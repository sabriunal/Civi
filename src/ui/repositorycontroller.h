#pragma once

#include "commitfilemodel.h"
#include "core/repository.h"
#include "diffsource.h"
#include "filemodel.h"

#include <QSettings>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <functional>

namespace civi {

/// The open repository, for QML. Runs git in one background thread, in the order
/// of the calls.
class RepositoryController : public DiffSource
{
    Q_OBJECT
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY repositoryChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY repositoryChanged)
    Q_PROPERTY(QString name READ name NOTIFY repositoryChanged)
    /// Whether the changed files are known. Before, nothing may say that there are none.
    Q_PROPERTY(bool isRead READ isRead NOTIFY readChanged)
    /// Empty if HEAD is detached
    Q_PROPERTY(QString branch READ branch NOTIFY statusChanged)
    Q_PROPERTY(bool hasCommits READ hasCommits NOTIFY statusChanged)
    Q_PROPERTY(int stagedCount READ stagedCount NOTIFY statusChanged)
    /// Whether a merge, or a commit that is applied to this branch, waits for its commit
    Q_PROPERTY(bool isMerging READ isMerging NOTIFY statusChanged)
    Q_PROPERTY(bool isPicking READ isPicking NOTIFY statusChanged)
    Q_PROPERTY(int conflictCount READ conflictCount NOTIFY statusChanged)
    /// What the branch follows, such as "origin/main"; or empty
    Q_PROPERTY(QString upstream READ upstream NOTIFY statusChanged)
    Q_PROPERTY(int ahead READ ahead NOTIFY statusChanged)
    Q_PROPERTY(int behind READ behind NOTIFY statusChanged)
    /// Maps with `name`, `url` and `address`, which is the url as it may be shown
    Q_PROPERTY(QVariantList remotes READ remotes NOTIFY statusChanged)
    Q_PROPERTY(bool hasSubmodules READ hasSubmodules NOTIFY statusChanged)
    /// Maps with `path`, `state` and `isFetched`; see loadSubmodules()
    Q_PROPERTY(QVariantList submodules READ submodules NOTIFY submodulesChanged)
    Q_PROPERTY(int fileCount READ fileCount NOTIFY statusChanged)
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// The row whose diff is shown; -1 if there is none
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool currentIsStaged READ currentIsStaged NOTIFY currentIndexChanged)
    /// The group whose files are all shown instead, a FileChange::Group; or -1
    /// Ends when a file is selected.
    Q_PROPERTY(int overview READ overview NOTIFY overviewChanged)
    /// The rows of all files that are selected: the current one, several, or those of a group
    Q_PROPERTY(QList<int> chosen READ chosen NOTIFY chosenChanged)
    Q_PROPERTY(QAbstractItemModel *overviewFiles READ overviewFiles CONSTANT)
    /// How many files are left out, because there are very many
    Q_PROPERTY(int overviewHidden READ overviewHidden NOTIFY overviewChanged)
    Q_PROPERTY(QString message READ message WRITE setMessage NOTIFY messageChanged)
    /// Whether it is refreshed when another program has changed something with git
    Q_PROPERTY(bool isWatched READ isWatched WRITE setWatched NOTIFY watchedChanged)
    /// How many messages of earlier commits are kept for each repository, and for how long
    Q_PROPERTY(int maxPastMessages READ maxPastMessages WRITE setMaxPastMessages NOTIFY pastLimitsChanged)
    Q_PROPERTY(int maxPastDays READ maxPastDays WRITE setMaxPastDays NOTIFY pastLimitsChanged)
    /// Maps with `text`, `subject` and `time`, the newest first; see loadPastMessages()
    Q_PROPERTY(QVariantList pastMessages READ pastMessages NOTIFY pastMessagesChanged)
    Q_PROPERTY(bool amend READ amend WRITE setAmend NOTIFY amendChanged)
    Q_PROPERTY(bool signOff READ signOff WRITE setSignOff NOTIFY commitOptionsChanged)
    Q_PROPERTY(bool sign READ sign WRITE setSign NOTIFY commitOptionsChanged)
    /// Only for the next commit
    Q_PROPERTY(bool skipHooks READ skipHooks WRITE setSkipHooks NOTIFY commitOptionsChanged)
    Q_PROPERTY(bool canCommit READ canCommit NOTIFY canCommitChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    RepositoryController();
    ~RepositoryController() override;

    const Repository &repository() const { return m_repository; }
    bool isOpen() const { return !m_repository.isNull(); }
    bool isRead() const { return m_isRead; }
    int overview() const { return m_overview; }
    QList<int> chosen() const;
    /// Selects several files, whose changes are then shown together. They are all staged or all unstaged, as
    /// the current one is; others are left out.
    Q_INVOKABLE void choose(const QList<int> &rows, int current);
    QAbstractItemModel *overviewFiles() { return &m_overviewFiles; }
    int overviewHidden() const { return int(m_overviewFiles.files().size()) - m_overviewFiles.rowCount(); }
    /// Does nothing if there are no such files.
    Q_INVOKABLE void showOverview(int group);
    Q_INVOKABLE void setOverviewExpanded(int row, bool expanded) { m_overviewFiles.setExpanded(row, expanded); }
    Q_INVOKABLE void showMoreOverview();
    QString folder() const { return m_repository.root(); }
    QString name() const;
    QString branch() const { return m_status.branch; }
    bool hasCommits() const { return m_status.hasCommits; }
    int stagedCount() const;
    bool isMerging() const { return m_status.isMerging || m_status.isPicking; }
    bool isPicking() const { return m_status.isPicking; }
    int conflictCount() const;
    QString upstream() const { return m_status.upstream; }
    int ahead() const { return m_status.ahead; }
    int behind() const { return m_status.behind; }
    QVariantList remotes() const;
    bool hasSubmodules() const { return m_status.hasSubmodules; }
    QVariantList submodules() const { return m_submodules; }
    int fileCount() const { return int(m_status.files.size()); }
    QAbstractItemModel *files() { return &m_files; }
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int index);
    bool currentIsStaged() const { return m_index >= 0 && m_status.files[m_index].staged; }
    bool canDiscardLines() const override { return hasHunks() && Repository::canDiscard(m_diffFile); }
    QString message() const { return m_message; }
    void setMessage(const QString &message);
    QVariantList pastMessages() const { return m_pastMessages; }
    bool isWatched() const { return m_watchTimer.isActive(); }
    void setWatched(bool watched);
    int maxPastMessages() const { return m_maxPastMessages; }
    void setMaxPastMessages(int count);
    int maxPastDays() const { return m_maxPastDays; }
    void setMaxPastDays(int days);
    bool amend() const { return m_amend; }
    void setAmend(bool amend);
    bool signOff() const { return m_signOff; }
    void setSignOff(bool signOff);
    bool sign() const { return m_sign; }
    void setSign(bool sign);
    bool skipHooks() const { return m_skipHooks; }
    void setSkipHooks(bool skip);
    bool canCommit() const;
    QString error() const { return m_error; }

    Q_INVOKABLE void open(const QUrl &folder) { openPath(folder.toLocalFile()); }
    Q_INVOKABLE void openPath(const QString &folder);
    /// Only puts it into the list of repositories, and opens nothing. A folder that is no repository may have some in it.
    Q_INVOKABLE void add(const QUrl &folder) { addPath(folder.toLocalFile()); }
    void addPath(const QString &folder);
    /// Waits for git, for a window that is not there yet.
    void openNow(const QString &folder);
    Q_INVOKABLE void close();
    Q_INVOKABLE void refresh();
    /// Stages an unstaged file, or the other way around. Asks if it still has the marks of a
    /// conflict.
    Q_INVOKABLE void toggle(int index);
    /// The same for the file whose change is shown, such as a picture, which has no lines to stage
    Q_INVOKABLE void toggleShown();
    /// Whether changeAll() or discardFiles() has something to do for any of these rows
    Q_INVOKABLE bool canChangeAny(const QList<int> &rows) const;
    Q_INVOKABLE bool canDiscardAny(const QList<int> &rows) const;
    /// Stages the files in these rows, but not those with conflicts, or unstages them.
    Q_INVOKABLE void changeAll(const QList<int> &rows, bool stage);
    // Positions in the text of the diff. If nothing is selected, `start` is the same as
    // `end` and the hunk around it is meant.
    // `side` is 0 or 1 if they are in the text of one side, see DiffSource. Then only the
    // removed or only the added lines are meant.
    /// Stages lines, or unstages them if the diff is that of a staged file.
    Q_INVOKABLE void toggleLines(int start, int end, int side = -1);
    /// These ask with discardRequested(); confirmDiscard() then does it.
    Q_INVOKABLE void discardLines(int start, int end, int side = -1);
    Q_INVOKABLE void discardFile(int index);
    Q_INVOKABLE void discardFiles(const QList<int> &rows);
    Q_INVOKABLE void confirmDiscard();
    Q_INVOKABLE void cancelDiscard() { m_discard = nullptr; }
    Q_INVOKABLE bool canDiscard(int index) const;
    Q_INVOKABLE bool isConflicted(int index) const;
    Q_INVOKABLE bool isStaged(int index) const { return index >= 0 && index < m_status.files.size() && m_status.files[index].staged; }
    /// Takes the file of the current branch, or that of the other one. Asks first.
    Q_INVOKABLE void resolve(int index, bool withOurs);
    Q_INVOKABLE QString path(int index) const;
    /// Opens a submodule in Civi, and other files with their program.
    Q_INVOKABLE void openFile(int index);
    Q_INVOKABLE bool isSubmodule(int index) const;
    /// Stages a submodule at one of its commits.
    Q_INVOKABLE void stageCommit(const QString &path, const QString &hash);
    /// The submodule whose change is shown, if it is there; otherwise without a path
    FileChange shownSubmodule() const;
    /// The same for a file by its path, as it is in the folder now
    Q_INVOKABLE void openFileAt(const QString &path);
    Q_INVOKABLE bool hasFile(const QString &path) const;
    /// Shows the folder that a file is in, also if the file itself is gone.
    Q_INVOKABLE void openFolderOf(const QString &path) const;
    /// Shows the folder in the file manager.
    Q_INVOKABLE void openFolder() const;
    /// A map with `name` and `email`: those for all repositories, or those only for this one
    Q_INVOKABLE QVariantMap author(bool onlyHere) const;
    /// Says what went wrong. If they are for all, this repository loses its own ones.
    Q_INVOKABLE QString setAuthor(const QString &name, const QString &email, bool onlyHere);
    Q_INVOKABLE void loadSubmodules();

    // For branches and tags, see Repository. The first three answer with named().
    Q_INVOKABLE void createBranch(const QString &name, const QString &start, bool switchTo);
    Q_INVOKABLE void createTag(const QString &name, const QString &start, const QString &message);
    /// Whether the line of a branch or tag is always shown, at the left of the history
    Q_INVOKABLE void setMainline(const QString &id, bool isMainline);
    Q_INVOKABLE void setUpstream(const QString &branch, const QString &upstream);
    Q_INVOKABLE void renameBranch(const QString &name, const QString &newName);
    Q_INVOKABLE void switchTo(const QString &id);
    // These ask first.
    Q_INVOKABLE void merge(const QString &id);
    /// Applies a commit to the current branch.
    Q_INVOKABLE void pick(const QString &hash, const QString &subject);
    /// Or ends pick()
    Q_INVOKABLE void abortMerge();
    Q_INVOKABLE void removeRemote(const QString &name);
    Q_INVOKABLE void dropStash(const QString &hash, const QString &name);
    /// Overwrites the file, because the dialog has asked.
    Q_INVOKABLE void savePatch(const QString &hash, const QUrl &file);
    // These answer with named().
    Q_INVOKABLE void addRemote(const QString &name, const QString &url);
    Q_INVOKABLE void setRemoteUrl(const QString &name, const QString &url);
    Q_INVOKABLE void stash(const QString &message, bool withUntracked);
    Q_INVOKABLE void applyStash(const QString &hash, bool drop);
    /// Asks with discardRequested(), and says how many commits would be lost.
    Q_INVOKABLE void deleteRef(const QString &id);

    /// Selects the next (1) or previous (-1) staged file.
    Q_INVOKABLE void selectStaged(int step);
    Q_INVOKABLE void commit();
    /// Those that were committed with Civi, also if the commit is gone, and those of the
    /// user's other commits
    Q_INVOKABLE void loadPastMessages();
    Q_INVOKABLE void clearError() { setError({}); }

    void setDiffOptions(const DiffOptions &options);
    bool canChangeLines() const override { return hasHunks() && !m_diffIgnoresWhitespace; }

    // For RemoteController
    /// Merges without a question, or says that there is nothing to merge.
    void mergeNow(const QString &id);
    /// Asks with discardRequested(); `work` is done by confirmDiscard().
    void ask(const QString &title, const QString &question, const QString &action, const QString &icon, std::function<void()> work);
    void setError(const QString &error);

