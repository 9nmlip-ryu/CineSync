#import <AVFoundation/AVFoundation.h>
#import <Security/Security.h>
#include "../vault.h"
#include "../art_selection.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <QBuffer>
#include <QDesktopServices>
#include <QImage>
#include <QSettings>
#include <QUrl>
#include <QScopeGuard>
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QVersionNumber>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>

namespace {
QByteArray localKey(bool create){
    @autoreleasepool {
        NSDictionary *identity=@{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
            (__bridge id)kSecAttrService:@"io.github.9nmlip-ryu.CineSync",
            (__bridge id)kSecAttrAccount:@"desktop-v1"};
        NSMutableDictionary *query=[NSMutableDictionary dictionaryWithDictionary:identity];
        query[(__bridge id)kSecReturnData]=@YES;
        CFTypeRef out=nullptr;
        auto status=SecItemCopyMatching((__bridge CFDictionaryRef)query,&out);
        if(status==errSecSuccess&&out){
            auto bytes=QByteArray::fromCFData((CFDataRef)out);CFRelease(out);return bytes;
        }
        if(!create||status!=errSecItemNotFound)return {};
        QByteArray bytes(32,Qt::Uninitialized);
        if(RAND_bytes(reinterpret_cast<unsigned char*>(bytes.data()),32)!=1)return {};
        auto entry=[NSMutableDictionary dictionaryWithDictionary:identity];
        entry[(__bridge id)kSecValueData]=[NSData dataWithBytes:bytes.constData() length:32];
        entry[(__bridge id)kSecAttrAccessible]=(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
        if(SecItemAdd((__bridge CFDictionaryRef)entry,nullptr)!=errSecSuccess)return {};
        return bytes;
    }
}
}
QByteArray vault(QByteArray input,bool unlock){
    if(input.isEmpty()||input.size()>16777216||(unlock&&(!input.startsWith("CSM1")||input.size()<=32)))return {};
    auto key=localKey(!unlock);
    if(key.size()!=32)return {};
    auto ctx=EVP_CIPHER_CTX_new();
    const auto cleanup=qScopeGuard([&]{OPENSSL_cleanse(key.data(),key.size());EVP_CIPHER_CTX_free(ctx);});
    auto ptr=[](QByteArray &b){return reinterpret_cast<unsigned char*>(b.data());};
    QByteArray nonce(12,Qt::Uninitialized),tag(16,Qt::Uninitialized);
    if(unlock){nonce=input.mid(4,12);tag=input.right(16);input=input.mid(16,input.size()-32);}
    else if(RAND_bytes(ptr(nonce),12)!=1)return {};
    int n=0,last=0;
    QByteArray out(input.size()+16,Qt::Uninitialized);
    if(!ctx||EVP_CipherInit_ex(ctx,EVP_aes_256_gcm(),nullptr,ptr(key),ptr(nonce),!unlock)!=1||
       EVP_CipherUpdate(ctx,ptr(out),&n,ptr(input),int(input.size()))!=1)return {};
    if(unlock&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,16,ptr(tag))!=1)return {};
    if(EVP_CipherFinal_ex(ctx,ptr(out)+n,&last)!=1)return {};
    out.resize(n+last);
    if(unlock)return out;
    if(EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,16,ptr(tag))!=1)return {};
    return "CSM1"+nonce+out+tag;
}
QByteArray thumbnail(QString file){
    @autoreleasepool {
        auto asset=[AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:file.toNSString()] options:nil];
        auto reader=[AVAssetImageGenerator assetImageGeneratorWithAsset:asset];
        reader.appliesPreferredTrackTransform=YES;
        reader.maximumSize=CGSizeMake(960,540);
        QImage best;int score=-1;
        for(double pos:{.32,.48,.67}){
            auto frame=[reader copyCGImageAtTime:CMTimeMultiplyByFloat64(asset.duration,pos) actualTime:nullptr error:nullptr];
            if(!frame)continue;
            QImage image(int(CGImageGetWidth(frame)),int(CGImageGetHeight(frame)),QImage::Format_ARGB32_Premultiplied);
            auto space=CGColorSpaceCreateDeviceRGB();
            auto ctx=CGBitmapContextCreate(image.bits(),image.width(),image.height(),8,image.bytesPerLine(),space,
                kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Host);
            if(ctx){
                CGContextDrawImage(ctx,CGRectMake(0,0,image.width(),image.height()),frame);
                CGContextRelease(ctx);
                auto value=stillScore(image);if(value>score){score=value;best=image;}
            }
            CGColorSpaceRelease(space);CGImageRelease(frame);
        }
        QByteArray data;QBuffer buf(&data);buf.open(QIODevice::WriteOnly);
        if(!best.isNull())best.save(&buf,"PNG");
        return data;
    }
}
class Desktop;
void updates(Desktop *,QSettings &,bool automatic){
    if(automatic||qApp->arguments().contains("--smoke"))return;
    const auto url=QUrl("https://github.com/9nmlip-ryu/CineSync/releases/latest");
    QDesktopServices::openUrl(url);
}
#include "../voice.h"
void Voice::readAloud(QString message){
    static AVSpeechSynthesizer *engine=nil;
    if(message.isEmpty()){
        [engine stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];return;
    }
    if(!engine)engine=[[AVSpeechSynthesizer alloc] init];
    if(engine.speaking)[engine stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
    AVSpeechUtterance *line=[AVSpeechUtterance speechUtteranceWithString:message.toNSString()];
    [engine speakUtterance:line];
}
