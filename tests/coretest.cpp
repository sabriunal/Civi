// Tests everything that needs no interface, with real repositories.

#include "testrepository.h"

#include "core/diff.h"
#include "core/repository.h"

#include <QProcess>
#include <QTest>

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

    void header()
    {
        QCOMPARE(diff::withoutHeader(u"diff --git a/a b/a\n--- a/a\n+++ b/a\n@@ -1 +1 @@\n-a\n+b\n"_s), u"@@ -1 +1 @@\n-a\n+b\n"_s);
        const QString mode = u"diff --git a/a b/a\nold mode 100644\nnew mode 100755\n"_s;
        QCOMPARE(diff::withoutHeader(mode), mode);
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "coretest.moc"
