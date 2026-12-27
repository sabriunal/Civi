#include "commitgraph.h"

#include <QPainter>
#include <QPainterPath>

namespace civi {
namespace {

/// Can be seen on light and dark backgrounds
QColor colorOf(int number)
{
    static constexpr std::array Colors{0x3d8fd1, 0xd9822b, 0x3fa45b, 0xc9518f, 0x8a6fd1, 0x2aa1a1, 0xb58a1b, 0xd1534f};
    return QColor::fromRgb(QRgb(Colors[std::size_t(number) % Colors.size()]));
}

} // namespace

CommitGraph::CommitGraph(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &CommitGraph::changed, this, [this] {
        update();
    });
}

void CommitGraph::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const auto x = [this](int lane) {
        return (lane + 0.5) * m_laneWidth;
    };
    const qreal middle = height() / 2;
    for (qsizetype i = 0; i + 4 <= m_lines.size(); i += 4) {
        const qreal from = x(m_lines[i]);
        const qreal to = x(m_lines[i + 1]);
        const qreal top = m_lines[i + 2] ? middle : 0;
        const qreal bottom = m_lines[i + 2] ? height() : middle;
        QPainterPath path(QPointF(from, top));
        path.cubicTo(QPointF(from, (top + bottom) / 2), QPointF(to, (top + bottom) / 2), QPointF(to, bottom));
        painter->setPen(QPen(colorOf(m_lines[i + 3]), 2));
        painter->drawPath(path);
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(colorOf(m_laneColor));
    painter->drawEllipse(QPointF(x(m_lane), middle), m_laneWidth * 0.32, m_laneWidth * 0.32);
}

} // namespace civi
