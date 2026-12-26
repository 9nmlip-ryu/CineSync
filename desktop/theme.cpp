#include "desktop.h"
#include "opening.h"
#include "avatar_letters.h"
#include <QColor>
#include <QRegularExpression>
#include <cmath>

namespace {
constexpr auto blue = "#5aa7ff";
bool valid(const QString &hex) {
    static const QRegularExpression format("\\A#[0-9a-fA-F]{6}\\z");
    return format.match(hex).hasMatch();
}
QColor mix(QColor a, QColor b, double amount) {
    auto lerp = [amount](int x, int y) {return qRound(x + amount * (y - x));};
    return {lerp(a.red(),b.red()), lerp(a.green(),b.green()), lerp(a.blue(),b.blue())};
}
double luminance(QColor c) {
    auto linear = [](double v) {return v <= .04045 ? v/12.92 : std::pow((v+.055)/1.055,2.4);};
    return .2126*linear(c.redF()) + .7152*linear(c.greenF()) + .0722*linear(c.blueF());
}
double contrast(QColor a, QColor b) {
    const auto x=luminance(a)+.05, y=luminance(b)+.05;
    return qMax(x,y)/qMin(x,y);
}
// Keep the user's original RGB value. Only adjust roles that lack contrast.
QColor readable(QColor color, QColor background, QColor toward, double ratio=4.5) {
    for(int i=0;i<32;++i) {
        auto candidate=mix(color,toward,i/32.);
        if(contrast(candidate,background)>=ratio)return candidate;
    }
    return toward;
}
}

// The same choice as logoColors in Theme.qml, before there is any QML.
OpeningLook Desktop::openingLook()const{
    const auto colors=themeColors();
    const QColor ground(colors["bg"].toString()),pale("#f4f6fa"),deep("#14181f");
    const QColor ink=contrast(pale,ground)>=contrast(deep,ground)?pale:deep;
    const auto pair=[](const char *a,const char *b,const char *c){return Brand::Colors{QColor(a),QColor(b),QColor(c),{}};};
    const auto dark=pair("#3fcf8e","#4f9cff","#48b7c4"),light=pair("#18a866","#2f7ae5","#2391a6");
    const auto least=[&](const Brand::Colors &c){return qMin(contrast(c.green,ground),contrast(c.blue,ground));};
    const bool onDark=least(dark)>=least(light);
    auto own=onDark?dark:light;
    if(const int tint=prefs.value("ui/logoTint").toInt()){
        const auto mono=prefs.value("ui/logoMono").toString();
        const QColor one=mono.isEmpty()?ink:QColor(mono);
        if(tint==1)own.green=own.blue=own.blend=one;
        else{
            own.green=mix(one,Qt::white,onDark?.5:.18);own.blue=mix(one,Qt::black,onDark?0:.38);
            own.blend=mix(own.green,own.blue,.5);
        }
    }
    own.ink=ink;
    return {own,ground,colors["day"].toBool(),!prefs.contains("ui/opened"),reduceMotion()};
}
bool Desktop::setThemeColor(QString hex, bool custom) {
    hex=hex.trimmed().toLower();
    if(!valid(hex))return false;
    prefs.setValue("theme/accent",hex);
    if(custom)prefs.setValue("theme/custom",hex);
    emit themeChanged();
    return true;
}

