#include <QImageReader>
#include <QBuffer>
QImage decodedImage(QByteArray bytes){
    QBuffer buffer(&bytes);buffer.open(QBuffer::ReadOnly);QImageReader r(&buffer);
    auto size=r.size();
    if(!size.isValid()||size.width()>12000||size.height()>12000||qint64(size.width())*size.height()>24000000||
       !QList<QByteArray>{"jpeg","jpg","png","bmp","webp","gif"}.contains(r.format()))return {};
    r.setAutoTransform(true);return r.read();
}
QString checkedImage(QString base64){
    if(base64.isEmpty()||base64.size()>2100000)return {};
    auto image=decodedImage(QByteArray::fromBase64(base64.toLatin1(),QByteArray::AbortOnBase64DecodingErrors));
    if(image.isNull())return {};
    if(image.width()>1600||image.height()>1600)image=image.scaled(1600,1600,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    QByteArray out;QBuffer b(&out);b.open(QIODevice::WriteOnly);
    if(!image.save(&b,"JPEG",85)||out.size()>1700000)return {};
    return QString::fromLatin1(out.toBase64());
}
