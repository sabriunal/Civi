#pragma once

#include <QAbstractListModel>

namespace civi {

class FileModel;

/// The files that one list shows, with the headings of their groups. `row` of an item is its place
/// among all files, which is what RepositoryController wants. A group is a FileChange::Group.
class FileFilter : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *sourceModel READ sourceModel WRITE setSourceModel NOTIFY changed)
    /// Shows only this group, and no headings
    Q_PROPERTY(bool stagedOnly READ stagedOnly WRITE setStagedOnly NOTIFY changed)
    /// Whether there is a heading for submodules, even if none of them has changed
    Q_PROPERTY(bool hasSubmodules READ hasSubmodules WRITE setHasSubmodules NOTIFY changed)
    /// A part of the path, in any case
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)
    /// The groups below the last file, which have none
    Q_PROPERTY(QVariantList emptyGroups READ emptyGroups NOTIFY changed)

public:
    /// `headings` of a file are the groups to name above it: the empty ones before its own, and its
    /// own if it is the first one there.
    enum Role { RowRole = Qt::UserRole + 100, GroupRole, HeadingsRole };

    using QAbstractListModel::QAbstractListModel;

    QAbstractItemModel *sourceModel() const;
    void setSourceModel(QAbstractItemModel *model);
    bool stagedOnly() const { return m_stagedOnly; }
    void setStagedOnly(bool stagedOnly);
    bool hasSubmodules() const { return m_hasSubmodules; }
    void setHasSubmodules(bool hasSubmodules);
    QString text() const { return m_text; }
    void setText(const QString &text);
    QVariantList emptyGroups() const;

    /// Where a file is in this list; -1 if it is not shown
    Q_INVOKABLE int placeOf(int row) const;
    /// The file at a place; -1 if there is none
    Q_INVOKABLE int rowAt(int place) const;
    /// The group of the file at a place; -1 if there is none
    Q_INVOKABLE int groupAt(int place) const;
    /// The files of a group that are shown
    Q_INVOKABLE QList<int> rows(int group) const;
    /// Whether a group has files, shown or not
    Q_INVOKABLE bool hasFiles(int group) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void changed();

private:
    void update();
    int groupOf(int row) const;
    /// The groups between two others that have a heading
    QVariantList groupsBetween(int before, int after) const;

    FileModel *m_source = nullptr;
    QList<int> m_rows;
    bool m_stagedOnly = false;
    bool m_hasSubmodules = false;
    QString m_text;
};

} // namespace civi
