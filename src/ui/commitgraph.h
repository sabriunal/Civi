#pragma once

#include <QColor>
#include <QQuickPaintedItem>

namespace civi {

/// The lines and the dot of one row in the history
class CommitGraph : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(int lane MEMBER m_lane NOTIFY changed)
    Q_PROPERTY(int laneColor MEMBER m_laneColor NOTIFY changed)
    /// Five numbers for each line; see CommitModel::LinesRole
    Q_PROPERTY(QList<int> lines MEMBER m_lines NOTIFY changed)
    Q_PROPERTY(qreal laneWidth MEMBER m_laneWidth NOTIFY changed)

public:
    explicit CommitGraph(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void changed();

private:
    int m_lane = 0;
    int m_laneColor = 0;
    QList<int> m_lines;
    qreal m_laneWidth = 12;
};

} // namespace civi