Q_SIGNALS:
    void opened(const QString &folder);
    void added(const QString &folder);
    void severalFound(const QStringList &folders);
    void repositoryChanged();
    void readChanged();
    void statusChanged();
    void currentIndexChanged();
    void overviewChanged();
    void chosenChanged();
    /// The state was read again, whether it is another one or not.
    void refreshed();
    void messageChanged();
    void pastMessagesChanged();
    void pastLimitsChanged();
    void watchedChanged();
    void submodulesChanged();
    void amendChanged();
    void canCommitChanged();
    void errorChanged();
    void commitOptionsChanged();
    void discardRequested(const QString &title, const QString &question, const QString &action, const QString &icon);
    /// Something is done, or there was nothing to do.
    void noticed(const QString &text);
    /// A merge or a stash has left conflicts.
    void conflicted();
    /// A branch or tag has its name, or `error` says why not.
    void named(const QString &error);
    void committed();

private:
    void look();
    /// Runs `work` in the background and gives its result to `done`, unless another
    /// repository was opened meanwhile.
    template<typename Work, typename Done>
    void run(Work work, Done done);
    /// Changes the index, then shows the new status.
    using Change = std::function<git::Expected<void>(const Repository &)>;
    void change(Change work);
    void requestDiscard(const QString &title, const QString &question, const QString &action, Change work);
    void merge(const QString &id, bool asks);
    /// Shows what came of a merge or a stash.
    void finish(const git::Expected<Repository::Outcome> &result, const QString &conflictNotice);
    /// Uses the message that git suggests for a merge.
    void suggestMergeMessage(bool replace);
    void name(Change work);
    std::optional<diff::Patch> patch(int start, int end, int side, bool reverse);
    /// The message is kept until it is committed, also if Civi is closed.
    void saveDraft();
    /// Keeps the message of a commit for loadPastMessages().
    void remember(const QString &message);
    /// A name in the settings that belongs to this repository
    QString settingsKey(QLatin1StringView group) const;
    /// Shows a repository that was opened, or why it was not.
    void use(const git::Expected<Repository> &result);
    void setRepository(const Repository &repository);
    void setRead(bool read);
    void setStatus(const Status &status);
    void loadDiff();
    void setOverview(int overview);
    void discard(const QList<FileChange> &files, const QString &question);
    /// Reads the files of the overview again.
    void updateOverview();
    void loadOverviewDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file);

    QThreadPool m_pool;
    Repository m_repository;
    int m_generation = 0; // counts the repositories
    int m_diffRequest = 0;
    bool m_isRead = false;
    Status m_status;
    FileModel m_files;
    int m_index = -1;
    /// A group, or ChosenFiles; -1 while a single file is shown
    static constexpr int ChosenFiles = 4;
    int m_overview = -1;
    QList<FileChange> m_chosen; // while m_overview is ChosenFiles
    CommitFileModel m_overviewFiles;
    std::atomic_int m_overviewRound = 0; // What was asked for in an earlier one is not read any more.
    QString m_message;
    QSettings m_settings;
    QTimer m_watchTimer;
    QByteArray m_stamp; // of what is shown; see Repository::stamp()
    bool m_isLooking = false;
    QTimer m_draftTimer;
    QString m_amendedMessage; // that of the last commit, if it was filled in
    std::function<void()> m_discard;
    QString m_mergeMessage; // that of git, if it was filled in
    bool m_selectConflict = false; // as soon as the files are known
    QVariantList m_pastMessages;
    QVariantList m_submodules;
    DiffOptions m_diffOptions;
    bool m_diffIgnoresWhitespace = false; // that of the diff that is shown
    bool m_amend = false;
    bool m_signOff = false;
    bool m_sign = false;
    int m_maxPastMessages;
    int m_maxPastDays;
    bool m_skipHooks = false;
    bool m_committing = false;
    QString m_error;
};

} // namespace civi
