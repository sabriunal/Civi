#pragma once

#include "core/status.h"

#include <QAbstractListModel>

namespace civi {

/// The changed files, the staged ones first
class FileModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { NameRole = Qt::UserRole, FolderRole, OldPathRole, StagedRole, KindRole, IconRole };

    using QAbstractListModel::QAbstractListModel;

    static QString describe(FileChange::Kind kind);
    const QList<FileChange> &files() const { return m_files; }
    void setFiles(const QList<FileChange> &files);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    QList<FileChange> m_files;
};

} // namespace civi
