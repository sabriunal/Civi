// The state of the working tree, from `git status --porcelain=v2 -z --branch`
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace civi {

/// One row of the file list. A file that is changed in the index and again in the
/// working tree has two.
struct FileChange {
    enum class Kind { Added, Modified, Deleted, Renamed, Copied, TypeChanged, Untracked, Conflicted };

    QString path; // from the top folder of the repository
    QString oldPath; // of a renamed or copied file
    Kind kind = Kind::Modified;
    bool staged = false;

    bool operator==(const FileChange &) const = default;
};

struct Status {
    QString branch; // empty if HEAD is detached
    bool hasCommits = false;
    bool isMerging = false; // whether a merge waits for its commit; parseStatus() cannot know
    QList<FileChange> files; // the staged ones first

    bool operator==(const Status &) const = default;
};

Status parseStatus(const QByteArray &output);

} // namespace civi
