#pragma once

#include "commitfilemodel.h"

#include <QSet>

namespace civi {

/// All files of a commit as a tree, in which folders and files can be unfolded. Folders are
/// only read then. What is unfolded stays so when another commit is shown.
class CommitTreeModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { NameRole = Qt::UserRole, PathRole, DepthRole, KindRole, ExpandedRole, ContentRole, HiddenRole };

    using QAbstractListModel::QAbstractListModel;

    /// Shows the files of a commit; none for an empty hash.
    void setCommit(const QString &hash);
    /// Folds everything in the next commit.
    void forget() { m_open.clear(); }
    /// Folds or unfolds a folder or a file, or shows more of a very long folder.
    void toggle(int row);
    /// The answer to folderWanted()
    void setFolder(const QString &path, int generation, const QList<TreeEntry> &entries);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void folderWanted(const QString &path, const QString &hash, int generation);
    void contentWanted(const std::shared_ptr<civi::FileDiff> &content, const QString &path, const QString &hash);

private:
    struct Row {
        TreeEntry entry;
        QString path;
        int depth = 0;
        bool expanded = false;
        bool isFilled = false; // whether the entries of a folder are there
        std::shared_ptr<FileDiff> content;
        QList<TreeEntry> rest; // The row stands for these, and not for an entry.
    };
    void insert(int at, const QString &folder, int depth, const QList<TreeEntry> &entries);
    void expand(int row);

    QList<Row> m_rows;
    QSet<QString> m_open; // paths
    int m_generation = 0; // counts the commits
};

} // namespace civi
