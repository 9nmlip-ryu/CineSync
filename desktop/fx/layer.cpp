#include "layer.h"
#include <QFile>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRunnable>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QtConcurrentRun>
#include <utility>

struct FxLayer::Pictures {
    std::unique_ptr<QSGTexture> sheet[2];
};
namespace {
struct Vertex {float x,y,u,v,sheet;uchar r,g,b,a;};
const QSGGeometry::AttributeSet &layout(){
    static const QSGGeometry::Attribute fields[]={
        QSGGeometry::Attribute::create(0,2,QSGGeometry::FloatType,true),
        QSGGeometry::Attribute::create(1,3,QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(2,4,QSGGeometry::UnsignedByteType)};
    static const QSGGeometry::AttributeSet set={3,sizeof(Vertex),fields};
    return set;
}
class SpriteMaterial final:public QSGMaterial {
public:
    std::shared_ptr<FxLayer::Pictures> pictures;
    explicit SpriteMaterial(std::shared_ptr<FxLayer::Pictures> p):pictures(std::move(p)){setFlag(Blending);}
    QSGMaterialType *type()const override{static QSGMaterialType t;return &t;}
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode)const override;
    int compare(const QSGMaterial *other)const override{
        auto a=pictures.get(),b=static_cast<const SpriteMaterial*>(other)->pictures.get();
        return a==b?0:a<b?-1:1;
    }
};
class SpriteShader final:public QSGMaterialShader {
public:
    SpriteShader(){
        setShaderFileName(VertexStage,QStringLiteral(":/fx/sprite.vert.qsb"));
        setShaderFileName(FragmentStage,QStringLiteral(":/fx/sprite.frag.qsb"));
    }
    bool updateUniformData(RenderState &state,QSGMaterial*,QSGMaterial*)override{
        auto data=state.uniformData()->data();
        if(state.isMatrixDirty())memcpy(data,state.combinedMatrix().constData(),64);
        const float opacity=state.opacity();
        if(state.isOpacityDirty())memcpy(data+64,&opacity,4);
        return state.isMatrixDirty()||state.isOpacityDirty();
    }
    void updateSampledImage(RenderState &state,int binding,QSGTexture **texture,QSGMaterial *material,QSGMaterial*)override{
        auto sheet=static_cast<SpriteMaterial*>(material)->pictures->sheet[binding-1].get();
        sheet->commitTextureOperations(state.rhi(),state.resourceUpdateBatch());
        *texture=sheet;
    }
};
QSGMaterialShader *SpriteMaterial::createShader(QSGRendererInterface::RenderMode)const{return new SpriteShader;}

QList<QImage> readPictures(){
    QList<QImage> result;
    for(auto name:{":/fx/sprite.vert.qsb",":/fx/sprite.frag.qsb"})if(!QFile::exists(QString::fromLatin1(name)))return {};
    for(auto name:{":/fx/pieces.webp",":/fx/juice.webp"}){
        QImage image(QString::fromLatin1(name));
        if(image.isNull())return {};
        result<<image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    }
    return result;
}
}

