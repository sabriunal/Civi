// Drives the real QML interface.

#include "testrepository.h"

#include "ui/application.h"

#include <QApplication>
#include <QClipboard>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTest>

using namespace civi;
using namespace Qt::StringLiterals;

namespace {

QStringList messages; // what Qt printed during the test

void collect(QtMsgType, const QMessageLogContext &, const QString &message)
{
    messages.append(message);
}

} // namespace

class UiTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> settings;
    std::unique_ptr<TestRepository> test;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *root = nullptr;

    QQuickItem *item(const QString &name) const
    {
        QList<QQuickItem *> found{root->contentItem()};
        for (qsizetype i = 0; i < found.size(); ++i) {
            if (found[i]->objectName() == name && found[i]->isVisible()) {
                return found[i];
            }
            found += found[i]->childItems();
        }
        return nullptr;
    }

    QString diffText() const { return item(u"diff"_s)->property("text").toString(); }

private Q_SLOTS:
    void init()
    {
        // Leave the real settings alone.
        settings = std::make_unique<QTemporaryDir>();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings->path());
        test = std::make_unique<TestRepository>();
        test->write(u"a.txt"_s, "one\n");
        test->write(u"b.txt"_s, "one\n");
        test->write(u"c.txt"_s, "one\n");
        test->commitAll(u"First"_s);
        for (const QString &name : {u"a.txt"_s, u"b.txt"_s, u"c.txt"_s}) {
            test->write(name, "two " + name.toUtf8() + "\n");
        }
        test->git({u"add"_s, u"a.txt"_s, u"b.txt"_s});
        test->write(u"c.txt"_s, "one\ntwo\nthree\n");

        messages.clear();
        qInstallMessageHandler(collect);
        backend = std::make_unique<Backend>();
        engine = createEngine(*backend);
        QVERIFY2(!engine->rootObjects().isEmpty(), qPrintable(messages.join(u'\n')));
        root = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(item(u"welcomePage"_s));
        backend->repository()->openPath(test->path());
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("two a.txt"_L1));
        QTRY_VERIFY(item(u"unstageAll"_s) && item(u"stageAll"_s)); // the list is visible
    }

    void cleanup()
    {
        engine.reset();
        backend.reset();
        qInstallMessageHandler(nullptr);
        const QStringList ours = messages.filter(u"qrc:/qml"_s);
        QVERIFY2(ours.isEmpty(), qPrintable(ours.join(u'\n')));
    }

    void browsingWhileWriting()
    {
        QQuickItem *message = item(u"message"_s);
        message->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_X);
        QTest::keyClick(root, Qt::Key_PageDown, Qt::ControlModifier);
        QTRY_VERIFY(diffText().contains("two b.txt"_L1));
        // c.txt is not staged.
        QTest::keyClick(root, Qt::Key_PageDown, Qt::ControlModifier);
        QTest::qWait(100);
        QVERIFY(diffText().contains("two b.txt"_L1));
        QTest::keyClick(root, Qt::Key_Y);
        QCOMPARE(backend->repository()->message(), u"xy"_s);
        QTest::keyClick(root, Qt::Key_PageUp, Qt::ControlModifier);
        QTRY_VERIFY(diffText().contains("two a.txt"_L1));
    }

    void copying()
    {
        QQuickItem *diff = item(u"diff"_s);
        diff->forceActiveFocus();
        QMetaObject::invokeMethod(diff, "selectAll");
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"one\ntwo a.txt\n"_s);
        // Looking again keeps the selection.
        backend->repository()->refresh();
        QTest::qWait(200);
        QVERIFY(!diff->property("selectedText").toString().isEmpty());
        backend->repository()->copy(0, int(diffText().size()), true);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"@@ -1 +1 @@\n-one\n+two a.txt\n"_s);
    }

    void stagingLines()
    {
        RepositoryController *repository = backend->repository();
        repository->setCurrentIndex(2);
        QTRY_COMPARE(diffText(), u"@@ -1 +1,3 @@\n one\n+two\n+three\n"_s);
        const int start = int(diffText().indexOf("+two"_L1));
        QMetaObject::invokeMethod(item(u"diff"_s), "select", Q_ARG(int, start), Q_ARG(int, start + 4));
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(repository->stagedCount(), 3);
        QCOMPARE(test->git({u"show"_s, u":c.txt"_s}), u"one\ntwo\n"_s);
        // The rest is still shown, and discarding it asks first.
        QTRY_COMPARE(diffText(), u"@@ -1,2 +1,3 @@\n one\n two\n+three\n"_s);
        repository->discardLines(0, 0);
        QTRY_VERIFY(root->findChild<QObject *>(u"discardDialog"_s)->property("visible").toBool());
        QCOMPARE(test->read(u"c.txt"_s), "one\ntwo\nthree\n");
        repository->confirmDiscard();
        QTRY_COMPARE(test->read(u"c.txt"_s), "one\ntwo\n");
    }

    void addingToTheMessage()
    {
        item(u"message"_s)->setProperty("text", u"Use "_s);
        item(u"message"_s)->setProperty("cursorPosition", 4);
        const int start = int(diffText().indexOf("+two"_L1));
        QMetaObject::invokeMethod(item(u"diff"_s), "select", Q_ARG(int, start), Q_ARG(int, int(diffText().size())));
        QTest::keyClick(root, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(backend->repository()->message(), u"Use two a.txt"_s);
        QVERIFY(item(u"message"_s)->hasActiveFocus());

        // Without a selection it is the name of the file.
        backend->repository()->setMessage({});
        QMetaObject::invokeMethod(item(u"diff"_s), "deselect");
        QTest::keyClick(root, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(backend->repository()->message(), u"a.txt"_s);
        // The header of a hunk has no code, so its text is taken as it is.
        QCOMPARE(backend->repository()->code(0, 5), u"@@ -1"_s);
    }

    void selectingWithTheMouse()
    {
        QQuickItem *diff = item(u"diff"_s);
        // From the sign of "+two a.txt" to the end of the line
        const auto place = [&](int position) {
            QRectF rect;
            QMetaObject::invokeMethod(diff, "positionToRectangle", Q_RETURN_ARG(QRectF, rect), Q_ARG(int, position));
            return diff->mapToScene(rect.center()).toPoint();
        };
        const int start = int(diffText().indexOf("+two"_L1));
        const QPoint from = place(start);
        const QPoint to = place(start + 10);
        QTest::mousePress(root, Qt::LeftButton, {}, from);
        for (int x = from.x(); x <= to.x(); x += 3) {
            QTest::mouseMove(root, QPoint(x, from.y()));
            QTest::qWait(5);
        }
        QTest::mouseMove(root, to);
        QTest::mouseRelease(root, Qt::LeftButton, {}, to);
        QCOMPARE(diff->property("selectedText").toString(), u"+two a.txt"_s);
        QTest::keyClick(root, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(backend->repository()->message(), u"two a.txt"_s);
    }

    void shortcutsAfterTheMenu_data()
    {
        QTest::addColumn<bool>("openMenu");
        QTest::newRow("before") << false;
        QTest::newRow("after") << true;
    }

    void shortcutsAfterTheMenu()
    {
        QFETCH(bool, openMenu);
        QByteArray text;
        for (int i = 1; i <= 40; ++i) {
            text += QByteArray::number(i) + "\n";
        }
        test->write(u"a.txt"_s, text);
        test->git({u"commit"_s, u"--quiet"_s, u"-am"_s, u"Numbers"_s});
        test->write(u"a.txt"_s, "first\n" + text + "last\n");
        backend->repository()->refresh();
        QTRY_VERIFY(diffText().contains("+last"_L1));
        QQuickItem *diff = item(u"diff"_s);
        if (openMenu) {
            // The menu has the same actions as the toolbar.
            const QPoint place = diff->mapToScene(QPointF(30, 30)).toPoint();
            QTest::mouseClick(root, Qt::RightButton, {}, place);
            QObject *menu = root->findChild<QObject *>(u"diffMenu"_s);
            QTRY_VERIFY(menu->property("opened").toBool());
            QMetaObject::invokeMethod(menu, "close");
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        item(u"message"_s)->forceActiveFocus();
        diff->setProperty("cursorPosition", 0);
        const int second = int(diffText().lastIndexOf("@@ -"_L1));
        QTest::keyClick(root, Qt::Key_Down, Qt::ControlModifier);
        QCOMPARE(diff->property("cursorPosition").toInt(), second);
        QTest::keyClick(root, Qt::Key_Up, Qt::ControlModifier);
        QCOMPARE(diff->property("cursorPosition").toInt(), 0);
        const int start = int(diffText().indexOf("+last"_L1));
        QMetaObject::invokeMethod(diff, "select", Q_ARG(int, start), Q_ARG(int, start + 5));
        QTest::keyClick(root, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(backend->repository()->message(), u"last"_s);
    }

    void drafts()
    {
        RepositoryController *repository = backend->repository();
        repository->setMessage(u"Not yet"_s);
        repository->close();
        QCOMPARE(repository->message(), QString());
        repository->openPath(test->path());
        QTRY_COMPARE(repository->message(), u"Not yet"_s);
        // The message of an amended commit does not stay behind.
        repository->setMessage({});
        repository->setAmend(true);
        QTRY_COMPARE(repository->message(), u"First"_s);
        repository->setAmend(false);
        QCOMPARE(repository->message(), QString());
    }

    void stagingAndCommitting()
    {
        RepositoryController *repository = backend->repository();
        QCOMPARE(repository->stagedCount(), 2);
        QVERIFY(QMetaObject::invokeMethod(item(u"unstageAll"_s), "clicked"));
        QTRY_COMPARE(repository->stagedCount(), 0);
        repository->toggle(2);
        QTRY_COMPARE(repository->stagedCount(), 1);

        QVERIFY(!item(u"commit"_s)->isEnabled());
        item(u"message"_s)->setProperty("text", u"Second"_s);
        QVERIFY(item(u"commit"_s)->isEnabled());
        item(u"message"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(item(u"message"_s)->property("text").toString(), QString());
        QTRY_COMPARE(repository->stagedCount(), 0);
        QCOMPARE(test->git({u"show"_s, u"--format=%s"_s, u"--name-only"_s}), u"Second\n\nc.txt\n"_s);

        repository->setAmend(true);
        QTRY_COMPARE(item(u"message"_s)->property("text").toString(), u"Second"_s);
        QVERIFY(item(u"commit"_s)->isEnabled());
    }

    void failedCommitKeepsTheMessage()
    {
        test->write(u".git/hooks/pre-commit"_s, "#!/bin/sh\necho Not today >&2\nexit 1\n");
        QFile::setPermissions(test->path() + "/.git/hooks/pre-commit"_L1, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        backend->repository()->setMessage(u"Second"_s);
        backend->repository()->commit();
        QTRY_COMPARE(backend->repository()->error(), u"Not today"_s);
        QCOMPARE(item(u"message"_s)->property("text").toString(), u"Second"_s);
        QTRY_VERIFY(item(u"errorMessage"_s));
    }

    void recentRepositories()
    {
        QCOMPARE(backend->recentRepositories(), QStringList{test->path()});
        backend->repository()->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        QTRY_COMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 1);
        backend->repository()->openPath(settings->path());
        QTRY_VERIFY(!backend->repository()->error().isEmpty());
        backend->forgetRepository(test->path());
        QCOMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 0);
    }

    /// Set CIVI_SCREENSHOT to a file to see the window.
    void screenshot()
    {
        const QString file = qEnvironmentVariable("CIVI_SCREENSHOT");
        if (file.isEmpty()) {
            QSKIP("Not asked for");
        }
        QByteArray text;
        for (int i = 1; i <= 40; ++i) {
            text += "Line " + QByteArray::number(i) + "\n";
        }
        test->write(u"src/example.txt"_s, text);
        test->commitAll(u"Example"_s);
        test->write(u"src/example.txt"_s, QByteArray(text).replace("Line 5\n", "The fifth line\nand one more\n").replace("Line 30\n", ""));
        test->write(u"new.txt"_s, "x\n");
        test->git({u"add"_s, u"src/example.txt"_s});
        backend->repository()->refresh();
        backend->repository()->setMessage(u"Replace one with two\n\nThe diff stays in view while this is written."_s);
        QTest::qWait(700);
        QVERIFY(root->grabWindow().save(file));
    }
};

int main(int argc, char **argv)
{
    setupStyle();
    QApplication app(argc, argv);
    setupApplication();
    UiTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "uitest.moc"
