#include "desktop.h"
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

bool Desktop::setThemeColor(QString hex, bool custom) {
    hex=hex.trimmed().toLower();
    if(!valid(hex))return false;
    prefs.setValue("theme/accent",hex);
    if(custom)prefs.setValue("theme/custom",hex);
    emit themeChanged();
    return true;
}

QVariantMap Desktop::themeColors() const {
    auto chosen=prefs.value("theme/accent").toString().toLower();
    if(!valid(chosen))chosen=blue;
    auto saved=prefs.value("theme/custom").toString().toLower();
    const bool day=light();
    QVariantMap colors{{"base",chosen},{"custom",valid(saved)?saved:QString()},
        {"brand",blue},{"ink","#07192e"},{"hover","#83c1ff"},{"pressed","#458ddf"},
        {"accent",day?"#145cae":"#73b6ff"},{"selected",day?"#cedff5":"#1c324d"},
        {"outline",day?"#dae7f7":"#142439"},{"deep","#275f9e"},
        {"edge","#5298ec"},{"muted",day?"#93bdee":"#3567a4"},{"check","#83c1ff"},
        {"toggle",day?"#307bdb":blue},{"screen",day?"#377ece":"#d4eaff"},
        {"glow",day?"#377ece":"#3d91ff"}};
    if(chosen==blue){
        if(day){
            colors["brand"]="#216bc0";colors["ink"]="#ffffff";
            colors["hover"]="#185fae";colors["pressed"]="#134d90";
        }
        return colors;
    }

    const QColor source(chosen), white(Qt::white), black(Qt::black);
    const QColor card(day?"#eaeef3":"#181b22");
    const auto toward=day?black:white;
    const auto brand=readable(source,card,toward,1.95);
    const auto selected=mix(card,source,day?.17:.21);
    const auto ink=contrast(brand,white)>contrast(brand,black)?white:black;
    const auto hover=mix(brand,ink==white?black:white,.17);
    const auto accent=readable(source,selected,toward,4.6);
    colors["brand"]=brand.name();
    colors["ink"]=ink.name();
    colors["hover"]=hover.name();
    colors["pressed"]=readable(mix(brand,ink,.12),ink,ink==white?black:white).name();
    colors["accent"]=accent.name();
    colors["selected"]=selected.name();
    colors["outline"]=mix(card,source,.08).name();
    colors["deep"]=readable(mix(source,black,.25),white,black).name();
    colors["edge"]=readable(source,card,toward,2.6).name();
    colors["muted"]=mix(card,brand,.55).name();
    colors["check"]=readable(brand,QColor("#07192e"),white).name();
    colors["toggle"]=readable(brand,white,black,2.3).name();
    colors["screen"]=(day?accent:mix(brand,white,.68)).name();
    colors["glow"]=brand.name();
    return colors;
}
