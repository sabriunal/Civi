#include "history.h"

namespace civi {

QList<Commit> parseLog(const QByteArray &output)
{
    constexpr qsizetype Fields = 6;
    QList<Commit> commits;
    const QList<QByteArray> fields = output.split('\0');
    for (qsizetype i = 0; i + Fields <= fields.size(); i += Fields) {
        commits.append({
            .hash = QString::fromLatin1(fields[i]),
            .parents = QString::fromLatin1(fields[i + 1]).split(u' ', Qt::SkipEmptyParts),
            .author = QString::fromUtf8(fields[i + 2]),
            .email = QString::fromUtf8(fields[i + 3]),
            .time = QDateTime::fromSecsSinceEpoch(fields[i + 4].toLongLong()),
            .subject = QString::fromUtf8(fields[i + 5]),
        });
    }
    return commits;
}

int Graph::laneOf(const QString &hash) const
{
    for (int lane = 0; lane < m_lanes.size(); ++lane) {
        if (m_lanes[lane].awaited == hash) {
            return lane;
        }
    }
    return -1;
}

int Graph::freeLane()
{
    int lane = laneOf({});
    if (lane < 0) {
        lane = int(m_lanes.size());
        m_lanes.append(Lane());
    }
    m_lanes[lane].color = m_nextColor++;
    return lane;
}

GraphRow Graph::add(const Commit &commit)
{
    GraphRow row;
    row.lane = laneOf(commit.hash);
    const bool isTip = row.lane < 0;
    if (isTip) {
        row.lane = freeLane();
    }
    row.color = m_lanes[row.lane].color;

    // The other lines pass by.
    for (int lane = 0; lane < m_lanes.size(); ++lane) {
        const Lane &passing = m_lanes[lane];
        if (lane != row.lane && !passing.awaited.isEmpty()) {
            row.lines.append({lane, lane, false, passing.color});
            row.lines.append({lane, lane, true, passing.color});
        }
    }
    if (!isTip) {
        row.lines.append({row.lane, row.lane, false, row.color});
    }
    row.width = int(m_lanes.size());

    m_lanes[row.lane].awaited.clear();
    for (qsizetype i = 0; i < commit.parents.size(); ++i) {
        const QString &parent = commit.parents[i];
        int lane = laneOf(parent);
        if (lane < 0) {
            // The first parent goes on with the line of the commit.
            lane = i == 0 ? row.lane : freeLane();
            m_lanes[lane].awaited = parent;
        }
        row.lines.append({row.lane, lane, true, lane == row.lane || i > 0 ? m_lanes[lane].color : row.color});
    }
    row.width = std::max(row.width, int(m_lanes.size()));
    while (!m_lanes.isEmpty() && m_lanes.last().awaited.isEmpty()) {
        m_lanes.removeLast();
    }
    return row;
}

} // namespace civi
