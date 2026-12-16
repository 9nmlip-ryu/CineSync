// Compile the app's vector mark into Windows and Chromium resources.
#include <QBuffer>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QImageReader>
#include <QSaveFile>

static bool save(const QString &file, const QByteArray &bytes) {
    QSaveFile out(file);
    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2 && argc != 3) return 1;
    QDir root(app.arguments().at(1));
    QImageReader svg(root.filePath("assets/CineSync.svg"));
    svg.setScaledSize({1024, 1024});
    const auto mark = svg.read();
    if (mark.isNull()) return 2;
    if (argc == 3) return mark.save(app.arguments().at(2), "PNG") ? 0 : 3;

    constexpr quint16 sizes[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    const quint16 count = std::size(sizes);
    QByteArray directory, payload;
    QDataStream ico(&directory, QIODevice::WriteOnly);
    ico.setByteOrder(QDataStream::LittleEndian);
    ico << quint16(0) << quint16(1) << count;
    for (int n : sizes) {
        QBuffer png;
        if (!png.open(QIODevice::WriteOnly) ||
            !mark.scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(&png, "PNG")) return 3;
        const auto &data = png.data();
        if (n == 64 && !save(root.filePath("assets/icon64.png"), data)) return 4;
        if ((n == 16 || n == 32 || n == 48 || n == 128) &&
            !save(root.filePath(QString("extension/icon%1.png").arg(n)), data)) return 5;
        // ICO uses a zero byte for the 256 pixel size.
        ico << quint8(n) << quint8(n) << quint16(0) << quint16(1) << quint16(32)
            << quint32(data.size()) << quint32(6 + 16 * count + payload.size());
        payload += data;
    }
    return save(root.filePath("assets/icon.ico"), directory + payload) ? 0 : 6;
}
