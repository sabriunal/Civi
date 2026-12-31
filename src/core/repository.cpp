#include "repository.h"

#include "i18n.h"
#include "sandbox.h"

#include <QDirIterator>
#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

/// More than this would block the interface.
constexpr qsizetype MaxDiff = 2'000'000;
constexpr qsizetype MaxBlob = 30'000'000;

git::Expected<void> withoutOutput(const git::Expected<QByteArray> &result)
{
    if (!result) {
        return std::unexpected(result.error());
    }
    return {};
}

QStringList diffOptions(const DiffOptions &options)
{
    // Programs that the repository's configuration names must not run just for looking.
    // The user's settings for the look of a diff would make patches that git cannot read.
    QStringList list{u"--no-color"_s, u"--no-ext-diff"_s, u"--no-textconv"_s, u"--unified=%1"_s.arg(options.context < 0 ? 100'000'000 : options.context),
                     u"--src-prefix=a/"_s, u"--dst-prefix=b/"_s, u"--submodule=log"_s};
    if (options.ignoresWhitespace) {
        list += u"--ignore-all-space"_s;
    }
    return list;
}

git::Expected<QByteArray> notTooLarge(git::Expected<QByteArray> diff)
{
    if (diff && diff->size() > MaxDiff) {
        return std::unexpected(_("This change is too large to show"));
    }
    return diff;
}

/// Git itself uses a pattern to take new files away. With GIT_LITERAL_PATHSPECS, which run()
/// sets, they would be in the stash and stay in the folder, too.
QStringList stashCommand(const QStringList &arguments)
{
    return QStringList{u"--no-literal-pathspecs"_s, u"stash"_s} + arguments;
}

/// Compares a commit with its first parent, or with nothing.
QStringList compare(const Commit &commit)
{
    QStringList command{u"diff-tree"_s, u"-r"_s, u"-M"_s, u"--no-commit-id"_s};
    return commit.parents.isEmpty() ? command + QStringList{u"--root"_s, commit.hash} : command + QStringList{commit.parents.first(), commit.hash};
}

FileChange::Kind kindOf(char letter)
{
    using Kind = FileChange::Kind;
    switch (letter) {
    case 'A':
        return Kind::Added;
    case 'D':
        return Kind::Deleted;
    case 'R':
        return Kind::Renamed;
    case 'C':
        return Kind::Copied;
    case 'T':
        return Kind::TypeChanged;
    default:
        return Kind::Modified;
    }
}

} // namespace

RequestLink requestLinkIn(const QString &messages)
{
    // "remote: Create a pull request for 'topic' on GitHub by visiting:", and the address in the next line. Other
    // addresses, such as of a page about security, belong to other sentences.
    static const QRegularExpression address(u"https?://\\S+"_s);
    bool isAbout = false;
    bool isNew = true;
    for (const QString &line : messages.split(u'\n')) {
        if (!line.startsWith("remote:"_L1)) {
            continue;
        }
        const QString text = line.sliced(7).trimmed();
        const auto match = address.match(text);
        const QString words = match.hasMatch() ? text.first(match.capturedStart()) : text;
        if (!words.trimmed().isEmpty()) {
            isAbout = words.contains("pull request"_L1, Qt::CaseInsensitive) || words.contains("merge request"_L1, Qt::CaseInsensitive);
            isNew = words.contains("create"_L1, Qt::CaseInsensitive);
        }
        if (const QUrl url(match.captured(), QUrl::StrictMode); isAbout && match.hasMatch() && url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()) {
            return {url, isNew};
        }
    }
    return {};
}

git::Expected<Repository> Repository::open(const QString &folder)
{
    const auto output = git::run(folder, {u"rev-parse"_s, u"--show-toplevel"_s});
    if (!output && sandbox::isActive()) {
        if (!QDir(folder).exists()) {
            return std::unexpected(_("Civi may not use this folder yet. Choose it with “Add…”."));
        }
        if (output.error().contains("not a git repository"_L1)) {
            return std::unexpected(_("Civi only sees the folder that you choose. Choose the top folder of a repository, the one with “.git” in it. To add several, choose the folder that they are in. A worktree or a submodule cannot be opened alone."));
        }
    }
    if (!output) {
        return std::unexpected(output.error());
    }
    Repository repository;
    const auto path = [](const QByteArray &line) {
        return QString::fromUtf8(line.endsWith('\n') ? line.chopped(1) : line);
    };
    repository.m_root = path(*output);
    const auto gitFolder = git::run(folder, {u"rev-parse"_s, u"--absolute-git-dir"_s});
    if (!gitFolder) {
        return std::unexpected(gitFolder.error());
    }
    repository.m_gitFolder = path(*gitFolder);
    return repository;
}

QStringList Repository::repositoriesIn(const QString &folder)
{
    QStringList found;
    const auto look = [&found](const auto &self, const QString &folder, int depth) -> void {
        const auto entries = QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : entries) {
            // A file instead belongs to a worktree or a submodule, whose repository is elsewhere.
            if (QFileInfo(entry.filePath() + "/.git"_L1).isDir()) {
                found.append(entry.filePath());
            } else if (depth > 1) {
                self(self, entry.filePath(), depth - 1);
            }
        }
    };
    look(look, folder, 2);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::stable_sort(found, [&collator](const QString &a, const QString &b) {
        return collator.compare(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0;
    });
    return found;
}

git::Expected<Status> Repository::status() const
{
    return git::run(m_root, {u"status"_s, u"--porcelain=v2"_s, u"-z"_s, u"--branch"_s, u"--untracked-files=all"_s}).transform([this](const QByteArray &output) {
        Status status = parseStatus(output);
        status.isMerging = isMerging();
        status.isPicking = isPicking();
        status.remotes = remotes();
        status.hasSubmodules = QFile::exists(m_root + "/.gitmodules"_L1);
        return status;
    });
}