FxLayer::FxLayer(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&FxLayer::optionsChanged,this,[this]{stage.still=still;stage.subtitles=subtitles;});
    connect(&loader,&QFutureWatcherBase::finished,this,[this]{loaded(loader.result());});
}
void FxLayer::loaded(const QList<QImage> &result){
    images=result;
    const auto waiting=std::exchange(unseen,{});
    if(images.isEmpty()){
        failed=true;emit readyChanged();
        // First the others, so that the window need not close in between.
        for(const auto &t:waiting)emit missed(t.mark,t.actor,t.name,t.mine);
        clear();
    }
    update();
}
FxLayer::~FxLayer(){loader.waitForFinished();releaseResources();}
bool FxLayer::ready()const{
    if(rehearsal)return !failed;
#ifdef Q_OS_MACOS
    return false;
#else
    return !failed&&window()&&window()->rendererInterface()->graphicsApi()!=QSGRendererInterface::Software;
#endif
}
void FxLayer::load(){
    if(rehearsal||failed||loader.isRunning()||!images.isEmpty())return;
    loader.setFuture(QtConcurrent::run(readPictures));
}
bool FxLayer::play(const QString &mark,const QString &actor,const QString &name,bool mine){
    const int kind=mark=="🍅"?fx::Stage::Tomatoes:mark=="🍿"?fx::Stage::Popcorn:mark=="🎉"?fx::Stage::Party:-1;
    if(kind<0||!ready()||width()<=0||height()<=0)return false;
    if(!pictures){load();if(images.isEmpty())unseen.append({mark,actor,name,mine});}
    stage.aspect=width()/height();
    stage.play(fx::Stage::Kind(kind),actor,named?name:QString(),mine,QRandomGenerator::global()->generate());
    refresh();
    return true;
}
void FxLayer::advance(double seconds){
    if(!active)return;
    // The first throw starts when it can be seen: the window and the pictures take a moment.
    if(!rehearsal&&(!pictures||!painted)&&(waited+=seconds)<1.5){update();return;}
    stage.step(qBound(0.,seconds,.05));
    refresh();
}
void FxLayer::clear(){unseen.clear();stage.clear();refresh();}
void FxLayer::refresh(){
    if(namesNow!=stage.names()||crowdNow!=stage.crowd()){
        namesNow=stage.names();crowdNow=stage.crowd();emit wordsChanged();
    }
    if(active!=stage.busy()){
        active=!active;waited=0;painted=false;
        emit busyChanged();
    }
    update();
}
void FxLayer::itemChange(ItemChange change,const ItemChangeData &value){
    if(change==ItemSceneChange){
        disconnect(farewell);
        if(value.window)farewell=connect(value.window,&QQuickWindow::sceneGraphInvalidated,this,[this]{pictures.reset();},Qt::DirectConnection);
        emit readyChanged();
    }
    QQuickItem::itemChange(change,value);
}
// Textures have to be let go where they were made.
void FxLayer::releaseResources(){
    struct Job final:QRunnable {
        std::shared_ptr<Pictures> last;
        void run()override{last.reset();}
    };
    if(!pictures)return;
    auto job=new Job;job->last=std::move(pictures);
    if(window())window()->scheduleRenderJob(job,QQuickWindow::NoStage);
    else delete job;
}
QSGNode *FxLayer::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    auto node=static_cast<QSGGeometryNode*>(old);
    painted=true;
    if(!pictures&&ready()&&!rehearsal){
        if(images.isEmpty()){
            // The window was taken down in between.
            if(active)QMetaObject::invokeMethod(this,[this]{load();},Qt::QueuedConnection);
        }else{
            pictures=std::make_shared<Pictures>();
            for(int i=0;i<2;++i){
                auto &sheet=pictures->sheet[i];
                sheet.reset(window()->createTextureFromImage(images[i],{QQuickWindow::TextureHasAlphaChannel,QQuickWindow::TextureHasMipmaps}));
                sheet->setFiltering(QSGTexture::Linear);sheet->setMipmapFiltering(QSGTexture::Linear);
            }
            images.clear();
        }
    }
    fx::Sprites out;
    if(pictures&&active)stage.draw(out);
    // A node that starts without content is never picked up again: rather have none.
    if(out.list.isEmpty()){delete node;return nullptr;}
    if(!node){
        node=new QSGGeometryNode;
        auto geometry=new QSGGeometry(layout(),0,0,QSGGeometry::UnsignedShortType);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        geometry->setVertexDataPattern(QSGGeometry::StreamPattern);geometry->setIndexDataPattern(QSGGeometry::StreamPattern);
        node->setGeometry(geometry);node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new SpriteMaterial(pictures));node->setFlag(QSGNode::OwnsMaterial);
    }
    const int count=out.list.size();
    node->geometry()->allocate(count*4,count*6);
    auto v=static_cast<Vertex*>(node->geometry()->vertexData());
    auto index=node->geometry()->indexDataAsUShort();
    const double unit=height(),middle=width()/2;
    const QSizeF sizes[2]={pictures->sheet[0]->textureSize(),pictures->sheet[1]->textureSize()};
    for(int i=0;i<count;++i){
        const auto &s=out.list[i];const auto &size=sizes[s.cell.sheet];
        const float c=std::cos(s.angle),k=std::sin(s.angle);
        const double x=middle+(s.x-stage.aspect/2)*unit,y=s.y*unit;
        const uchar alpha=uchar(255*s.alpha+.5f);
        const auto tint=[&](float channel){return uchar(255*qMin(1.f,s.alpha*s.light*channel)+.5f);};
        const uchar red=tint(s.red),green=tint(s.green),blue=tint(s.blue);
        for(int corner=0;corner<4;++corner){
            const int right=corner&1,low=corner>>1;
            const float px=(right-.5f)*s.w,py=(low-.5f)*s.h;
            *v++={float(x+(px*c-py*k)*unit),float(y+(px*k+py*c)*unit),
                float((s.cell.x+(right?s.cell.w-.5:.5))/size.width()),float((s.cell.y+(low?s.cell.h-.5:.5))/size.height()),
                float(s.cell.sheet),red,green,blue,alpha};
        }
        for(int corner:{0,1,2,2,1,3})*index++=quint16(i*4+corner);
    }
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
