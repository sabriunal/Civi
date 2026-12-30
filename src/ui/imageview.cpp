#include "imageview.h"

#include <QPainter>

#include <algorithm>

civi::ImageView::ImageView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &ImageView::changed, this, [this] {
        m_difference = {};
    });
    connect(this, &ImageView::changed, this, &ImageView::placeChanged);
    connect(this, &QQuickItem::widthChanged, this, &ImageView::placeChanged);
    connect(this, &QQuickItem::heightChanged, this, &ImageView::placeChanged);
    connect(this, &ImageView::changed, this, [this] {
        update();
    });
}

QRectF civi::ImageView::place() const
{
    if (m_frame.isEmpty() || width() <= 0 || height() <= 0) {
        return {};
    }
    const qreal scale = std::min({1.0, width() / m_frame.width(), height() / m_frame.height()});
    const QSizeF size = QSizeF(m_frame) * scale;
    return {QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size};
}

const QImage &civi::ImageView::difference() const
{
    if (m_difference.isNull() && !m_image.isNull() && !m_other.isNull() && !m_frame.isEmpty()) {
        // Both on gray, so that also what is transparent in only one of them differs
        const auto onGray = [this](const QImage &image) {
            QImage canvas(m_frame, QImage::Format_RGB32);
            canvas.fill(Qt::gray);
            QPainter painter(&canvas);
            const QSize rest = m_frame - image.size();
            painter.drawImage(QRect(QPoint(rest.width() / 2, rest.height() / 2), image.size()), image);
            return canvas;
        };
        m_difference = onGray(m_image);
        QPainter painter(&m_difference);
        painter.setCompositionMode(QPainter::CompositionMode_Difference);
        painter.drawImage(0, 0, onGray(m_other));
    }
    return m_difference;
}

bool civi::ImageView::isSame() const
{
    const QImage &image = difference();
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        if (std::any_of(line, line + image.width(), [](QRgb pixel) {
                return (pixel & RGB_MASK) != 0;
            })) {
            return false;
        }
    }
    return !image.isNull();
}

void civi::ImageView::paint(QPainter *painter)
{
    const QRectF frame = place();
    if (m_image.isNull() || frame.isEmpty()) {
        return;
    }
    if (!m_other.isNull()) {
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(frame, difference());
        return;
    }
    const qreal scale = frame.width() / m_frame.width();
    QRectF target(QPointF(), QSizeF(m_image.size()) * scale);
    target.moveCenter(frame.center());
    painter->setClipRect(QRectF(frame.x() + m_from * frame.width(), frame.y(), (m_to - m_from) * frame.width(), frame.height()));

    // Squares behind what is transparent, as everywhere
    constexpr int Square = 8;
    QImage squares(2 * Square, 2 * Square, QImage::Format_RGB32);
    squares.fill(QColor(0xff, 0xff, 0xff));
    QPainter pattern(&squares);
    pattern.fillRect(0, 0, Square, Square, QColor(0xd8, 0xd8, 0xd8));
    pattern.fillRect(Square, Square, Square, Square, QColor(0xd8, 0xd8, 0xd8));
    pattern.end();
    painter->fillRect(target, QBrush(squares));

    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(target, m_image);
}
