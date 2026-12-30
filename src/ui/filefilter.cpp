#include "filefilter.h"

#include "filemodel.h"

#include <algorithm>

namespace civi {
namespace {

using Group = FileChange::Group;
constexpr int GroupCount = int(Group::Submodule) + 1;

} // namespace

QAbstractItemModel *FileFilter::sourceModel() const
{
    return m_source;
}

void FileFilter::setSourceModel(QAbstractItemModel *model)
{
    auto *source = qobject_cast<FileModel *>(model);
    if (source == m_source) {
        return;
    }
    if (m_source) {
        disconnect(m_source, nullptr, this, nullptr);
    }
    m_source = source;
    if (m_source) {
        connect(m_source, &QAbstractItemModel::modelReset, this, &FileFilter::update);
        connect(m_source, &QObject::destroyed, this, [this] {
            m_source = nullptr;
            update();
        });
    }
    update();
}

void FileFilter::setStagedOnly(bool stagedOnly)
{
    if (stagedOnly != m_stagedOnly) {
        m_stagedOnly = stagedOnly;
        update();
    }
}

void FileFilter::setHasSubmodules(bool hasSubmodules)
{
    if (hasSubmodules != m_hasSubmodules) {
        m_hasSubmodules = hasSubmodules;
        update();
    }
}

void FileFilter::setText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        update();
    }
}

void FileFilter::update()
{
    // Always as a whole, because the headings of a file depend on those before it.
    beginResetModel();
    m_rows.clear();
    for (int row = 0; m_source && row < m_source->files().size(); ++row) {
        const FileChange &file = m_source->files()[row];
        if ((file.staged || !m_stagedOnly) && (file.path.contains(m_text, Qt::CaseInsensitive) || file.oldPath.contains(m_text, Qt::CaseInsensitive))) {
            m_rows.append(row);
        }
    }
    endResetModel();
    Q_EMIT changed();
}

int FileFilter::groupOf(int row) const
{
    return int(m_source->files()[row].group());
}

QVariantList FileFilter::groupsBetween(int before, int after) const
{
    QVariantList groups;
    for (int group = before + 1; group < after && !m_stagedOnly; ++group) {
        if (group != int(Group::Submodule) || m_hasSubmodules) {
            groups.append(group);
        }
    }
    return groups;
}

QVariantList FileFilter::emptyGroups() const
{
    return groupsBetween(groupAt(int(m_rows.size()) - 1), GroupCount);
}

int FileFilter::placeOf(int row) const
{
    return int(m_rows.indexOf(row));
}

int FileFilter::rowAt(int place) const
{
    return m_rows.value(place, -1);
}

int FileFilter::groupAt(int place) const
{
    const int row = rowAt(place);
    return row < 0 ? -1 : groupOf(row);
}

QList<int> FileFilter::rows(int group) const
{
    QList<int> found;
    std::ranges::copy_if(m_rows, std::back_inserter(found), [&](int row) {
        return groupOf(row) == group;
    });
    return found;
}

bool FileFilter::hasFiles(int group) const
{
    return m_source && std::ranges::contains(m_source->files(), Group(group), &FileChange::group);
}

int FileFilter::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant FileFilter::data(const QModelIndex &index, int role) const
{
    if (!m_source || !checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const int row = m_rows[index.row()];
    switch (role) {
    case RowRole:
        return row;
    case GroupRole:
        return groupOf(row);
    case HeadingsRole: {
        const int group = groupOf(row);
        const int before = groupAt(index.row() - 1);
        QVariantList headings = groupsBetween(before, group);
        if (before != group && !m_stagedOnly) {
            headings.append(group);
        }
        return headings;
    }
    default:
        return m_source->data(m_source->index(row), role);
    }
}

QHash<int, QByteArray> FileFilter::roleNames() const
{
    QHash<int, QByteArray> names = FileModel().roleNames();
    names.insert(RowRole, "row");
    names.insert(GroupRole, "group");
    names.insert(HeadingsRole, "headings");
    return names;
}

} // namespace civi
