#pragma once

#include "commitfilemodel.h"
#include "commitmodel.h"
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
    /// all branches and tags, and the second one for all branches. Each kind starts with a header, with `isHeader`, `count` and
    /// `expanded`; the others of a kind that is folded are left out.
    Q_PROPERTY(QVariantList refs READ refs NOTIFY refsChanged)
    /// The `id` and `name` of all remote branches, also while they are folded
    Q_PROPERTY(QVariantList remoteBranches READ remoteBranches NOTIFY refsChanged)
    /// The one whose history is shown
    Q_PROPERTY(QString ref READ ref WRITE setRef NOTIFY refChanged)
    // Settings
    /// A Selection: what is shown first when a repository opens
    Q_PROPERTY(int defaultSelection READ defaultSelection WRITE setDefaultSelection NOTIFY optionsChanged)
    /// Whether the branches with the newest commits come first, and not those with an A
    Q_PROPERTY(bool sortsByActivity READ sortsByActivity WRITE setSortsByActivity NOTIFY optionsChanged)
    /// Whether a branch is shown together with the remote one that it follows
    Q_PROPERTY(bool showsUpstream READ showsUpstream WRITE setShowsUpstream NOTIFY optionsChanged)
    Q_PROPERTY(bool isTopological READ isTopological WRITE setTopological NOTIFY optionsChanged)
    // The lines; see Graph::Options
    Q_PROPERTY(bool collapsesLines READ collapsesLines WRITE setCollapsesLines NOTIFY optionsChanged)
    Q_PROPERTY(int collapseAfter READ collapseAfter WRITE setCollapseAfter NOTIFY optionsChanged)
    /// Whether the selected commit is shown below the list or beside it
    Q_PROPERTY(bool showsCommit READ showsCommit WRITE setShowsCommit NOTIFY optionsChanged)
    Q_PROPERTY(bool keepsMainline READ keepsMainline WRITE setKeepsMainline NOTIFY optionsChanged)
    /// All columns of the list from left to right, those that are not shown with a "-" in front:
    /// subject, author, time, committer, commitTime, hash. The subject is always shown.
    Q_PROPERTY(QStringList columns READ columns NOTIFY optionsChanged)
    Q_PROPERTY(QStringList shownColumns READ shownColumns NOTIFY optionsChanged)
    /// Whether the names of the columns are above them
    Q_PROPERTY(bool showsHeader READ showsHeader WRITE setShowsHeader NOTIFY optionsChanged)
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
    /// committer, `isCommittedLater`, `subject`, `body`, `message` and `isMerge`. Those with several
    /// parents have `parents`, maps with `hash` and `subject`, and in `parent` the index of the
    /// one that the files are compared with. Empty if there is none.
    Q_PROPERTY(QVariantMap commit READ commit NOTIFY commitChanged)
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// How many files of the commit are not in the list; see showMoreFiles()
    Q_PROPERTY(int hiddenFiles READ hiddenFiles NOTIFY filesChanged)
    Q_PROPERTY(bool allExpanded READ allExpanded NOTIFY filesChanged)
    /// Whether the text below the subject is unfolded, for all commits
    Q_PROPERTY(bool bodyExpanded READ bodyExpanded WRITE setBodyExpanded NOTIFY bodyExpandedChanged)