namespace {
constexpr auto defaultSurface = "#18283b";
bool isDay(int mode,const QString &surface) {
    return mode==1 || (mode==2 && luminance(QColor(surface))>.18);
}
QVariantMap makePalette(int mode,const QString &surface,const QString &chosen,const QString &saved) {
    const bool day=isDay(mode,surface);
    const bool personal=mode==2;
    const QColor source(chosen),white(Qt::white),black(Qt::black);
    const QColor bg(personal?surface:QString(day?"#f3f5f8":"#0c1016"));
    const auto pale=mix(bg,white,.94), dark=mix(bg,black,.88);
    const auto opposite=day?dark:pale;
    const auto toward=day?black:white;
    // Preserve the base RGB. Keep custom reading surfaces on the same side
    // of the contrast boundary, including mid-tone and saturated backgrounds.
    auto surfaceTone=[&](double amount) {
        auto result=mix(bg,opposite,amount);
        if(contrast(result,toward)<4.5)return readable(result,toward,day?white:black);
        return result;
    };
    const auto card=personal?(day?mix(bg,pale,.63):surfaceTone(.07)):QColor(day?"#ffffff":"#151a24");
    auto textOnAll=[&](QColor color,double ratio){
        return readable(color,day?bg:card,toward,ratio);
    };
    QVariantMap colors{{"base",chosen},{"custom",valid(saved)?saved:QString()},
        {"scheme",mode},{"baseSurface",surface},{"day",day},{"bg",bg.name()},{"card",card.name()},
        {"brand",blue},{"ink","#07192e"},{"hover","#83c1ff"},{"pressed","#458ddf"},
        {"accent",day?"#145cae":"#73b6ff"},{"selected",day?"#cedff5":"#1c324d"},
        {"outline",day?"#dae7f7":"#142439"},{"deep","#275f9e"},
        {"edge","#5298ec"},{"muted",day?"#93bdee":"#3567a4"},{"check","#83c1ff"},
        {"toggle",day?"#307bdb":blue},{"screen",day?"#377ece":"#d4eaff"},
        {"glow",day?"#377ece":"#3d91ff"}};
    if(personal){
        colors["side"]=surfaceTone(day?.041:.033).name();
        colors["line"]=mix(bg,opposite,day?.142:.135).name();
        colors["stroke"]=mix(bg,opposite,day?.159:.164).name();
        colors["border"]=mix(bg,opposite,.228).name();
        colors["field"]=(day?surfaceTone(.04):mix(bg,dark,.21)).name();
        colors["button"]=surfaceTone(day?.052:.115).name();
        colors["buttonHover"]=surfaceTone(.14).name();
        colors["checked"]=(day?pale:surfaceTone(.155)).name();
        colors["text"]=textOnAll(mix(bg,opposite,.97),7).name();
        colors["dim"]=textOnAll(mix(bg,opposite,.69),4.5).name();
        const auto green=textOnAll(QColor(day?"#006c48":"#5fd69a"),4.5);
        colors["green"]=green.name();
        colors["greenSoft"]=mix(card,green,.12).name();
        colors["red"]=textOnAll(QColor(day?"#b5323e":"#ff9386"),4.5).name();
        colors["whisper"]=textOnAll(QColor(day?"#7357d6":"#a98bff"),4.5).name();
        colors["dangerBg"]=mix(card,QColor(colors["red"].toString()),.10).name();
    }
    if(chosen==blue&&!personal){
        if(day){
            colors["brand"]="#216bc0";colors["ink"]="#ffffff";
            colors["hover"]="#185fae";colors["pressed"]="#134d90";
        }
        return colors;
    }
    const auto panel=personal?card:QColor(day?"#eaeef3":"#181b22");
    const auto brand=readable(source,panel,toward,personal?2.35:1.95);
    auto selected=mix(panel,source,day?.17:.21);
    if(personal)selected=readable(mix(panel,source,day?.155:.205),toward,day?white:black);
    const auto ink=contrast(brand,white)>contrast(brand,black)?white:black;
    const auto hover=mix(brand,ink==white?black:white,personal?.13:.17);
    auto accent=readable(source,selected,toward,4.6);
    if(personal)accent=textOnAll(accent,4.5);
    colors["brand"]=brand.name();
    colors["ink"]=ink.name();
    colors["hover"]=hover.name();
    colors["pressed"]=readable(mix(brand,ink,.12),ink,ink==white?black:white).name();
    colors["accent"]=accent.name();
    colors["selected"]=selected.name();
    colors["outline"]=mix(panel,source,personal?.09:.08).name();
    colors["deep"]=readable(mix(source,black,.25),white,black).name();
    colors["edge"]=readable(source,panel,toward,2.6).name();
    colors["muted"]=mix(panel,brand,.55).name();
    colors["check"]=readable(brand,QColor("#07192e"),white).name();
    colors["toggle"]=readable(brand,white,black,2.3).name();
    colors["screen"]=(day?accent:mix(brand,white,.68)).name();
    colors["glow"]=brand.name();
    return colors;
}
}
QVariantMap Desktop::themeColors() const {
    auto chosen=prefs.value("theme/accent").toString().toLower();
    if(!valid(chosen))chosen=blue;
    auto surface=prefs.value("theme/surface").toString().toLower();
    if(!valid(surface))surface=defaultSurface;
    int mode=prefs.value("theme/personal",false).toBool()?2:(light()?1:0);
    return makePalette(mode,surface,chosen,prefs.value("theme/custom").toString().toLower());
}

QVariantMap Desktop::previewColors(int mode,QString surface,QString accent) const {
    if(mode<0||mode>2||!valid(surface)||!valid(accent))return themeColors();
    return makePalette(mode,surface.toLower(),accent.toLower(),prefs.value("theme/custom").toString());
}

QString Desktop::avatarLetter(const QString &name,const QStringList &group)const {return Avatar::letter(name,group);}
bool Desktop::setInterface(int mode,QString surface,QString accent) {
    if(mode<0||mode>2||!valid(surface)||!valid(accent))return false;
    const bool day=isDay(mode,surface);
    const bool changed=day!=light();
    prefs.setValue("theme/personal",mode==2);
    prefs.setValue("theme/surface",surface.toLower());
    prefs.setValue("light",day);
    if(prefs.value("theme/accent",blue).toString()!=accent.toLower()){
        prefs.setValue("theme/accent",accent.toLower());
        prefs.setValue("theme/custom",accent.toLower());
    }
    emit themeChanged();
    if(changed)emit updated();
    return true;
}

void Desktop::resetColors() {
    for(auto key:{"theme/personal","theme/surface","theme/accent","theme/custom","light"})prefs.remove(key);
    emit themeChanged();
    emit updated();
}
