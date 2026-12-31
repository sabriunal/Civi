// What Civi does with a repository. Everything here waits for git, so call it in
// a background thread.
#pragma once

#include "git.h"
#include "history.h"
#include "status.h"

#include <QDateTime>
#include <QUrl>

#include <optional>

namespace civi {

/// Where the server says that a pull request, or a merge request, can be made for a branch that was pushed
struct RequestLink {
    QUrl url; // empty if there is none
    bool isNew = true; // whether it is still to be made
};
/// Finds it in what git wrote while pushing.
RequestLink requestLinkIn(const QString &messages);

struct PastMessage {
    QDateTime time;
    QString text;
};

struct CommitFile {
    FileChange change;
    int added = 0; // lines
    int removed = 0;
    bool isBinary = false;

    bool operator==(const CommitFile &) const = default;
};

/// A file or folder of a commit, whether it was changed or not
/// How changes are shown
struct DiffOptions {
    int context = 3; // lines around a change; -1 for the whole file
    bool ignoresWhitespace = false; // such a diff is no patch

    bool operator==(const DiffOptions &) const = default;
};

/// The content of a file before and after a change; nothing if there is no such file, or if it
/// is too large
struct Versions {
    std::optional<QByteArray> before;
    std::optional<QByteArray> after;
};

struct Submodule {
    enum class State { Current, NotFetched, OtherCommit, Conflicted };
    QString path;
    State state = State::Current;
};

struct TreeEntry {
    enum class Kind { Folder, File, Link, Submodule };

    Kind kind = Kind::File;
    QString name; // without the folder
    QString hash; // of its content

    bool operator==(const TreeEntry &) const = default;
};

struct CommitDetails {
    QString committer; // who may be another one than the author, such as after a rebase
    QString committerEmail;
    QDateTime commitTime;
    QString message;
    QList<CommitFile> files; // compared with the first parent
};

struct CommitOptions {
    bool amend = false;
    bool signOff = false;
    bool sign = false; // also signs without this if the user's configuration says so
    bool skipHooks = false;
};

/// Who is named in new commits
struct Author {
    QString name;
    QString email;
    bool operator==(const Author &) const = default;
};

class Repository
{
public:
    /// Finds the repository that a folder belongs to.
    static git::Expected<Repository> open(const QString &folder);
    /// The repositories in a folder and in the folders of it, sorted by name; not those inside of others
    static QStringList repositoriesIn(const QString &folder);

    /// The details for all repositories, or those that only the one in `folder` has. What is not
    /// set is empty. Git also looks at the environment, which is not meant here.
    static git::Expected<Author> author(const QString &folder, bool onlyThere);
    /// Takes away what is empty.
    static git::Expected<void> setAuthor(const QString &folder, bool onlyThere, const Author &author);

    Repository() = default;
    bool isNull() const { return m_root.isEmpty(); }
    QString root() const { return m_root; }

    git::Expected<Status> status() const;
    /// Another value after git has changed something: a commit, a branch, the index. Only looks at
    /// the times of a few files.
    QByteArray stamp() const;
    /// As git writes it, with the header
    git::Expected<QByteArray> diff(const FileChange &file, const DiffOptions &options = {}) const;
    /// For a conflict, these are the version of this branch and the incoming one.
    Versions versions(const FileChange &file) const;
    git::Expected<void> stage(const QList<FileChange> &files) const;
    git::Expected<void> unstage(const QList<FileChange> &files) const;
    /// Takes a patch from diff::patchOf() into the index, or out of it.
    git::Expected<void> stagePatch(const QByteArray &patch) const;
    git::Expected<void> unstagePatch(const QByteArray &patch) const;

    /// Whether a file still has the marks that git puts around a conflict
    bool hasConflictMarks(const FileChange &file) const;
    /// Ends a conflict with the file of the current branch or the other one, even if it is
    /// deleted there.
    git::Expected<void> resolve(const FileChange &file, bool withOurs) const;

    static bool canDiscard(const FileChange &file);
    /// Brings a file back to what is in the index. New files go to the trash.
    /// Returns the folder where a new file is kept if it could not go to the trash.
    git::Expected<QString> discard(const FileChange &file) const;
    /// The same for several; those that cannot be discarded are left alone.
    git::Expected<QString> discardAll(const QList<FileChange> &files) const;
    /// A file with patterns of ignored files that is set, but cannot be read here; or empty
    QString missingIgnoreFile() const;
    git::Expected<void> discardPatch(const QByteArray &patch) const;

    git::Expected<void> commit(const QString &message, const CommitOptions &options) const;
    git::Expected<QString> lastMessage() const;
    /// Those of the user's own commits on this branch, the newest first
    git::Expected<QList<PastMessage>> pastMessages(int count) const;

