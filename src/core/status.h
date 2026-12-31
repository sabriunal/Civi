// The state of the working tree, from `git status --porcelain=v2 -z --branch`
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace civi {

/// One row of the file list. A file that is changed in the index and again in the
/// working tree has two.
struct FileChange {
    enum class Kind { Added, Modified, Deleted, Renamed, Copied, TypeChanged, Untracked, Conflicted };
    /// In the order in which they are listed
    enum class Group { Staged, Unstaged, Untracked, Submodule };

    QString path; // from the top folder of the repository
    QString oldPath; // of a renamed or copied file
    Kind kind = Kind::Modified;
    bool staged = false;
    bool isSubmodule = false; // another repository in a folder of this one
    bool isStale = false; // a submodule whose files have changed, but not its commit
    // Of a submodule: the commit before the change, or empty if it is new, and the one after it. For an unstaged change
    // that is the one checked out there, which git status does not tell, so it is empty.
    QString oldCommit;
    QString newCommit;

    /// Submodule is only for those of which nothing can be staged here (isStale). One at another commit is
    /// unstaged like any file, and so is every conflict.
    Group group() const;

    bool operator==(const FileChange &) const = default;
};

struct Remote {
    QString name;
    QString url; // as it is in the configuration

    /// The address to show: without the password that some people have in it
    QString address() const;
    bool operator==(const Remote &) const = default;
};

struct Status {
    QString branch; // empty if HEAD is detached
    bool hasCommits = false;
    bool isMerging = false; // whether a merge waits for its commit; parseStatus() cannot know
    bool isPicking = false; // the same for a commit that is applied to this branch
    QString upstream; // the branch that this one follows, such as "origin/main"; or empty
    int ahead = 0; // commits that only this branch has
    int behind = 0; // commits that only the upstream has, as far as it was fetched
    bool hasSubmodules = false; // the same
    QList<Remote> remotes; // parseStatus() cannot know these either
    QList<FileChange> files; // the staged ones first

    bool operator==(const Status &) const = default;
};

Status parseStatus(const QByteArray &output);

} // namespace civi
