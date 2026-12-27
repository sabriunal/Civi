#pragma once

#include "commitfilemodel.h"
#include "commitmodel.h"
#include "committreemodel.h"
#include "core/repository.h"

#include <QSettings>
#include <QThreadPool>
#include <QTimer>

namespace civi {

/// The history of the open repository, for QML. It has a thread of its own, so that a long
/// search does not keep files from being staged.
class HistoryController : public QObject
{
    Q_OBJECT
    /// Whether it is shown. It is only read then.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY loadingChanged)
    /// Maps with `id`, `name`, `hash`, `kind` and `isCurrent`. The first one, without an id, is for
    /// all branches and tags. Each kind starts with a header, with `isHeader`, `count` and
    /// `expanded`; the others of a kind that is folded are left out.
    Q_PROPERTY(QVariantList refs READ refs NOTIFY refsChanged)
    /// The one whose history is shown
    Q_PROPERTY(QString ref READ ref WRITE setRef NOTIFY refChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchChanged)
    /// 0: message or hash, 1: author, 2: file or folder
    Q_PROPERTY(int searchField READ searchField WRITE setSearchField NOTIFY searchChanged)
    /// A Period. For Days, these are from `since` to `until`.
    Q_PROPERTY(int period READ period WRITE setPeriod NOTIFY searchChanged)
    Q_PROPERTY(QDateTime since READ since NOTIFY searchChanged)
    Q_PROPERTY(QDateTime until READ until NOTIFY searchChanged)
    Q_PROPERTY(QAbstractItemModel *commits READ commits CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    /// The selected commit: a map with `hash`, `author`, `email`, `time`, the same of the
    /// committer, `isCommittedLater`, `subject`, `body`, `message` and `isMerge`. Empty if
    /// there is none.
    Q_PROPERTY(QVariantMap commit READ commit NOTIFY commitChanged)
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// Whether all files of the commit are shown as a tree, instead of the changed ones
    Q_PROPERTY(bool showsTree READ showsTree WRITE setShowsTree NOTIFY showsTreeChanged)
    Q_PROPERTY(QAbstractItemModel *tree READ tree CONSTANT)
    /// How many files of the commit are not in the list; see showMoreFiles()
    Q_PROPERTY(int hiddenFiles READ hiddenFiles NOTIFY filesChanged)
    Q_PROPERTY(bool allExpanded READ allExpanded NOTIFY filesChanged)
    /// Whether the text below the subject is unfolded, for all commits
    Q_PROPERTY(bool bodyExpanded READ bodyExpanded WRITE setBodyExpanded NOTIFY bodyExpandedChanged)

public:
    enum class Period { Any, Week, Month, Year, Days };

    HistoryController();
    ~HistoryController() override;

    void setRepository(const Repository &repository);
    /// Looks for new commits, if the history is shown.
    void refresh();

    void setDiffOptions(const DiffOptions &options);

    bool active() const { return m_active; }
    void setActive(bool active);
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QVariantList refs() const;
    QString ref() const { return m_ref; }
    void setRef(const QString &ref);
    QString searchText() const { return m_searchText; }
    void setSearchText(const QString &text);
    int searchField() const { return int(m_searchField); }
    void setSearchField(int field);
    int period() const { return int(m_period); }
    void setPeriod(int period);
    QDateTime since() const { return m_since.startOfDay(); }
    QDateTime until() const { return m_until.startOfDay(); }
    Q_INVOKABLE void setDays(const QDateTime &since, const QDateTime &until);
    QAbstractItemModel *commits() { return &m_commits; }
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int index);
    QVariantMap commit() const { return m_commit; }
    QAbstractItemModel *files() { return &m_files; }
    bool showsTree() const { return m_showsTree; }
    void setShowsTree(bool shows);
    QAbstractItemModel *tree() { return &m_tree; }
    Q_INVOKABLE void toggleTree(int row) { m_tree.toggle(row); }
    int hiddenFiles() const { return int(m_files.files().size()) - m_files.rowCount(); }
    bool allExpanded() const;
    bool bodyExpanded() const { return m_bodyExpanded; }
    void setBodyExpanded(bool expanded);

    Q_INVOKABLE QString hash(int index) const { return m_commits.commits().value(index).hash; }
    /// How git would name the file of a patch, but with all letters
    Q_INVOKABLE QString patchName(int index) const;
    /// Folds or unfolds a kind of `refs`, for all repositories.
    Q_INVOKABLE void toggleRefs(const QString &kind);
    Q_INVOKABLE void setFileExpanded(int row, bool expanded);
    /// Also decides how the files of the commits that are selected next are shown.
    Q_INVOKABLE void setAllExpanded(bool expanded);
    Q_INVOKABLE void showMoreFiles();

Q_SIGNALS:
    void activeChanged();
    void loadingChanged();
    void refsChanged();
    void refChanged();
    void searchChanged();
    void currentIndexChanged();
    void commitChanged();
    void filesChanged();
    void showsTreeChanged();
    void bodyExpandedChanged();

private:
    template<typename Work, typename Done>
    void run(Work work, Done done);
    HistoryQuery query() const;
    /// Shows the commits for query(), if these are not there already.
    void load();
    void loadMore();
    void select(int index);
    void loadCommit();
    void showCommit(const QVariantMap &commit, const QList<CommitFile> &files);
    /// Unfolds the files if the user wants that, but not more than can be shown at once.
    void expandAsWanted();
    void loadDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file);
    void loadFolder(const QString &path, const QString &hash, int generation);
    void loadContent(const std::shared_ptr<FileDiff> &content, const QString &path, const QString &hash);
    void setLoading(bool loading, const QString &error = {});

    QThreadPool m_pool;
    Repository m_repository;
    int m_generation = 0; // counts the repositories
    bool m_active = false;
    bool m_loading = false;
    QString m_error;
    Refs m_refs;
    QString m_ref;
    QString m_searchText;
    HistoryQuery::Field m_searchField = HistoryQuery::Field::Message;
    Period m_period = Period::Any;
    QDate m_since; // only for Period::Days
    QDate m_until;
    QTimer m_searchTimer;
    HistoryQuery m_query; // that of the commits in the list
    int m_logRequest = 0;
    CommitModel m_commits;
    int m_index = -1;
    QTimer m_commitTimer;
    int m_commitRequest = 0;
    QVariantMap m_commit;
    Commit m_shown; // the commit that the files belong to
    CommitFileModel m_files;
    DiffOptions m_diffOptions;
    CommitTreeModel m_tree;
    QSettings m_settings;
    bool m_bodyExpanded;
    bool m_filesExpanded;
    bool m_showsTree;
    QStringList m_foldedRefs;
};

} // namespace civi