QByteArray Repository::stamp() const
{
    QByteArray stamp;
    const auto add = [&stamp](const QString &path) {
        const QFileInfo info(path);
        stamp += QByteArray::number(info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0) + ' ' + QByteArray::number(info.size()) + ' ';
    };
    // The branches of a worktree are in the main repository.
    QString common = m_gitFolder;
    if (QFile file(m_gitFolder + "/commondir"_L1); file.open(QIODevice::ReadOnly)) {
        common = QDir(m_gitFolder).absoluteFilePath(QString::fromUtf8(file.readAll().trimmed()));
    }
    for (const char *name : {"HEAD", "index", "MERGE_HEAD", "CHERRY_PICK_HEAD"}) {
        add(m_gitFolder + u'/' + QLatin1StringView(name));
    }
    add(common + "/packed-refs"_L1);
    add(common + "/config"_L1);
    // git writes a new file and renames it, which also changes the folder.
    add(common + "/refs"_L1);
    QDirIterator folders(common + "/refs"_L1, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (folders.hasNext()) {
        add(folders.next());
    }
    return stamp;
}

git::Expected<QByteArray> Repository::diff(const FileChange &file, const DiffOptions &options) const
{
    QStringList command = QStringList{u"diff"_s} + diffOptions(options);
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
    return notTooLarge(git::run(m_root, command, {}, highestGoodCode));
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

bool Repository::hasConflictMarks(const FileChange &file) const
{
    QFile content(QDir(m_root).filePath(file.path));
    if (!content.open(QIODevice::ReadOnly)) {
        return false; // It may be deleted.
    }
    while (!content.atEnd()) {
        const QByteArray line = content.readLine();
        if (line.startsWith("<<<<<<< ") || line.startsWith(">>>>>>> ")) {
            return true;
        }
    }
    return false;
}

git::Expected<void> Repository::resolve(const FileChange &file, bool withOurs) const
{
    // "mode hash stage\tpath"; a side that has deleted the file is not there.
    const auto sides = git::run(m_root, {u"ls-files"_s, u"--unmerged"_s, u"-z"_s, u"--"_s, file.path});
    if (!sides) {
        return std::unexpected(sides.error());
    }
    if (sides->isEmpty()) {
        return std::unexpected(_("This file has no conflict any more"));
    }
    if (!sides->contains(withOurs ? " 2\t" : " 3\t")) {
        return withoutOutput(git::run(m_root, {u"rm"_s, u"--quiet"_s, u"--force"_s, u"--"_s, file.path}));
    }
    const auto done = git::run(m_root, {u"checkout"_s, u"--quiet"_s, withOurs ? u"--ours"_s : u"--theirs"_s, u"--"_s, file.path});
    return done ? stage({file}) : withoutOutput(done);
}

bool Repository::canDiscard(const FileChange &file)
{
    using Kind = FileChange::Kind;
    // A path that ends with a slash is another repository.
    return !file.staged && !file.isSubmodule && file.kind != Kind::Conflicted && file.kind != Kind::Renamed && file.kind != Kind::Copied && !file.path.endsWith(u'/');
}

git::Expected<QString> Repository::discard(const FileChange &file) const
{
    if (!canDiscard(file)) {
        return std::unexpected(_("This change cannot be discarded"));
    }
    if (file.kind == FileChange::Kind::Untracked) {
        // Git has no copy of it, so it is never deleted for good.
        const auto kept = sandbox::discard(QDir(m_root).filePath(file.path));
        if (!kept) {
            return std::unexpected(_("The file could not be moved to the trash"));
        }
        return *kept;
    }
    return changeIndex({u"restore"_s, u"--worktree"_s}, {file}).transform([] {
        return QString();
    });
}

git::Expected<QString> Repository::discardAll(const QList<FileChange> &files) const
{
    QString folder;
    QList<FileChange> changed;
    for (const FileChange &file : files) {
        if (!canDiscard(file)) {
            continue;
        }
        if (file.kind != FileChange::Kind::Untracked) {
            changed.append(file);
        } else if (const auto kept = discard(file); !kept) {
            return kept;
        } else if (!kept->isEmpty()) {
            folder = *kept;
        }
    }
    if (changed.isEmpty()) {
        return folder;
    }
    return changeIndex({u"restore"_s, u"--worktree"_s}, changed).transform([&] {
        return folder;
    });
}

QString Repository::missingIgnoreFile() const
{
    const auto file = git::run(m_root, {u"config"_s, u"--type=path"_s, u"--get"_s, u"core.excludesFile"_s}, {}, 1);
    const QString path = file ? QString::fromUtf8(*file).chopped(file->endsWith('\n') ? 1 : 0) : QString();
    return path.isEmpty() || QFileInfo(path).isReadable() ? QString() : path;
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

git::Expected<Refs> Repository::refs() const
{
    Refs refs;
    const auto head = git::run(m_root, {u"rev-parse"_s, u"--verify"_s, u"--quiet"_s, u"HEAD^{commit}"_s}, {}, 1);
    if (!head) {
        return std::unexpected(head.error());
    }
    refs.head = QString::fromLatin1(head->trimmed());
    refs.remotes = remoteNames();

    const auto add = [&](const QStringList &options) -> git::Expected<void> {
        const auto output = git::run(m_root,
                                     QStringList{u"for-each-ref"_s,
                                                 u"--format=%(refname)%00%(objecttype)%00%(objectname)%00%(*objecttype)%00%(*objectname)%00%(HEAD)%00%(symref)%00%(creatordate:unix)%00%(upstream)"_s}
                                         + options);
        if (!output) {
            return std::unexpected(output.error());
        }
        for (const QByteArray &line : output->split('\n')) {
            const QList<QByteArray> fields = line.split('\0');
            // Another name for a branch, such as origin/HEAD, says nothing new.
            if (fields.size() != 9 || !fields[6].isEmpty()) {
                continue;
            }
            // An annotated tag is an object of its own. Few tags are of something else than a commit.
            const bool isTagObject = fields[1] == "tag";
            if (fields[isTagObject ? 3 : 1] != "commit") {
                continue;
            }
            Ref ref;
            ref.id = QString::fromUtf8(fields[0]);
            ref.hash = QString::fromLatin1(fields[isTagObject ? 4 : 2]);
            ref.isCurrent = fields[5] == "*";
            ref.time = fields[7].toLongLong();
            ref.upstream = QString::fromUtf8(fields[8]);
            ref.kind = ref.id.startsWith("refs/heads/"_L1) ? Ref::Kind::Branch : ref.id.startsWith("refs/tags/"_L1) ? Ref::Kind::Tag : Ref::Kind::RemoteBranch;
            ref.name = ref.id.section(u'/', 2);
            if (ref.kind == Ref::Kind::RemoteBranch) {
                // The name of a remote can have a slash, too. Branches stay when it is only taken out of the configuration.
                for (const QString &remote : std::as_const(refs.remotes)) {
                    if (remote.size() > ref.remote.size() && ref.name.startsWith(remote + u'/')) {
                        ref.remote = remote;
                    }
                }
                if (ref.remote.isEmpty() && ref.name.contains(u'/')) {
                    ref.remote = ref.name.section(u'/', 0, 0);
                }
            }
            refs.list.append(ref);
        }
        return {};
    };
    if (const auto done = add({u"refs/heads"_s, u"refs/remotes"_s}); !done) {
        return std::unexpected(done.error());
    }
    if (const auto done = add({u"--sort=-creatordate"_s, u"refs/tags"_s}); !done) {
        return std::unexpected(done.error());
    }

    const auto stashes = git::run(m_root, {u"stash"_s, u"list"_s, u"-z"_s, u"--no-show-signature"_s, u"--encoding=UTF-8"_s, u"--format=%H%x00%gs"_s});
    if (!stashes) {
        return std::unexpected(stashes.error());
    }
    const QList<QByteArray> fields = stashes->split('\0');
    for (qsizetype i = 0; i + 2 <= fields.size(); i += 2) {
        const QString hash = QString::fromLatin1(fields[i]);
        refs.list.append({.kind = Ref::Kind::Stash, .name = QString::fromUtf8(fields[i + 1]), .id = "stash/"_L1 + hash, .hash = hash});
    }
    // The setting of gitg, so that what was chosen there is kept. Without it, gitg takes the branch that new repositories get.
    const auto settings = git::run(m_root, {u"config"_s, u"-z"_s, u"--get-regexp"_s, u"^(gitg\\.mainline|init\\.defaultbranch)$"_s}, {}, 1);
    std::optional<QStringList> chosen;
    QStringList byDefault;
    for (const QByteArray &setting : settings ? settings->split('\0') : QList<QByteArray>()) {
        const QString value = QString::fromUtf8(setting.sliced(setting.indexOf('\n') + 1));
        if (setting.startsWith("gitg.mainline\n")) {
            chosen = value.split(u',', Qt::SkipEmptyParts);
        } else if (setting.startsWith("init.defaultbranch\n")) {
            byDefault = {"refs/heads/"_L1 + value};
        }
    }
    for (const QString &id : chosen.value_or(byDefault)) {
        if (std::ranges::contains(refs.list, id, &Ref::id) && !refs.mainline.contains(id)) {
            refs.mainline.append(id);
        }
    }
    return refs;
}

git::Expected<void> Repository::checkName(const QString &id) const
{
    const QString name = id.section(u'/', 2);
    // A name such as "-f" would be an option.
    if (name.startsWith(u'-') || !git::run(m_root, {u"check-ref-format"_s, id})) {
        return std::unexpected(QString(_("“{name}” cannot be a name. Spaces and some other characters are not allowed.")).replace("{name}"_L1, name));
    }
    return {};
}

git::Expected<void> Repository::createBranch(const QString &name, const QString &start, bool switchTo) const
{
    if (const auto good = checkName("refs/heads/"_L1 + name); !good) {
        return good;
    }
    // In one step, so that no branch is left behind if git cannot switch.
    return withoutOutput(git::run(m_root, switchTo ? QStringList{u"switch"_s, u"--quiet"_s, u"--no-track"_s, u"--create"_s, name, start}
                                                   : QStringList{u"branch"_s, u"--no-track"_s, name, start}));
}

git::Expected<void> Repository::createTag(const QString &name, const QString &start, const QString &message) const
{
    if (const auto good = checkName("refs/tags/"_L1 + name); !good) {
        return good;
    }
    if (message.trimmed().isEmpty()) {
        return withoutOutput(git::run(m_root, {u"tag"_s, name, start}));
    }
    // Lines with # belong to the message.
    return withoutOutput(git::run(m_root, {u"tag"_s, u"--annotate"_s, u"--cleanup=whitespace"_s, u"--file=-"_s, name, start}, message.toUtf8()));
}

git::Expected<void> Repository::renameBranch(const QString &name, const QString &newName) const
{
    if (const auto good = checkName("refs/heads/"_L1 + newName); !good) {
        return good;
    }
    return withoutOutput(git::run(m_root, {u"branch"_s, u"--move"_s, name, newName}));
}

git::Expected<void> Repository::setMainline(const QString &id, bool isMainline) const
{
    const auto refs = this->refs();
    if (!refs) {
        return std::unexpected(refs.error());
    }
    QStringList mainline = refs->mainline;
    mainline.removeAll(id);
    if (isMainline) {
        mainline.append(id);
    }
    return withoutOutput(git::run(m_root, {u"config"_s, u"--local"_s, u"--replace-all"_s, u"gitg.mainline"_s, mainline.join(u',')}));
}

git::Expected<void> Repository::setUpstream(const QString &branch, const QString &upstream) const
{
    if (!upstream.isEmpty()) {
        return withoutOutput(git::run(m_root, {u"branch"_s, u"--quiet"_s, "--set-upstream-to="_L1 + upstream, branch}));
    }
    // Git takes it for an error if there is none.
    const auto known = git::run(m_root, {u"config"_s, u"--get-all"_s, "branch."_L1 + branch + ".merge"_L1}, {}, 1);
    if (!known || known->isEmpty()) {
        return withoutOutput(known);
    }
    return withoutOutput(git::run(m_root, {u"branch"_s, u"--unset-upstream"_s, branch}));
}

git::Expected<void> Repository::switchTo(const QString &id) const
{
    const QString name = id.section(u'/', 2);
    if (id.startsWith("refs/heads/"_L1)) {
        return withoutOutput(git::run(m_root, {u"switch"_s, u"--quiet"_s, u"--no-guess"_s, name}));
    }
    const auto branches = git::run(m_root, {u"for-each-ref"_s, u"--format=%(refname)%00%(upstream)"_s, u"refs/heads"_s});
    if (!branches) {
        return std::unexpected(branches.error());
    }
    for (const QByteArray &line : branches->split('\n')) {
        const QList<QByteArray> fields = line.split('\0');
        if (fields.size() == 2 && QString::fromUtf8(fields[1]) == id) {
            return switchTo(QString::fromUtf8(fields[0]));
        }
    }
    return withoutOutput(git::run(m_root, {u"switch"_s, u"--quiet"_s, u"--track"_s, name}));
}

bool Repository::isMerging() const
{
    return QFile::exists(m_gitFolder + "/MERGE_HEAD"_L1);
}

bool Repository::hasConflicts() const
{
    const auto files = git::run(m_root, {u"ls-files"_s, u"--unmerged"_s, u"-z"_s});
    return files && !files->isEmpty();
}

git::Expected<int> Repository::incomingCommits(const QString &id) const
{
    return git::run(m_root, {u"rev-list"_s, u"--count"_s, "HEAD.."_L1 + id}).transform([](const QByteArray &output) {
        return output.trimmed().toInt();
    });
}

bool Repository::isPicking() const
{
    // A rebase has this file too, but is another thing.
    return QFile::exists(m_gitFolder + "/CHERRY_PICK_HEAD"_L1) && !QFile::exists(m_gitFolder + "/rebase-merge"_L1);
}

git::Expected<bool> Repository::isMergeCommit(const QString &hash) const
{
    return git::run(m_root, {u"rev-parse"_s, u"--verify"_s, u"--quiet"_s, hash + "^2"_L1}, {}, 1).transform([](const QByteArray &parent) {
        return !parent.isEmpty();
    });
}

git::Expected<Repository::Outcome> Repository::pick(const QString &hash) const
{
    if (isMerging() || isPicking() || hasConflicts()) {
        return std::unexpected(_("Finish the merge and resolve all conflicts first"));
    }
    if (const auto isMerge = isMergeCommit(hash); !isMerge) {
        return std::unexpected(isMerge.error());
    } else if (*isMerge) {
        return std::unexpected(_("A merge cannot be cherry-picked. Take its commits one by one."));
    }
    const auto done = git::run(m_root, {u"cherry-pick"_s, hash});
    if (done) {
        return Outcome::Done;
    }
    if (!isPicking()) {
        return std::unexpected(done.error()); // It did not start.
    }
    if (hasConflicts()) {
        return Outcome::Conflicts;
    }
    // git does not start with staged files, so these would be from the commit.
    const auto staged = git::run(m_root, {u"diff"_s, u"--cached"_s, u"--name-only"_s});
    if (staged && staged->isEmpty()) {
        return abortPick().transform([] {
            return Outcome::Nothing;
        });
    }
    return std::unexpected(done.error()); // such as from a hook
}

git::Expected<void> Repository::abortPick() const
{
    return withoutOutput(git::run(m_root, {u"cherry-pick"_s, u"--abort"_s}));
}

git::Expected<QByteArray> Repository::patchOf(const QString &hash) const
{
    if (const auto isMerge = isMergeCommit(hash); !isMerge) {
        return std::unexpected(isMerge.error());
    } else if (*isMerge) {
        return std::unexpected(_("There is no patch of a merge. Take its commits one by one."));
    }
    return git::run(m_root, {u"format-patch"_s, u"--stdout"_s, u"--no-color"_s, u"-1"_s, hash});
}

git::Expected<Repository::Outcome> Repository::merge(const QString &id) const
{
    if (isMerging() || isPicking() || hasConflicts()) {
        return std::unexpected(_("Finish the merge and resolve all conflicts first"));
    }
    // As short as it is clear, because the name goes into the message.
    const auto name = git::run(m_root, {u"for-each-ref"_s, u"--format=%(refname:short)"_s, id});
    if (!name) {
        return std::unexpected(name.error());
    }
    const auto done = git::run(m_root, {u"merge"_s, u"--quiet"_s, u"--no-edit"_s, QString::fromUtf8(name->trimmed())});
    if (done) {
        return Outcome::Done;
    }
    // A hook may also have stopped it.
    if (isMerging() && hasConflicts()) {
        return Outcome::Conflicts;
    }
    return std::unexpected(done.error());
}

git::Expected<void> Repository::abortMerge() const
{
    return withoutOutput(git::run(m_root, {u"merge"_s, u"--abort"_s}));
}

QString Repository::mergeMessage() const
{
    QFile file(m_gitFolder + "/MERGE_MSG"_L1);
    if (!(isMerging() || isPicking()) || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    // The files with conflicts are listed at the end, as comments.
    QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    while (!lines.isEmpty() && (lines.last().isEmpty() || lines.last().startsWith(u'#'))) {
        lines.removeLast();
    }
    return lines.join(u'\n');
}

git::Expected<void> Repository::stash(const QString &message, bool withUntracked) const
{
    QStringList command = stashCommand({u"push"_s, u"--quiet"_s});
    if (withUntracked) {
        command += u"--include-untracked"_s;
    }
    if (!message.trimmed().isEmpty()) {
        command += "--message="_L1 + message.trimmed();
    }
    return withoutOutput(git::run(m_root, command));
}

git::Expected<QString> Repository::stashName(const QString &hash) const
{
    // The numbers change when a stash comes or goes.
    const auto list = git::run(m_root, {u"stash"_s, u"list"_s, u"--no-show-signature"_s, u"--format=%H"_s});
    if (!list) {
        return std::unexpected(list.error());
    }
    const qsizetype number = list->split('\n').indexOf(hash.toLatin1());
    if (hash.isEmpty() || number < 0) {
        return std::unexpected(_("This stash does not exist any more"));
    }
    return u"stash@{%1}"_s.arg(number);
}

git::Expected<Repository::Outcome> Repository::applyStash(const QString &hash, bool drop) const
{
    const auto name = stashName(hash);
    if (!name) {
        return std::unexpected(name.error());
    }
    if (hasConflicts()) {
        return std::unexpected(_("Finish the merge and resolve all conflicts first"));
    }
    const QStringList command = stashCommand({drop ? u"pop"_s : u"apply"_s, u"--quiet"_s});
    // What was staged is staged again, if that is possible.
    const auto done = git::run(m_root, command + QStringList{u"--index"_s, *name});
    if (done) {
        return Outcome::Done;
    }
    if (hasConflicts()) {
        return Outcome::Conflicts;
    }
    const auto withoutIndex = git::run(m_root, command + QStringList{*name});
    if (withoutIndex) {
        return Outcome::Done;
    }
    if (hasConflicts()) {
        return Outcome::Conflicts;
    }
    return std::unexpected(done.error().contains("--index"_L1) ? withoutIndex.error() : done.error());
}

git::Expected<void> Repository::dropStash(const QString &hash) const
{
    const auto name = stashName(hash);
    return name ? withoutOutput(git::run(m_root, stashCommand({u"drop"_s, u"--quiet"_s, *name}))) : std::unexpected(name.error());
}

QStringList Repository::remoteNames() const
{
    const auto names = git::run(m_root, {u"remote"_s});
    return names ? QString::fromUtf8(*names).split(u'\n', Qt::SkipEmptyParts) : QStringList();
}

QList<Remote> Repository::remotes() const
{
    QList<Remote> remotes;
    for (const QString &name : remoteNames()) {
        remotes.append({name, {}});
    }
    if (remotes.isEmpty()) {
        return remotes;
    }
    // Not from "git remote", which already replaces what `url.….insteadOf` says.
    const auto settings = git::run(m_root, {u"config"_s, u"-z"_s, u"--get-regexp"_s, u"^remote\\..*\\.url$"_s}, {}, 1);
    for (const QByteArray &setting : settings ? settings->split('\0') : QList<QByteArray>()) {
        const qsizetype end = setting.indexOf('\n');
        const QString key = QString::fromUtf8(setting.first(std::max<qsizetype>(end, 0)));
        const auto remote = std::ranges::find_if(remotes, [&](const Remote &remote) {
            return key == "remote."_L1 + remote.name + ".url"_L1;
        });
        // If there are several, the first one is that to fetch from.
        if (remote != remotes.end() && remote->url.isEmpty()) {
            remote->url = QString::fromUtf8(setting.sliced(end + 1));
        }
    }
    return remotes;
}

git::Expected<void> Repository::setRemoteUrl(const QString &name, const QString &url) const
{
    if (url.trimmed().isEmpty()) {
        return std::unexpected(_("The address is missing"));
    }
    return withoutOutput(git::run(m_root, {u"remote"_s, u"set-url"_s, u"--"_s, name, url.trimmed()}));
}

git::Expected<void> Repository::removeRemote(const QString &name) const
{
    return withoutOutput(git::run(m_root, {u"remote"_s, u"remove"_s, u"--"_s, name}));
}

git::Expected<Repository::Upstream> Repository::upstream() const
{
    const auto head = git::run(m_root, {u"symbolic-ref"_s, u"--quiet"_s, u"HEAD"_s}, {}, 1);
    if (!head) {
        return std::unexpected(head.error());
    }
    if (!head->isEmpty()) {
        const auto names = git::run(m_root, {u"for-each-ref"_s, u"--format=%(upstream:remotename)%00%(upstream)"_s, QString::fromUtf8(head->trimmed())});
        const QList<QByteArray> fields = names ? names->trimmed().split('\0') : QList<QByteArray>();
        if (fields.size() == 2 && !fields[0].isEmpty() && !fields[1].isEmpty()) {
            return Upstream{QString::fromUtf8(fields[0]), QString::fromUtf8(fields[1])};
        }
    }
    return std::unexpected(_("This branch does not follow a remote branch"));
}

git::Expected<void> Repository::addRemote(const QString &name, const QString &url) const
{
    if (const auto good = checkName("refs/remotes/"_L1 + name); !good) {
        return good;
    }
    if (url.trimmed().isEmpty()) {
        return std::unexpected(_("The address is missing"));
    }
    return withoutOutput(git::run(m_root, {u"remote"_s, u"add"_s, u"--"_s, name, url.trimmed()}));
}

git::Expected<Repository::PushTarget> Repository::pushTarget(const QString &id) const
{
    PushTarget target{.ref = id, .isNew = true};
    QString known; // what was fetched of the target
    if (id.startsWith("refs/heads/"_L1)) {
        const auto names = git::run(m_root, {u"for-each-ref"_s, u"--format=%(upstream:remotename)%00%(upstream:remoteref)%00%(upstream)"_s, id});
        if (!names) {
            return std::unexpected(names.error());
        }
        const QList<QByteArray> fields = names->trimmed().split('\0');
        // A branch can also follow a local one; the remote is a dot then.
        if (fields.size() == 3 && !fields[0].isEmpty() && fields[0] != "." && !fields[1].isEmpty()) {
            target.remote = QString::fromUtf8(fields[0]);
            target.ref = QString::fromUtf8(fields[1]);
            known = QString::fromUtf8(fields[2]);
            target.isNew = false;
        }
    }
    if (target.remote.isEmpty()) {
        const QStringList names = remoteNames();
        if (names.isEmpty()) {
            return std::unexpected(_("There is no remote repository yet. Add one first."));
        }
        const auto wanted = git::run(m_root, {u"config"_s, u"--get"_s, u"remote.pushDefault"_s}, {}, 1);
        const QString byDefault = wanted ? QString::fromUtf8(wanted->trimmed()) : QString();
        target.remote = names.contains(byDefault) ? byDefault : names.contains("origin"_L1) ? u"origin"_s : names.first();
    }
    const auto count = git::run(m_root, {u"rev-list"_s, u"--count"_s, id, u"--not"_s, "--remotes="_L1 + target.remote});
    if (!count) {
        return std::unexpected(count.error());
    }
    target.commits = count->trimmed().toInt();
    if (!target.isNew) {
        // Another branch there may have the commits already.
        const auto missing = git::run(m_root, {u"rev-list"_s, u"--count"_s, id, u"--not"_s, known, u"--"_s});
        if (missing) {
            target.commits = missing->trimmed().toInt();
        } else {
            target.isNew = true; // It was deleted there.
        }
    }
    return target;
}

git::Expected<void> Repository::fetch(const QString &remote, git::Task &task) const
{
    return withoutOutput(git::run(m_root, {u"fetch"_s, u"--progress"_s, remote.isEmpty() ? u"--all"_s : remote}, task));
}

/// What `git push --porcelain` says about the one branch or tag
static git::Expected<void> pushed(const QByteArray &output, const git::Task &task)
{
    // "!\tfrom:to\t[rejected] (fetch first)"
    for (const QByteArray &line : output.split('\n')) {
        if (line.startsWith("!\t")) {
            if (line.endsWith("(fetch first)") || line.endsWith("(non-fast-forward)")) {
                return std::unexpected(_("The remote branch has commits that you do not have. Pull first, then push again."));
            }
            return std::unexpected(task.messages.isEmpty() ? QString::fromUtf8(line.sliced(2)) : task.messages);
        }
    }
    // Without a line for the branch, it did not come that far.
    if (!output.contains("\nDone") && !output.startsWith("Done")) {
        return std::unexpected(task.messages.isEmpty() ? _("Git failed without a message") : task.messages);
    }
    return {};
}

git::Expected<void> Repository::deleteRemoteBranch(const Ref &ref, git::Task &task) const
{
    const QString id = "refs/heads/"_L1 + ref.name.sliced(ref.remote.size() + 1);
    // Only if it is still at the commit that the user knows
    const auto output = git::run(m_root, {u"push"_s, u"--progress"_s, u"--porcelain"_s, "--force-with-lease="_L1 + id + u':' + ref.hash, ref.remote, u':' + id}, task, 1);
    if (!output) {
        return std::unexpected(output.error());
    }
    if (output->contains("(stale info)")) {
        const auto there = git::run(m_root, {u"ls-remote"_s, u"--heads"_s, ref.remote, id}, task);
        if (!there) {
            return std::unexpected(there.error());
        }
        if (!there->isEmpty()) {
            return std::unexpected(_("The remote branch has commits that you do not have. Fetch first, then look at them."));
        }
        // Somebody else has deleted it already, so only what is known of it here is left.
        return withoutOutput(git::run(m_root, {u"branch"_s, u"--quiet"_s, u"--delete"_s, u"--remotes"_s, ref.name}));
    }
    return pushed(*output, task);
}

git::Expected<void> Repository::push(const QString &id, const PushTarget &target, git::Task &task) const
{
    QStringList command{u"push"_s, u"--progress"_s, u"--porcelain"_s};
    if (target.isNew && id.startsWith("refs/heads/"_L1)) {
        command += u"--set-upstream"_s;
    }
    const auto output = git::run(m_root, command + QStringList{target.remote, id + u':' + target.ref}, task, 1);
    if (!output) {
        return std::unexpected(output.error());
    }
    return pushed(*output, task);
}

git::Expected<Author> Repository::author(const QString &folder, bool onlyThere)
{
    Author author;
    for (const auto &[key, value] : {std::pair(u"user.name"_s, &author.name), std::pair(u"user.email"_s, &author.email)}) {
        const auto setting = git::run(folder, {u"config"_s, onlyThere ? u"--local"_s : u"--global"_s, u"--includes"_s, u"-z"_s, u"--get"_s, key}, {}, 1);
        if (!setting) {
            return std::unexpected(setting.error());
        }
        *value = QString::fromUtf8(setting->chopped(setting->endsWith('\0') ? 1 : 0));
    }
    return author;
}

git::Expected<void> Repository::setAuthor(const QString &folder, bool onlyThere, const Author &author)
{
    const QString scope = onlyThere ? u"--local"_s : u"--global"_s;
    for (const auto &[key, value] : {std::pair(u"user.name"_s, author.name.trimmed()), std::pair(u"user.email"_s, author.email.trimmed())}) {
        if (!value.isEmpty()) {
            if (const auto done = git::run(folder, {u"config"_s, scope, u"--replace-all"_s, u"--"_s, key, value}); !done) {
                return std::unexpected(done.error());
            }
            continue;
        }
        // Git complains if there is nothing to take away.
        const auto old = git::run(folder, {u"config"_s, scope, u"--get-all"_s, key}, {}, 1);
        if (!old) {
            return std::unexpected(old.error());
        }
        if (!old->isEmpty()) {
            if (const auto done = git::run(folder, {u"config"_s, scope, u"--unset-all"_s, key}); !done) {
                return std::unexpected(done.error());
            }
        }
    }
    return {};
}

git::Expected<QString> Repository::clone(const QString &url, const QString &parent, git::Task &task)
{
    // As git names it: "https://host/some/name.git/" and "host:name"
    QString name = url.trimmed();
    while (name.endsWith(u'/')) {
        name.chop(1);
    }
    if (name.endsWith(".git"_L1)) {
        name.chop(4);
    }
    name = name.sliced(std::max(name.lastIndexOf(u'/'), name.lastIndexOf(u':')) + 1);
    if (name.isEmpty() || name.startsWith(u'.')) {
        return std::unexpected(_("The address has no name of a repository at its end"));
    }
    const QString folder = QDir(parent).filePath(name);
    return git::run(parent, {u"clone"_s, u"--progress"_s, u"--"_s, url.trimmed(), folder}, task).transform([&](const QByteArray &) {
        return folder;
    });
}

git::Expected<int> Repository::commitsOnlyIn(const QString &id) const
{
    return git::run(m_root, {u"rev-list"_s, u"--count"_s, id + "^{commit}"_L1, u"--not"_s, "--exclude="_L1 + id, u"--all"_s})
        .transform([](const QByteArray &output) {
            return output.trimmed().toInt();
        });
}

git::Expected<void> Repository::deleteRef(const QString &id) const
{
    const QString name = id.section(u'/', 2);
    if (id.startsWith("refs/tags/"_L1)) {
        return withoutOutput(git::run(m_root, {u"tag"_s, u"--delete"_s, name}));
    }
    return withoutOutput(git::run(m_root, {u"branch"_s, u"--delete"_s, u"--force"_s, name}));
}

git::Expected<QList<Commit>> Repository::log(const HistoryQuery &query, int skip, int count) const
{
    // Without a commit to start from, git would take HEAD.
    if (query.tips.isEmpty()) {
        return QList<Commit>();
    }
    const QStringList common{u"log"_s, u"-z"_s, u"--no-show-signature"_s, u"--no-color"_s, u"--encoding=UTF-8"_s, QString::fromLatin1(LogFormat)};
    QStringList command = common + QStringList{query.topological ? u"--topo-order"_s : u"--date-order"_s, u"--stdin"_s};
    const bool hasDates = query.since.isValid() || query.until.isValid();
    if (hasDates) {
        command += u"--format=%H %at"_s;
    } else {
        command += {u"--skip=%1"_s.arg(skip), u"--max-count=%1"_s.arg(count)};
    }
    if (query.firstParentOnly) {
        command += u"--first-parent"_s;
    }
    if (!query.text.isEmpty()) {
        switch (query.field) {
        case HistoryQuery::Field::Message: {
            static const QRegularExpression hash(u"^[0-9a-fA-F]{4,64}$"_s);
            // Who asks for a certain commit gets it, whatever its date.
            if (hash.match(query.text).hasMatch()) {
                const auto found = git::run(m_root, common + QStringList{u"--no-walk"_s, query.text + "^{commit}"_L1, u"--"_s});
                if (found) {
                    return skip > 0 ? QList<Commit>() : parseLog(*found);
                }
            }
            command += {u"--fixed-strings"_s, u"--regexp-ignore-case"_s, "--grep="_L1 + query.text};
            break;
        }
        case HistoryQuery::Field::Author:
            command += {u"--fixed-strings"_s, u"--regexp-ignore-case"_s, "--author="_L1 + query.text};
            break;
        case HistoryQuery::Field::Path:
            command += {u"--"_s, query.text};
            break;
        }
    }
    QStringList places = query.tips;
    for (const QString &hash : query.excluded) {
        places.append(u'^' + hash);
    }
    const auto found = git::run(m_root, command, places.join(u'\n').toLatin1() + '\n');
    if (!hasDates || !found) {
        return found.transform(parseLog);
    }
    // git only knows limits for the time of the last change to a commit, such as a rebase. The
    // list shows when it was written.
    QByteArray wanted;
    int place = 0;
    for (const QByteArray &line : found->split('\0')) {
        const qsizetype space = line.indexOf(' ');
        if (space < 0) {
            continue;
        }
        const QDate day = QDateTime::fromSecsSinceEpoch(line.sliced(space + 1).toLongLong()).date();
        if ((query.since.isValid() && day < query.since) || (query.until.isValid() && day > query.until)) {
            continue;
        }
        if (place >= skip && place < skip + count) {
            wanted += line.first(space);
            wanted += '\n';
        }
        ++place;
    }
    if (wanted.isEmpty()) {
        return QList<Commit>();
    }
    return git::run(m_root, common + QStringList{u"--no-walk=unsorted"_s, u"--stdin"_s}, wanted).transform(parseLog);
}

git::Expected<CommitDetails> Repository::details(const Commit &commit) const
{
    const auto text = git::run(m_root, {u"log"_s, u"--no-walk"_s, u"--no-show-signature"_s, u"--encoding=UTF-8"_s,
                                        u"--format=%cn%x00%ce%x00%ct%x00%B"_s, commit.hash, u"--"_s});
    if (!text) {
        return std::unexpected(text.error());
    }
    const auto names = git::run(m_root, compare(commit) + QStringList{u"-z"_s, u"--name-status"_s});
    if (!names) {
        return std::unexpected(names.error());
    }
    const auto counts = git::run(m_root, compare(commit) + QStringList{u"-z"_s, u"--numstat"_s});
    if (!counts) {
        return std::unexpected(counts.error());
    }
    const QList<QByteArray> parts = text->split('\0');
    CommitDetails details{
        .committer = QString::fromUtf8(parts.value(0)),
        .committerEmail = QString::fromUtf8(parts.value(1)),
        .commitTime = QDateTime::fromSecsSinceEpoch(parts.value(2).toLongLong()),
        .message = QString::fromUtf8(parts.value(3)).trimmed(),
        .files = {},
    };
    // Both list the same files in the same order. A renamed file has its two names in fields
    // of their own.
    const QList<QByteArray> fields = names->split('\0');
    const QList<QByteArray> numbers = counts->split('\0');
    qsizetype number = 0;
    for (qsizetype i = 0; i + 1 < fields.size() && !fields[i].isEmpty();) {
        CommitFile file;
        file.change.kind = kindOf(fields[i++].front());
        const bool hasTwoNames = file.change.kind == FileChange::Kind::Renamed || file.change.kind == FileChange::Kind::Copied;
        if (hasTwoNames) {
            file.change.oldPath = QString::fromUtf8(fields[i++]);
        }
        file.change.path = QString::fromUtf8(fields.value(i++));
        const QList<QByteArray> columns = numbers.value(number).split('\t');
        number += hasTwoNames ? 3 : 1;
        file.isBinary = columns.first() == "-";
        file.added = columns.first().toInt();
        file.removed = columns.value(1).toInt();
        details.files.append(file);
    }
    return details;
}

git::Expected<QByteArray> Repository::diff(const Commit &commit, const FileChange &file, const DiffOptions &options) const
{
    QStringList command = compare(commit) + QStringList{u"-p"_s} + diffOptions(options) + QStringList{u"--"_s, file.path};
    if (!file.oldPath.isEmpty()) {
        command += file.oldPath;
    }
    return notTooLarge(git::run(m_root, command));
}

std::optional<QByteArray> Repository::blob(const QString &name) const
{
    const auto size = git::run(m_root, {u"cat-file"_s, u"-s"_s, name});
    if (!size || size->trimmed().toLongLong() > MaxBlob) {
        return std::nullopt;
    }
    const auto content = git::run(m_root, {u"cat-file"_s, u"blob"_s, name});
    return content ? std::optional(*content) : std::nullopt;
}

Versions Repository::versions(const FileChange &file) const
{
    const QString oldPath = file.oldPath.isEmpty() ? file.path : file.oldPath;
    if (file.kind == FileChange::Kind::Conflicted) {
        return {blob(":2:"_L1 + file.path), blob(":3:"_L1 + file.path)};
    }
    if (file.staged) {
        return {blob("HEAD:"_L1 + oldPath), blob(":0:"_L1 + file.path)};
    }
    Versions versions{blob(":0:"_L1 + oldPath), {}};
    const QFileInfo info(QDir(m_root).filePath(file.path));
    QFile now(info.filePath());
    // A link could lead anywhere, and git only knows its text.
    if (info.isFile() && !info.isSymLink() && info.size() <= MaxBlob && now.open(QIODevice::ReadOnly)) {
        versions.after = now.readAll();
    }
    return versions;
}

Versions Repository::versions(const Commit &commit, const FileChange &file) const
{
    Versions versions{{}, blob(commit.hash + u':' + file.path)};
    if (!commit.parents.isEmpty()) {
        versions.before = blob(commit.parents.first() + u':' + (file.oldPath.isEmpty() ? file.path : file.oldPath));
    }
    return versions;
}

git::Expected<QList<Submodule>> Repository::submodules() const
{
    // " <hash> <path> (<name>)"; the first letter is the state. Only a submodule that is there and
    // has no conflict has a name.
    const auto output = git::run(m_root, {u"submodule"_s, u"status"_s});
    if (!output) {
        return std::unexpected(output.error());
    }
    static const QRegularExpression pattern(u"^(?|([-U])[0-9a-f]+ (.*)|([+ ])[0-9a-f]+ (.*?)(?: \\([^()]*\\))?)$"_s);
    QList<Submodule> list;
    for (const QString &line : QString::fromUtf8(*output).split(u'\n')) {
        if (const auto match = pattern.match(line); match.hasMatch()) {
            using State = Submodule::State;
            const QChar letter = match.capturedView(1).front();
            list.append({match.captured(2), letter == u'-' ? State::NotFetched : letter == u'+' ? State::OtherCommit : letter == u'U' ? State::Conflicted : State::Current});
        }
    }
    return list;
}

git::Expected<void> Repository::stageCommit(const QString &path, const QString &hash) const
{
    return withoutOutput(git::run(m_root, {u"update-index"_s, u"--add"_s, u"--cacheinfo"_s, "160000,"_L1 + hash + u',' + path}));
}

git::Expected<HistoryQuery> Repository::newCommits(const QString &from, const QString &to) const
{
    HistoryQuery query;
    query.tips.append(to);
    if (to.isEmpty()) {
        const auto head = git::run(m_root, {u"rev-parse"_s, u"--verify"_s, u"HEAD^{commit}"_s});
        if (!head) {
            return std::unexpected(head.error());
        }
        query.tips = {QString::fromLatin1(head->trimmed())};
    }
    if (!from.isEmpty()) {
        // An error means that the old commit is not there, because it was never fetched.
        const auto found = git::run(m_root, {u"rev-list"_s, u"--max-count=1"_s, from + ".."_L1 + query.tips.first()});
        if (found && !found->trimmed().isEmpty()) {
            query.excluded = {from};
        }
    }
    return query;
}

git::Expected<void> Repository::updateSubmodules(git::Task &task) const
{
    return withoutOutput(git::run(m_root, {u"submodule"_s, u"update"_s, u"--init"_s, u"--recursive"_s, u"--checkout"_s, u"--progress"_s}, task));
}

static QList<TreeEntry> parseTree(const QByteArray &output)
{
    QList<TreeEntry> entries;
    for (const QByteArray &line : output.split('\0')) {
        // "100644 blob <hash>\t<name>"
        const qsizetype tab = line.indexOf('\t');
        if (tab < 0) {
            continue;
        }
        const QList<QByteArray> fields = line.first(tab).split(' ');
        const QByteArray &mode = fields.first();
        using Kind = TreeEntry::Kind;
        const Kind kind = mode == "040000" ? Kind::Folder : mode == "120000" ? Kind::Link : mode == "160000" ? Kind::Submodule : Kind::File;
        entries.append({kind, QString::fromUtf8(line.sliced(tab + 1)), QString::fromLatin1(fields.last())});
    }
    return entries;
}

git::Expected<QList<TreeEntry>> Repository::tree(const QString &hash) const
{
    const auto output = git::run(m_root, {u"ls-tree"_s, u"-z"_s, u"--full-tree"_s, hash});
    if (!output) {
        return std::unexpected(output.error());
    }
    QList<TreeEntry> entries = parseTree(*output);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::stable_sort(entries, [&](const TreeEntry &a, const TreeEntry &b) {
        const bool aIsFolder = a.kind == TreeEntry::Kind::Folder;
        const bool bIsFolder = b.kind == TreeEntry::Kind::Folder;
        return aIsFolder != bIsFolder ? aIsFolder : collator.compare(a.name, b.name) < 0;
    });
    return entries;
}

std::optional<TreeEntry> Repository::entry(const QString &commit, const QString &path) const
{
    const auto output = git::run(m_root, {u"ls-tree"_s, u"-z"_s, u"--full-tree"_s, commit, u"--"_s, path});
    const auto entries = output ? parseTree(*output) : QList<TreeEntry>();
    return entries.isEmpty() ? std::nullopt : std::optional(entries.first());
}

QStringList Repository::filePaths(const QString &commit) const
{
    QStringList paths;
    const auto output = git::run(m_root, {u"ls-tree"_s, u"-r"_s, u"-z"_s, u"--full-tree"_s, commit});
    for (const TreeEntry &entry : output ? parseTree(*output) : QList<TreeEntry>()) {
        if (entry.kind != TreeEntry::Kind::Submodule) {
            paths.append(entry.name);
        }
    }
    return paths;
}

std::optional<Commit> Repository::lastChange(const QString &commit, const QString &path) const
{
    // Not with log(), whose order needs the whole history first
    const auto output = git::run(m_root, {u"log"_s, u"-z"_s, u"--max-count=1"_s, u"--no-show-signature"_s, u"--no-color"_s, u"--encoding=UTF-8"_s, QString::fromLatin1(LogFormat), commit, u"--"_s, path});
    const auto commits = output ? parseLog(*output) : QList<Commit>();
    return commits.isEmpty() ? std::nullopt : std::optional(commits.first());
}

git::Expected<QList<BlameBlock>> Repository::blame(const QString &commit, const QString &path, git::Task &task) const
{
    // Without textconv, which is a program and could show other lines than those of the file
    const auto output = git::run(m_root, {u"-c"_s, u"core.quotePath=false"_s, u"blame"_s, u"--porcelain"_s, u"--no-textconv"_s, commit, u"--"_s, path}, task);
    return output.transform([&](const QByteArray &text) {
        QList<BlameBlock> blocks = parseBlame(text);
        for (BlameBlock &block : blocks) {
            // Git puts quotes around a very odd name; it is nearly always the same one.
            if (block.previousPath.startsWith(u'"')) {
                block.previousPath = path;
            }
        }
        return blocks;
    });
}

git::Expected<QByteArray> Repository::content(const TreeEntry &file) const
{
    // Asked before, because it may not even fit into the memory
    const auto size = git::run(m_root, {u"cat-file"_s, u"-s"_s, file.hash});
    if (!size) {
        return size;
    }
    if (size->trimmed().toLongLong() > MaxDiff) {
        return std::unexpected(_("This file is too large to show"));
    }
    return git::run(m_root, {u"cat-file"_s, u"blob"_s, file.hash});
}

} // namespace civi
