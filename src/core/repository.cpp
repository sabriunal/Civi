#include "repository.h"

#include "i18n.h"

#include <QDir>
#include <QFile>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

/// More than this would block the interface.
constexpr qsizetype MaxDiff = 2'000'000;

git::Expected<void> withoutOutput(const git::Expected<QByteArray> &result)
{
    if (!result) {
        return std::unexpected(result.error());
    }
    return {};
}

} // namespace

git::Expected<Repository> Repository::open(const QString &folder)
{
    const auto output = git::run(folder, {u"rev-parse"_s, u"--show-toplevel"_s});
    if (!output) {
        return std::unexpected(output.error());
    }
    Repository repository;
    repository.m_root = QString::fromUtf8(output->endsWith('\n') ? output->chopped(1) : *output);
    return repository;
}

git::Expected<Status> Repository::status() const
{
    return git::run(m_root, {u"status"_s, u"--porcelain=v2"_s, u"-z"_s, u"--branch"_s, u"--untracked-files=all"_s}).transform(parseStatus);
}

git::Expected<QByteArray> Repository::diff(const FileChange &file) const
{
    // Programs that the repository's configuration names must not run just for looking.
    // The user's settings for the look of a diff would make patches that git cannot read.
    QStringList command{u"diff"_s, u"--no-color"_s, u"--no-ext-diff"_s, u"--no-textconv"_s, u"--unified=3"_s,
                        u"--src-prefix=a/"_s, u"--dst-prefix=b/"_s, u"--submodule=short"_s};
    int highestGoodCode = 0;
    if (file.kind == FileChange::Kind::Untracked) {
        command += {u"--no-index"_s, u"--"_s, u"/dev/null"_s, file.path};
        highestGoodCode = 1; // "there are differences"
    } else {
        if (file.staged) {
            command += {u"--cached"_s, u"-M"_s};
        }
        command += {u"--"_s, file.path};
        if (!file.oldPath.isEmpty()) {
            command += file.oldPath;
        }
    }
    auto output = git::run(m_root, command, {}, highestGoodCode);
    if (output && output->size() > MaxDiff) {
        return std::unexpected(_("This change is too large to show"));
    }
    return output;
}

git::Expected<void> Repository::changeIndex(const QStringList &command, const QList<FileChange> &files) const
{
    // Without a path, git would take all files.
    if (files.isEmpty()) {
        return {};
    }
    QByteArray paths;
    for (const FileChange &file : files) {
        paths += file.path.toUtf8() + '\0';
        // A copied file leaves the other one alone.
        if (file.kind == FileChange::Kind::Renamed) {
            paths += file.oldPath.toUtf8() + '\0';
        }
    }
    // Through stdin, because there may be too many for the command line
    return withoutOutput(git::run(m_root, command + QStringList{u"--pathspec-from-file=-"_s, u"--pathspec-file-nul"_s}, paths));
}

git::Expected<void> Repository::stage(const QList<FileChange> &files) const
{
    return changeIndex({u"add"_s, u"--all"_s}, files);
}

git::Expected<void> Repository::unstage(const QList<FileChange> &files) const
{
    // Unlike `git restore --staged` this also works before the first commit.
    return changeIndex({u"reset"_s, u"--quiet"_s}, files);
}

git::Expected<void> Repository::apply(const QStringList &options, const QByteArray &patch) const
{
    return withoutOutput(git::run(m_root, QStringList{u"apply"_s, u"--whitespace=nowarn"_s} + options + QStringList{u"-"_s}, patch));
}

git::Expected<void> Repository::stagePatch(const QByteArray &patch) const
{
    return apply({u"--cached"_s}, patch);
}

git::Expected<void> Repository::unstagePatch(const QByteArray &patch) const
{
    return apply({u"--cached"_s, u"--reverse"_s}, patch);
}

git::Expected<void> Repository::discardPatch(const QByteArray &patch) const
{
    return apply({u"--reverse"_s}, patch);
}

bool Repository::canDiscard(const FileChange &file)
{
    using Kind = FileChange::Kind;
    // A path that ends with a slash is another repository.
    return !file.staged && file.kind != Kind::Conflicted && file.kind != Kind::Renamed && file.kind != Kind::Copied && !file.path.endsWith(u'/');
}

git::Expected<void> Repository::discard(const FileChange &file) const
{
    if (!canDiscard(file)) {
        return std::unexpected(_("This change cannot be discarded"));
    }
    if (file.kind == FileChange::Kind::Untracked) {
        // Git has no copy of it, so it is never deleted for good.
        if (!QFile::moveToTrash(QDir(m_root).filePath(file.path))) {
            return std::unexpected(_("The file could not be moved to the trash"));
        }
        return {};
    }
    return changeIndex({u"restore"_s, u"--worktree"_s}, {file});
}

git::Expected<void> Repository::commit(const QString &message, const CommitOptions &options) const
{
    // A line that starts with # belongs to the message; nobody sees a template here.
    QStringList command{u"commit"_s, u"--cleanup=whitespace"_s, u"--file=-"_s};
    if (options.amend) {
        command += u"--amend"_s;
    }
    if (options.signOff) {
        command += u"--signoff"_s;
    }
    if (options.sign) {
        command += u"--gpg-sign"_s;
    }
    if (options.skipHooks) {
        command += u"--no-verify"_s;
    }
    return withoutOutput(git::run(m_root, command, message.toUtf8()));
}

git::Expected<QString> Repository::lastMessage() const
{
    return git::run(m_root, {u"log"_s, u"-1"_s, u"--format=%B"_s}).transform([](const QByteArray &output) {
        return QString::fromUtf8(output).trimmed();
    });
}

git::Expected<QList<PastMessage>> Repository::pastMessages(int count) const
{
    QStringList command{u"log"_s, u"--no-show-signature"_s, u"--no-mailmap"_s, u"--no-merges"_s, u"--max-count=%1"_s.arg(count), u"--format=%at %B%x00"_s};
    // "Name <address> time zone"; without a name, git cannot tell which are the user's.
    if (const auto author = git::run(m_root, {u"var"_s, u"GIT_AUTHOR_IDENT"_s})) {
        const qsizetype start = author->lastIndexOf('<');
        command += {u"--fixed-strings"_s, "--author="_L1 + QString::fromUtf8(author->sliced(start, author->lastIndexOf('>') + 1 - start))};
    }
    return git::run(m_root, command).transform([](const QByteArray &output) {
        QList<PastMessage> messages;
        for (const QByteArray &entry : output.split('\0')) {
            const QByteArray text = entry.trimmed();
            const qsizetype space = text.indexOf(' ');
            if (space > 0) {
                messages.append({QDateTime::fromSecsSinceEpoch(text.first(space).toLongLong()), QString::fromUtf8(text.sliced(space + 1)).trimmed()});
            }
        }
        return messages;
    });
}

} // namespace civi
