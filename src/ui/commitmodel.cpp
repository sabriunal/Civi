#include "commitmodel.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace civi {

void CommitModel::add(const QList<Commit> &commits)
{
    m_commits += commits;
    for (const Commit &commit : commits) {
        m_rows.append(m_withGraph ? m_graph.add(commit) : GraphRow());
    }
}

void CommitModel::reset(const QList<Commit> &commits, bool withGraph, bool hasMore)
{
    beginResetModel();
    m_commits.clear();
    m_rows.clear();
    m_graph = Graph(m_graphOptions);
    m_withGraph = withGraph;
    m_hasMore = hasMore;
    add(commits);
    endResetModel();
}

void CommitModel::setGraphOptions(const Graph::Options &options)
{
    if (options == m_graphOptions) {
        return;
    }
    m_graphOptions = options;
    m_graph = Graph(options);
    if (m_withGraph && !m_commits.isEmpty()) {
        std::ranges::transform(m_commits, m_rows.begin(), [this](const Commit &commit) {
            return m_graph.add(commit);
        });
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {LaneRole, ColorRole, WidthRole, LinesRole});
    }
}

void CommitModel::append(const QList<Commit> &commits, bool hasMore)
{
    m_hasMore = hasMore;
    if (!commits.isEmpty()) {
        beginInsertRows({}, rowCount(), rowCount() + int(commits.size()) - 1);
        add(commits);
        endInsertRows();
    }
}

void CommitModel::setRefs(const Refs &refs)
{
    m_refs.clear();
    bool isDetached = !refs.head.isEmpty();
    for (const Ref &ref : refs.list) {
        if (ref.kind == Ref::Kind::Stash) {
            continue;
        }
        isDetached = isDetached && !ref.isCurrent;
        const QString kind = ref.kind == Ref::Kind::Branch ? u"branch"_s : ref.kind == Ref::Kind::Tag ? u"tag"_s : u"remote"_s;
        const QVariantMap entry{{u"name"_s, ref.name}, {u"kind"_s, kind}, {u"isCurrent"_s, ref.isCurrent}};
        auto &names = m_refs[ref.hash];
        ref.isCurrent ? names.prepend(entry) : names.append(entry);
    }
    if (isDetached) {
        m_refs[refs.head].prepend(QVariantMap{{u"name"_s, u"HEAD"_s}, {u"kind"_s, u"branch"_s}, {u"isCurrent"_s, true}, {u"isDetached"_s, true}});
    }
    if (!m_commits.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {RefsRole});
    }
}

int CommitModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_commits.size());
}

QVariant CommitModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Commit &commit = m_commits[index.row()];
    const GraphRow &row = m_rows[index.row()];
    switch (role) {
    case SubjectRole:
        return commit.subject;
    case AuthorRole:
        return commit.author;
    case TimeRole:
        return commit.time;
    case CommitterRole:
        return commit.committer;
    case CommitTimeRole:
        return commit.commitTime;
    case HashRole:
        return commit.hash;
    case RefsRole:
        return m_refs.value(commit.hash);
    case LaneRole:
        return row.lane;
    case ColorRole:
        return row.color;
    case WidthRole:
        return row.width;
    case LinesRole: {
        // Five numbers for each line
        QList<int> lines;
        for (const GraphRow::Line &line : row.lines) {
            lines += {line.from, line.to, line.lower, line.color, line.cut};
        }
        return QVariant::fromValue(lines);
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> CommitModel::roleNames() const
{
    return {{SubjectRole, "subject"}, {AuthorRole, "author"}, {TimeRole, "time"}, {RefsRole, "refs"},
            {LaneRole, "lane"}, {ColorRole, "laneColor"}, {WidthRole, "lanes"}, {LinesRole, "lines"},
            {CommitterRole, "committer"}, {CommitTimeRole, "commitTime"}, {HashRole, "hash"}};
}

bool CommitModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_hasMore;
}

void CommitModel::fetchMore(const QModelIndex &parent)
{
    if (canFetchMore(parent)) {
        m_hasMore = false; // until these are there
        Q_EMIT moreWanted();
    }
}

} // namespace civi
