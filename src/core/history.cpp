#include "history.h"

#include <QHash>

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

QList<BlameBlock> parseBlame(const QByteArray &output)
{
    QList<BlameBlock> blocks;
    QHash<QByteArray, BlameBlock> known; // Only the first lines of a commit tell about it.
    BlameBlock *current = nullptr;
    QByteArray hash;
    int line = 0;
    for (qsizetype start = 0; start < output.size();) {
        qsizetype end = output.indexOf('\n', start);
        end = end < 0 ? output.size() : end;
        const QByteArrayView text = QByteArrayView(output).sliced(start, end - start);
        start = end + 1;
        if (text.startsWith('\t')) { // the line of the file, which ends what is said about it
            if (current) {
                if (!blocks.isEmpty() && blocks.last().commit.hash == current->commit.hash) {
                    ++blocks.last().count;
                } else {
                    blocks.append(*current);
                    blocks.last().first = line;
                    blocks.last().count = 1;
                }
            }
            ++line;
            current = nullptr;
            continue;
        }
        const qsizetype space = text.indexOf(' ');
        const QByteArrayView key = space < 0 ? text : text.first(space);
        const QByteArrayView value = space < 0 ? QByteArrayView() : text.sliced(space + 1);
        if (!current) { // "<hash> <old line> <line> [<count>]"
            hash = key.toByteArray();
            current = &known[hash];
            current->commit.hash = QString::fromLatin1(hash);
        } else if (key == "author") {
            current->commit.author = QString::fromUtf8(value);
        } else if (key == "author-mail") {
            current->commit.email = QString::fromUtf8(value.startsWith('<') && value.endsWith('>') ? value.sliced(1, value.size() - 2) : value);
        } else if (key == "author-time") {
            current->commit.time = QDateTime::fromSecsSinceEpoch(value.toLongLong());
        } else if (key == "summary") {
            current->commit.subject = QString::fromUtf8(value);
        } else if (key == "previous") { // "<hash> <path>"
            const qsizetype separator = value.indexOf(' ');
            current->previousHash = QString::fromLatin1(value.first(std::max<qsizetype>(separator, 0)));
            current->previousPath = QString::fromUtf8(value.sliced(separator + 1));
        }
    }
    return blocks;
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