public:
    enum class Period { Any, Week, Month, Year, Days };

    enum class Selection { CurrentBranch, AllCommits };

    HistoryController();
    ~HistoryController() override;

    void setRepository(const Repository &repository);
    /// Looks for new commits, if the history is shown.
    void refresh();

    void setDiffOptions(const DiffOptions &options);
    /// Shows what the tips of this query find, whatever the branches are. Its other parts are not used.
    void setRange(const HistoryQuery &range) { m_range = range; }
    /// The first parent of a commit in the list, if that is in the list, too
    QString parentInList(int index) const;

    bool active() const { return m_active; }
    void setActive(bool active);
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QVariantList refs() const;
    QVariantList remoteBranches() const;
    QString ref() const { return m_ref; }
    void setRef(const QString &ref);
    int defaultSelection() const { return m_defaultSelection; }
    void setDefaultSelection(int selection);
    bool sortsByActivity() const { return m_sortsByActivity; }
    void setSortsByActivity(bool sorts);
    bool showsUpstream() const { return m_showsUpstream; }
    void setShowsUpstream(bool shows);
    bool isTopological() const { return m_isTopological; }
    void setTopological(bool topological);
    bool collapsesLines() const { return m_collapsesLines; }
    void setCollapsesLines(bool collapses);
    int collapseAfter() const { return m_collapseAfter; }
    void setCollapseAfter(int rows);
    bool showsCommit() const { return m_showsCommit; }
    void setShowsCommit(bool shows);
    bool keepsMainline() const { return m_keepsMainline; }
    void setKeepsMainline(bool keeps);
    QStringList columns() const { return m_columns; }
    QStringList shownColumns() const;
    Q_INVOKABLE void showColumn(const QString &name, bool show);
    /// To the right for 1, to the left for -1
    Q_INVOKABLE void moveColumn(const QString &name, int step);
    bool showsHeader() const { return m_showsHeader; }
    void setShowsHeader(bool shows);
    /// Takes over the settings of another window.
    void useOptionsOf(const HistoryController &other);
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
    int hiddenFiles() const { return int(m_files.files().size()) - m_files.rowCount(); }
    bool allExpanded() const;
    bool bodyExpanded() const { return m_bodyExpanded; }
    void setBodyExpanded(bool expanded);

    Q_INVOKABLE QString hash(int index) const { return m_commits.commits().value(index).hash; }
    /// How git would name the file of a patch, but with all letters
    Q_INVOKABLE QString patchName(int index) const;
    /// Folds or unfolds a kind of `refs` or a remote, for all repositories: `fold` of its header.
    Q_INVOKABLE void toggleRefs(const QString &fold);
    Q_INVOKABLE void setFileExpanded(int row, bool expanded);
    /// Also decides how the files of the commits that are selected next are shown.
    Q_INVOKABLE void setAllExpanded(bool expanded);
    Q_INVOKABLE void showMoreFiles();
    /// Compares the selected commit with another one of its parents, until another commit is selected.
    Q_INVOKABLE void compareWithParent(int index);

Q_SIGNALS:
    void activeChanged();
    void loadingChanged();
    void refsChanged();
    void refChanged();
    void optionsChanged();
    void searchChanged();
    void currentIndexChanged();
    void commitChanged();
    void filesChanged();
    void bodyExpandedChanged();

private:
    template<typename Work, typename Done>
    void run(Work work, Done done);
    template<typename T>
    bool set(T &member, T value, QLatin1StringView key);
    void selectDefault();
    void layOutLines();
    QString hashOf(const QString &id) const;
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
    void setLoading(bool loading, const QString &error = {});

    QThreadPool m_pool;
    Repository m_repository;
    int m_generation = 0; // counts the repositories
    bool m_active = false;
    HistoryQuery m_range; // without tips if the branches decide
    bool m_loading = false;
    QString m_error;
    Refs m_refs;
    QString m_ref;
    bool m_wantsDefault = false; // until the branches are known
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
    Commit m_shown; // the commit that the files belong to; the parent it is compared with is first
    int m_parent = 0;
    CommitFileModel m_files;
    DiffOptions m_diffOptions;
    QSettings m_settings;
    int m_defaultSelection;
    bool m_sortsByActivity;
    bool m_showsUpstream;
    bool m_isTopological;
    bool m_collapsesLines;
    int m_collapseAfter;
    bool m_keepsMainline;
    QStringList m_columns;
    bool m_showsHeader;
    bool m_bodyExpanded;
    bool m_showsCommit;
    bool m_filesExpanded;
    QStringList m_foldedRefs;
};

} // namespace civi
