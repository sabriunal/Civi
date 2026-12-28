#pragma once

#include "core/history.h"

#include <QAbstractListModel>
#include <QVariantList>

namespace civi {

/// The commits of the history. More are asked for when the list comes to its end.
class CommitModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { SubjectRole = Qt::UserRole, AuthorRole, TimeRole, RefsRole, LaneRole, ColorRole, WidthRole, LinesRole, CommitterRole, CommitTimeRole, HashRole };

    using QAbstractListModel::QAbstractListModel;

    const QList<Commit> &commits() const { return m_commits; }
    /// Replaces all commits. Found ones have gaps between them, so there are no lines then.
    void reset(const QList<Commit> &commits, bool withGraph, bool hasMore);
    /// How the lines are laid out, from now on and for the commits that are there
    void setGraphOptions(const Graph::Options &options);
    void append(const QList<Commit> &commits, bool hasMore);
    void setRefs(const Refs &refs);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

Q_SIGNALS:
    void moreWanted();

private:
    void add(const QList<Commit> &commits);

    QList<Commit> m_commits;
    QList<GraphRow> m_rows;
    Graph::Options m_graphOptions;
    Graph m_graph;
    bool m_withGraph = true;
    bool m_hasMore = false;
    QHash<QString, QVariantList> m_refs; // by the hash of the commit
};

} // namespace civi
