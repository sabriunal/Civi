#pragma once

#include <QSortFilterProxyModel>

namespace civi {

/// The files that one list shows. `row` of an item is its place among all files, which
/// is what RepositoryController wants.
class FileFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(bool stagedOnly READ stagedOnly WRITE setStagedOnly NOTIFY changed)
    /// A part of the path, in any case
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)

public:
    explicit FileFilter(QObject *parent = nullptr);

    bool stagedOnly() const { return m_stagedOnly; }
    void setStagedOnly(bool stagedOnly);
    QString text() const { return m_text; }
    void setText(const QString &text);

    /// Where a file is in this list; -1 if it is not shown
    Q_INVOKABLE int placeOf(int row) const;
    /// The file at a place; -1 if there is none
    Q_INVOKABLE int rowAt(int place) const;
    /// The staged or unstaged files that are shown
    Q_INVOKABLE QList<int> rows(bool staged) const;

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void changed();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    bool m_stagedOnly = false;
    QString m_text;
};

} // namespace civi