    git::Expected<Refs> refs() const;
    /// Adds a branch or tag to `Refs::mainline`, or takes it out.
    git::Expected<void> setMainline(const QString &id, bool isMainline) const;
    // `start` is a hash or "HEAD".
    git::Expected<void> createBranch(const QString &name, const QString &start, bool switchTo) const;
    /// With a message, the tag also knows who made it and when.
    git::Expected<void> createTag(const QString &name, const QString &start, const QString &message) const;
    /// `upstream` is the id of a remote branch, or empty if the branch is to follow none.
    git::Expected<void> setUpstream(const QString &branch, const QString &upstream) const;
    git::Expected<void> renameBranch(const QString &name, const QString &newName) const;
    /// Takes the id of a branch. For a remote one, this is a local branch that follows it,
    /// which is made if there is none. Changes that are not committed are kept, or git refuses.
    git::Expected<void> switchTo(const QString &id) const;
    enum class Outcome { Done, Conflicts, Nothing };
    /// How many commits a merge would bring to the current branch
    git::Expected<int> incomingCommits(const QString &id) const;
    git::Expected<Outcome> merge(const QString &id) const;
    git::Expected<void> abortMerge() const;
    /// Applies what a commit has changed to the current branch, as a new commit. The outcome is
    /// Nothing if all of it is there already.
    git::Expected<Outcome> pick(const QString &hash) const;
    git::Expected<void> abortPick() const;
    /// A commit as a file for `git am`
    git::Expected<QByteArray> patchOf(const QString &hash) const;
    /// What git suggests as the message of the merge or picked commit that is not finished
    QString mergeMessage() const;

    /// Puts all changes away, the staged ones too.
    git::Expected<void> stash(const QString &message, bool withUntracked) const;
    /// Brings them back, given the hash of the stash. It is only dropped if there are no conflicts.
    git::Expected<Outcome> applyStash(const QString &hash, bool drop) const;
    git::Expected<void> dropStash(const QString &hash) const;

    struct Upstream {
        QString remote;
        QString id; // such as "refs/remotes/origin/main"
    };
    /// What the current branch follows
    git::Expected<Upstream> upstream() const;
    git::Expected<void> addRemote(const QString &name, const QString &url) const;
    git::Expected<void> setRemoteUrl(const QString &name, const QString &url) const;
    /// Also forgets its branches here. Nothing changes there.
    git::Expected<void> removeRemote(const QString &name) const;
    struct PushTarget {
        QString remote;
        QString ref; // there
        bool isNew = false; // whether the branch follows nothing yet
        int commits = 0; // that the remote does not have, as far as it was fetched
    };
    git::Expected<PushTarget> pushTarget(const QString &id) const;

    // These need the network and take long. A remote branch is never overwritten.
    /// Fetches from all remotes if none is given.
    git::Expected<void> fetch(const QString &remote, git::Task &task) const;
    /// Deletes a remote branch there. Refuses if it has commits that were not fetched.
    git::Expected<void> deleteRemoteBranch(const Ref &ref, git::Task &task) const;
    git::Expected<void> push(const QString &id, const PushTarget &target, git::Task &task) const;
    /// Makes a folder in `parent` with the name of the repository, and returns its path.
    static git::Expected<QString> clone(const QString &url, const QString &parent, git::Task &task);

    /// How many commits could no longer be reached without this branch or tag
    git::Expected<int> commitsOnlyIn(const QString &id) const;
    /// Deletes a local branch or a tag, even if commits are lost.
    git::Expected<void> deleteRef(const QString &id) const;
    /// Children come before their parents, and otherwise the newest first.
    git::Expected<QList<Commit>> log(const HistoryQuery &query, int skip, int count) const;
    git::Expected<CommitDetails> details(const Commit &commit) const;
    /// What a commit changed in one of its files, compared with the first parent
    git::Expected<QByteArray> diff(const Commit &commit, const FileChange &file, const DiffOptions &options = {}) const;
    Versions versions(const Commit &commit, const FileChange &file) const;
    /// What is in a folder, given by its hash or that of a commit; folders come first.
    git::Expected<QList<TreeEntry>> tree(const QString &hash) const;
    /// One of the files or folders of a commit, by its path
    std::optional<TreeEntry> entry(const QString &commit, const QString &path) const;
    /// All files of a commit, without submodules
    QStringList filePaths(const QString &commit) const;
    /// The last commit before `commit`, or this one, that changed the file or folder
    std::optional<Commit> lastChange(const QString &commit, const QString &path) const;
    /// Which commits changed the lines of a file last, as of `commit`
    git::Expected<QList<BlameBlock>> blame(const QString &commit, const QString &path, git::Task &task) const;
    git::Expected<QByteArray> content(const TreeEntry &file) const;
    /// The same for a file that is not text, which may be larger
    std::optional<QByteArray> blob(const QString &name) const;

    git::Expected<QList<Submodule>> submodules() const;
    /// Stages a submodule at one of its commits, whatever is checked out there.
    git::Expected<void> stageCommit(const QString &path, const QString &hash) const;
    /// For a submodule, whose commit was `from` and is now `to`, or the one checked out if that is empty: a query for
    /// what is new. If it went back to an older commit, nothing is, so that finds the older one and all before it.
    git::Expected<HistoryQuery> newCommits(const QString &from, const QString &to) const;
    /// Gets all submodules, and brings them to the commits that belong to this repository.
    /// Needs the network. Git refuses if changes in them would be lost.
    git::Expected<void> updateSubmodules(git::Task &task) const;

private:
    git::Expected<void> changeIndex(const QStringList &command, const QList<FileChange> &files) const;

    git::Expected<void> apply(const QStringList &options, const QByteArray &patch) const;

    QStringList remoteNames() const;
    QList<Remote> remotes() const;
    git::Expected<bool> isMergeCommit(const QString &hash) const;
    git::Expected<QString> stashName(const QString &hash) const;
    bool isMerging() const;
    bool isPicking() const;
    bool hasConflicts() const;
    git::Expected<void> checkName(const QString &id) const;

    QString m_root;
    QString m_gitFolder; // that of this working tree
};

} // namespace civi
