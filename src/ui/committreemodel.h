#pragma once

#include "core/repository.h"

#include <QAbstractListModel>
#include <QSet>
#include <QStringList>

#include <optional>

namespace civi {

/// All files of a commit as a tree, in which folders can be unfolded. They are only read then. What is unfolded stays so when another commit is shown.
class CommitTreeModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { NameRole = Qt::UserRole, PathRole, DepthRole, KindRole, ExpandedRole, HiddenRole };

    using QAbstractListModel::QAbstractListModel;

    /// Shows the files of a commit; none for an empty hash.
    void setCommit(const QString &hash);
    /// Only these files, and the folders that they are in, are in the next commit; or all. These folders are
    /// unfolded, if they are not too many. Returns whether this is something else than before.
    bool setOnly(const std::optional<QStringList> &paths);
    /// Folds everything in the next commit.
    void forget() { m_open.clear(); }
    /// Folds or unfolds a folder, or shows more of a very long folder.
    void toggle(int row);
    /// Unfolds the folders that the file is in.
    void reveal(const QString &path);
    int rowOf(const QString &path) const;
    /// The answer to folderWanted()
    void setFolder(const QString &path, int generation, const QList<TreeEntry> &entries);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void folderWanted(const QString &path, const QString &hash, int generation);

private:
    struct Row {
        TreeEntry entry;
        QString path;
        int depth = 0;
        bool expanded = false;
        bool isFilled = false; // whether the entries of a folder are there
        QList<TreeEntry> rest; // The row stands for these, and not for an entry.
    };
    void insert(int at, const QString &folder, int depth, const QList<TreeEntry> &all);
    void expand(int row);

    QList<Row> m_rows;
    QSet<QString> m_open; // paths
    std::optional<QStringList> m_only;
    QSet<QString> m_shown; // these, and their folders
    int m_generation = 0; // counts the commits
};

} // namespace civi
