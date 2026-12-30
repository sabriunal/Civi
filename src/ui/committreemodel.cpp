#include "committreemodel.h"

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr qsizetype EntriesAtOnce = 200;
// Each folder is read on its own.
constexpr qsizetype MaxUnfolded = 200;

} // namespace

void CommitTreeModel::setCommit(const QString &hash)
{
    ++m_generation;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    if (!hash.isEmpty()) {
        Q_EMIT folderWanted({}, hash, m_generation);
    }
}

bool CommitTreeModel::setOnly(const std::optional<QStringList> &paths)
{
    if (paths == m_only) {
        return false;
    }
    m_only = paths;
    m_shown.clear();
    for (const QString &path : paths.value_or(QStringList())) {
        m_shown.insert(path);
        for (qsizetype end = path.indexOf(u'/'); end >= 0; end = path.indexOf(u'/', end + 1)) {
            m_shown.insert(path.first(end));
        }
    }
    return true;
}

void CommitTreeModel::setFolder(const QString &path, int generation, const QList<TreeEntry> &entries)
{
    if (generation != m_generation) {
        return;
    }
    if (path.isEmpty()) {
        if (m_rows.isEmpty()) {
            insert(0, {}, 0, entries);
        }
        return;
    }
    const auto folder = std::ranges::find_if(m_rows, [&](const Row &row) {
        return row.path == path && row.rest.isEmpty();
    });
    // It may have been folded again.
    if (folder != m_rows.end() && folder->expanded && !folder->isFilled) {
        folder->isFilled = true;
        insert(int(folder - m_rows.begin()) + 1, path, folder->depth + 1, entries);
    }
}

void CommitTreeModel::insert(int at, const QString &folder, int depth, const QList<TreeEntry> &all)
{
    const auto pathOf = [&folder](const TreeEntry &entry) {
        return folder.isEmpty() ? entry.name : folder + u'/' + entry.name;
    };
    QList<TreeEntry> entries = all;
    if (m_only) {
        entries.removeIf([&](const TreeEntry &entry) {
            return !m_shown.contains(pathOf(entry));
        });
    }
    if (entries.isEmpty()) {
        return;
    }
    QList<Row> rows;
    for (const TreeEntry &entry : entries.first(std::min(entries.size(), EntriesAtOnce))) {
        rows.append(Row{.entry = entry, .path = pathOf(entry), .depth = depth});
    }
    if (entries.size() > EntriesAtOnce) {
        rows.append(Row{.path = folder, .depth = depth, .rest = entries.sliced(EntriesAtOnce)});
    }
    beginInsertRows({}, at, at + int(rows.size()) - 1);
    m_rows = m_rows.first(at) + rows + m_rows.sliced(at);
    endInsertRows();
    for (int row = at; row < at + rows.size(); ++row) {
        if (m_rows[row].rest.isEmpty() && (m_open.contains(m_rows[row].path) || (m_only && m_shown.size() <= MaxUnfolded))) {
            expand(row);
        }
    }
}

void CommitTreeModel::expand(int index)
{
    Row &row = m_rows[index];
    if (row.expanded || row.entry.kind != TreeEntry::Kind::Folder) {
        return;
    }
    row.expanded = true;
    const Row copy = row;
    Q_EMIT dataChanged(this->index(index), this->index(index), {ExpandedRole});
    Q_EMIT folderWanted(copy.path, copy.entry.hash, m_generation);
}

void CommitTreeModel::reveal(const QString &path)
{
    // Those that are not there yet unfold when they come.
    for (qsizetype end = path.indexOf(u'/'); end >= 0; end = path.indexOf(u'/', end + 1)) {
        const QString folder = path.first(end);
        m_open.insert(folder);
        if (const int row = rowOf(folder); row >= 0) {
            expand(row);
        }
    }
}

int CommitTreeModel::rowOf(const QString &path) const
{
    const auto row = std::ranges::find_if(m_rows, [&](const Row &row) {
        return row.path == path && row.rest.isEmpty();
    });
    return row == m_rows.end() ? -1 : int(row - m_rows.begin());
}

void CommitTreeModel::toggle(int index)
{
    if (index < 0 || index >= m_rows.size()) {
        return;
    }
    if (!m_rows[index].rest.isEmpty()) {
        beginRemoveRows({}, index, index);
        const Row more = m_rows.takeAt(index);
        endRemoveRows();
        insert(index, more.path, more.depth, more.rest);
        return;
    }
    Row &row = m_rows[index];
    if (!row.expanded) {
        if (row.entry.kind == TreeEntry::Kind::Folder) {
            m_open.insert(row.path);
            expand(index);
        }
        return;
    }
    m_open.remove(row.path);
    row.expanded = false;
    row.isFilled = false;
    Q_EMIT dataChanged(this->index(index), this->index(index), {ExpandedRole});
    int end = index + 1;
    while (end < m_rows.size() && m_rows[end].depth > m_rows[index].depth) {
        ++end;
    }
    if (end > index + 1) {
        beginRemoveRows({}, index + 1, end - 1);
        m_rows.remove(index + 1, end - index - 1);
        endRemoveRows();
    }
}

int CommitTreeModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant CommitTreeModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case NameRole:
        return row.entry.name;
    case PathRole:
        return row.path;
    case DepthRole:
        return row.depth;
    case KindRole:
        switch (row.entry.kind) {
        case TreeEntry::Kind::Folder:
            return u"folder"_s;
        case TreeEntry::Kind::File:
            return u"file"_s;
        case TreeEntry::Kind::Link:
            return u"link"_s;
        case TreeEntry::Kind::Submodule:
            return u"submodule"_s;
        }
        return {};
    case ExpandedRole:
        return row.expanded;
    case HiddenRole:
        return int(row.rest.size());
    default:
        return {};
    }
}

QHash<int, QByteArray> CommitTreeModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {DepthRole, "depth"}, {KindRole, "kind"},
            {ExpandedRole, "expanded"}, {HiddenRole, "hiddenCount"}};
}

} // namespace civi
