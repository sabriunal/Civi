// What Civi does with a repository. Everything here waits for git, so call it in
// a background thread.
#pragma once

#include "git.h"
#include "status.h"

#include <QDateTime>

namespace civi {

struct PastMessage {
    QDateTime time;
    QString text;
};

struct CommitOptions {
    bool amend = false;
    bool signOff = false;
    bool sign = false; // also signs without this if the user's configuration says so
    bool skipHooks = false;
};

class Repository
{
public:
    /// Finds the repository that a folder belongs to.
    static git::Expected<Repository> open(const QString &folder);

    Repository() = default;
    bool isNull() const { return m_root.isEmpty(); }
    QString root() const { return m_root; }

    git::Expected<Status> status() const;
    /// As git writes it, with the header
    git::Expected<QByteArray> diff(const FileChange &file) const;
    git::Expected<void> stage(const QList<FileChange> &files) const;
    git::Expected<void> unstage(const QList<FileChange> &files) const;
    /// Takes a patch from diff::patchOf() into the index, or out of it.
    git::Expected<void> stagePatch(const QByteArray &patch) const;
    git::Expected<void> unstagePatch(const QByteArray &patch) const;

    static bool canDiscard(const FileChange &file);
    /// Brings a file back to what is in the index. New files go to the trash.
    git::Expected<void> discard(const FileChange &file) const;
    git::Expected<void> discardPatch(const QByteArray &patch) const;

    git::Expected<void> commit(const QString &message, const CommitOptions &options) const;
    git::Expected<QString> lastMessage() const;
    /// Those of the user's own commits on this branch, the newest first
    git::Expected<QList<PastMessage>> pastMessages(int count) const;

private:
    git::Expected<void> changeIndex(const QStringList &command, const QList<FileChange> &files) const;

    git::Expected<void> apply(const QStringList &options, const QByteArray &patch) const;

    QString m_root;
};

} // namespace civi
