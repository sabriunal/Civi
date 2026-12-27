#pragma once

#include "core/repository.h"
#include "diffsource.h"

#include <QAbstractListModel>

#include <memory>

namespace civi {

/// What a commit changed in one file. It is only read when the file is unfolded.
class FileDiff : public DiffSource
{
    Q_OBJECT
    Q_PROPERTY(bool isLoaded READ isLoaded NOTIFY loaded)

public:
    bool isLoaded() const { return m_isLoaded; }
    void set(const FileChange &file, const git::Expected<QByteArray> &diff, const QString &hash, const Images &images = {});
    /// Shows all of a file instead, as a single hunk without changes.
    void setContent(const QString &path, const git::Expected<QByteArray> &content, const QString &hash, const Images &images = {});

Q_SIGNALS:
    void loaded();

private:
    bool m_isLoaded = false;
};

/// The files of a commit, which can be unfolded. Of very many, only the first are shown
/// until showMore().
class CommitFileModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { PathRole = Qt::UserRole, OldPathRole, KindRole, AddedRole, RemovedRole, IsBinaryRole, ExpandedRole, DiffRole };

    using QAbstractListModel::QAbstractListModel;

    const QList<CommitFile> &files() const { return m_files; }
    void setFiles(const QList<CommitFile> &files);
    void showMore();
    /// Asks again for all changes that are there.
    void reload();
    bool isExpanded(int row) const { return m_expanded.value(row); }
    /// Asks with diffWanted() for what is not there yet.
    void setExpanded(int row, bool expanded);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void diffWanted(const std::shared_ptr<civi::FileDiff> &diff, const civi::FileChange &file);

private:
    QList<CommitFile> m_files;
    QList<bool> m_expanded;
    QList<std::shared_ptr<FileDiff>> m_diffs; // null until they are wanted
    int m_count = 0;
};

} // namespace civi
