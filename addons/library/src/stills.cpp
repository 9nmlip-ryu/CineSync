#include "art_selection.h"
#include <QDir>
#include <QImage>
#include <QScopeGuard>
#include <QBuffer>
#ifdef Q_OS_WIN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shobjidl.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
#endif

// Evaluate the area which survives a portrait crop as well as the whole still.
// Flat edges on all sides are common in studio idents and title cards.
int stillScore(QImage &image){
    if(image.width()<240||image.height()<100||image.width()<image.height()*1.25)return -1;
    auto probe=image.scaled(80,48,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    auto black=[&](int y){
        int lit=0;
        for(int x=0;x<80;x++)lit+=qGray(probe.pixel(x,y))>22;
        return lit<=2;
    };
    int top=0,end=48;
    while(top<end&&black(top))++top;
    while(end>top&&black(end-1))--end;
    if(end-top<28)return -1;
    const int y0=image.height()*top/48, y1=image.height()*end/48;
    if(top||end<48)image=image.copy(0,y0,image.width(),y1-y0);
    probe=image.scaled(80,48,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    int detailed=0,center=0,contrast=0;
    for(int j=0;j<4;j++)for(int i=0;i<5;i++){
        int edges=0;
        for(int y=j*12+1;y<(j+1)*12;y++)for(int x=i*16+1;x<(i+1)*16;x++){
            int v=qGray(probe.pixel(x,y));
            int delta=qAbs(v-qGray(probe.pixel(x-1,y)))+qAbs(v-qGray(probe.pixel(x,y-1)));
            if(delta>=12)++edges;
            contrast+=qMin(delta,50)*(i==2?3:1);
        }
        if(edges>=13){++detailed;if(i==2)++center;}
    }
    if(detailed<9||center<2)return -1;
    return contrast+1000*detailed+2500*center;
}

#ifdef Q_OS_WIN
namespace {
constexpr DWORD video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
QImage readFrame(IMFSourceReader *reader,LONGLONG when){
    PROPVARIANT pos{};pos.vt=VT_I8;pos.hVal.QuadPart=when;
    if(FAILED(reader->SetCurrentPosition(GUID_NULL,pos)))return {};
    ComPtr<IMFSample> sample;
    for(int i=0;i<8&&!sample;i++){
        DWORD flags=0;
        if(FAILED(reader->ReadSample(video,0,nullptr,&flags,nullptr,&sample))||
           (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM)))return {};
    }
    ComPtr<IMFMediaType> type;UINT64 size=0;GUID format{};
    if(!sample||FAILED(reader->GetCurrentMediaType(video,&type))||
       FAILED(type->GetGUID(MF_MT_SUBTYPE,&format))||format!=MFVideoFormat_RGB32||
       FAILED(type->GetUINT64(MF_MT_FRAME_SIZE,&size)))return {};
    UINT32 w=size>>32,h=UINT32(size);
    if(w<240||w>8192||h<100||h>4320)return {};
    ComPtr<IMFMediaBuffer> buffer;
    if(FAILED(sample->ConvertToContiguousBuffer(&buffer)))return {};
    ComPtr<IMF2DBuffer> surface;BYTE *p=nullptr;LONG stride=0;
    QImage image;
    if(SUCCEEDED(buffer.As(&surface))&&SUCCEEDED(surface->Lock2D(&p,&stride))){
        const auto unlock=qScopeGuard([&]{surface->Unlock2D();});
        if(!p||qAbs(qint64(stride))<w*4)return {};
        if(stride<0)p+=qint64(h-1)*stride;
        image=QImage(p,w,h,qAbs(qint64(stride)),QImage::Format_RGB32).scaledToWidth(qMin(960u,w),Qt::SmoothTransformation).copy();
        if(stride<0)image=image.mirrored();
    }else{
        DWORD length=0;
        if(FAILED(buffer->Lock(&p,nullptr,&length)))return {};
        const auto unlock=qScopeGuard([&]{buffer->Unlock();});
        UINT32 pitch=0;
        if(FAILED(type->GetUINT32(MF_MT_DEFAULT_STRIDE,&pitch)))pitch=w*4;
        const auto bytes=qAbs(qint64(LONG(pitch)));
        if(!p||bytes<w*4||bytes*h>length)return {};
        image=QImage(p,w,h,bytes,QImage::Format_RGB32).scaledToWidth(qMin(960u,w),Qt::SmoothTransformation).copy();
        if(LONG(pitch)<0)image=image.mirrored();
    }
    return image;
}

// Media Foundation is optional on Windows N. Resolve from System32 only,
// keeping the audio-only FFmpeg build and the shell fallback independent.
// The best of the pictures at these places, or the first that will do.
QImage scene(const QString &path,std::initializer_list<int> places,bool first){
    auto platform=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto library=LoadLibraryExW(L"mfreadwrite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto unload=qScopeGuard([&]{if(library)FreeLibrary(library);if(platform)FreeLibrary(platform);});
    if(!platform||!library)return {};
    auto start=reinterpret_cast<decltype(&MFStartup)>(GetProcAddress(platform,"MFStartup"));
    auto stop=reinterpret_cast<decltype(&MFShutdown)>(GetProcAddress(platform,"MFShutdown"));
    auto attributes=reinterpret_cast<decltype(&MFCreateAttributes)>(GetProcAddress(platform,"MFCreateAttributes"));
    auto mediaType=reinterpret_cast<decltype(&MFCreateMediaType)>(GetProcAddress(platform,"MFCreateMediaType"));
    auto open=reinterpret_cast<decltype(&MFCreateSourceReaderFromURL)>(GetProcAddress(library,"MFCreateSourceReaderFromURL"));
    if(!start||!stop||!attributes||!mediaType||!open||FAILED(start(MF_VERSION,MFSTARTUP_LITE)))return {};
    const auto shutdown=qScopeGuard([&]{stop();});
    ComPtr<IMFAttributes> opts;ComPtr<IMFSourceReader> reader;ComPtr<IMFMediaType> type;
    if(FAILED(attributes(&opts,1))||FAILED(opts->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))||
       FAILED(open(path.toStdWString().c_str(),opts.Get(),&reader))||
       FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))||
       FAILED(reader->SetStreamSelection(video,TRUE))||FAILED(mediaType(&type))||
       FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video))||
       FAILED(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32))||
       FAILED(reader->SetCurrentMediaType(video,nullptr,type.Get())))return {};
    PROPVARIANT duration{};
    const auto clear=qScopeGuard([&]{PropVariantClear(&duration);});
    if(FAILED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&duration))||
       duration.vt!=VT_UI8||duration.uhVal.QuadPart<10000000||duration.uhVal.QuadPart>864000000000ull)return {};
    QImage best;int high=-1;
    for(int percent:places){
        auto frame=readFrame(reader.Get(),duration.uhVal.QuadPart*percent/100);
        auto score=stillScore(frame);
        if(score>high){high=score;best=frame;if(first)break;}
    }
    return best;
}
}

static QImage still(const QString &file,std::initializer_list<int> places,bool first){
    if(!QDir::isAbsolutePath(file)||FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return {};
    const auto cleanup=qScopeGuard([]{CoUninitialize();});
    auto path=QDir::toNativeSeparators(file);
    auto image=scene(path,places,first);
    if(image.isNull()){
        ComPtr<IShellItemImageFactory> factory;
        HBITMAP bitmap=nullptr;
        if(FAILED(SHCreateItemFromParsingName(path.toStdWString().c_str(),nullptr,IID_PPV_ARGS(&factory)))||
           FAILED(factory->GetImage(SIZE{650,400},SIIGBF_THUMBNAILONLY,&bitmap)))return {};
        image=QImage::fromHBITMAP(bitmap);DeleteObject(bitmap);
        if(stillScore(image)<0)return {};
    }
    return image;
}
QByteArray thumbnail(QString file){
    const auto image=still(file,{32,48,67},false);
    if(image.isNull())return {};
    QByteArray data;QBuffer buf(&data);buf.open(QIODevice::WriteOnly);
    image.save(&buf,"PNG");
    return data;
}
// Past the opening, and early enough not to give the end away.
QImage episodeStill(QString file){return still(file,{26,38,52},true);}
#endif
