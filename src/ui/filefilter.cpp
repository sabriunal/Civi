#include "filefilter.h"

#include "filemodel.h"

namespace civi {
namespace {
constexpr int RowRole = FileModel::IconRole + 1;
}

FileFilter::FileFilter(QObject *parent)
    : QSortFilterProxyModel(parent)
{
}

void FileFilter::setStagedOnly(bool stagedOnly)
{
    if (stagedOnly != m_stagedOnly) {
        beginFilterChange();
        m_stagedOnly = stagedOnly;
        endFilterChange();
        Q_EMIT changed();
    }
}

void FileFilter::setText(const QString &text)
{
    if (text != m_text) {
        beginFilterChange();
        m_text = text;
        endFilterChange();
        Q_EMIT changed();
    }
}

int FileFilter::placeOf(int row) const
{
    return sourceModel() ? mapFromSource(sourceModel()->index(row, 0)).row() : -1;
}

int FileFilter::rowAt(int place) const
{
    return mapToSource(index(place, 0)).row();
}

QList<int> FileFilter::rows(bool staged) const
{
    QList<int> found;
    for (int place = 0; place < rowCount(); ++place) {
        if (index(place, 0).data(FileModel::StagedRole).toBool() == staged) {
            found.append(rowAt(place));
        }
    }
    return found;
}

QVariant FileFilter::data(const QModelIndex &index, int role) const
{
    return role == RowRole ? mapToSource(index).row() : QSortFilterProxyModel::data(index, role);
}

QHash<int, QByteArray> FileFilter::roleNames() const
{
    auto names = QSortFilterProxyModel::roleNames();
    names.insert(RowRole, "row");
    return names;
}

bool FileFilter::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const auto *model = qobject_cast<const FileModel *>(sourceModel());
    if (!model || parent.isValid()) {
        return false;
    }
    const FileChange &file = model->files()[row];
    return (file.staged || !m_stagedOnly) && (file.path.contains(m_text, Qt::CaseInsensitive) || file.oldPath.contains(m_text, Qt::CaseInsensitive));
}

} // namespace civi
