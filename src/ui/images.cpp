#include "images.h"

#include "core/i18n.h"

#include <QBuffer>
#include <QImageReader>
#include <QLocale>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

/// A drawing has no pixels of its own, and icons are small.
constexpr int DrawingSize = 512;
/// Larger pictures are made smaller, because the graphics card has limits, too.
constexpr int LargestSide = 4096;

std::pair<QImage, QString> read(QByteArray data)
{
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QByteArray format = reader.format();
    const QSize size = reader.size();
    const bool isDrawing = format.startsWith("svg");
    if (size.isValid() && (isDrawing || std::max(size.width(), size.height()) > LargestSide)) {
        const int side = isDrawing ? DrawingSize : LargestSide;
        reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio));
    }
    const QImage image = reader.read();
    if (image.isNull()) {
        return {{}, _("This picture cannot be shown")};
    }
    const QSize shown = !size.isValid() ? image.size() : reader.transformation() & QImageIOHandler::TransformationRotate90 ? size.transposed() : size;
    return {image, u"%1 × %2, %3, %4"_s.arg(shown.width()).arg(shown.height()).arg(QString::fromLatin1(format).toUpper(), QLocale().formattedDataSize(data.size()))};
}

} // namespace

bool isImage(const QString &path)
{
    static const QStringList endings{u"png"_s, u"jpg"_s, u"jpeg"_s, u"gif"_s, u"webp"_s, u"bmp"_s, u"ico"_s, u"svg"_s, u"svgz"_s, u"avif"_s, u"jxl"_s, u"tif"_s, u"tiff"_s, u"xpm"_s};
    return endings.contains(path.section(u'.', -1).toLower());
}

Images readImages(const Versions &versions)
{
    Images images;
    if (versions.before) {
        std::tie(images.before, images.beforeInfo) = read(*versions.before);
    }
    if (versions.after) {
        std::tie(images.after, images.afterInfo) = read(*versions.after);
    }
    return images;
}

} // namespace civi
