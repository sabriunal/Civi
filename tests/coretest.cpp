// Tests everything that needs no interface, with real repositories.

#include "testrepository.h"

#include "core/diff.h"
#include "core/languages.h"
#include "core/repository.h"
#include "core/sandbox.h"

#include <QElapsedTimer>
#include <QScopeGuard>
#include <QThread>
#include <QProcess>
#include <QTest>

#include <thread>

using namespace civi;
using namespace Qt::StringLiterals;
using Kind = FileChange::Kind;

namespace {

Repository openAt(const QString &path)
{
    const auto repository = Repository::open(path);
    if (!repository) {
        qFatal("%s", qPrintable(repository.error()));
    }
    return *repository;
}

QString textOf(const git::Expected<QByteArray> &diff)
{
    return diff ? diff::withoutHeader(QString::fromUtf8(*diff)) : "ERROR "_L1 + diff.error();
}

QByteArray patchOf(const QByteArray &diff, const QByteArray &firstLine, const QByteArray &lastLine, bool reverse)
{
    const QList<QByteArray> lines = diff.sliced(diff.indexOf("\n@@") + 1).split('\n');
    const auto patch = diff::patchOf(diff, {lines.indexOf(firstLine), lines.indexOf(lastLine)}, reverse);
    return patch ? patch->data : QByteArray();
}

QByteArray numbers(int from, int to)
{
    QByteArray text;
    for (int i = from; i <= to; ++i) {
        text += QByteArray::number(i) + '\n';
    }
    return text;
}

} // namespace

class CoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void noRepository()
    {
        const QTemporaryDir folder;
        QVERIFY(!Repository::open(folder.path()));
        QVERIFY(!Repository::open(folder.filePath(u"missing"_s)));
    }

    void opensFromSubfolder()
    {
        const TestRepository test;
        test.write(u"a/b/c.txt"_s, "x");
        QCOMPARE(openAt(test.path() + "/a/b"_L1).root(), test.path());
    }

    void beforeTheFirstCommit()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "one\n");
        Status status = repository.status().value();
        QCOMPARE(status.branch, u"main"_s);
        QVERIFY(!status.hasCommits);
        const FileChange untracked{u"a.txt"_s, {}, Kind::Untracked, false};
        const FileChange added{u"a.txt"_s, {}, Kind::Added, true};
        QCOMPARE(status.files, QList{untracked});
        QCOMPARE(textOf(repository.diff(untracked)), u"@@ -0,0 +1 @@\n+one\n"_s);

        QVERIFY(repository.stage({untracked}));
        QCOMPARE(repository.status()->files, QList{added});
        QCOMPARE(textOf(repository.diff(added)), u"@@ -0,0 +1 @@\n+one\n"_s);
        QVERIFY(repository.unstage({added}));
        QCOMPARE(repository.status()->files, QList{untracked});
        QVERIFY(!repository.lastMessage());
    }

    void stagedAndChangedAgain()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, "two\n");
        test.git({u"add"_s, u"a.txt"_s});
        test.write(u"a.txt"_s, "three\n");
        const FileChange staged{u"a.txt"_s, {}, Kind::Modified, true};
        const FileChange unstaged{u"a.txt"_s, {}, Kind::Modified, false};
        QCOMPARE(repository.status()->files, (QList{staged, unstaged}));
        QVERIFY(textOf(repository.diff(staged)).endsWith("-one\n+two\n"_L1));
        QVERIFY(textOf(repository.diff(unstaged)).endsWith("-two\n+three\n"_L1));
    }

    void renamedAndDeleted()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"old name.txt"_s, "1\n2\n3\n4\n5\n6\n");
        test.write(u"gone.txt"_s, "x\n");
        test.commitAll(u"First"_s);
        test.remove(u"old name.txt"_s);
        test.remove(u"gone.txt"_s);
        test.write(u"new/çivi name.txt"_s, "1\n2\n3\n4\n5\n7\n");

        QVERIFY(repository.stage(repository.status()->files));
        const QList<FileChange> files = repository.status()->files;
        const FileChange renamed{u"new/çivi name.txt"_s, u"old name.txt"_s, Kind::Renamed, true};
        QCOMPARE(files, (QList{FileChange{u"gone.txt"_s, {}, Kind::Deleted, true}, renamed}));
        QVERIFY(textOf(repository.diff(renamed)).endsWith("-6\n+7\n"_L1));

        // Both ends of the renaming are unstaged.
        QVERIFY(repository.unstage({renamed}));
        QCOMPARE(repository.status()->files.size(), 3);
    }

    void namesAreNotPatterns()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        for (const QString &name : {u"*.txt"_s, u"a.txt"_s, u"-b"_s, u"[a].txt"_s}) {
            test.write(name, "x\n");
        }
        QVERIFY(repository.stage({{u"*.txt"_s, {}, Kind::Untracked, false}, {u"[a].txt"_s, {}, Kind::Untracked, false}}));
        QCOMPARE(repository.status()->files.first(2),
                 (QList{FileChange{u"*.txt"_s, {}, Kind::Added, true}, FileChange{u"[a].txt"_s, {}, Kind::Added, true}}));
        QVERIFY(!repository.status()->files[2].staged);
        QVERIFY(repository.diff({u"-b"_s, {}, Kind::Untracked, false}));
    }

    void nothingToChange()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "x\n");
        QVERIFY(repository.stage({})); // must not stage everything
        QVERIFY(!repository.status()->files.first().staged);
    }

    void committing()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        const auto nothing = repository.commit(u"Nothing"_s, {});
        QVERIFY(!nothing && !nothing.error().isEmpty());
        test.write(u"a.txt"_s, "x\n");
        QVERIFY(repository.stage(repository.status()->files));
        const QString message = u"Çivi\n\n#1 is fixed\n-m is no option"_s;
        QVERIFY(repository.commit(message, {}));
        QCOMPARE(repository.lastMessage().value(), message);
        QVERIFY(repository.status()->hasCommits);
        QVERIFY(repository.commit(u"Better"_s, {.amend = true}));
        QCOMPARE(repository.lastMessage().value(), u"Better"_s);
        QCOMPARE(test.git({u"rev-list"_s, u"--count"_s, u"HEAD"_s}).trimmed(), u"1"_s);
    }

    void conflicts()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        test.git({u"checkout"_s, u"--quiet"_s, u"-b"_s, u"other"_s});
        test.write(u"a.txt"_s, "two\n");
        test.commitAll(u"Second"_s);
        test.git({u"checkout"_s, u"--quiet"_s, u"main"_s});
        test.write(u"a.txt"_s, "three\n");
        test.commitAll(u"Third"_s);
        QVERIFY(!git::run(test.path(), {u"merge"_s, u"other"_s}));
        const FileChange conflict{u"a.txt"_s, {}, Kind::Conflicted, false};
        QCOMPARE(repository.status()->files, QList{conflict});
        const QString text = textOf(repository.diff(conflict));
        QVERIFY(text.startsWith("@@@ "_L1));
        QCOMPARE(diff::codeIn(text, 0, text.size()), u"<<<<<<< HEAD\nthree\n=======\ntwo\n>>>>>>> other\n"_s);
    }

    void stagingLines()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        const QString name = u"çivi \"a\" b.txt"_s; // git writes this name in quotes
        test.write(name, numbers(1, 30));
        test.commitAll(u"First"_s);
        // The same text at several places: a wrong number would change the wrong one.
        const QByteArray content = "new a\nnew b\n" + numbers(1, 14) + "x\ny\n" + numbers(17, 28) + "30\nend\n";
        test.write(name, content);
        const FileChange unstaged{name, {}, Kind::Modified, false};
        const FileChange staged{name, {}, Kind::Modified, true};

        const QByteArray diff = repository.diff(unstaged).value();
        QVERIFY(repository.stagePatch(patchOf(diff, "+new b", "+new b", false)));
        QCOMPARE(test.git({u"show"_s, ":"_L1 + name}).toUtf8(), "new b\n" + numbers(1, 30));
        // -16 and +x without -15 and +y
        QVERIFY(repository.stagePatch(patchOf(repository.diff(unstaged).value(), "-16", "+x", false)));
        QCOMPARE(test.git({u"show"_s, ":"_L1 + name}).toUtf8(), "new b\n" + numbers(1, 15) + "x\n" + numbers(17, 30));
        QVERIFY(repository.stagePatch(patchOf(repository.diff(unstaged).value(), "+end", "+end", false)));

        // Take one of them back.
        QVERIFY(repository.unstagePatch(patchOf(repository.diff(staged).value(), "+x", "+x", true)));
        QCOMPARE(test.git({u"show"_s, ":"_L1 + name}).toUtf8(), "new b\n" + numbers(1, 15) + numbers(17, 30) + "end\n");
        QVERIFY(repository.unstagePatch(patchOf(repository.diff(staged).value(), "-16", "-16", true)));
        QCOMPARE(test.git({u"show"_s, ":"_L1 + name}).toUtf8(), "new b\n" + numbers(1, 30) + "end\n");
        // The file itself was never touched.
        QCOMPARE(test.read(name), content);
        QVERIFY(repository.discardPatch(patchOf(repository.diff(unstaged).value(), "+new a", "+new a", true)));
        QCOMPARE(test.read(name), content.sliced(6));
    }

    void linesOfNewAndDeletedFiles()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"old.txt"_s, "a\nb\nc\n");
        test.commitAll(u"First"_s);
        test.write(u"new.txt"_s, "a\nb\nc\n");
        const FileChange untracked{u"new.txt"_s, {}, Kind::Untracked, false};
        QVERIFY(repository.stagePatch(patchOf(repository.diff(untracked).value(), "+a", "+b", false)));
        QCOMPARE(test.git({u"show"_s, u":new.txt"_s}), u"a\nb\n"_s);
        const FileChange added{u"new.txt"_s, {}, Kind::Added, true};
        QVERIFY(repository.unstagePatch(patchOf(repository.diff(added).value(), "+a", "+a", true)));
        QCOMPARE(test.git({u"show"_s, u":new.txt"_s}), u"b\n"_s);
        QVERIFY(repository.unstagePatch(patchOf(repository.diff(added).value(), "+b", "+b", true)));
        QCOMPARE(repository.status()->files, QList{untracked});

        test.remove(u"old.txt"_s);
        const FileChange deleted{u"old.txt"_s, {}, Kind::Deleted, false};
        QVERIFY(repository.stagePatch(patchOf(repository.diff(deleted).value(), "-b", "-b", false)));
        QCOMPARE(test.git({u"show"_s, u":old.txt"_s}), u"a\nc\n"_s);
        QVERIFY(repository.stage({deleted}));
        const FileChange gone{u"old.txt"_s, {}, Kind::Deleted, true};
        QVERIFY(repository.unstagePatch(patchOf(repository.diff(gone).value(), "-b", "-b", true)));
        QCOMPARE(test.git({u"show"_s, u":old.txt"_s}), u"b\n"_s);
    }

    void linesInOtherEncodings()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "\xfe\r\n");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, "\xfe\r\n\xfd\r\n\xf0\r\n");
        const QByteArray diff = repository.diff({u"a.txt"_s, {}, Kind::Modified, false}).value();
        QVERIFY(repository.stagePatch(patchOf(diff, "+\xfd\r", "+\xfd\r", false)));
        QCOMPARE(git::run(test.path(), {u"show"_s, u":a.txt"_s}).value(), QByteArray("\xfe\r\n\xfd\r\n"));
    }

    void linesWithoutLineBreak()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "a");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, "a\nb");
        const QByteArray diff = repository.diff({u"a.txt"_s, {}, Kind::Modified, false}).value();
        // This would give "ab".
        QVERIFY(patchOf(diff, "+b", "+b", false).isEmpty());
        QVERIFY(repository.stagePatch(patchOf(diff, "-a", "+a", false)));
        QCOMPARE(test.git({u"show"_s, u":a.txt"_s}), u"a\n"_s);
        QVERIFY(patchOf(diff, "@@ -1 +1,2 @@", "@@ -1 +1,2 @@", false).isEmpty());
    }

    void discarding()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, "two\n");
        test.git({u"add"_s, u"a.txt"_s});
        test.write(u"a.txt"_s, "three\n");
        QVERIFY(!repository.discard({u"a.txt"_s, {}, Kind::Modified, true}));
        QVERIFY(repository.discard({u"a.txt"_s, {}, Kind::Modified, false}));
        QCOMPARE(test.read(u"a.txt"_s), "two\n"); // what is staged stays
        QVERIFY(!repository.discard({u"other/"_s, {}, Kind::Untracked, false}));
    }

    void settingsOfTheUser()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.git({u"config"_s, u"diff.noprefix"_s, u"true"_s});
        test.git({u"config"_s, u"diff.context"_s, u"0"_s});
        test.git({u"config"_s, u"color.ui"_s, u"always"_s});
        test.write(u"a.txt"_s, numbers(1, 9));
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, numbers(2, 9));
        const QByteArray diff = repository.diff({u"a.txt"_s, {}, Kind::Modified, false}).value();
        QVERIFY(repository.stagePatch(patchOf(diff, "-1", "-1", false)));
    }

    void commitOptions()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        test.write(u"a.txt"_s, "x\n");
        test.git({u"add"_s, u"a.txt"_s});
        test.write(u".git/hooks/pre-commit"_s, "#!/bin/sh\nexit 1\n");
        QFile::setPermissions(test.path() + "/.git/hooks/pre-commit"_L1, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(!repository.commit(u"No"_s, {}));
        QVERIFY(repository.commit(u"Yes"_s, {.signOff = true, .skipHooks = true}));
        QCOMPARE(repository.lastMessage().value(), u"Yes\n\nSigned-off-by: Test <test@example.org>"_s);

        const QTemporaryDir keys;
        QCOMPARE(QProcess::execute(u"ssh-keygen"_s, {u"-q"_s, u"-t"_s, u"ed25519"_s, u"-N"_s, QString(), u"-f"_s, keys.filePath(u"key"_s)}), 0);
        test.git({u"config"_s, u"gpg.format"_s, u"ssh"_s});
        test.git({u"config"_s, u"user.signingKey"_s, keys.filePath(u"key"_s)});
        QVERIFY(repository.commit(u"Signed"_s, {.amend = true, .sign = true, .skipHooks = true}));
        QVERIFY(test.git({u"cat-file"_s, u"commit"_s, u"HEAD"_s}).contains("BEGIN SSH SIGNATURE"_L1));
    }

    void pastMessages()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        QVERIFY(!repository.pastMessages(9));
        test.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"First"_s});
        test.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--author=Other <other@example.org>"_s, u"-m"_s, u"Not mine"_s});
        test.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Çivi\n\nTwo\nlines"_s});
        const auto messages = repository.pastMessages(9).value();
        QCOMPARE(messages.size(), 2);
        QCOMPARE(messages[0].text, u"Çivi\n\nTwo\nlines"_s);
        QVERIFY(messages[0].time.secsTo(QDateTime::currentDateTime()) < 60);
    }

    void history()
    {
        const TestRepository test;
        const Repository repository = openAt(test.path());
        QCOMPARE(repository.refs().value(), Refs());
        QVERIFY(repository.log({}, 0, 9).value().isEmpty());

        test.write(u"a.txt"_s, numbers(1, 20));
        test.commitAll(u"Birinci işleme"_s);
        test.git({u"tag"_s, u"-m"_s, u"annotated"_s, u"v1"_s});
        test.git({u"tag"_s, u"tree"_s, u"HEAD^{tree}"_s}); // not of a commit
        test.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"feature/x"_s});
        test.git({u"mv"_s, u"a.txt"_s, u"ç d.txt"_s});
        test.git({u"commit"_s, u"--quiet"_s, u"--author=Other <other@example.org>"_s, u"-m"_s, u"Rename\n\nBody with 100%"_s});
        test.git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test.write(u"b.txt"_s, "b\n");
        test.commitAll(u"Add b"_s);
        test.git({u"merge"_s, u"--quiet"_s, u"-m"_s, u"Merge it"_s, u"feature/x"_s});
        test.write(u"b.txt"_s, "stashed\n");
        test.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, u"later"_s});

        const Refs refs = repository.refs().value();
        QStringList names;
        for (const Ref &ref : refs.list) {
            names.append(ref.name);
        }
        QCOMPARE(names, QStringList({u"feature/x"_s, u"main"_s, u"v1"_s, u"On main: later"_s}));
        QVERIFY(refs.list[1].isCurrent && !refs.list[0].isCurrent);
        QCOMPARE(refs.list[1].hash, refs.head);

        const HistoryQuery all{.tips = {refs.head}};
        const auto commits = repository.log(all, 0, 9).value();
        QCOMPARE(commits.size(), 4);
        QCOMPARE(commits[0].subject, u"Merge it"_s);
        QCOMPARE(commits[0].parents.size(), 2);
        QCOMPARE(commits[3].subject, u"Birinci işleme"_s);
        QCOMPARE(refs.list[2].hash, commits[3].hash); // the commit, not the tag
        QCOMPARE(repository.log(all, 1, 2).value().size(), 2);
        QCOMPARE(repository.log(all, 1, 2).value()[1].hash, commits[2].hash);

        // Compared with the first parent, the merge brought the new name.
        const CommitDetails merge = repository.details(commits[0]).value();
        QCOMPARE(merge.files, QList<CommitFile>({{{u"ç d.txt"_s, u"a.txt"_s, Kind::Renamed, false}, 0, 0, false}}));
        const CommitDetails first = repository.details(commits[3]).value();
        QCOMPARE(first.files, QList<CommitFile>({{{u"a.txt"_s, {}, Kind::Added, false}, 20, 0, false}}));
        QVERIFY(textOf(repository.diff(commits[3], first.files[0].change)).startsWith("@@ -0,0 +1,20 @@\n+1\n"_L1));

        const auto search = [&](HistoryQuery::Field field, const QString &text) {
            const auto found = repository.log({.tips = {refs.head}, .field = field, .text = text}, 0, 9);
            QStringList subjects;
            for (const Commit &commit : found.value()) {
                subjects.append(commit.subject);
            }
            return subjects;
        };
        using Field = HistoryQuery::Field;
        QCOMPARE(search(Field::Message, u"body WITH 100%"_s), QStringList(u"Rename"_s));
        QCOMPARE(search(Field::Message, commits[3].hash.first(8)), QStringList(u"Birinci işleme"_s));
        QCOMPARE(search(Field::Message, u"beef"_s), QStringList()); // no such commit
        QCOMPARE(search(Field::Author, u"other@"_s), QStringList(u"Rename"_s));
        QCOMPARE(search(Field::Path, u"b.txt"_s), QStringList(u"Add b"_s));
        QCOMPARE(search(Field::Path, u"--all"_s), QStringList());

        // The numbers belong to the right files, also after a renamed one.
        test.git({u"mv"_s, u"ç d.txt"_s, u"b1.txt"_s});
        test.write(u"a.bin"_s, QByteArray("\0x", 2));
        test.write(u"z.txt"_s, "1\n2\n");
        test.git({u"add"_s, u"--all"_s});
        test.git({u"commit"_s, u"--quiet"_s, u"--author=Other <other@example.org>"_s, u"-m"_s, u"More"_s});
        const auto more = repository.log({.tips = {repository.refs().value().head}}, 0, 1).value();
        const CommitDetails mixed = repository.details(more[0]).value();
        QCOMPARE(mixed.files.size(), 3);
        QVERIFY(mixed.files[0].isBinary);
        QCOMPARE(mixed.files[1].change.kind, Kind::Renamed);
        QCOMPARE(mixed.files[2], (CommitFile{{u"z.txt"_s, {}, Kind::Added, false}, 2, 0, false}));
        QCOMPARE(more[0].author, u"Other"_s);
        QCOMPARE(mixed.committer, u"Test"_s);

        // A stash is a merge of its own kind.
        const HistoryQuery stash{.tips = {refs.list[3].hash}, .firstParentOnly = true};
        const auto stashed = repository.log(stash, 0, 1).value();
        QCOMPARE(repository.details(stashed[0]).value().files, QList<CommitFile>({{{u"b.txt"_s, {}, Kind::Modified, false}, 1, 1, false}}));
    }

    void graph()
    {
        const auto commit = [](const QString &hash, const QStringList &parents) {
            return Commit{.hash = hash, .parents = parents, .author = {}, .email = {}, .time = {}, .subject = {}};
        };
        using Line = GraphRow::Line;
        Graph graph;
        // m merges b into a; both come from r.
        const GraphRow m = graph.add(commit(u"m"_s, {u"a"_s, u"b"_s}));
        QCOMPARE(m.lane, 0);
        QCOMPARE(m.width, 2);
        QCOMPARE(m.lines, QList<Line>({{0, 0, true, 0}, {0, 1, true, 1}}));
        const GraphRow b = graph.add(commit(u"b"_s, {u"r"_s}));
        QCOMPARE(b.lane, 1);
        QCOMPARE(b.lines, QList<Line>({{0, 0, false, 0}, {0, 0, true, 0}, {1, 1, false, 1}, {1, 1, true, 1}}));
        // The line of a joins that of b.
        const GraphRow a = graph.add(commit(u"a"_s, {u"r"_s}));
        QCOMPARE(a.lane, 0);
        QCOMPARE(a.lines, QList<Line>({{1, 1, false, 1}, {1, 1, true, 1}, {0, 0, false, 0}, {0, 1, true, 0}}));
        const GraphRow r = graph.add(commit(u"r"_s, {}));
        QCOMPARE(r.lane, 1);
        QCOMPARE(r.lines, QList<Line>({{1, 1, false, 1}}));
        // Another root starts at the left again.
        QCOMPARE(graph.add(commit(u"x"_s, {})).lane, 0);
    }

    void graphWithMainline()
    {
        const auto commit = [](const QString &hash, const QStringList &parents) {
            return Commit{.hash = hash, .parents = parents, .author = {}, .email = {}, .time = {}, .subject = {}};
        };
        using Line = GraphRow::Line;
        Graph graph(Graph::Options{.mainlines = {u"h"_s}});
        // Another branch is newer, but the place at the left is kept.
        const GraphRow o = graph.add(commit(u"o"_s, {u"r"_s}));
        QCOMPARE(o.lane, 1);
        QCOMPARE(o.lines, QList<Line>({{1, 1, true, 1}})); // nothing is drawn there yet
        const GraphRow h = graph.add(commit(u"h"_s, {u"r"_s}));
        QCOMPARE(h.lane, 0);
        // The other line joins the main one, and not the other way round.
        QCOMPARE(h.lines, QList<Line>({{1, 1, false, 1}, {1, 0, true, 1}, {0, 0, true, 0}}));
        const GraphRow r = graph.add(commit(u"r"_s, {}));
        QCOMPARE(r.lane, 0);
        QCOMPARE(r.lines, QList<Line>({{0, 0, false, 0}}));

        // With something newer on top of it, the line starts there.
        Graph ahead(Graph::Options{.mainlines = {u"h"_s}});
        QCOMPARE(ahead.add(commit(u"n"_s, {u"h"_s})).lines, QList<Line>({{1, 0, true, 1}}));
        QCOMPARE(ahead.add(commit(u"h"_s, {})).lines, QList<Line>({{0, 0, false, 0}}));

        // Each of two has its place. The second one joins the first, whichever comes first.
        Graph both(Graph::Options{.mainlines = {u"a"_s, u"b"_s}});
        QCOMPARE(both.add(commit(u"b"_s, {u"a"_s})).lane, 1);
        QCOMPARE(both.add(commit(u"a"_s, {u"r"_s})).lane, 0);
        QCOMPARE(both.add(commit(u"r"_s, {})).lane, 0);
        Graph other(Graph::Options{.mainlines = {u"a"_s, u"b"_s}});
        QCOMPARE(other.add(commit(u"a"_s, {u"b"_s})).lane, 0);
        QCOMPARE(other.add(commit(u"b"_s, {})).lane, 0);
        Graph fork(Graph::Options{.mainlines = {u"a"_s, u"b"_s}});
        fork.add(commit(u"a"_s, {u"r"_s}));
        QCOMPARE(fork.add(commit(u"b"_s, {u"r"_s})).lines, QList<Line>({{0, 0, false, 0}, {0, 0, true, 0}, {1, 0, true, 1}}));
    }

    void mainlineOfARepository()
    {
        TestRepository test;
        test.write(u"a.txt"_s, "a\n");
        test.commitAll(u"First"_s);
        test.git({u"branch"_s, u"-M"_s, u"main"_s});
        test.git({u"branch"_s, u"next"_s});
        const Repository repository = openAt(test.path());
        QCOMPARE(repository.refs()->mainline, QStringList());
        // As in gitg, that is the branch of new repositories until something is chosen.
        test.git({u"config"_s, u"init.defaultBranch"_s, u"main"_s});
        QCOMPARE(repository.refs()->mainline, QStringList({u"refs/heads/main"_s}));
        QVERIFY(repository.setMainline(u"refs/heads/next"_s, true));
        QCOMPARE(repository.refs()->mainline, QStringList({u"refs/heads/main"_s, u"refs/heads/next"_s}));
        QCOMPARE(git::run(test.path(), {u"config"_s, u"gitg.mainline"_s}).value(), "refs/heads/main,refs/heads/next\n");
        QVERIFY(repository.setMainline(u"refs/heads/main"_s, false));
        QVERIFY(repository.setMainline(u"refs/heads/next"_s, false));
        QCOMPARE(repository.refs()->mainline, QStringList()); // chosen, unlike the default
        QVERIFY(repository.setMainline(u"refs/heads/next"_s, true));
        test.git({u"branch"_s, u"-D"_s, u"next"_s});
        QCOMPARE(repository.refs()->mainline, QStringList());
    }

    void graphWithCutLines()
    {
        const auto commit = [](const QString &hash, const QStringList &parents) {
            return Commit{.hash = hash, .parents = parents, .author = {}, .email = {}, .time = {}, .subject = {}};
        };
        using Line = GraphRow::Line;
        Graph graph(Graph::Options{.collapseAfter = 2});
        graph.add(commit(u"m"_s, {u"1"_s, u"b"_s}));
        QCOMPARE(graph.add(commit(u"1"_s, {u"2"_s})).lines.size(), 4);
        QCOMPARE(graph.add(commit(u"2"_s, {u"3"_s})).lines.size(), 4);
        const GraphRow cut = graph.add(commit(u"3"_s, {u"4"_s}));
        QCOMPARE(cut.lines, QList<Line>({{1, 1, false, 1, Line::GoesOn}, {0, 0, false, 0}, {0, 0, true, 0}}));
        const GraphRow after = graph.add(commit(u"4"_s, {u"r"_s}));
        QCOMPARE(after.width, 1);
        const GraphRow b = graph.add(commit(u"b"_s, {u"r"_s}));
        QCOMPARE(b.lane, 1);
        QCOMPARE(b.color, 1); // as before
        QCOMPARE(b.lines.first(), Line({1, 1, false, 1, Line::ComesBack}));

        // Another child of the same commit takes the line up again, and no arrow is left over.
        Graph again(Graph::Options{.collapseAfter = 1});
        again.add(commit(u"m"_s, {u"1"_s, u"b"_s}));
        again.add(commit(u"1"_s, {u"2"_s}));
        QCOMPARE(again.add(commit(u"2"_s, {u"3"_s})).lines.first().cut, Line::GoesOn);
        QCOMPARE(again.add(commit(u"3"_s, {u"4"_s, u"b"_s})).lines.last(), Line({0, 1, true, 1}));
        for (const Line &line : again.add(commit(u"b"_s, {})).lines) {
            QCOMPARE(line.cut, Line::None);
        }
    }

    void branchesAndTags()
    {
        const TestRepository test;
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        const QString first = test.git({u"rev-parse"_s, u"HEAD"_s}).trimmed();
        const auto current = [&] {
            return test.git({u"branch"_s, u"--show-current"_s}).trimmed();
        };
        const QString main = current();

        for (const QString &bad : {u"two words"_s, u"-f"_s, u"a..b"_s, QString()}) {
            QVERIFY(!repository.createBranch(bad, first, false));
            QVERIFY(!repository.createTag(bad, first, {}));
            QVERIFY(!repository.renameBranch(main, bad));
        }
        QVERIFY(repository.createBranch(u"other"_s, first, false));
        QCOMPARE(current(), main);
        QVERIFY(!repository.createBranch(u"other"_s, first, false));
        QVERIFY(repository.createBranch(u"feature/ş"_s, first, true));
        QCOMPARE(current(), u"feature/ş"_s);
        test.write(u"a.txt"_s, "two\n");
        test.commitAll(u"Second"_s);
        QVERIFY(repository.renameBranch(u"feature/ş"_s, u"feature/x"_s));
        QCOMPARE(current(), u"feature/x"_s);
        QVERIFY(!repository.renameBranch(u"feature/x"_s, u"other"_s)); // which exists

        // Only while no other branch or tag has the commit, it would be lost.
        QVERIFY(repository.switchTo("refs/heads/"_L1 + main));
        QCOMPARE(repository.commitsOnlyIn(u"refs/heads/feature/x"_s).value(), 1);
        QCOMPARE(repository.commitsOnlyIn(u"refs/heads/other"_s).value(), 0);
        QVERIFY(repository.createTag(u"v1"_s, u"feature/x"_s, u"# Heading\n\nText"_s));
        QCOMPARE(test.git({u"tag"_s, u"--list"_s, u"--format=%(contents)"_s, u"v1"_s}).trimmed(), u"# Heading\n\nText"_s);
        QCOMPARE(repository.commitsOnlyIn(u"refs/heads/feature/x"_s).value(), 0);
        QVERIFY(repository.deleteRef(u"refs/heads/feature/x"_s));
        QCOMPARE(repository.commitsOnlyIn(u"refs/tags/v1"_s).value(), 1);
        QVERIFY(!repository.deleteRef("refs/heads/"_L1 + main)); // the current one

        // What is not committed must survive, or stop the switch.
        QVERIFY(repository.createBranch(u"second"_s, u"v1"_s, false));
        test.write(u"a.txt"_s, "mine\n");
        QVERIFY(!repository.switchTo(u"refs/heads/second"_s));
        QCOMPARE(current(), main);
        QCOMPARE(test.git({u"diff"_s}).count("+mine"_L1), 1);
        QVERIFY(repository.switchTo(u"refs/heads/other"_s));
        QCOMPARE(test.git({u"diff"_s}).count("+mine"_L1), 1);
        QVERIFY(repository.deleteRef(u"refs/tags/v1"_s));
        QCOMPARE(test.git({u"tag"_s}), QString());
    }

    void merging()
    {
        using Outcome = Repository::Outcome;
        const TestRepository test;
        test.write(u"a.txt"_s, "one\n");
        test.write(u"gone.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        test.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"feature/x"_s});
        test.write(u"a.txt"_s, "theirs\n");
        test.remove(u"gone.txt"_s);
        test.write(u"new.txt"_s, "new\n");
        test.commitAll(u"Theirs"_s);
        test.git({u"branch"_s, u"clean"_s, u"main"_s});
        test.git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test.write(u"a.txt"_s, "ours\n");
        test.write(u"gone.txt"_s, "changed\n");
        test.commitAll(u"Ours"_s);

        const QString id = u"refs/heads/feature/x"_s;
        QCOMPARE(repository.incomingCommits(id).value(), 1);
        QCOMPARE(repository.incomingCommits(u"refs/heads/clean"_s).value(), 0);
        QCOMPARE(repository.merge(id).value(), Outcome::Conflicts);
        QVERIFY(repository.status()->isMerging);
        QCOMPARE(repository.mergeMessage(), u"Merge branch 'feature/x'"_s);
        QVERIFY(!repository.merge(id)); // one at a time

        QVERIFY(repository.abortMerge());
        QVERIFY(!repository.status()->isMerging);
        QCOMPARE(test.read(u"a.txt"_s), "ours\n");

        QCOMPARE(repository.merge(id).value(), Outcome::Conflicts);
        const FileChange a{u"a.txt"_s, {}, Kind::Conflicted, false};
        const FileChange gone{u"gone.txt"_s, {}, Kind::Conflicted, false};
        QVERIFY(repository.hasConflictMarks(a));
        QVERIFY(!repository.hasConflictMarks(gone));
        QVERIFY(repository.resolve(a, true));
        QCOMPARE(test.read(u"a.txt"_s), "ours\n");
        QVERIFY(!repository.resolve(a, false)); // It is resolved.
        QVERIFY(repository.resolve(gone, false)); // They have deleted it.
        QVERIFY(!QFile::exists(test.path() + "/gone.txt"_L1));
        QVERIFY(repository.commit(repository.mergeMessage(), {}));
        QVERIFY(!repository.status()->isMerging);
        QCOMPARE(test.git({u"log"_s, u"-1"_s, u"--format=%P"_s}).split(u' ').size(), 2);

        // Changes that would be overwritten stop it before it starts.
        test.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"other"_s});
        test.write(u"a.txt"_s, "other\n");
        test.commitAll(u"Other"_s);
        test.git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test.write(u"a.txt"_s, "mine\n");
        QVERIFY(!repository.merge(u"refs/heads/other"_s));
        QVERIFY(!repository.status()->isMerging);
        QCOMPARE(test.read(u"a.txt"_s), "mine\n");
        test.git({u"checkout"_s, u"--quiet"_s, u"a.txt"_s});
        QCOMPARE(repository.merge(u"refs/heads/other"_s).value(), Outcome::Done);
        QCOMPARE(test.read(u"a.txt"_s), "other\n");
    }

    void picking()
    {
        using Outcome = Repository::Outcome;
        const TestRepository test;
        const auto head = [&](const QString &name) {
            return test.git({u"rev-parse"_s, name}).trimmed();
        };
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        test.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"other"_s});
        test.write(u"new.txt"_s, "new\n");
        test.commitAll(u"New file"_s);
        const QString clean = head(u"HEAD"_s);
        test.write(u"a.txt"_s, "theirs\n");
        test.git({u"commit"_s, u"--quiet"_s, u"--all"_s, u"--author=Else <else@example.org>"_s, u"-m"_s, u"Theirs\n\nWhy"_s});
        const QString conflicting = head(u"HEAD"_s);
        test.git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test.write(u"a.txt"_s, "ours\n");
        test.commitAll(u"Ours"_s);

        QCOMPARE(repository.pick(clean).value(), Outcome::Done);
        QCOMPARE(test.read(u"new.txt"_s), "new\n");
        // Again: it is there already, and changes that are not staged stay.
        const QString before = head(u"HEAD"_s);
        test.write(u"a.txt"_s, "mine\n");
        QCOMPARE(repository.pick(clean).value(), Outcome::Nothing);
        QVERIFY(!repository.status()->isPicking);
        QCOMPARE(head(u"HEAD"_s), before);
        QCOMPARE(test.read(u"a.txt"_s), "mine\n");
        // They stop a commit that would overwrite them.
        QVERIFY(!repository.pick(conflicting));
        QVERIFY(!repository.status()->isPicking);
        test.git({u"checkout"_s, u"--quiet"_s, u"a.txt"_s});

        QCOMPARE(repository.pick(conflicting).value(), Outcome::Conflicts);
        QVERIFY(repository.status()->isPicking && !repository.status()->isMerging);
        QCOMPARE(repository.mergeMessage(), u"Theirs\n\nWhy"_s);
        QVERIFY(!repository.pick(clean) && !repository.merge(u"refs/heads/other"_s));
        QVERIFY(repository.abortPick());
        QCOMPARE(test.read(u"a.txt"_s), "ours\n");
        QCOMPARE(repository.pick(conflicting).value(), Outcome::Conflicts);
        QVERIFY(repository.resolve({u"a.txt"_s, {}, Kind::Conflicted, false}, false));
        QVERIFY(repository.commit(repository.mergeMessage(), {}));
        QVERIFY(!repository.status()->isPicking);
        QCOMPARE(test.git({u"log"_s, u"-1"_s, u"--format=%an %s"_s}).trimmed(), u"Else Theirs"_s); // still by its author

        // The patch makes the same commit again.
        const QByteArray patch = repository.patchOf(conflicting).value();
        const TestRepository target;
        target.write(u"a.txt"_s, "one\n");
        target.commitAll(u"First"_s);
        QVERIFY(git::run(target.path(), {u"am"_s, u"--quiet"_s}, patch));
        QCOMPARE(target.read(u"a.txt"_s), "theirs\n");

        test.git({u"merge"_s, u"--quiet"_s, u"--no-ff"_s, u"-s"_s, u"ours"_s, u"-m"_s, u"Merge"_s, u"other"_s});
        QVERIFY(!repository.pick(head(u"HEAD"_s)));
        QVERIFY(!repository.patchOf(head(u"HEAD"_s)));

        // A rebase that has stopped is not a cherry-pick, which could be aborted.
        test.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"rebased"_s, u"other~2"_s});
        test.write(u"a.txt"_s, "rebased\n");
        test.commitAll(u"Rebased"_s);
        QVERIFY(!git::run(test.path(), {u"rebase"_s, u"main"_s}));
        QVERIFY(!repository.status()->isPicking);
    }

    void optionsForChanges()
    {
        const TestRepository test;
        QByteArray lines;
        for (int i = 1; i <= 40; ++i) {
            lines += QByteArray::number(i) + '\n';
        }
        test.write(u"a.txt"_s, lines);
        test.write(u"b.txt"_s, "if (x)\n\ty();\n");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, QByteArray(lines).replace("\n20\n", "\ntwenty\n"));
        test.write(u"b.txt"_s, "if (x)\n    y();\n");
        const Repository repository = openAt(test.path());
        const auto count = [&](const DiffOptions &options) {
            return repository.diff({u"a.txt"_s}, options).value().split('\n').size() - 5; // the header, and the end
        };
        QCOMPARE(count({}), 1 + 3 + 2 + 3);
        QCOMPARE(count({.context = 10}), 1 + 10 + 2 + 10);
        QCOMPARE(count({.context = -1}), 1 + 41);
        // A patch with more lines around it can still be staged.
        const QByteArray whole = repository.diff({u"a.txt"_s}, {.context = -1}).value();
        QVERIFY(repository.stagePatch(diff::patchOf(whole, {0, 41}, false)->data));
        QVERIFY(repository.diff({u"a.txt"_s}).value().isEmpty());

        QVERIFY(repository.diff({u"b.txt"_s}).value().contains("+    y();"));
        QVERIFY(repository.diff({u"b.txt"_s}, {.ignoresWhitespace = true}).value().isEmpty());
    }

    void versionsOfAFile()
    {
        const TestRepository test;
        test.write(u"a.png"_s, "one");
        test.write(u"old.png"_s, "a longer content that is found again");
        test.commitAll(u"First"_s);
        test.write(u"a.png"_s, "two");
        test.git({u"add"_s, u"a.png"_s});
        test.git({u"mv"_s, u"old.png"_s, u"new.png"_s});
        test.write(u"a.png"_s, "three");
        test.write(u"n.png"_s, "new");
        const Repository repository = openAt(test.path());
        const auto check = [](const Versions &versions, const std::optional<QByteArray> &before, const std::optional<QByteArray> &after) {
            return versions.before == before && versions.after == after;
        };
        QVERIFY(check(repository.versions(FileChange{u"a.png"_s, {}, Kind::Modified, true}), "one", "two"));
        QVERIFY(check(repository.versions(FileChange{u"a.png"_s, {}, Kind::Modified, false}), "two", "three"));
        QVERIFY(check(repository.versions(FileChange{u"n.png"_s, {}, Kind::Untracked, false}), {}, "new"));
        const QByteArray content = "a longer content that is found again";
        QVERIFY(check(repository.versions(FileChange{u"new.png"_s, u"old.png"_s, Kind::Renamed, true}), content, content));
        // A link must not show a file from elsewhere.
        test.remove(u"n.png"_s);
        QVERIFY(QFile::link(u"/etc/hostname"_s, test.path() + "/n.png"_L1));
        QVERIFY(check(repository.versions(FileChange{u"n.png"_s, {}, Kind::Untracked, false}), {}, {}));
        test.remove(u"n.png"_s);

        test.commitAll(u"Second"_s);
        const QString head = test.git({u"rev-parse"_s, u"HEAD"_s}).trimmed();
        const QString first = test.git({u"rev-parse"_s, u"HEAD^"_s}).trimmed();
        QVERIFY(check(repository.versions(Commit{.hash = head, .parents = {first}}, {u"a.png"_s}), "one", "three"));
        QVERIFY(check(repository.versions(Commit{.hash = first}, {u"a.png"_s}), {}, "one"));
    }

    void submodules()
    {
        // Otherwise git does not clone a submodule from a folder.
        qputenv("GIT_ALLOW_PROTOCOL", "file");
        const auto cleanup = qScopeGuard([] {
            qunsetenv("GIT_ALLOW_PROTOCOL");
        });
        using State = Submodule::State;
        const TestRepository library;
        library.write(u"lib.txt"_s, "one\n");
        library.commitAll(u"Library"_s);
        const TestRepository test;
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        QVERIFY(!repository.status()->hasSubmodules);
        QVERIFY(repository.submodules()->isEmpty());
        test.git({u"submodule"_s, u"--quiet"_s, u"add"_s, library.path(), u"my lib (x)"_s});
        test.commitAll(u"Submodule"_s);
        QVERIFY(repository.status()->hasSubmodules);
        const auto stateOf = [](const Repository &repository) {
            const auto list = repository.submodules().value();
            return list.size() == 1 && list[0].path == "my lib (x)"_L1 ? std::optional(list[0].state) : std::nullopt;
        };
        QCOMPARE(stateOf(repository), State::Current);

        // Only a file in it has changed: nothing can be staged here.
        const QString folder = test.path() + "/my lib (x)"_L1;
        test.write(u"my lib (x)/lib.txt"_s, "two\n");
        auto files = repository.status()->files;
        QCOMPARE(files.size(), 1);
        QVERIFY(files[0].isSubmodule && files[0].isStale && !Repository::canDiscard(files[0]));
        QCOMPARE(files[0].group(), FileChange::Group::Submodule);
        // Another commit can be, and its subject is shown.
        QVERIFY(git::run(folder, {u"commit"_s, u"--quiet"_s, u"--all"_s, u"-m"_s, u"Better library"_s}));
        files = repository.status()->files;
        QCOMPARE(files.size(), 1);
        QVERIFY(files[0].isSubmodule && !files[0].isStale);
        QCOMPARE(files[0].group(), FileChange::Group::Unstaged);
        QVERIFY(repository.diff(files[0]).value().contains("Better library"));
        QCOMPARE(stateOf(repository), State::OtherCommit);
        // What is new in it, or all if it went back
        const Repository inside = Repository::open(folder).value();
        const QString before = files[0].oldCommit;
        const auto fresh = inside.newCommits(before, {}).value();
        QCOMPARE(fresh.excluded, QStringList{before});
        const auto commits = inside.log(fresh, 0, 9).value();
        QCOMPARE(commits.size(), 1);
        QCOMPARE(commits[0].subject, u"Better library"_s);
        const auto back = inside.newCommits(commits[0].hash, before).value();
        QVERIFY(back.excluded.isEmpty());
        QCOMPARE(inside.log(back, 0, 9).value().size(), 1);
        QVERIFY(inside.newCommits(QString(40, u'1'), {}).value().excluded.isEmpty()); // not there
        QVERIFY(repository.stageCommit(files[0].path, commits[0].hash));
        QCOMPARE(repository.status()->files.value(0).newCommit, commits[0].hash);
        QVERIFY(repository.unstage(files));
        QVERIFY(repository.stage(files));
        QVERIFY(repository.status()->files.value(0).staged);
        QVERIFY(repository.unstage(files));

        // Back to the commit that belongs here
        git::Task task;
        QVERIFY(repository.updateSubmodules(task));
        QVERIFY(repository.status()->files.isEmpty());
        QCOMPARE(test.read(u"my lib (x)/lib.txt"_s), "one\n");

        // A clone has it only after updating.
        QTemporaryDir parent;
        const QString path = Repository::clone(test.path(), parent.path(), task).value();
        const Repository copy = openAt(path);
        QCOMPARE(stateOf(copy), State::NotFetched);
        const auto updated = copy.updateSubmodules(task);
        QVERIFY2(updated, qPrintable(updated.error_or(QString())));
        QCOMPARE(stateOf(copy), State::Current);
        QVERIFY(QFile::exists(path + "/my lib (x)/lib.txt"_L1));
    }

    void stashing()
    {
        using Outcome = Repository::Outcome;
        const TestRepository test;
        test.write(u"a.txt"_s, "one\n");
        test.write(u"b.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        const auto stashes = [&] {
            QStringList hashes;
            for (const Ref &ref : repository.refs()->list) {
                if (ref.kind == Ref::Kind::Stash) {
                    hashes.append(ref.hash);
                }
            }
            return hashes;
        };
        test.write(u"a.txt"_s, "two\n");
        test.git({u"add"_s, u"a.txt"_s});
        test.write(u"b.txt"_s, "two\n");
        test.write(u"new.txt"_s, "new\n");
        const auto before = repository.status()->files;
        QVERIFY(repository.stash(u"-my work"_s, false));
        QVERIFY(QFile::exists(test.path() + "/new.txt"_L1));
        QCOMPARE(repository.applyStash(stashes().first(), true).value(), Outcome::Done);
        QCOMPARE(repository.status()->files, before); // The staged file is staged again.
        QVERIFY(stashes().isEmpty());

        QVERIFY(repository.stash({}, true));
        QVERIFY(repository.status()->files.isEmpty());
        const QString first = stashes().first();
        test.write(u"b.txt"_s, "other\n");
        QVERIFY(repository.stash({}, true));
        QCOMPARE(stashes().size(), 2);

        // Changes in the way are not touched.
        test.write(u"b.txt"_s, "mine\n");
        QVERIFY(!repository.applyStash(first, true));
        QCOMPARE(test.read(u"b.txt"_s), "mine\n");
        QCOMPARE(stashes().size(), 2);
        // With conflicts, the stash stays.
        test.commitAll(u"Mine"_s);
        QCOMPARE(repository.applyStash(first, true).value(), Outcome::Conflicts);
        QCOMPARE(stashes().size(), 2);
        QVERIFY(!repository.status()->isMerging);
        // The older one is meant, whatever its number is.
        QVERIFY(repository.dropStash(first));
        QVERIFY(!stashes().contains(first));
        QCOMPARE(stashes().size(), 1);
        QVERIFY(!repository.dropStash(first));
    }

    void settingsInTheSandbox()
    {
        const QTemporaryDir folder;
        const auto write = [&](const QString &name, const QByteArray &text) {
            QDir().mkpath(QFileInfo(folder.filePath(name)).path());
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
        };
        write(u"home/.gitconfig"_s, "[user]\n\tname = Theirs\n\temail = theirs@example.org\n[init]\n\tdefaultBranch = fromhome\n");
        write(u"conf/git/config"_s, "[init]\n\tdefaultBranch = fromconf\n[fetch]\n\tprune = true\n");
        const QString own = folder.filePath(u"with space/git"_s);
        const QString config = sandbox::gitConfig(own, folder.filePath(u"home"_s), folder.filePath(u"conf"_s));
        const QByteArray before = qgetenv("GIT_CONFIG_GLOBAL");
        qputenv("GIT_CONFIG_GLOBAL", config.toUtf8());
        const auto restore = qScopeGuard([&] {
            qputenv("GIT_CONFIG_GLOBAL", before);
        });
        const TestRepository test;
        const auto value = [&](const QString &key) {
            return test.git({u"config"_s, key}).trimmed();
        };
        QCOMPARE(value(u"core.checkStat"_s), u"minimal"_s);
        QCOMPARE(value(u"core.sshCommand"_s), "ssh -o \"UserKnownHostsFile='"_L1 + own + "/known_hosts' ~/.ssh/known_hosts\""_L1);
        QCOMPARE(value(u"init.defaultBranch"_s), u"fromhome"_s);
        QCOMPARE(value(u"fetch.prune"_s), u"true"_s);
        // What Civi sets wins, and the file of the user stays as it is.
        QCOMPARE(Repository::author(test.path(), false)->name, u"Theirs"_s);
        QVERIFY(Repository::setAuthor(test.path(), false, {u"Ours"_s, u"ours@example.org"_s}));
        QCOMPARE(value(u"user.name"_s), u"Ours"_s);
        QCOMPARE(sandbox::gitConfig(own, {}, {}), config); // It is not made again.
        QCOMPARE(value(u"user.name"_s), u"Ours"_s);
        QFile theirs(folder.filePath(u"home/.gitconfig"_s));
        QVERIFY(theirs.open(QIODevice::ReadOnly) && theirs.readAll().contains("Theirs"));

        QCOMPARE(openAt(test.path()).missingIgnoreFile(), QString());
        test.git({u"config"_s, u"core.excludesFile"_s, u"/not/there"_s});
        QCOMPARE(openAt(test.path()).missingIgnoreFile(), u"/not/there"_s);
    }

    void keepingDiscardedFiles()
    {
        const QTemporaryDir folder;
        const TestRepository test;
        const QString kept = folder.filePath(u"some/place"_s);
        test.write(u"a.txt"_s, "one");
        QVERIFY(sandbox::keep(test.path() + "/a.txt"_L1, kept));
        test.write(u"a.txt"_s, "two");
        QVERIFY(sandbox::keep(test.path() + "/a.txt"_L1, kept));
        QVERIFY(!QFile::exists(test.path() + "/a.txt"_L1));
        QCOMPARE(QDir(kept).entryList(QDir::Files).size(), 2);
        test.write(u"b.txt"_s, "stays");
        QVERIFY(QFile::link(test.path() + "/b.txt"_L1, test.path() + "/link"_L1));
        QVERIFY(sandbox::keep(test.path() + "/link"_L1, kept));
        QCOMPARE(test.read(u"b.txt"_s), "stays");
        QVERIFY(!sandbox::keep(test.path() + "/none"_L1, kept));
        QCOMPARE(sandbox::hostPath(test.path()), test.path());
    }

    void authors()
    {
        // Never the user's own settings
        const QTemporaryDir folder;
        const QByteArray before = qgetenv("GIT_CONFIG_GLOBAL");
        qputenv("GIT_CONFIG_GLOBAL", folder.filePath(u"config"_s).toUtf8());
        const auto restore = qScopeGuard([&] {
            qputenv("GIT_CONFIG_GLOBAL", before);
        });
        const TestRepository test;
        QCOMPARE(Repository::author(folder.path(), false), Author());
        QVERIFY(Repository::setAuthor(folder.path(), false, {}));
        const Author all{u" -Ünal "_s, u"all@example.org"_s};
        QVERIFY(Repository::setAuthor(folder.path(), false, all));
        QCOMPARE(Repository::author(test.path(), false), (Author{u"-Ünal"_s, all.email}));
        QCOMPARE(Repository::author(test.path(), true), Author());
        const Author here{u"Here"_s, u"here@example.org"_s};
        QVERIFY(Repository::setAuthor(test.path(), true, here));
        QCOMPARE(Repository::author(test.path(), true), here);
        QCOMPARE(Repository::author(test.path(), false)->email, all.email);
        QCOMPARE(test.git({u"config"_s, u"user.name"_s}), u"Here\n"_s);
        QVERIFY(Repository::setAuthor(test.path(), true, {}));
        QCOMPARE(Repository::author(test.path(), true), Author());
        QCOMPARE(test.git({u"config"_s, u"user.email"_s}), u"all@example.org\n"_s);
        QVERIFY(!Repository::setAuthor(folder.path(), true, here)); // There is no repository.
    }

    void remotes()
    {
        QTemporaryDir folder;
        const QString shared = folder.filePath(u"shared.git"_s);
        QVERIFY(git::run(folder.path(), {u"init"_s, u"--quiet"_s, u"--bare"_s, u"--initial-branch=main"_s, shared}));
        const TestRepository test;
        test.write(u"a.txt"_s, "one\n");
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        const QString main = u"refs/heads/main"_s;
        QVERIFY(!repository.pushTarget(main)); // There is no remote yet.
        QVERIFY(!repository.upstream());
        QVERIFY(!repository.addRemote(u"-x"_s, shared));
        QVERIFY(!repository.addRemote(u"origin"_s, u" "_s));
        QVERIFY(repository.addRemote(u"origin"_s, shared));
        QCOMPARE(repository.status()->remotes, (QList<Remote>{{u"origin"_s, shared}}));
        QVERIFY(repository.addRemote(u"a.b"_s, u"https://me:secret@example.org/x.git"_s));
        QCOMPARE(repository.status()->remotes[0].address(), u"https://me@example.org/x.git"_s);
        QCOMPARE((Remote{{}, u"git@example.org:x.git"_s}).address(), u"git@example.org:x.git"_s);
        QVERIFY(!repository.setRemoteUrl(u"a.b"_s, u" "_s));
        QVERIFY(!repository.setRemoteUrl(u"none"_s, shared));
        QVERIFY(repository.setRemoteUrl(u"a.b"_s, u"/other place"_s));
        QCOMPARE(repository.status()->remotes[0], (Remote{u"a.b"_s, u"/other place"_s}));
        QVERIFY(repository.removeRemote(u"a.b"_s));
        QVERIFY(!repository.removeRemote(u"a.b"_s));
        QCOMPARE(repository.status()->remotes.size(), 1);

        git::Task task;
        auto target = repository.pushTarget(main).value();
        QCOMPARE(target.remote, u"origin"_s);
        QVERIFY(target.isNew && target.commits == 1);
        QVERIFY(repository.push(main, target, task));
        QCOMPARE(repository.status()->upstream, u"origin/main"_s);
        QCOMPARE(repository.upstream()->id, u"refs/remotes/origin/main"_s);
        QCOMPARE(repository.pushTarget(main)->commits, 0);

        // Somebody else pushes.
        const auto path = Repository::clone(shared, folder.path(), task);
        QCOMPARE(path.value(), folder.filePath(u"shared"_s));
        QVERIFY(!Repository::clone(shared, folder.path(), task)); // The folder exists.
        QVERIFY(QFile::exists(folder.filePath(u"shared/a.txt"_s)));
        QVERIFY(!Repository::clone(u"https://"_s, folder.path(), task));
        const Repository other = openAt(*path);
        QVERIFY(git::run(*path, {u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Theirs"_s}));
        QVERIFY(other.push(main, other.pushTarget(main).value(), task));

        // Their commit is never overwritten.
        test.write(u"b.txt"_s, "b\n");
        test.commitAll(u"Ours"_s);
        target = repository.pushTarget(main).value();
        QVERIFY(!target.isNew && target.commits == 1);
        const auto rejected = repository.push(main, target, task);
        QVERIFY(!rejected);
        QVERIFY2(rejected.error().contains("Pull first"_L1), qPrintable(rejected.error()));
        QVERIFY(repository.fetch({}, task));
        QCOMPARE(repository.status()->ahead, 1);
        QCOMPARE(repository.status()->behind, 1);
        QCOMPARE(repository.merge(repository.upstream()->id).value(), Repository::Outcome::Done);
        QVERIFY(repository.push(main, repository.pushTarget(main).value(), task));
        QCOMPARE(repository.status()->ahead, 0);

        // Where to make a pull request, in the words of several servers
        const auto github = requestLinkIn(u"remote: \nremote: Create a pull request for 'topic' on GitHub by visiting:        \nremote:      https://github.com/me/app/pull/new/topic        \nremote: \nTo github.com:me/app.git"_s);
        QCOMPARE(github.url, QUrl(u"https://github.com/me/app/pull/new/topic"_s));
        QVERIFY(github.isNew);
        const auto gitlab = requestLinkIn(u"remote: \nremote: View merge request for topic:\nremote:   https://gitlab.com/me/app/-/merge_requests/1\nremote: "_s);
        QCOMPARE(gitlab.url, QUrl(u"https://gitlab.com/me/app/-/merge_requests/1"_s));
        QVERIFY(!gitlab.isNew);
        QVERIFY(requestLinkIn(u"remote: GitHub found 3 vulnerabilities. To find out more, visit:\nremote:      https://github.com/me/app/security/dependabot"_s).url.isEmpty());
        QVERIFY(requestLinkIn(u"remote: Create a pull request:\nremote:   file:///etc/passwd\nremote: https://me:secret@example.org/"_s).url.isEmpty());

        // A branch that starts at another one is pushed under its own name, and a tag too.
        QVERIFY(repository.createBranch(u"feature/x"_s, u"origin/main"_s, false));
        target = repository.pushTarget(u"refs/heads/feature/x"_s).value();
        QCOMPARE(target.ref, u"refs/heads/feature/x"_s);
        QVERIFY(target.isNew && target.commits == 0);
        QVERIFY(repository.push(u"refs/heads/feature/x"_s, target, task));
        QVERIFY(repository.createTag(u"v1"_s, u"HEAD"_s, {}));
        QVERIFY(repository.push(u"refs/tags/v1"_s, repository.pushTarget(u"refs/tags/v1"_s).value(), task));
        const QString there = QString::fromUtf8(git::run(shared, {u"for-each-ref"_s, u"--format=%(refname)"_s}).value());
        QCOMPARE(there, u"refs/heads/feature/x\nrefs/heads/main\nrefs/tags/v1\n"_s);

        // A branch can follow another one, or none.
        const auto refOf = [&repository](const QString &id) {
            const Refs refs = repository.refs().value();
            const auto ref = std::ranges::find(refs.list, id, &Ref::id);
            return ref == refs.list.end() ? Ref() : *ref;
        };
        const QString feature = u"refs/heads/feature/x"_s;
        const QString remoteFeature = u"refs/remotes/origin/feature/x"_s;
        QCOMPARE(refOf(feature).upstream, remoteFeature);
        QVERIFY(repository.setUpstream(u"feature/x"_s, u"refs/remotes/origin/main"_s));
        QCOMPARE(refOf(feature).upstream, u"refs/remotes/origin/main"_s);
        QVERIFY(repository.setUpstream(u"feature/x"_s, {}));
        QCOMPARE(refOf(feature).upstream, QString());
        QVERIFY(repository.setUpstream(u"feature/x"_s, {})); // nothing to do

        // A remote branch is only deleted as the user knows it.
        QCOMPARE(refOf(remoteFeature).remote, u"origin"_s);
        QVERIFY(git::run(*path, {u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD^:refs/heads/spare"_s}));
        QVERIFY(repository.fetch({}, task));
        QVERIFY(git::run(*path, {u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD:refs/heads/spare"_s}));
        const QString spare = u"refs/remotes/origin/spare"_s;
        const auto kept = repository.deleteRemoteBranch(refOf(spare), task);
        QVERIFY(!kept);
        QVERIFY2(kept.error().contains("Fetch first"_L1), qPrintable(kept.error()));
        QVERIFY(git::run(shared, {u"rev-parse"_s, u"--verify"_s, u"refs/heads/spare"_s}));
        QVERIFY(repository.fetch({}, task));
        QVERIFY(repository.deleteRemoteBranch(refOf(spare), task));
        QVERIFY(refOf(spare).id.isEmpty());
        QVERIFY(!git::run(shared, {u"rev-parse"_s, u"--verify"_s, u"--quiet"_s, u"refs/heads/spare"_s}));
        // Somebody else was faster.
        QVERIFY(git::run(shared, {u"branch"_s, u"-D"_s, u"feature/x"_s}));
        QVERIFY(repository.deleteRemoteBranch(refOf(remoteFeature), task));
        QVERIFY(refOf(remoteFeature).id.isEmpty());
        QCOMPARE(refOf(feature).id, feature); // The local one stays.

        // An error of git is shown without the progress.
        test.git({u"remote"_s, u"set-url"_s, u"origin"_s, folder.filePath(u"gone"_s)});
        const auto failed = repository.fetch(u"origin"_s, task);
        QVERIFY(!failed && failed.error().contains("gone"_L1));
        const auto notPushed = repository.push(main, {u"origin"_s, main}, task);
        QVERIFY(!notPushed && notPushed.error().contains("gone"_L1));
    }

    void cancelling()
    {
        const TestRepository test;
        test.git({u"remote"_s, u"add"_s, u"origin"_s, u"ssh://nowhere/x"_s});
        test.git({u"config"_s, u"core.sshCommand"_s, u"sleep 30 #"_s});
        const Repository repository = openAt(test.path());
        git::Task task;
        QElapsedTimer timer;
        timer.start();
        std::thread stop([&] {
            QThread::msleep(300);
            task.isCancelled = true;
        });
        const auto result = repository.fetch(u"origin"_s, task);
        stop.join();
        QVERIFY(!result);
        QVERIFY2(timer.elapsed() < 5000, qPrintable(QString::number(timer.elapsed())));
    }

    void switchingToARemoteBranch()
    {
        const TestRepository origin;
        origin.write(u"a.txt"_s, "one\n");
        origin.commitAll(u"First"_s);
        origin.git({u"branch"_s, u"feature/x"_s});
        const TestRepository test;
        test.git({u"remote"_s, u"add"_s, u"origin"_s, origin.path()});
        test.git({u"fetch"_s, u"--quiet"_s, u"origin"_s});
        const Repository repository = openAt(test.path());
        const auto current = [&] {
            return test.git({u"branch"_s, u"--show-current"_s}).trimmed();
        };
        QVERIFY(repository.switchTo(u"refs/remotes/origin/feature/x"_s));
        QCOMPARE(current(), u"feature/x"_s);
        // The branch that follows it may have another name.
        QVERIFY(repository.renameBranch(u"feature/x"_s, u"mine"_s));
        QVERIFY(repository.createBranch(u"other"_s, u"HEAD"_s, true));
        QVERIFY(repository.switchTo(u"refs/remotes/origin/feature/x"_s));
        QCOMPARE(current(), u"mine"_s);
    }

    void filesOfACommit()
    {
        const TestRepository test;
        test.write(u"b10.txt"_s, "x\n");
        test.write(u"B9.txt"_s, "content\n");
        test.write(u"z/über \"a\".txt"_s, "in a folder\n");
        QVERIFY(QFile::link(u"B9.txt"_s, test.path() + "/link"_L1));
        test.commitAll(u"First"_s);
        const Repository repository = openAt(test.path());
        const auto entries = repository.tree(test.git({u"rev-parse"_s, u"HEAD"_s}).trimmed()).value();
        QStringList names;
        for (const TreeEntry &entry : entries) {
            names.append(entry.name);
        }
        QCOMPARE(names, QStringList({u"z"_s, u"B9.txt"_s, u"b10.txt"_s, u"link"_s}));
        QCOMPARE(entries[0].kind, TreeEntry::Kind::Folder);
        QCOMPARE(entries[3].kind, TreeEntry::Kind::Link);
        QCOMPARE(repository.content(entries[1]).value(), "content\n");
        const auto inFolder = repository.tree(entries[0].hash).value();
        QCOMPARE(inFolder.size(), 1);
        QCOMPARE(inFolder[0].name, u"über \"a\".txt"_s);

        const QString first = test.git({u"rev-parse"_s, u"HEAD"_s}).trimmed();
        const QString path = u"z/über \"a\".txt"_s;
        QCOMPARE(repository.filePaths(first), QStringList({u"B9.txt"_s, u"b10.txt"_s, u"link"_s, path}));
        QCOMPARE(repository.entry(first, path)->hash, inFolder[0].hash);
        QCOMPARE(repository.entry(first, u"z"_s)->kind, TreeEntry::Kind::Folder);
        QVERIFY(!repository.entry(first, u"missing"_s));
        test.write(u"b10.txt"_s, "y\n");
        test.commitAll(u"Second"_s);
        QCOMPARE(repository.lastChange(u"HEAD"_s, path)->hash, first);
        QCOMPARE(repository.lastChange(u"HEAD"_s, u"b10.txt"_s)->subject, u"Second"_s);
        QVERIFY(!repository.lastChange(first, u"missing"_s));
    }

    void commitsOfSomeDays()
    {
        const TestRepository test;
        // The time of the last change is that of now for all.
        for (const QString &day : {u"2020-01-01"_s, u"2020-01-05"_s, u"2020-01-03"_s, u"2020-01-09"_s}) {
            test.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, day, u"--date"_s, day + "T23:30:00"_L1});
        }
        const Repository repository = openAt(test.path());
        HistoryQuery query{.tips = {test.git({u"rev-parse"_s, u"HEAD"_s}).trimmed()}};
        const auto subjects = [&](int skip = 0, int count = 10) {
            QStringList list;
            for (const Commit &commit : repository.log(query, skip, count).value()) {
                list.append(commit.subject);
            }
            return list;
        };
        query.since = QDate(2020, 1, 3);
        QCOMPARE(subjects(), QStringList({u"2020-01-09"_s, u"2020-01-03"_s, u"2020-01-05"_s}));
        QCOMPARE(subjects(1, 1), QStringList({u"2020-01-03"_s}));
        QCOMPARE(subjects(3), QStringList());
        query.until = QDate(2020, 1, 5);
        QCOMPARE(subjects(), QStringList({u"2020-01-03"_s, u"2020-01-05"_s}));
        query.text = u"-05"_s;
        QCOMPARE(subjects(), QStringList({u"2020-01-05"_s}));
    }

    void sides()
    {
        const QString text = u"@@ -1,4 +1,4 @@ f\n a\n-b\n-c\n\\ No newline at end of file\n+B\n d\n+e\n"_s;
        const auto left = diff::sideOf(text, diff::Side::Old);
        const auto right = diff::sideOf(text, diff::Side::New);
        QCOMPARE(left.text, u"@@ -1,4 +1,4 @@ f\na\nb\nc\n\\ No newline at end of file\nd\n"_s);
        QCOMPARE(left.lines, QList<int>({0, 1, 2, 3, 4, 6, -1}));
        QCOMPARE(right.text, u"@@ -1,4 +1,4 @@ f\na\nB\n\n\nd\ne"_s);
        QCOMPARE(right.lines, QList<int>({0, 1, 5, -1, -1, 6, 7}));
        QCOMPARE(diff::linesOfSide(text, diff::Side::New)[3].kind, diff::Line::Kind::Filler);
        QCOMPARE(diff::linesOfSide(text, diff::Side::New)[5].newNumber, 3);
    }

    void stagingOneSide()
    {
        const TestRepository test;
        test.write(u"a.txt"_s, "1\n2\n3\n");
        test.commitAll(u"First"_s);
        test.write(u"a.txt"_s, "1\nx\n3\ny\n");
        const Repository repository = openAt(test.path());
        const QByteArray diff = repository.diff({u"a.txt"_s, {}, Kind::Modified, false}).value();
        const auto patch = diff::patchOf(diff, {0, 99}, false, diff::Side::New);
        QVERIFY(patch && !patch->isWhole);
        QVERIFY(repository.stagePatch(patch->data));
        QCOMPARE(test.git({u"show"_s, u":a.txt"_s}), u"1\n2\nx\n3\ny\n"_s);
        const auto removed = diff::patchOf(repository.diff({u"a.txt"_s, {}, Kind::Modified, false}).value(), {0, 99}, false, diff::Side::Old);
        QVERIFY(removed && repository.stagePatch(removed->data));
        QCOMPARE(test.git({u"show"_s, u":a.txt"_s}), u"1\nx\n3\ny\n"_s);
    }

    void lineNumbers()
    {
        const auto lines = diff::lines(u"@@ -4,2 +7,2 @@ f()\n a\n-b\n+c\n\\ No newline"_s);
        QCOMPARE(lines.size(), 5);
        QCOMPARE(lines[0].kind, diff::Line::Kind::Header);
        QCOMPARE(std::pair(lines[1].oldNumber, lines[1].newNumber), std::pair(4, 7));
        QCOMPARE(std::pair(lines[2].oldNumber, lines[2].newNumber), std::pair(5, 0));
        QCOMPARE(std::pair(lines[3].oldNumber, lines[3].newNumber), std::pair(0, 8));
        QCOMPARE(lines[4].kind, diff::Line::Kind::Note);
    }

    void selectedLines()
    {
        const QString text = u"@@ -1 +1 @@\n-a\n+b\n@@ -9 +9 @@\n-c\n+d\n"_s;
        const auto lines = [&](qsizetype start, qsizetype end) {
            const auto range = diff::linesOf(text, start, end);
            return std::pair(range.first, range.last);
        };
        QCOMPARE(lines(12, 15), std::pair(1, 1)); // with the line break
        QCOMPARE(lines(13, 16), std::pair(1, 2));
        QCOMPARE(lines(13, 13), std::pair(0, 2)); // the hunk
        QCOMPARE(lines(text.indexOf("+d"_L1), text.indexOf("+d"_L1)).first, 3);
    }

    void copyingCode()
    {
        const QString text = u"@@ -1,2 +1,2 @@ int f()\n same\r\n-old\n+@@ new\n\\ No newline at end of file\n@@ -9 +9 @@\n+end\n"_s;
        QCOMPARE(diff::codeIn(text, 0, text.size()), u"same\r\nold\n@@ new\nend\n"_s);
        // A part of a line, and the sign alone
        const qsizetype old = text.indexOf("-old"_L1);
        QCOMPARE(diff::codeIn(text, old + 2, old + 4), u"ld"_s);
        QCOMPARE(diff::codeIn(text, old, old + 4), u"old"_s);
        QCOMPARE(diff::codeIn(text, old, old + 1), QString());
        QCOMPARE(diff::toDisplay(text).size(), text.size());
        QVERIFY(!diff::toDisplay(text).contains(u'\r'));
    }

    void trashingFolders()
    {
        // Only what must never go; the rest would end in the trash of the user.
        QVERIFY(!sandbox::trashFolder(QDir::homePath()));
        QVERIFY(!sandbox::trashFolder(QDir::homePath() + "/.."_L1));
        QVERIFY(!sandbox::trashFolder(u"/"_s));
        QVERIFY(!sandbox::trashFolder(QString()));
        const TestRepository repository;
        QVERIFY(!sandbox::trashFolder(repository.path() + "/missing"_L1));
        QVERIFY(QFile::link(repository.path(), repository.path() + "/link"_L1));
        QVERIFY(!sandbox::trashFolder(repository.path() + "/link"_L1));
    }

    void languages()
    {
        const TestRepository repository;
        QVERIFY(languagesOf(repository.path()).isEmpty());
        repository.write(u"data.yml"_s, "a: 1\n");
        repository.write(u"src/a.cpp"_s, "");
        repository.write(u"src/a.h"_s, "");
        repository.write(u"src/a.qml"_s, "");
        repository.write(u".vala"_s, "");
        QVERIFY(languagesOf(repository.path()).isEmpty()); // Files that are not in git do not count.
        repository.commitAll(u"Files"_s);
        QCOMPARE(languagesOf(repository.path()), QStringList{u"C++"_s});
        repository.write(u"a.doap"_s, "<Project><programming-language>Vala</programming-language><programming-language> C </programming-language></Project>");
        QCOMPARE(languagesOf(repository.path()), (QStringList{u"Vala"_s, u"C"_s}));
        QCOMPARE(mostUsedLanguage({u"a.h"_s, u"b.H"_s, u"c.py"_s}), u"C"_s);
        QCOMPARE(mostUsedLanguage({u"README.md"_s, u"d.d/file"_s}), QString());
    }

    void header()
    {
        QCOMPARE(diff::withoutHeader(u"diff --git a/a b/a\n--- a/a\n+++ b/a\n@@ -1 +1 @@\n-a\n+b\n"_s), u"@@ -1 +1 @@\n-a\n+b\n"_s);
        const QString mode = u"diff --git a/a b/a\nold mode 100644\nnew mode 100755\n"_s;
        QCOMPARE(diff::withoutHeader(mode), mode);
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "coretest.moc"
