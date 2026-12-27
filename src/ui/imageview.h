#pragma once

#include <QImage>
#include <QQuickPaintedItem>

namespace civi {

/// A picture in the middle of the item. It is made smaller to fit, but never larger.
class ImageView : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QImage image MEMBER m_image NOTIFY changed)
    /// The size that has to fit, so that two pictures have the same scale
    Q_PROPERTY(QSize frame MEMBER m_frame NOTIFY changed)
    /// Only the part between these is painted; 0 is the left and 1 the right side of the frame.
    Q_PROPERTY(qreal from MEMBER m_from NOTIFY changed)
    Q_PROPERTY(qreal to MEMBER m_to NOTIFY changed)
    /// Where the frame is in the item
    Q_PROPERTY(QRectF place READ place NOTIFY placeChanged)

public:
    explicit ImageView(QQuickItem *parent = nullptr);

    QRectF place() const;
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void changed();
    void placeChanged();

private:
    QImage m_image;
    QSize m_frame;
    qreal m_from = 0;
    qreal m_to = 1;
};

} // namespace civi
