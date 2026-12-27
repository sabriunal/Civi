#include "commitfilemodel.h"

#include "filemodel.h"

#include <QQmlEngine>

namespace civi {
namespace {

constexpr qsizetype FilesAtOnce = 200;

} // namespace

void FileDiff::set(const FileChange &file, const git::Expected<QByteArray> &diff, const QString &hash)
{
    setDiff(file, diff.value_or(QByteArray()), diff ? QString() : diff.error(), hash);
    m_isLoaded = true;
    Q_EMIT loaded();
}

void CommitFileModel::setFiles(const QList<CommitFile> &files)
{
    // The old ones have to outlive their rows.
    const auto old = std::exchange(m_diffs, QList<std::shared_ptr<FileDiff>>(files.size()));
    beginResetModel();
    m_files = files;
    m_expanded = QList<bool>(files.size(), false);
    m_count = int(std::min(files.size(), FilesAtOnce));
    endResetModel();
}

void CommitFileModel::showMore()
{
    const int count = int(std::min(m_files.size(), m_count + FilesAtOnce));
    if (count > m_count) {
        beginInsertRows({}, m_count, count - 1);
        m_count = count;
        endInsertRows();
    }
}

void CommitFileModel::setExpanded(int row, bool expanded)
{
    if (row < 0 || row >= m_count || m_expanded[row] == expanded) {
        return;
    }
    m_expanded[row] = expanded;
    const bool isWanted = !m_diffs[row];
    if (isWanted) {
        // Qt deletes it only after the view has let go of it.
        m_diffs[row] = std::shared_ptr<FileDiff>(new FileDiff, [](FileDiff *diff) {
            diff->deleteLater();
        });
        QQmlEngine::setObjectOwnership(m_diffs[row].get(), QQmlEngine::CppOwnership);
    }
    Q_EMIT dataChanged(index(row), index(row), {ExpandedRole, DiffRole});
    if (isWanted) {
        Q_EMIT diffWanted(m_diffs[row], m_files[row].change);
    }
}

int CommitFileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_count;
}

QVariant CommitFileModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const CommitFile &file = m_files[index.row()];
    switch (role) {
    case PathRole:
        return file.change.path;
    case OldPathRole:
        return file.change.oldPath;
    case KindRole:
        return FileModel::describe(file.change.kind);
    case AddedRole:
        return file.added;
    case RemovedRole:
        return file.removed;
    case IsBinaryRole:
        return file.isBinary;
    case ExpandedRole:
        return m_expanded[index.row()];
    case DiffRole:
        return QVariant::fromValue<QObject *>(m_diffs[index.row()].get());
    default:
        return {};
    }
}

QHash<int, QByteArray> CommitFileModel::roleNames() const
{
    return {{PathRole, "path"}, {OldPathRole, "oldPath"}, {KindRole, "kind"}, {AddedRole, "added"},
            {RemovedRole, "removed"}, {IsBinaryRole, "isBinary"}, {ExpandedRole, "expanded"}, {DiffRole, "source"}};
}

} // namespace civi
