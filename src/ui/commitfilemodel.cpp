#include "commitfilemodel.h"

#include "core/i18n.h"
#include "filemodel.h"

#include <QQmlEngine>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr qsizetype FilesAtOnce = 200;
// Of all files together, so that the window does not stop; as in the history
constexpr int MaxOverviewLines = 3000;

} // namespace

FileContent readChange(const Repository &repository, const FileChange &file, const DiffOptions &options)
{
    Images images;
    if (isImage(file.path)) {
        images = readImages(repository.versions(file));
        images.isConflict = file.kind == FileChange::Kind::Conflicted;
    }
    return {repository.diff(file, options), images};
}

void FileDiff::set(const FileChange &file, const git::Expected<QByteArray> &diff, const QString &hash, const Images &images)
{
    setDiff(file, diff.value_or(QByteArray()), diff ? QString() : diff.error(), hash, images);
    m_isLoaded = true;
    Q_EMIT loaded();
}

void FileDiff::setContent(const QString &path, const git::Expected<QByteArray> &content, const QString &hash, const Images &images)
{
    const FileChange file{.path = path};
    if (content && content->first(std::min<qsizetype>(content->size(), 8000)).contains('\0')) { // as git decides it
        set(file, std::unexpected(_("This is a binary file")), hash, images);
    } else if (!content || content->isEmpty()) {
        set(file, content, hash, images);
    } else {
        const bool isEnded = content->endsWith('\n');
        const QByteArray count = QByteArray::number(content->count('\n') + (isEnded ? 0 : 1));
        QByteArray lines = ' ' + *content;
        lines.replace("\n", "\n ");
        set(file, "@@ -1," + count + " +1," + count + " @@\n" + (isEnded ? lines.chopped(1) : lines), hash, images);
    }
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

void CommitFileModel::makeDiff(int row)
{
    // Qt deletes it only after the view has let go of it.
    m_diffs[row] = std::shared_ptr<FileDiff>(new FileDiff, [](FileDiff *diff) {
        diff->deleteLater();
    });
    QQmlEngine::setObjectOwnership(m_diffs[row].get(), QQmlEngine::CppOwnership);
}

int CommitFileModel::rowOf(const FileDiff *diff) const
{
    const auto found = std::ranges::find(m_diffs, diff, &std::shared_ptr<FileDiff>::get);
    return found == m_diffs.end() ? -1 : int(found - m_diffs.begin());
}

void CommitFileModel::updateFiles(const QList<CommitFile> &files)
{
    // What is not shown yet is simply replaced.
    m_files.resize(m_count);
    m_expanded.resize(m_count);
    m_diffs.resize(m_count);
    const int count = int(std::min(files.size(), std::max<qsizetype>(m_count, FilesAtOnce)));
    QSet<QString> paths;
    for (const CommitFile &file : files.first(count)) {
        paths.insert(file.change.path);
    }
    const auto remove = [this](int row) {
        const auto old = m_diffs[row]; // It has to outlive its row.
        beginRemoveRows({}, row, row);
        m_files.removeAt(row);
        m_expanded.removeAt(row);
        m_diffs.removeAt(row);
        --m_count;
        endRemoveRows();
    };
    for (int row = 0; row < count; ++row) {
        while (row < m_count && !paths.contains(m_files[row].change.path)) {
            remove(row);
        }
        if (row < m_count && m_files[row].change.path == files[row].change.path) {
            if (m_files[row].change != files[row].change) {
                m_files[row].change = files[row].change;
                Q_EMIT dataChanged(index(row), index(row), {OldPathRole, KindRole});
            }
            continue;
        }
        beginInsertRows({}, row, row);
        m_files.insert(row, files[row]);
        m_expanded.insert(row, false);
        m_diffs.insert(row, nullptr);
        ++m_count;
        endInsertRows();
    }
    while (m_count > count) {
        remove(m_count - 1);
    }
    m_files.append(files.sliced(count));
    m_expanded.resize(files.size());
    m_diffs.resize(files.size());
}

void CommitFileModel::loadAll()
{
    for (int row = 0; row < m_count; ++row) {
        if (!m_diffs[row]) {
            makeDiff(row);
            Q_EMIT dataChanged(index(row), index(row), {DiffRole});
        }
        Q_EMIT diffWanted(m_diffs[row], m_files[row].change);
    }
}

void CommitFileModel::show(FileDiff *diff, const FileChange &file, const FileContent &content)
{
    const bool isFirst = !diff->isLoaded();
    diff->set(file, content.first, file.staged ? u"staged"_s : u"unstaged"_s, content.second);
    int added = 0;
    int removed = 0;
    const QStringList lines = diff->hasHunks() ? diff->diff().split(u'\n') : QStringList();
    for (const QString &line : lines) {
        added += line.startsWith(u'+');
        removed += line.startsWith(u'-');
    }
    setCounts(diff, added, removed, !diff->hasHunks());
    if (isFirst) {
        expandWithin(diff, MaxOverviewLines);
    }
}

void CommitFileModel::setCounts(const FileDiff *diff, int added, int removed, bool isBinary)
{
    const int row = rowOf(diff);
    if (row < 0) {
        return;
    }
    CommitFile &file = m_files[row];
    if (file.added != added || file.removed != removed || file.isBinary != isBinary) {
        file.added = added;
        file.removed = removed;
        file.isBinary = isBinary;
        Q_EMIT dataChanged(index(row), index(row), {AddedRole, RemovedRole, IsBinaryRole});
    }
}

void CommitFileModel::expandWithin(const FileDiff *diff, int maxLines)
{
    const int row = rowOf(diff);
    if (row < 0) {
        return;
    }
    int lines = m_files[row].added + m_files[row].removed;
    for (int other = 0; other < m_count; ++other) {
        if (other != row && m_expanded[other]) {
            lines += m_files[other].added + m_files[other].removed;
        }
    }
    if (lines <= maxLines) {
        setExpanded(row, true);
    }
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

void CommitFileModel::reload()
{
    for (int row = 0; row < m_count; ++row) {
        if (m_diffs[row]) {
            Q_EMIT diffWanted(m_diffs[row], m_files[row].change);
        }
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
        makeDiff(row);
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
