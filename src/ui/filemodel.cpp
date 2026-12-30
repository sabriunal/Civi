#include "filemodel.h"

#include "core/i18n.h"

using namespace Qt::StringLiterals;

namespace {

using Kind = civi::FileChange::Kind;

/// Only icons in the color of the text; that of `edit-delete` stays red, even as a mask.
QString iconOf(Kind kind)
{
    switch (kind) {
    case Kind::Added:
    case Kind::Copied:
    case Kind::Untracked:
        return u"list-add"_s;
    case Kind::Deleted:
        return u"trash-empty-symbolic"_s;
    case Kind::Conflicted:
        return u"vcs-merge"_s;
    default:
        return u"document-edit"_s;
    }
}

} // namespace

QString civi::FileModel::describe(Kind kind)
{
    switch (kind) {
    case Kind::Added:
        return civi::_("Added");
    case Kind::Deleted:
        return civi::_("Deleted");
    case Kind::Renamed:
        return civi::_("Renamed");
    case Kind::Copied:
        return civi::_("Copied");
    case Kind::TypeChanged:
        return civi::_("Type changed");
    case Kind::Untracked:
        return civi::_("New file");
    case Kind::Conflicted:
        return civi::_("Conflict");
    case Kind::Modified:
        break;
    }
    return civi::_("Modified");
}

void civi::FileModel::setFiles(const QList<FileChange> &files)
{
    beginResetModel();
    m_files = files;
    endResetModel();
}

int civi::FileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_files.size());
}

QVariant civi::FileModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const FileChange &file = m_files[index.row()];
    const qsizetype slash = file.path.lastIndexOf(u'/');
    switch (role) {
    case NameRole:
        return file.path.sliced(slash + 1);
    case FolderRole:
        return file.path.first(std::max<qsizetype>(slash, 0));
    case OldPathRole:
        return file.oldPath;
    case StagedRole:
        return file.staged;
    case KindRole:
        return file.isSubmodule ? civi::_("Submodule") + ": "_L1 + describe(file.kind) : describe(file.kind);
    case IconRole:
        return file.isSubmodule && file.kind != Kind::Conflicted ? u"folder-git"_s : iconOf(file.kind);
    default:
        return {};
    }
}

QHash<int, QByteArray> civi::FileModel::roleNames() const
{
    return {{NameRole, "name"}, {FolderRole, "folder"}, {OldPathRole, "oldPath"}, {StagedRole, "staged"}, {KindRole, "kind"}, {IconRole, "iconName"}};
}
