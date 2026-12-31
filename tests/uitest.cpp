// Drives the real QML interface.

#include "testrepository.h"

#include "ui/application.h"
#include "ui/authorpicture.h"
#include "ui/imageview.h"
#include "ui/language.h"
#include "ui/askpass.h"

#include <KFontChooserDialog>

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQmlListReference>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QTimer>
#include <QBuffer>
#include <QFontDatabase>
#include <QCryptographicHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QScopeGuard>
#include <QTest>
#include <QTextBlock>
#include <QTextLayout>

#include <algorithm>

using namespace civi;
using namespace Qt::StringLiterals;

namespace {

QStringList messages; // what Qt printed during the test

void collect(QtMsgType, const QMessageLogContext &, const QString &message)
{
    messages.append(message);
}

} // namespace

/// Stands for the file manager
class FolderHandler : public QObject
{
    Q_OBJECT

public:
    QUrl url;

public Q_SLOTS:
    void open(const QUrl &folder) { url = folder; }
};

class UiTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> settings;
    std::unique_ptr<TestRepository> test;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *root = nullptr;

    QQuickWindow *commitWindow() const { return root->findChild<QQuickWindow *>(u"commitWindow"_s); }

    /// An item of the commit window if that is open, or else of the main window
    QQuickItem *item(const QString &name) const
    {
        QQuickWindow *window = commitWindow();
        return window && window->isVisible() ? itemOf(window, name) : itemOf(root, name);
    }

    void openCommitWindow()
    {
        // Without a window manager, nothing goes back to the main window by itself.
        root->requestActivate();
        QTRY_VERIFY(root->isActive());
        QTest::keyClick(root, Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(commitWindow()->isVisible() && commitWindow()->isActive());
        QTRY_VERIFY(item(u"message"_s) && item(u"message"_s)->hasActiveFocus());
    }

    void type(const QString &letters) const
    {
        for (const QChar letter : letters) {
            QTest::keyClick(commitWindow(), letter.toLatin1());
        }
    }

    static KFontChooserDialog *fontDialog()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget->objectName() == "fontDialog"_L1) {
                return qobject_cast<KFontChooserDialog *>(widget);
            }
        }
        return nullptr;
    }

    static QQuickItem *itemOf(QQuickWindow *window, const QString &name)
    {
        QList<QQuickItem *> found{window->contentItem()};
        for (qsizetype i = 0; i < found.size(); ++i) {
            if (found[i]->objectName() == name && found[i]->isVisible()) {
                return found[i];
            }
            found += found[i]->childItems();
        }
        return nullptr;
    }

    QString diffText() const { return item(u"diff"_s)->property("text").toString(); }

    /// Does what a button of the toolbar does.
    void trigger(const QString &name) const { QMetaObject::invokeMethod(root->findChild<QObject *>(name), "trigger"); }

    /// The button that the toolbar has made for an action
    QQuickItem *button(const QString &name) const
    {
        const auto *action = root->findChild<QObject *>(name);
        QList<QQuickItem *> found = item(u"toolBar"_s)->childItems();
        for (int i = 0; i < found.size(); ++i) {
            if (found[i]->isVisible() && found[i]->property("action").value<QObject *>() == action) {
                return found[i];
            }
            found += found[i]->childItems();
        }
        return nullptr;
    }

    /// Chooses an entry from the menu of a branch or stash.
    void choose(const QString &kind, const QString &name, const QString &entry)
    {
        QObject *menu = root->findChild<QObject *>(u"refMenu"_s);
        QVERIFY(menu);
        for (const QVariant &ref : backend->history()->refs()) {
            const QVariantMap map = ref.toMap();
            if (map[u"kind"_s] == kind && !map[u"isHeader"_s].toBool() && !map[u"isPlaceholder"_s].toBool() && (name.isEmpty() || map[u"name"_s] == name)) {
                menu->setProperty("ref", ref);
                QMetaObject::invokeMethod(menu->findChild<QObject *>(entry), "triggered");
                return;
            }
        }
        QFAIL(qPrintable("There is no "_L1 + name));
    }

public Q_SLOTS:
    void keepOpened(const QUrl &url)
    {
        m_opened = url;
    }

private:
    QUrl m_opened;

private Q_SLOTS:
    void init()
    {
        // Leave the real settings alone.
        settings = std::make_unique<QTemporaryDir>();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings->path());
        QSettings().setValue("historySelection"_L1, 2); // so that all commits are in the tests
        QSettings().setValue("watchRepository"_L1, false); // Nothing may change by itself.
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
        root->resize(1440, 756); // An earlier test may have left another size.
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

    void changesBesideTheMessageAreRemembered()
    {
        openCommitWindow();
        auto *action = commitWindow()->findChild<QObject *>(u"changesAction"_s);
        QVERIFY(action && action->property("checked").toBool());
        QVERIFY(itemOf(commitWindow(), u"stagedFiles"_s));
        for (const bool shown : {false, true}) {
            QMetaObject::invokeMethod(action, "trigger");
            QCOMPARE(action->property("checked").toBool(), shown);
            QTRY_COMPARE(itemOf(commitWindow(), u"stagedFiles"_s) != nullptr, shown);
            QCOMPARE(Backend().showStagedChanges(), shown); // as at the next start
            // Also when it is not the button that changes it
            backend->setShowStagedChanges(!shown);
            QCOMPARE(action->property("checked").toBool(), !shown);
            backend->setShowStagedChanges(shown);
        }
    }

    void linesBesideTheMessage()
    {
        openCommitWindow();
        QVERIFY(!item(u"subjectGuide"_s) && !item(u"bodyGuide"_s));
        backend->setShowSubjectGuide(true);
        QTRY_VERIFY(item(u"subjectGuide"_s) && !item(u"bodyGuide"_s));
        backend->setShowBodyGuide(true);
        QTRY_VERIFY(item(u"bodyGuide"_s));
        QVERIFY(item(u"bodyGuide"_s)->x() > item(u"subjectGuide"_s)->x());
        const double before = item(u"bodyGuide"_s)->x();
        backend->setBodyColumn(80);
        QVERIFY(item(u"bodyGuide"_s)->x() > before);
        const Backend next;
        QVERIFY(next.showSubjectGuide() && next.showBodyGuide());
        QCOMPARE(next.subjectColumn(), 50);
        QCOMPARE(next.bodyColumn(), 80);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            backend->repository()->setMessage(u"Wrod in the first line\n\nThis sentence has a mistkae in it.\nBu cümlede yanlış yazılmış bir sözcük var: deişiklik."_s);
            QTest::qWait(1500);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-guides.png"_L1)));
        }
    }

    void spelling()
    {
        const QVariantList dictionaries = backend->dictionaries();
        QCOMPARE(dictionaries.first().toMap()[u"value"_s].toString(), QString());
        const bool hasEnglish = std::ranges::any_of(dictionaries, [](const QVariant &choice) {
            return choice.toMap()[u"value"_s] == u"en_US"_s;
        });
        if (!hasEnglish) {
            QSKIP("There is no English dictionary.");
        }
        const auto restore = qScopeGuard([] {
            Backend().setSpellingLanguage({});
        });
        openCommitWindow();
        // The words that are marked
        const auto marked = [this] {
            QStringList words;
            auto *document = item(u"message"_s)->property("textDocument").value<QQuickTextDocument *>();
            for (QTextBlock block = document->textDocument()->begin(); block.isValid(); block = block.next()) {
                for (const QTextLayout::FormatRange &range : block.layout()->formats()) {
                    if (range.format.underlineStyle() != QTextCharFormat::SpellCheckUnderline) {
                        continue;
                    }
                    words.append(block.text().mid(range.start, range.length));
                }
            }
            return words;
        };
        backend->setSpellingLanguage(u"en_US"_s);
        backend->repository()->setMessage(u"This sentence has one mistkae in it and is long enough"_s);
        QTRY_COMPARE(marked(), QStringList{u"mistkae"_s});
        backend->setCheckSpelling(false);
        QTRY_COMPARE(marked(), QStringList());
        QVERIFY(!Backend().checkSpelling());
        backend->setCheckSpelling(true);
        QTRY_COMPARE(marked(), QStringList{u"mistkae"_s});
        // Another language does not turn it off, and there and back it is the same.
        backend->setSpellingLanguage({});
        QVERIFY(backend->checkSpelling());
        backend->setSpellingLanguage(u"en_US"_s);
        QTRY_COMPARE(marked(), QStringList{u"mistkae"_s});
        QCOMPARE(Backend().spellingLanguage(), u"en_US"_s);

        // The first line is bold, the others are not.
        backend->repository()->setMessage(u"The titel mistkae\n\nSome text, src/mistkae.cpp"_s);
        auto *document = item(u"message"_s)->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        QCOMPARE(document->begin().layout()->formats().first().format.fontWeight(), int(QFont::Bold));
        QVERIFY(document->lastBlock().layout()->formats().isEmpty());
        QTRY_COMPARE(marked(), (QStringList{u"titel"_s, u"mistkae"_s}));

        // A word is left alone while it is written, however long that takes.
        backend->repository()->setMessage({});
        item(u"message"_s)->forceActiveFocus();
        type(u"fol"_s);
        QTest::qWait(2000);
        QCOMPARE(marked(), QStringList());
        type(u"der folx"_s);
        QTest::qWait(2000);
        QCOMPARE(marked(), QStringList());
        type(u" "_s);
        QCOMPARE(marked(), QStringList()); // not at once
        QTRY_COMPARE(marked(), QStringList{u"folx"_s});
        type(u"and"_s);
        QCOMPARE(marked(), QStringList{u"folx"_s}); // stays while the rest is written

        // The menu puts a suggestion in its place, and the button turns it off.
        QRectF place;
        QMetaObject::invokeMethod(item(u"message"_s), "positionToRectangle", Q_RETURN_ARG(QRectF, place), Q_ARG(int, 9));
        const QPoint wrong = item(u"message"_s)->mapToScene(place.center()).toPoint();
        QTest::mouseMove(commitWindow(), wrong);
        QTest::qWait(500); // until the tooltip of a button is gone, which would be clicked instead
        QTest::mouseClick(commitWindow(), Qt::RightButton, {}, wrong);
        auto *menu = commitWindow()->findChild<QObject *>(u"messageMenu"_s);
        QTRY_VERIFY(menu->property("opened").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-spelling.png"_L1)));
        }
        QQuickItem *suggestion = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, suggestion), Q_ARG(int, 0));
        QCOMPARE(suggestion->objectName(), u"suggestion"_s);
        const QString word = suggestion->property("text").toString();
        QTest::mouseClick(commitWindow(), Qt::LeftButton, {}, suggestion->mapToScene({10, 10}).toPoint());
        QTRY_COMPARE(backend->repository()->message(), "folder "_L1 + word + " and"_L1);
        QTRY_COMPARE(marked(), QStringList());
        QMetaObject::invokeMethod(commitWindow()->findChild<QObject *>(u"spellingAction"_s), "trigger");
        QVERIFY(!backend->checkSpelling());
        backend->setCheckSpelling(true);
    }

    void limitsOfEarlierMessages()
    {
        RepositoryController *repository = backend->repository();
        QCOMPARE(repository->maxPastMessages(), 100);
        QCOMPARE(repository->maxPastDays(), 365);
        repository->setMaxPastMessages(5000);
        repository->setMaxPastDays(36500);
        QCOMPARE(Backend().repository()->maxPastMessages(), 5000);
        QCOMPARE(Backend().repository()->maxPastDays(), 36500);
        const auto subjects = [repository] {
            QStringList list;
            for (const QVariant &message : repository->pastMessages()) {
                list.append(message.toMap()[u"subject"_s].toString());
            }
            return list;
        };
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--date=2001-02-03T04:05:06"_s, u"-m"_s, u"Old"_s});
        for (const QString &subject : {u"Second"_s, u"Third"_s}) {
            test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, subject});
        }
        repository->loadPastMessages();
        QTRY_COMPARE(subjects().size(), 4);
        repository->setMaxPastDays(365);
        repository->loadPastMessages();
        QTRY_COMPARE(subjects().size(), 3);
        QVERIFY(!subjects().contains(u"Old"_s));
        repository->setMaxPastMessages(2);
        repository->loadPastMessages();
        QTRY_COMPARE(subjects().size(), 2);
        QVERIFY(!subjects().contains(u"First"_s));
        Backend next;
        QCOMPARE(next.repository()->maxPastMessages(), 2);
        QCOMPARE(next.repository()->maxPastDays(), 365);
    }

    void datesAsChosen()
    {
        const QDateTime time(QDate(2026, 3, 9), QTime(14, 5));
        const QLocale locale;
        QCOMPARE(backend->formatTime(time, {}), locale.toString(time, QLocale::ShortFormat));
        QCOMPARE(backend->formatTime(time, u"yyyy-MM-dd HH:mm"_s), u"2026-03-09 14:05"_s);
        QCOMPARE(backend->formatDay(time, {}), locale.toString(time.date(), QLocale::ShortFormat));
        QCOMPARE(backend->formatDay(time, u"yyyy-MM-dd HH:mm"_s), u"2026-03-09"_s);
        QCOMPARE(backend->formatDay(time, u"d/M/yy, 'hour' h"_s), u"9/3/26, hour"_s);
        QCOMPARE(backend->formatDay(time, u"HH:mm dd.MM"_s), locale.toString(time.date(), QLocale::ShortFormat));

        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        const auto shows = [this](const QString &text) {
            QList<QQuickItem *> found = item(u"commits"_s)->childItems();
            for (int i = 0; i < found.size(); ++i) {
                if (found[i]->property("text").toString() == text) {
                    return true;
                }
                found += found[i]->childItems();
            }
            return false;
        };
        QTRY_VERIFY(item(u"commits"_s) && item(u"commits"_s)->property("count").toInt() == 1);
        const QString year = QString::number(QDate::currentDate().year());
        QVERIFY(!shows("year "_L1 + year));
        backend->setDateFormat(u"'year' yyyy"_s);
        QTRY_VERIFY(shows("year "_L1 + year));
        QCOMPARE(Backend().dateFormat(), u"'year' yyyy"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            backend->setDateFormat(u"d MMMM yyyy dddd HH:mm"_s);
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-dates.png"_L1)));
        }
    }

    void optionsOfTheHistory()
    {
        // main <- origin/main is one commit ahead; "a-old" is older, and has a tag of its own beside it
        const QString main = backend->repository()->branch();
        const auto commit = [this](const QString &subject, const QString &day) {
            const QString date = day + "T12:00:00"_L1;
            qputenv("GIT_COMMITTER_DATE", date.toLatin1());
            test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, "--date="_L1 + date, u"-m"_s, subject});
            qunsetenv("GIT_COMMITTER_DATE");
        };
        test->git({u"stash"_s, u"--quiet"_s});
        test->git({u"stash"_s, u"drop"_s, u"--quiet"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"a-old"_s});
        commit(u"Old"_s, u"2037-01-01"_s);
        test->git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
        commit(u"Only a tag"_s, u"2037-01-02"_s);
        test->git({u"tag"_s, u"v1"_s});
        test->git({u"switch"_s, u"--quiet"_s, main});
        commit(u"Here"_s, u"2037-01-03"_s);
        test->git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
        commit(u"There"_s, u"2037-01-04"_s);
        test->git({u"update-ref"_s, u"refs/remotes/origin/main"_s, u"HEAD"_s});
        test->git({u"switch"_s, u"--quiet"_s, main});
        test->git({u"config"_s, u"remote.origin.url"_s, u"/nowhere"_s});
        test->git({u"config"_s, u"remote.origin.fetch"_s, u"+refs/heads/*:refs/remotes/origin/*"_s});
        test->git({u"config"_s, "branch."_L1 + main + ".remote"_L1, u"origin"_s});
        test->git({u"config"_s, "branch."_L1 + main + ".merge"_L1, u"refs/heads/main"_s});

        HistoryController *history = backend->history();
        const auto open = [&](HistoryController::Selection selection) {
            history->setDefaultSelection(int(selection));
            backend->repository()->close();
            backend->repository()->openPath(test->path());
            QTRY_VERIFY(backend->repository()->isOpen());
            history->setActive(true);
            QTRY_VERIFY(history->commits()->rowCount() > 0 && !history->loading());
        };
        const auto subjects = [history] {
            QStringList list;
            for (int row = 0; row < history->commits()->rowCount(); ++row) {
                list.append(history->commits()->index(row, 0).data(CommitModel::SubjectRole).toString());
            }
            return list;
        };
        const auto lane = [history](int row) {
            return history->commits()->index(row, 0).data(CommitModel::LaneRole).toInt();
        };
        open(HistoryController::Selection::CurrentBranch);
        QCOMPARE(history->ref(), "refs/heads/"_L1 + main);
        QCOMPARE(subjects(), QStringList({u"There"_s, u"Here"_s, u"First"_s}));
        history->setShowsUpstream(false);
        QTRY_COMPARE(subjects(), QStringList({u"Here"_s, u"First"_s}));

        // It follows when another branch is checked out, but not if one has chosen another.
        test->git({u"switch"_s, u"--quiet"_s, u"a-old"_s});
        backend->repository()->refresh();
        QTRY_COMPARE(history->ref(), u"refs/heads/a-old"_s);
        QTRY_COMPARE(subjects(), QStringList({u"Old"_s, u"First"_s}));
        history->setRef({});
        QTRY_COMPARE(history->commits()->rowCount(), 5);
        test->git({u"switch"_s, u"--quiet"_s, main});
        backend->repository()->refresh();
        QTest::qWait(300);
        QCOMPARE(history->ref(), QString());

        open(HistoryController::Selection::AllCommits);
        QTRY_COMPARE(subjects(), QStringList({u"There"_s, u"Here"_s, u"Only a tag"_s, u"Old"_s, u"First"_s}));

        // The current branch is at the left, also when it is not the newest one.
        test->git({u"switch"_s, u"--quiet"_s, u"a-old"_s});
        backend->repository()->refresh();
        QTRY_COMPARE(lane(3), 0);
        QVERIFY(lane(0) > 0);
        history->setKeepsMainline(false);
        QCOMPARE(lane(0), 0);
        QVERIFY(lane(3) > 0);

        const auto branches = [history] {
            QStringList list;
            for (const QVariant &ref : history->refs()) {
                if (ref.toMap()[u"kind"_s] == u"branch"_s && !ref.toMap()[u"isHeader"_s].toBool()) {
                    list.append(ref.toMap()[u"name"_s].toString());
                }
            }
            return list;
        };
        QCOMPARE(branches(), QStringList({main, u"a-old"_s}));
        history->setSortsByActivity(false);
        QCOMPARE(branches(), QStringList({u"a-old"_s, main}));
        const HistoryController next;
        QVERIFY(!next.sortsByActivity() && !next.showsUpstream() && !next.keepsMainline());
        QCOMPARE(next.defaultSelection(), int(HistoryController::Selection::AllCommits));
    }

    void colorsAndFontOfTheCode()
    {
        test->write(u"code.cpp"_s, "int main() { return 0; }\n");
        test->git({u"add"_s, u"code.cpp"_s});
        backend->repository()->refresh();
        QTRY_COMPARE(backend->repository()->stagedCount(), 3);
        backend->repository()->selectStaged(2);
        QTRY_VERIFY(diffText().contains("int main"_L1));
        const auto colors = [this] {
            QSet<QRgb> found;
            auto *document = item(u"diff"_s)->property("textDocument").value<QQuickTextDocument *>()->textDocument();
            for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
                for (const QTextLayout::FormatRange &range : block.layout()->formats()) {
                    found.insert(range.format.foreground().color().rgb());
                }
            }
            return found;
        };
        QTRY_VERIFY(!colors().isEmpty());
        const auto usual = colors();
        backend->setHighlightCode(false);
        QTRY_VERIFY(colors().isEmpty());
        QVERIFY(diffText().contains("int main"_L1));
        backend->setHighlightCode(true);
        QTRY_COMPARE(colors(), usual);

        // Each kind of interface has its own.
        const auto names = [](const QVariantList &choices) {
            QStringList list;
            for (const QVariant &choice : choices) {
                list.append(choice.toMap()[u"value"_s].toString());
            }
            return list;
        };
        const bool dark = item(u"diff"_s)->property("dark").toBool();
        QVERIFY(names(backend->codeSchemes(true)).contains(u"Dracula"_s) && !names(backend->codeSchemes(false)).contains(u"Dracula"_s));
        QVERIFY(names(backend->codeSchemes(false)).contains(u"Solarized Light"_s));
        dark ? backend->setLightCodeScheme(u"Solarized Light"_s) : backend->setDarkCodeScheme(u"Dracula"_s);
        QTest::qWait(50);
        QCOMPARE(colors(), usual);
        dark ? backend->setDarkCodeScheme(u"Dracula"_s) : backend->setLightCodeScheme(u"Solarized Light"_s);
        QTRY_VERIFY(!colors().isEmpty() && colors() != usual);

        // The font only counts if that of the system is not wanted.
        const auto used = [this] {
            return item(u"diff"_s)->property("font").value<QFont>();
        };
        const QFont system = used();
        QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPointSize(30);
        font.setBold(true);
        backend->setCodeFont(font);
        QTest::qWait(50);
        QCOMPARE(used(), system);
        backend->setUsesSystemFont(false);
        QTRY_COMPARE(used().pointSize(), 30);
        QVERIFY(used().bold());
        QTRY_VERIFY(diffText().contains("int main"_L1));
        backend->setSplitDiff(true);
        QTRY_VERIFY(!item(u"diff"_s));
        backend->setSplitDiff(false);
        QTRY_VERIFY(item(u"diff"_s));
        const Backend next;
        QVERIFY(!next.usesSystemFont());
        QCOMPARE(next.codeFont(), backend->codeFont());
        QVERIFY(Backend::fontName(font).endsWith(" 30"_L1));

        // The dialog of KDE
        for (const bool accept : {false, true}) {
            backend->chooseCodeFont(root);
            QTRY_VERIFY(fontDialog() && fontDialog()->isVisible());
            QCOMPARE(fontDialog()->windowHandle()->transientParent(), root);
            QCOMPARE(fontDialog()->font().pointSize(), 30);
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QTest::qWait(500);
                QVERIFY(fontDialog()->grab().save(QString(file).replace(".png"_L1, "-font.png"_L1)));
            }
            QFont other = font;
            other.setPointSize(17);
            fontDialog()->setFont(other, true);
            accept ? fontDialog()->accept() : fontDialog()->reject();
            QCOMPARE(backend->codeFont().pointSize(), accept ? 17 : 30);
            QTRY_VERIFY(!fontDialog());
        }
        QTRY_COMPARE(used().pointSize(), 17);
    }

    void changesOfOtherPrograms()
    {
        RepositoryController *repository = backend->repository();
        QVERIFY(!repository->isWatched());
        repository->refresh();
        QTRY_COMPARE(repository->stagedCount(), 2);
        repository->setWatched(true);
        QTest::qWait(100);
        QSignalSpy refreshed(repository, &RepositoryController::refreshed);
        QTest::qWait(2500);
        QCOMPARE(refreshed.count(), 0); // Looking at it is no change.
        test->git({u"add"_s, u"c.txt"_s});
        QTRY_COMPARE_WITH_TIMEOUT(repository->stagedCount(), 3, 6000);
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"other"_s});
        QTRY_COMPARE_WITH_TIMEOUT(repository->branch(), u"other"_s, 6000);
        QTest::qWait(300);
        refreshed.clear();
        test->git({u"branch"_s, u"feature/deep"_s});
        QTRY_COMPARE_WITH_TIMEOUT(refreshed.count(), 1, 6000);
        test->git({u"update-ref"_s, u"-d"_s, u"refs/heads/feature/deep"_s});
        QTRY_VERIFY_WITH_TIMEOUT(refreshed.count() >= 2, 6000);
        repository->setWatched(false);
    }

    void picturesOfAuthors()
    {
        // Stands for Gravatar
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArrayList requests;
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::red);
        QByteArray png;
        QBuffer buffer(&png);
        image.save(&buffer, "PNG");
        bool hasPicture = true;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                requests.append(socket->readAll());
                const QByteArray body = hasPicture ? png : QByteArray();
                socket->write((hasPicture ? "HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nContent-Type: image/png\r\n" : "HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\n") + QByteArray("Connection: close\r\nContent-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        AuthorPicture::setServer(QUrl("http://127.0.0.1:"_L1 + QString::number(server.serverPort()) + "/avatar/"_L1));

        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"authorPicture"_s));
        QTRY_VERIFY(!backend->history()->commit().isEmpty());
        QTest::qWait(600);
        QVERIFY(requests.isEmpty()); // not without being asked
        backend->setShowAvatars(true);
        QTRY_VERIFY(item(u"authorPicture"_s)->property("isThere").toBool());
        QCOMPARE(requests.size(), 1);
        // The address itself is not sent, only its SHA-256.
        const QByteArray hash = QCryptographicHash::hash("test@example.org", QCryptographicHash::Sha256).toHex();
        QVERIFY(requests.first().startsWith("GET /avatar/" + hash + "?"));
        QVERIFY(!requests.first().contains("example"));
        backend->setShowAvatars(false);
        QTRY_VERIFY(!item(u"authorPicture"_s)->property("isThere").toBool());
        backend->setShowAvatars(true);
        QTRY_VERIFY(item(u"authorPicture"_s)->property("isThere").toBool());
        QCOMPARE(requests.size(), 1); // It is known by now.

        // One who has none is only asked for once.
        hasPicture = false;
        backend->setShowAvatars(false);
        AuthorPicture::setServer(QUrl("http://127.0.0.1:"_L1 + QString::number(server.serverPort()) + "/other/"_L1));
        for (int i = 0; i < 2; ++i) {
            backend->setShowAvatars(true);
            QTRY_COMPARE(requests.size(), 2);
            QTest::qWait(500);
            QVERIFY(!item(u"authorPicture"_s)->property("isThere").toBool());
            backend->setShowAvatars(false);
        }
        QCOMPARE(requests.size(), 2);
    }

    void hidingTheCommit()
    {
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"commits"_s) && item(u"commitView"_s) && item(u"commitView"_s)->height() > 100);
        QTRY_VERIFY(item(u"badges"_s));
        QTest::qWait(300);
        const auto edge = [this] {
            return item(u"commitView"_s)->mapToScene({item(u"commitView"_s)->width() / 4, 0}).toPoint();
        };
        const auto drag = [this](const QPoint &from, const QPoint &to) {
            QTest::mouseMove(root, from);
            QTest::mousePress(root, Qt::LeftButton, {}, from);
            for (int step = 1; step <= 10; ++step) {
                QTest::mouseMove(root, from + (to - from) * step / 10);
                QTest::qWait(10);
            }
            QTest::mouseRelease(root, Qt::LeftButton, {}, to);
        };
        const int bottom = root->height() - 1;
        for (const bool beside : {false, true}) {
            const int width = root->width();
            root->setWidth(1440);
            backend->setHistorySideBySide(beside);
            QTest::qWait(300);
            const auto size = [&] {
                return beside ? item(u"commitView"_s)->width() : item(u"commitView"_s)->height();
            };
            QTRY_VERIFY(size() > 100);
            const auto place = [&] {
                return beside ? item(u"commitView"_s)->mapToScene({0, 200}).toPoint() - QPoint(1, 0) : edge() - QPoint(0, 1);
            };
            drag(place(), beside ? QPoint(root->width() - 1, place().y()) : QPoint(place().x(), bottom));
            QTRY_COMPARE(size(), 0);
            QVERIFY(!backend->history()->showsCommit());
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QTest::qWait(300);
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, beside ? "-hidden-beside.png"_L1 : "-hidden.png"_L1)));
            }
            // The line at the edge brings it back.
            drag(place(), place() - (beside ? QPoint(400, 0) : QPoint(0, 250)));
            QTRY_VERIFY(size() > 200);
            QVERIFY(backend->history()->showsCommit());
            // So does a double click on a commit.
            drag(place(), beside ? QPoint(root->width() - 1, place().y()) : QPoint(place().x(), bottom));
            QTRY_COMPARE(size(), 0);
            QTest::mouseDClick(root, Qt::LeftButton, {}, item(u"cell-author"_s)->mapToScene({5, 5}).toPoint());
            QTRY_VERIFY(size() > 100);
            QTest::qWait(500); // not another double click
            root->setWidth(width);
        }
        backend->setHistorySideBySide(false);
    }

    void mainlineAndHead()
    {
        test->git({u"stash"_s, u"--quiet"_s, u"--include-untracked"_s});
        test->git({u"tag"_s, u"v1"_s});
        test->git({u"update-ref"_s, u"refs/remotes/origin/main"_s, u"HEAD"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"topic"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"On topic"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"On main"_s});
        HistoryController *history = backend->history();
        backend->repository()->refresh();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        // Also with little room
        const int width = root->width();
        root->setWidth(700);
        QTRY_VERIFY(item(u"commits"_s) && item(u"headMark"_s));
        root->setWidth(1440);
        const auto restore = qScopeGuard([this, width] {
            root->setWidth(width);
        });
        QTRY_VERIFY(item(u"headMark"_s));
        const auto count = [this] {
            return item(u"commits"_s)->property("count").toInt();
        };
        history->setRef({});
        QTRY_COMPARE(count(), 3);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-marks.png"_L1)));
        }
        history->setRef(u"refs/heads/main"_s);
        QTRY_COMPARE(count(), 2);
        // It is shown with every branch.
        choose(u"branch"_s, u"topic"_s, u"mainline"_s);
        QTRY_COMPARE(count(), 3);
        QCOMPARE(QString::fromUtf8(git::run(test->path(), {u"config"_s, u"gitg.mainline"_s}).value()), u"refs/heads/topic\n"_s);
        choose(u"branch"_s, u"topic"_s, u"mainline"_s);
        QTRY_COMPARE(count(), 2);
        // Without a branch, there is only HEAD.
        test->git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
        backend->repository()->refresh();
        QTRY_VERIFY(!item(u"headMark"_s));
    }

    void manyBranchesOfACommit()
    {
        for (int i = 1; i <= 8; ++i) {
            test->git({u"branch"_s, u"a-long-name-of-a-branch-%1"_s.arg(i)});
        }
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"cell-subject"_s) && item(u"moreRefs"_s));
        const auto left = [this](const QString &name) {
            return item(name)->mapToScene({}).x();
        };
        const auto right = [this](const QString &name) {
            return item(name)->mapToScene(QPointF(item(name)->width(), 0)).x();
        };
        const int before = root->width();
        for (const int width : {1500, 900, 700}) {
            root->setWidth(width);
            QTRY_COMPARE(root->contentItem()->width(), width);
            QTest::qWait(200);
            // The names, the subject and the author stand beside each other.
            QVERIFY2(right(u"badges"_s) <= left(u"cell-subject"_s) && item(u"headMark"_s), qPrintable(QString::number(width)));
            QVERIFY2(right(u"cell-subject"_s) <= left(u"cell-author"_s), qPrintable(QString::number(width)));
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, u"-refs%1.png"_s.arg(width))));
            }
        }
        root->setWidth(before);
        // Every name is either shown or counted.
        const int count = 9;
        QTRY_COMPARE(item(u"badges"_s)->property("fitting").toInt() + item(u"moreRefs"_s)->property("text").toString().mid(1).toInt(), count);
    }

    void columnsOfTheHistory()
    {
        test->git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--no-edit"_s, u"--author=Else <else@example.org>"_s, u"--date=2020-01-02T12:00:00"_s});
        backend->repository()->refresh();
        HistoryController *history = backend->history();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"cell-subject"_s));
        const auto text = [this](const QString &name) {
            return item(u"cell-"_s + name)->property("text").toString();
        };
        const auto left = [this](const QString &name) {
            return item(u"cell-"_s + name)->mapToScene({0, 0}).x();
        };
        QCOMPARE(history->shownColumns(), QStringList({u"subject"_s, u"author"_s, u"time"_s}));
        QTRY_VERIFY(text(u"time"_s).contains("2020"_L1));
        QCOMPARE(text(u"author"_s), u"Else"_s);
        QVERIFY(!item(u"cell-hash"_s) && !item(u"cell-committer"_s) && !item(u"historyHeader"_s));

        history->showColumn(u"hash"_s, true);
        history->showColumn(u"committer"_s, true);
        history->showColumn(u"commitTime"_s, true);
        history->showColumn(u"author"_s, false);
        QTRY_VERIFY(item(u"cell-hash"_s) && item(u"cell-commitTime"_s) && !item(u"cell-author"_s));
        QCOMPARE(text(u"hash"_s), test->git({u"rev-parse"_s, u"HEAD"_s}).first(10));
        QCOMPARE(text(u"committer"_s), u"Test"_s);
        QVERIFY(!text(u"commitTime"_s).contains("2020"_L1));
        history->showColumn(u"subject"_s, false);
        QVERIFY(item(u"cell-subject"_s));

        QTRY_VERIFY(left(u"hash"_s) > left(u"subject"_s));
        for (int i = 0; i < 9; ++i) {
            history->moveColumn(u"hash"_s, -1); // It stops at the left.
        }
        QCOMPARE(history->columns().first(), u"hash"_s);
        QTRY_VERIFY(item(u"cell-hash"_s) && left(u"hash"_s) < left(u"subject"_s));

        history->setShowsHeader(true);
        QTRY_VERIFY(item(u"historyHeader"_s));
        // The names are above their columns.
        QTRY_COMPARE(item(u"header-committer"_s)->mapToScene({0, 0}).x(), left(u"committer"_s));
        // With little room, they get narrower.
        const int width = root->width();
        const auto restore = qScopeGuard([this, width] {
            root->setWidth(width);
        });
        const auto end = [this](const QString &name) {
            return item(name)->mapToScene({item(name)->width(), 0}).x();
        };
        for (const int next : {root->minimumWidth(), 1440}) {
            root->setWidth(next);
            QTRY_VERIFY(end(u"cell-commitTime"_s) <= end(u"commits"_s) && end(u"cell-commitTime"_s) > end(u"commits"_s) - 40);
            QTRY_COMPARE(item(u"header-commitTime"_s)->mapToScene({0, 0}).x(), left(u"commitTime"_s));
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QTest::qWait(500);
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-columns"_L1 + QString::number(next) + ".png"_L1)));
            }
        }

        Backend next;
        QCOMPARE(next.history()->columns(), history->columns());
        QVERIFY(next.history()->showsHeader());
        // Whatever is in the settings, each column is there once.
        QSettings().setValue("historyColumns"_L1, QStringList{u"time"_s, u"time"_s, u"nonsense"_s, u"-subject"_s});
        QCOMPARE(HistoryController().columns(), QStringList({u"time"_s, u"subject"_s, u"author"_s, u"-committer"_s, u"-commitTime"_s, u"-hash"_s}));
    }

    void settingsAreReset()
    {
        // A second window follows.
        Backend other;
        backend->shareSettings(other);
        other.shareSettings(*backend);
        QSettings().remove("historySelection"_L1); // that of the tests
        test->git({u"config"_s, u"user.name"_s, u"Only Here"_s});
        QSettings().setValue("drafts/x"_L1, u"Draft"_s);
        const QStringList repositories = backend->recentRepositories();
        QVERIFY(!repositories.isEmpty());

        trigger(u"settingsAction"_s);
        QTRY_VERIFY(root->findChild<QQuickItem *>(u"settingsPage"_s));
        auto *page = root->findChild<QQuickItem *>(u"settingsPage"_s);
        QTRY_VERIFY(page->window() && page->window() != root && itemOf(page->window(), u"actionTextSetting"_s));
        const auto setting = [page](const QString &name) {
            return itemOf(page->window(), name);
        };
        QMetaObject::invokeMethod(setting(u"actionTextSetting"_s), "click");
        backend->setLanguage(u"de"_s);
        backend->colorThemes()->setCurrent(u"dark"_s);
        backend->setDateFormat(u"yyyy"_s);
        backend->setStartView(2);
        backend->setSplitDiff(true);
        backend->setTabWidth(4);
        backend->setContextLines(10);
        backend->setShowAvatars(true);
        backend->setHighlightCode(false);
        backend->repository()->setSignOff(true);
        backend->repository()->setMaxPastDays(5);
        backend->history()->showColumn(u"hash"_s, true);
        backend->history()->setCollapseAfter(10);
        QVERIFY(!backend->showActionText() && !other.showActionText());
        QVERIFY(other.repository()->signOff() && other.history()->shownColumns().contains(u"hash"_s));

        // Nothing happens without an answer.
        auto *dialog = page->findChild<QObject *>(u"resetDialog"_s);
        QVERIFY(dialog);
        QMetaObject::invokeMethod(setting(u"resetSettings"_s), "click");
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->property("parent").value<QQuickItem *>()->window(), page->window());
        QVERIFY(!backend->showActionText());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-reset.png"_L1)));
        }
        QMetaObject::invokeMethod(dialog, "close");
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(!backend->showActionText());

        QMetaObject::invokeMethod(setting(u"resetSettings"_s), "click");
        QTRY_VERIFY(dialog->property("opened").toBool());
        QMetaObject::invokeMethod(page->findChild<QObject *>(u"confirmReset"_s), "trigger");
        for (Backend *window : {backend.get(), &other}) {
            QVERIFY(window->showActionText() && window->highlightCode() && !window->showAvatars() && !window->splitDiff());
            QCOMPARE(window->colorThemes()->current(), u"system"_s);
            QCOMPARE(window->dateFormat(), QString());
            QCOMPARE(window->startView(), 0);
            QCOMPARE(window->tabWidth(), 8);
            QCOMPARE(window->contextLines(), 3);
            QVERIFY(!window->repository()->signOff());
            QCOMPARE(window->repository()->maxPastDays(), 365);
            QCOMPARE(window->history()->shownColumns(), QStringList({u"subject"_s, u"author"_s, u"time"_s}));
            QCOMPARE(window->history()->collapseAfter(), 30);
        }
        QCOMPARE(backend->language(), QString());
        // The page shows it, also where the user has changed something before.
        QTRY_VERIFY(setting(u"actionTextSetting"_s) && setting(u"actionTextSetting"_s)->property("checked").toBool());
        QCOMPARE(setting(u"startViewSetting"_s)->property("currentIndex").toInt(), 0);

        // Only what is no setting is left.
        QCOMPARE(test->git({u"config"_s, u"user.name"_s}), u"Only Here\n"_s);
        QCOMPARE(backend->recentRepositories(), repositories);
        QCOMPARE(QSettings().value("drafts/x"_L1).toString(), u"Draft"_s);
        for (const QString &key : QSettings().childKeys()) {
            QVERIFY2(QStringList({u"recentRepositories"_s, u"lastView"_s, u"showStagedChanges"_s, u"foldedRefs"_s, u"showsCommit"_s, u"bodyExpanded"_s, u"filesExpanded"_s, u"showsBlame"_s}).contains(key), qPrintable(key));
        }
        backend->repository()->setWatched(false);
    }

    void commitBesideTheList()
    {
        // The window remembers its size from one run to the next.
        const int width = root->width();
        const auto restore = qScopeGuard([this, width] {
            root->setWidth(width);
        });
        root->setWidth(1440);
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"commits"_s) && item(u"commitView"_s));
        const auto place = [this](const QString &name) {
            return item(name)->mapToScene({0, 0});
        };
        QVERIFY(place(u"commitView"_s).y() > place(u"commits"_s).y() + 50);
        backend->setHistorySideBySide(true);
        QTRY_VERIFY(place(u"commitView"_s).x() > place(u"commits"_s).x() + 200);
        QVERIFY(place(u"commitView"_s).y() < place(u"commits"_s).y() + 50);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-beside.png"_L1)));
        }
        // Without room, it goes below again.
        root->setWidth(root->minimumWidth());
        QTRY_VERIFY(place(u"commitView"_s).y() > place(u"commits"_s).y() + 50);
        QVERIFY(Backend().historySideBySide());
    }

    void languageFromTheSettings()
    {
        const QByteArray before = qgetenv("LANGUAGE");
        const QLocale locale;
        const auto restore = qScopeGuard([&] {
            QSettings().remove("language"_L1);
            language::apply();
            qputenv("LANGUAGE", before);
            QLocale::setDefault(locale);
        });
        Backend &settings = *backend;
        QCOMPARE(settings.language(), QString());
        QVERIFY(!settings.languageNeedsRestart());
        const QVariantList choices = settings.languages();
        QVERIFY(choices.size() >= 2);
        QCOMPARE(choices[0].toMap()[u"value"_s].toString(), QString());
        QCOMPARE(choices[1].toMap()[u"text"_s].toString(), u"English"_s);

        settings.setLanguage(u"en"_s);
        QVERIFY(settings.languageNeedsRestart());
        qputenv("LANGUAGE", "tr");
        language::apply(); // as at the next start
        QVERIFY(!settings.languageNeedsRestart());
        QCOMPARE(qgetenv("LANGUAGE"), "en");
        QCOMPARE(QLocale().language(), QLocale::English);

        // There is no such translation, so nothing changes.
        qputenv("LANGUAGE", "tr");
        QSettings().setValue("language"_L1, u"xx"_s);
        language::apply();
        QCOMPARE(language::current(), QString());
        QCOMPARE(qgetenv("LANGUAGE"), "tr");
    }

    /// Runs in Turkish and alone, since the texts of the first window were English.
    void textsOfTheLibraries()
    {
        if (QLocale().language() != QLocale::Turkish || QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"locale/tr/LC_MESSAGES/libkirigami6_qt.qm"_s).isEmpty()) {
            QSKIP("Needs the Turkish translations of KDE");
        }
        QTest::qWait(500);
        QStringList texts;
        QObjectList objects = root->findChildren<QObject *>();
        QList<QQuickItem *> items{root->contentItem()};
        for (qsizetype i = 0; i < items.size(); ++i) {
            objects.append(items[i]);
            items += items[i]->childItems();
        }
        for (const QObject *object : std::as_const(objects)) {
            texts.append(object->property("text").toString().remove(u'&'));
            texts.append(object->property("tooltip").toString());
        }
        QVERIFY(texts.contains(u"Daha fazla eylem"_s));
        // Not those that the application has too, whose translations may not be installed yet
        for (const QString &text : {u"More Actions"_s, u"Clear search"_s}) {
            QVERIFY2(!texts.contains(text), qPrintable(text));
        }
        // A standard key was only a number in the tooltips.
        QVERIFY(texts.filter(QRegularExpression(u"kısayolu ile"_s)).filter(QRegularExpression(u" \\d+ "_s)).isEmpty());
        QVERIFY(texts.filter(QRegularExpression(u"… \\(\\d+\\)$"_s)).isEmpty());
    }

    void browsingWhileWriting()
    {
        openCommitWindow();
        QVERIFY(!QTest::currentTestFailed());
        QQuickItem *message = item(u"message"_s);
        message->forceActiveFocus();
        QTest::keyClick(commitWindow(), Qt::Key_X);
        QTest::keyClick(commitWindow(), Qt::Key_PageDown, Qt::ControlModifier);
        QTRY_VERIFY(diffText().contains("two b.txt"_L1));
        // c.txt is not staged.
        QTest::keyClick(commitWindow(), Qt::Key_PageDown, Qt::ControlModifier);
        QTest::qWait(100);
        QVERIFY(diffText().contains("two b.txt"_L1));
        QTest::keyClick(commitWindow(), Qt::Key_Y);
        QCOMPARE(backend->repository()->message(), u"xy"_s);
        QTest::keyClick(commitWindow(), Qt::Key_PageUp, Qt::ControlModifier);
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

    void filteringFiles()
    {
        RepositoryController *repository = backend->repository();
        test->write(u"src/other.cpp"_s, "int f(); // new\n");
        test->write(u"src/b.cpp"_s, "x\n");
        repository->refresh();
        QTRY_COMPARE(item(u"files"_s)->property("count").toInt(), 5);
        // The field is always there, so the toolbar has no button for it.
        QVERIFY(item(u"fileSearch"_s) && !button(u"searchButton"_s));
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"fileSearch"_s)->hasActiveFocus());
        item(u"fileSearch"_s)->setProperty("text", u"SRC/"_s);
        QCOMPARE(item(u"files"_s)->property("count").toInt(), 2);
        // A click selects the file that is shown at this place.
        QQuickItem *files = item(u"files"_s);
        files->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Down);
        QTest::keyClick(root, Qt::Key_Down);
        QTRY_COMPARE(repository->diffPath(), u"src/other.cpp"_s);
        // The hidden c.txt must not be staged.
        QTRY_VERIFY(item(u"stageUntracked"_s) && !item(u"stageAll"_s));
        QMetaObject::invokeMethod(item(u"stageUntracked"_s), "clicked");
        QTRY_COMPARE(repository->stagedCount(), 4);
        QCOMPARE(test->git({u"diff"_s, u"--name-only"_s}), u"c.txt\n"_s);
        QTRY_VERIFY(item(u"unstageAll"_s));
        QMetaObject::invokeMethod(item(u"unstageAll"_s), "clicked");
        QTRY_COMPARE(repository->stagedCount(), 2);
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"fileSearch"_s)->hasActiveFocus());
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(item(u"fileSearch"_s)->property("text").toString().isEmpty());
        QCOMPARE(files->property("count").toInt(), 5);
        QVERIFY(files->hasActiveFocus());
    }

    void coloringCode()
    {
        // The comment is open in the new text only.
        test->write(u"d.cpp"_s, "int a;\nint b;\nint c;\n");
        test->commitAll(u"Code"_s);
        test->write(u"d.cpp"_s, "/* int a;\nint b; */\nint c;\n");
        backend->repository()->refresh();
        QTRY_VERIFY(diffText().contains("-int b;"_L1));
        auto *document = item(u"diff"_s)->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        const auto colorOf = [&](const QString &text, int column) {
            const QTextBlock block = document->findBlock(diffText().indexOf(text));
            for (const auto &range : block.layout()->formats()) {
                if (range.start <= column && column < range.start + range.length) {
                    return range.format.foreground().color();
                }
            }
            return QColor();
        };
        QVERIFY(colorOf(u"-int b;"_s, 1).isValid());
        QCOMPARE(colorOf(u"-int b;"_s, 1), colorOf(u" int c;"_s, 1)); // a type
        QCOMPARE(colorOf(u"+int b;"_s, 1), colorOf(u"+/* int a;"_s, 1)); // a comment
        QCOMPARE_NE(colorOf(u"+int b;"_s, 1), colorOf(u"-int b;"_s, 1));
    }

    void coloringLongChanges()
    {
        // Close to the limit up to which code is colored
        QByteArray text;
        while (text.size() < 90'000) {
            text += "    int value = compute(1, \"two\"); // three\n";
        }
        test->write(u"long.cpp"_s, text);
        backend->repository()->refresh();
        QTRY_COMPARE(item(u"files"_s)->property("count").toInt(), 4);
        // The longest time that the window does not answer
        qint64 longest = 0;
        QElapsedTimer since;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] {
            longest = std::max(longest, since.restart());
        });
        since.start();
        timer.start(0);
        item(u"fileSearch"_s)->setProperty("text", u"long"_s);
        item(u"files"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Down);
        QTRY_VERIFY(diffText().size() > 90'000);
        QTest::qWait(300);
        QTest::setBenchmarkResult(longest, QTest::WalltimeMilliseconds);
        QVERIFY(longest < 2000);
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

    void copyingToTheMessage()
    {
        openCommitWindow();
        QVERIFY(!QTest::currentTestFailed());
        item(u"message"_s)->setProperty("text", u"Use "_s);
        item(u"message"_s)->setProperty("cursorPosition", 4);
        // Also only a part of a line
        const int start = int(diffText().indexOf("two"_L1));
        QMetaObject::invokeMethod(item(u"diff"_s), "select", Q_ARG(int, start), Q_ARG(int, start + 3));
        item(u"diff"_s)->forceActiveFocus();
        QTest::keyClick(commitWindow(), Qt::Key_C, Qt::ControlModifier);
        item(u"message"_s)->forceActiveFocus();
        QTest::keyClick(commitWindow(), Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(backend->repository()->message(), u"Use two"_s);
        // Nothing can be done with the change there, so there is no bar below it.
        QVERIFY(!itemOf(commitWindow(), u"diffButtons"_s));
        // The header of a hunk has no code, so its text is taken as it is.
        QCOMPARE(backend->repository()->code(0, 5), u"@@ -1"_s);
    }

    void selectingSeveralFiles()
    {
        RepositoryController *repository = backend->repository();
        for (const QString &name : {u"new1"_s, u"new2"_s, u"new3"_s, u"new4"_s}) {
            test->write(name, "new\n");
        }
        test->write(u"c.txt"_s, "changed\n");
        repository->refresh();
        QQuickItem *files = item(u"files"_s);
        QTRY_COMPARE(files->property("count").toInt(), 7);
        // Staged: a.txt, b.txt (0, 1); unstaged: c.txt (2); then the new files (3 to 6)
        const auto place = [&](int row) {
            QQuickItem *entry = nullptr;
            QMetaObject::invokeMethod(files, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, row));
            // The headings are above the file.
            return entry->mapToScene({100, entry->height() - 10}).toPoint();
        };
        const auto click = [&](int row, Qt::KeyboardModifiers modifiers = {}) {
            QTest::mouseClick(root, Qt::LeftButton, modifiers, place(row));
        };
        using Rows = QList<int>;
        click(3);
        QCOMPARE(repository->chosen(), Rows({3}));
        click(5, Qt::ControlModifier);
        QCOMPARE(repository->chosen(), Rows({3, 5}));
        QTRY_VERIFY(item(u"changesOverview"_s) && item(u"overviewButtons"_s));
        QCOMPARE(repository->overviewFiles()->rowCount(), 2);
        click(5, Qt::ControlModifier); // takes it out
        QCOMPARE(repository->chosen(), Rows({3}));
        QTRY_VERIFY(!item(u"changesOverview"_s));
        // From the unstaged file to a new one, and back over the first; never to a staged one
        click(4);
        click(6, Qt::ShiftModifier);
        QCOMPARE(repository->chosen(), Rows({4, 5, 6}));
        click(0, Qt::ShiftModifier);
        QCOMPARE(repository->chosen(), Rows({2, 3, 4}));
        click(0, Qt::ControlModifier);
        QCOMPARE(repository->chosen(), Rows({0}));
        // With the keys
        click(4);
        QTest::keyClick(root, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(repository->chosen(), Rows({4, 5}));
        QTest::keyClick(root, Qt::Key_Up, Qt::ShiftModifier);
        QTest::keyClick(root, Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(repository->chosen(), Rows({3, 4}));
        QTest::keyClick(root, Qt::Key_Down);
        QCOMPARE(repository->chosen(), Rows({4}));

        // The menu keeps the selection, and is about all of it.
        click(6, Qt::ControlModifier);
        QTest::mouseClick(root, Qt::RightButton, {}, place(4));
        QCOMPARE(repository->chosen(), Rows({4, 6}));
        auto *menu = root->findChild<QObject *>(u"changedFileMenu"_s);
        QTRY_VERIFY(menu && menu->property("opened").toBool());
        QVERIFY(menu->property("several").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-several.png"_L1)));
        }
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(!menu->property("visible").toBool());

        const auto staged = [&] {
            return test->git({u"diff"_s, u"--cached"_s, u"--name-only"_s}).simplified();
        };
        // What the filter hides is not touched.
        item(u"fileSearch"_s)->setProperty("text", u"new4"_s);
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(staged(), u"a.txt b.txt new4"_s);
        item(u"fileSearch"_s)->setProperty("text", QString());
        QTRY_COMPARE(repository->stagedCount(), 3);
        QTRY_COMPARE(repository->chosen(), Rows({5})); // new2 is left

        // Stage and unstage: c.txt and new1
        click(3);
        click(4, Qt::ControlModifier);
        QTRY_VERIFY(item(u"changesOverview"_s));
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(staged(), u"a.txt b.txt c.txt new1 new4"_s);
        QTRY_COMPARE(repository->stagedCount(), 5);
        QTRY_COMPARE(repository->diffPath(), u"new2"_s);
        click(2);
        click(3, Qt::ShiftModifier);
        QTest::keyClick(root, Qt::Key_Space);
        QTRY_COMPARE(staged(), u"a.txt b.txt new4"_s);
        QTRY_COMPARE(repository->stagedCount(), 3);

        // Discarding asks once, and then does it for all of them.
        click(3);
        click(4, Qt::ControlModifier);
        QTRY_VERIFY(item(u"changesOverview"_s));
        QSignalSpy asked(repository, &RepositoryController::discardRequested);
        repository->discardFiles(repository->chosen());
        QCOMPARE(asked.count(), 1);
        QCOMPARE(repository->fileCount(), 7);
        repository->confirmDiscard();
        QTRY_COMPARE(repository->fileCount(), 5);
        QCOMPARE(repository->error(), QString());
        QVERIFY(!QFile::exists(test->path() + "/new1"_L1));
        QVERIFY(test->git({u"diff"_s, u"--name-only"_s}).isEmpty());
    }

    void selectingLines()
    {
        RepositoryController *repository = backend->repository();
        repository->setCurrentIndex(2);
        QTRY_COMPARE(diffText(), u"@@ -1 +1,3 @@\n one\n+two\n+three\n"_s);
        QQuickItem *diff = item(u"diff"_s);
        const auto place = [&](const QString &text, int more = 1) {
            QRectF rect;
            QMetaObject::invokeMethod(diff, "positionToRectangle", Q_RETURN_ARG(QRectF, rect), Q_ARG(int, int(diffText().indexOf(text)) + more));
            return diff->mapToScene(rect.center()).toPoint();
        };
        const auto selected = [&] {
            return diff->property("selectedText").toString().replace(QChar(0x2029), u'\n');
        };
        // A click selects the line, wherever it is, and another one takes that back.
        QTest::mouseClick(root, Qt::LeftButton, {}, place(u"+two"_s) + QPoint(300, 0));
        QCOMPARE(selected(), u"+two"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-lines.png"_L1)));
        }
        QTest::qWait(600); // no double click
        QTest::mouseClick(root, Qt::LeftButton, {}, place(u"+two"_s));
        QCOMPARE(selected(), QString());
        // Only marks the hunk
        QTest::mouseClick(root, Qt::LeftButton, {}, place(u" one"_s));
        QCOMPARE(selected(), QString());
        // From the middle of one line to that of another, upwards
        QTest::mousePress(root, Qt::LeftButton, {}, place(u"+three"_s, 3));
        QTest::mouseMove(root, place(u"+two"_s, 2));
        QTest::mouseRelease(root, Qt::LeftButton, {}, place(u"+two"_s, 2));
        QCOMPARE(selected(), u"+two\n+three"_s);
        // The keys
        QTest::mouseClick(root, Qt::LeftButton, {}, place(u" one"_s));
        QTest::qWait(600);
        QTest::mouseClick(root, Qt::LeftButton, {}, place(u"+two"_s));
        QTest::keyClick(root, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(selected(), u"+two"_s);
        QTest::keyClick(root, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(selected(), u"+two\n+three"_s);
        QTest::keyClick(root, Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(selected(), u"+two"_s);

        // The same beside each other
        backend->setSplitDiff(true);
        QTRY_VERIFY(item(u"diffNew"_s));
        diff = item(u"diffNew"_s);
        QTest::qWait(600);
        QRectF rect;
        QMetaObject::invokeMethod(diff, "positionToRectangle", Q_RETURN_ARG(QRectF, rect), Q_ARG(int, int(diff->property("text").toString().indexOf("two"_L1)) + 1));
        QTest::mouseClick(root, Qt::LeftButton, {}, diff->mapToScene(rect.center()).toPoint());
        QCOMPARE(selected(), u"two"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-lines-split.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(test->git({u"show"_s, u":c.txt"_s}), u"one\ntwo\n"_s);
        backend->setSplitDiff(false);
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
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"two a.txt"_s);
    }

    void shortcutsOfTheMenu()
    {
        // The menu does not show them, but they work.
        const auto *menu = root->findChild<QObject *>(u"menuButton"_s);
        QVERIFY(menu);
        const QQmlListReference entries(const_cast<QObject *>(menu), "children");
        QVERIFY(entries.count() > 8);
        for (qsizetype i = 0; i < entries.count(); ++i) {
            QVERIFY2(entries.at(i)->property("shortcut").value<QKeySequence>().isEmpty(), qPrintable(entries.at(i)->property("text").toString()));
        }
        for (const auto &[keys, name] : {std::pair(QKeySequence::Refresh, u"refreshAction"_s), std::pair(QKeySequence::Open, u"openAction"_s)}) {
            QSignalSpy spy(root->findChild<QObject *>(name), SIGNAL(triggered(QObject *)));
            QVERIFY(spy.isValid());
            QTest::keySequence(root, QKeySequence(keys));
            QTRY_COMPARE(spy.count(), 1);
        }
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
        const int start = int(diffText().indexOf("+last"_L1));
        QMetaObject::invokeMethod(diff, "select", Q_ARG(int, start), Q_ARG(int, start + 5));
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(test->git({u"show"_s, u":a.txt"_s}), QString::fromUtf8(text + "last\n"));
    }

    void messagesOfEarlierCommits()
    {
        RepositoryController *repository = backend->repository();
        const auto text = [this] {
            return item(u"message"_s)->property("text").toString();
        };
        repository->setMessage(u"Second\n\nWith a body"_s);
        repository->setSignOff(true);
        repository->commit();
        QTRY_COMPARE(repository->message(), QString());
        // The commit is taken back, but its message is not lost.
        test->git({u"reset"_s, u"--quiet"_s, u"--soft"_s, u"HEAD~"_s});
        repository->refresh();
        QTRY_COMPARE(repository->stagedCount(), 2);

        openCommitWindow();
        QTRY_COMPARE(repository->pastMessages().size(), 2);
        type(u"new"_s);
        const auto modifiers = Qt::ControlModifier | Qt::ShiftModifier;
        QTest::keyClick(commitWindow(), Qt::Key_PageUp, modifiers);
        QCOMPARE(text(), u"Second\n\nWith a body"_s);
        QTest::keyClick(commitWindow(), Qt::Key_PageUp, modifiers);
        QCOMPARE(text(), u"First"_s);
        QTest::keyClick(commitWindow(), Qt::Key_PageUp, modifiers); // There are no more.
        QCOMPARE(text(), u"First"_s);
        QTest::keyClick(commitWindow(), Qt::Key_PageDown, modifiers);
        QTest::keyClick(commitWindow(), Qt::Key_PageDown, modifiers);
        QCOMPARE(text(), u"new"_s);

        // From the list, with a search
        QTest::keyClick(commitWindow(), Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(item(u"pastMessages"_s));
        QTRY_COMPARE(item(u"pastMessages"_s)->property("count").toInt(), 2);
        type(u"body"_s);
        QTRY_COMPARE(item(u"pastMessages"_s)->property("count").toInt(), 1);
        QTest::keyClick(commitWindow(), Qt::Key_Down);
        QTest::keyClick(commitWindow(), Qt::Key_Return);
        QTRY_COMPARE(text(), u"Second\n\nWith a body"_s);
        QTRY_VERIFY(!item(u"pastMessages"_s));
        QMetaObject::invokeMethod(item(u"message"_s), "undo");
        QMetaObject::invokeMethod(item(u"message"_s), "undo");
        QCOMPARE(text(), u"new"_s);

        // Closing keeps the message.
        QTRY_VERIFY(item(u"message"_s)->hasActiveFocus());
        QTest::keyClick(commitWindow(), Qt::Key_Escape);
        QTRY_VERIFY(!commitWindow()->isVisible());
        QCOMPARE(repository->message(), u"new"_s);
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

    void stagingOneAfterTheOther()
    {
        RepositoryController *repository = backend->repository();
        for (const QString &name : {u"new1"_s, u"new2"_s, u"new3"_s, u"new4"_s}) {
            test->write(name, "new\n");
        }
        repository->refresh();
        QTRY_COMPARE(item(u"files"_s)->property("count").toInt(), 7);
        // Staged: a.txt, b.txt; unstaged: c.txt; then the new files
        repository->setCurrentIndex(4);
        QTRY_COMPARE(repository->diffPath(), u"new2"_s);
        const auto stage = [&](int staged) {
            QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE(repository->stagedCount(), staged);
        };
        stage(3);
        QTRY_COMPARE(repository->diffPath(), u"new3"_s);
        stage(4);
        QTRY_COMPARE(repository->diffPath(), u"new4"_s);
        // It was the last one, so the one before it is next.
        stage(5);
        QTRY_COMPARE(repository->diffPath(), u"new1"_s);
        // No new file is left.
        stage(6);
        QTRY_COMPARE(repository->diffPath(), u"c.txt"_s);
        QCOMPARE(repository->currentIndex(), 6);

        // The same the other way round
        repository->setCurrentIndex(1);
        QTRY_COMPARE(repository->diffPath(), u"b.txt"_s);
        stage(5);
        QTRY_COMPARE(repository->diffPath(), u"new1"_s);
    }

    void stagingAndCommitting()
    {
        RepositoryController *repository = backend->repository();
        QCOMPARE(repository->stagedCount(), 2);
        QVERIFY(QMetaObject::invokeMethod(item(u"unstageAll"_s), "clicked"));
        QTRY_COMPARE(repository->stagedCount(), 0);
        repository->toggle(2);
        QTRY_COMPARE(repository->stagedCount(), 1);

        openCommitWindow();
        QVERIFY(!item(u"commit"_s)->isEnabled());
        item(u"message"_s)->setProperty("text", u"Second"_s);
        QVERIFY(item(u"commit"_s)->isEnabled());
        item(u"message"_s)->forceActiveFocus();
        QTest::keyClick(commitWindow(), Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(!commitWindow()->isVisible());
        QCOMPARE(repository->message(), QString());
        QTRY_COMPARE(repository->stagedCount(), 0);
        QCOMPARE(test->git({u"show"_s, u"--format=%s"_s, u"--name-only"_s}), u"Second\n\nc.txt\n"_s);

        openCommitWindow();
        QVERIFY(!QTest::currentTestFailed());
        repository->setAmend(true);
        QTRY_COMPARE(item(u"message"_s)->property("text").toString(), u"Second"_s);
        QVERIFY(item(u"commit"_s)->isEnabled());
    }

    void failedCommitKeepsTheMessage()
    {
        test->write(u".git/hooks/pre-commit"_s, "#!/bin/sh\necho Not today >&2\nexit 1\n");
        QFile::setPermissions(test->path() + "/.git/hooks/pre-commit"_L1, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        openCommitWindow();
        backend->repository()->setMessage(u"Second"_s);
        backend->repository()->commit();
        QTRY_COMPARE(backend->repository()->error(), u"Not today"_s);
        QCOMPARE(item(u"message"_s)->property("text").toString(), u"Second"_s);
        QTRY_VERIFY(item(u"errorMessage"_s)); // in the window that is still open
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-hook.png"_L1)));
        }
    }

    void history()
    {
        HistoryController *history = backend->history();
        QVERIFY(item(u"allFiles"_s));
        test->git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Second\n\nWith a body"_s});
        test->git({u"tag"_s, u"v1"_s});
        root->requestActivate();
        QTRY_VERIFY(root->isActive());
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(!item(u"allFiles"_s) && item(u"commits"_s));
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);
        const auto subject = [this] {
            return item(u"commitSubject"_s) ? item(u"commitSubject"_s)->property("text").toString() : QString();
        };
        QTRY_COMPARE(subject(), u"Second"_s);
        QCOMPARE(history->files()->rowCount(), 2);
        QCOMPARE(item(u"refs"_s)->property("count").toInt(), 7); // all commits, four headers, main and "Empty" for the stash
        QTRY_VERIFY(item(u"refs-tag"_s)); // Tags are folded at first.
        QMetaObject::invokeMethod(item(u"refs-tag"_s), "clicked");
        QTRY_COMPARE(item(u"refs"_s)->property("count").toInt(), 8);
        QTRY_VERIFY(item(u"refs-branch"_s));
        QMetaObject::invokeMethod(item(u"refs-branch"_s), "clicked");
        QTRY_COMPARE(item(u"refs"_s)->property("count").toInt(), 7);
        // What is empty says so when it is unfolded.
        QVERIFY(!item(u"empty-remote"_s));
        QMetaObject::invokeMethod(item(u"refs-remote"_s), "clicked");
        QTRY_VERIFY(item(u"empty-remote"_s) && !item(u"empty-remote"_s)->isEnabled());
        QMetaObject::invokeMethod(item(u"refs-remote"_s), "clicked");
        QTRY_VERIFY(!item(u"empty-remote"_s));
        QVERIFY(!item(u"diff"_s)); // All files are folded.

        // The files of a commit are opened as they are now, and not if they are gone.
        QDesktopServices::setUrlHandler(u"file"_s, this, "keepOpened");
        const auto restore = qScopeGuard([] {
            QDesktopServices::unsetUrlHandler(u"file"_s);
        });
        const QDir folder(backend->repository()->folder());
        QVERIFY(folder.mkpath(u"deep"_s));
        backend->repository()->openFolderOf(u"deep/a.txt"_s);
        QCOMPARE(m_opened.toLocalFile(), folder.filePath(u"deep"_s));
        backend->repository()->openFolderOf(u"gone/for/ever.txt"_s);
        QCOMPARE(m_opened.toLocalFile(), folder.absolutePath());
        auto *fileMenu = item(u"commitFile"_s)->parentItem()->findChild<QObject *>(u"fileMenu"_s);
        const QString path = fileMenu->property("path").toString();
        QMetaObject::invokeMethod(fileMenu, "open");
        QTRY_VERIFY(fileMenu->property("opened").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-filemenu.png"_L1)));
        }
        QCOMPARE(fileMenu->findChild<QObject *>(u"openFile"_s)->property("enabled").toBool(), folder.exists(path));
        QVERIFY(folder.exists(path));
        QMetaObject::invokeMethod(fileMenu->findChild<QObject *>(u"openFile"_s), "triggered");
        QCOMPARE(m_opened.toLocalFile(), folder.filePath(path));
        QMetaObject::invokeMethod(fileMenu->findChild<QObject *>(u"copyPath"_s), "triggered");
        QCOMPARE(QGuiApplication::clipboard()->text(), path);
        QMetaObject::invokeMethod(fileMenu, "close");
        QTRY_VERIFY(!fileMenu->property("visible").toBool());
        QVERIFY(!backend->repository()->hasFile(u"gone.txt"_s));

        // The body can be folded, too.
        QCOMPARE(item(u"commitBody"_s)->property("text").toString(), u"With a body"_s);
        QMetaObject::invokeMethod(item(u"foldBody"_s), "clicked");
        QTRY_VERIFY(!item(u"commitBody"_s));

        // The keys of the other view work on the files of the commit.
        QTest::keyClick(root, Qt::Key_PageDown, Qt::ControlModifier);
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("+two a.txt"_L1));
        QTest::keyClick(root, Qt::Key_PageDown, Qt::ControlModifier);
        QTRY_VERIFY(history->allExpanded());
        QMetaObject::invokeMethod(item(u"expandAll"_s), "clicked");
        QTRY_VERIFY(!item(u"diff"_s));
        QTest::mouseClick(root, Qt::LeftButton, {}, item(u"commitFile"_s)->mapToScene(QPointF(60, 8)).toPoint());
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("+two a.txt"_L1));
        QMetaObject::invokeMethod(item(u"diff"_s), "selectAll");
        item(u"diff"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"one\ntwo a.txt\n"_s);

        item(u"commits"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Down);
        QTRY_COMPARE(subject(), u"First"_s);
        QCOMPARE(history->files()->rowCount(), 3);

        // Search, by author too
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"historySearch"_s) && item(u"historySearch"_s)->hasActiveFocus());
        for (const char letter : "body"_ba) {
            QTest::keyClick(root, letter);
        }
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 1);
        history->setSearchField(1);
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 0);
        item(u"historySearch"_s)->setProperty("text", QString());
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);

        // A commit from outside appears.
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Third"_s});
        backend->repository()->refresh();
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 3);
        QTRY_COMPARE(subject(), u"Third"_s);
        history->setRef(u"refs/tags/v1"_s);
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);

        // Back, where the same keys are for the staged files again
        QTest::keyClick(root, Qt::Key_1, Qt::ControlModifier);
        QTRY_VERIFY(item(u"allFiles"_s) && !item(u"commits"_s));
        QTRY_VERIFY(diffText().contains("+two\n"_L1));
    }

    void browsingFiles()
    {
        test->write(u"src/deep/code.cpp"_s, "int first;\n\nint " + QByteArray(400, 'x') + ";\n");
        test->write(u"zero.bin"_s, QByteArray("a\0b", 3));
        test->write(u"README.md"_s, "# Read this\n");
        test->commitAll(u"Code"_s);
        test->git({u"branch"_s, u"old"_s});
        test->write(u"src/deep/code.cpp"_s, "int second;\n");
        test->commitAll(u"Later"_s);
        FileBrowser *browser = backend->browser();
        QTest::keyClick(root, Qt::Key_3, Qt::ControlModifier);
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"commits"_s) && !item(u"allFiles"_s));
        QAbstractItemModel *tree = browser->tree();
        const auto names = [tree] {
            QStringList list;
            for (int row = 0; row < tree->rowCount(); ++row) {
                list.append(tree->index(row, 0).data(CommitTreeModel::NameRole).toString());
            }
            return list;
        };
        const auto text = [this] {
            return item(u"diffNew"_s) ? item(u"diffNew"_s)->property("text").toString() : QString();
        };
        const auto lastChange = [browser] {
            return browser->lastChange()[u"subject"_s].toString();
        };
        QTRY_COMPARE(names(), QStringList({u"src"_s, u"a.txt"_s, u"b.txt"_s, u"c.txt"_s, u"README.md"_s, u"zero.bin"_s}));
        // It starts with the file that is there to be read first.
        QTRY_VERIFY(text().endsWith("@@\n# Read this"_L1));
        QCOMPARE(browser->placeName(), u"main"_s);
        QTRY_COMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 4);
        QTRY_COMPARE(lastChange(), u"Code"_s);

        // Down to the folder, into it, and to the file, with the keys alone
        item(u"fileTree"_s)->forceActiveFocus();
        for (int i = 0; i < 4; ++i) {
            QTest::keyClick(root, Qt::Key_Up);
        }
        QCOMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 0);
        QTRY_VERIFY(text().endsWith("@@\ntwo a.txt"_L1)); // The folder has no content of its own.
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_COMPARE(tree->rowCount(), 7);
        QTRY_COMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 0);
        QTest::keyClick(root, Qt::Key_Down);
        QTest::keyClick(root, Qt::Key_Right);
        QTRY_COMPARE(names().mid(0, 4), QStringList({u"src"_s, u"deep"_s, u"code.cpp"_s, u"a.txt"_s}));
        QTRY_COMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 1);
        QTRY_VERIFY(itemOf(root, u"fileTree"_s)->property("count").toInt() == 8);
        QTest::qWait(100);
        QTest::keyClick(root, Qt::Key_Down);
        QTRY_VERIFY(text().endsWith("@@\nint second;"_L1));
        QTRY_COMPARE(lastChange(), u"Later"_s);
        QCOMPARE(item(u"browserPath"_s)->property("text").toString(), u"src/deep/code.cpp"_s);
        QTRY_COMPARE(item(u"lastChange"_s)->property("text").toString(), u"Later"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-files.png"_L1)));
        }

        // Another branch has the same file, as it was then.
        browser->chooseRef(u"refs/heads/old"_s);
        QTRY_VERIFY(text().contains("int first;"_L1));
        QCOMPARE(item(u"filesRef"_s)->property("displayText").toString(), u"old"_s);
        QTRY_COMPARE(tree->rowCount(), 8);
        QTRY_COMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 2);
        QTRY_VERIFY(item(u"splitScrollBar"_s)); // for the long line
        item(u"diffNew"_s)->forceActiveFocus();
        QMetaObject::invokeMethod(item(u"diffNew"_s), "selectAll");
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QVERIFY(QGuiApplication::clipboard()->text().startsWith("int first;\n\nint xxx"_L1));

        // Folding a folder takes all that is in it away, and brings it back.
        browser->toggle(0);
        QCOMPARE(tree->rowCount(), 6);
        browser->toggle(0);
        QTRY_COMPARE(tree->rowCount(), 8);
        browser->open(u"zero.bin"_s);
        QTRY_COMPARE(browser->content()->diffPath(), u"zero.bin"_s);
        QCOMPARE(browser->content()->diffError(), u"This is a binary file"_s);
        browser->toggle(0);

        // A file is found by a part of its path, and shown in the tree afterwards.
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"browserSearch"_s) && item(u"browserSearch"_s)->hasActiveFocus());
        for (const QChar letter : u"DEEP co"_s) {
            QTest::keyClick(root, letter.toLatin1());
        }
        QTRY_COMPARE(browser->found(), QStringList{u"src/deep/code.cpp"_s});
        QTRY_VERIFY(item(u"foundFiles"_s) && !item(u"fileTree"_s));
        QTest::keyClick(root, Qt::Key_Down);
        QTest::keyClick(root, Qt::Key_Down);
        QTRY_VERIFY(text().contains("int first;"_L1));
        trigger(u"searchButton"_s);
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"foundFiles"_s));
        QTRY_COMPARE(item(u"fileTree"_s)->property("currentIndex").toInt(), 2);

        // From the file to its history, and from a commit back to all files as they were then
        HistoryController *history = backend->history();
        browser->chooseRef(u"refs/heads/main"_s);
        QMetaObject::invokeMethod(item(u"fileHistory"_s), "clicked");
        QTRY_VERIFY(item(u"commits"_s) && !item(u"fileTree"_s));
        QTRY_COMPARE(history->commits()->rowCount(), 2);
        QCOMPARE(item(u"historySearch"_s)->property("text").toString(), u"src/deep/code.cpp"_s);
        // Back leads to the file, and the search is gone.
        const auto back = [this] {
            QMetaObject::invokeMethod(item(u"backButton"_s), "clicked");
        };
        back();
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"commits"_s));
        QCOMPARE(browser->path(), u"src/deep/code.cpp"_s);
        QVERIFY(history->searchText().isEmpty());
        QMetaObject::invokeMethod(item(u"fileHistory"_s), "clicked");
        QTRY_VERIFY(item(u"commits"_s) && history->commits()->rowCount() == 2);
        auto *menu = root->findChild<QObject *>(u"commitMenu"_s);
        QVERIFY(menu);
        menu->setProperty("index", 1);
        const QString hash = history->hash(1);
        QMetaObject::invokeMethod(menu->findChild<QObject *>(u"browseFiles"_s), "triggered");
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"commits"_s));
        QTRY_COMPARE(item(u"filesRef"_s)->property("displayText").toString(), hash.first(10) == test->git({u"rev-parse"_s, u"old"_s}).first(10) ? hash.first(10) : QString());
        QTRY_VERIFY(text().contains("int first;"_L1));

        // Back over both steps
        back();
        QTRY_VERIFY(item(u"commits"_s) && item(u"historySearch"_s));
        QCOMPARE(history->searchText(), u"src/deep/code.cpp"_s);
        back();
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"commits"_s));
        QTRY_COMPARE(browser->placeName(), u"main"_s);
        QTRY_VERIFY(text().contains("int second;"_L1));
        // Who chooses a view goes back to the repositories from there.
        QMetaObject::invokeMethod(item(u"fileHistory"_s), "clicked");
        QTRY_VERIFY(item(u"commits"_s));
        trigger(u"showFiles"_s);
        QTRY_VERIFY(item(u"fileTree"_s));
        QCOMPARE(item(u"commitPage"_s)->property("trail").toList().size(), 0);

        // What is not in a branch cannot be shown there.
        test->git({u"rm"_s, u"--quiet"_s, u"src/deep/code.cpp"_s});
        test->commitAll(u"Gone"_s);
        browser->chooseRef(u"refs/heads/main"_s);
        browser->refresh();
        QTRY_COMPARE(browser->path(), u"README.md"_s);
        QTRY_VERIFY(text().endsWith("# Read this"_L1));
    }

    void blame()
    {
        const auto commitAs = [this](const QString &author, const QString &subject, const QString &day) {
            test->git({u"add"_s, u"--all"_s});
            test->git({u"commit"_s, u"--quiet"_s, u"--author"_s, author + " <x@example.org>"_L1, u"-m"_s, subject, u"--date"_s, day + "T12:00:00"_L1});
        };
        QByteArray text;
        for (int i = 0; i < 300; ++i) {
            text += "int value" + QByteArray::number(i) + ";\n";
        }
        test->write(u"old.cpp"_s, text);
        commitAs(u"Ada"_s, u"Add values"_s, u"2025-01-01"_s);
        test->git({u"mv"_s, u"old.cpp"_s, u"code.cpp"_s});
        text.replace("int value3;\nint value4;\n", "long value3;\nlong value4;\n");
        text.replace("int value200;\n", "long value200;\n");
        test->write(u"code.cpp"_s, text);
        commitAs(u"Grace"_s, u"Make some longer"_s, u"2026-01-01"_s);
        FileBrowser *browser = backend->browser();
        QTest::keyClick(root, Qt::Key_3, Qt::ControlModifier);
        QTRY_VERIFY(browser->hasFiles());
        browser->open(u"code.cpp"_s);
        QTRY_VERIFY(item(u"diffNew"_s) && item(u"showBlame"_s));
        QVERIFY(!item(u"blame"_s));
        QMetaObject::invokeMethod(item(u"showBlame"_s), "click");
        QTRY_COMPARE(browser->blameCount(), 5);
        QVERIFY(item(u"showBlame"_s)->property("checked").toBool());
        QCOMPARE(browser->blameBlock(1)[u"author"_s].toString(), u"Grace"_s);
        QCOMPARE(browser->blameBlock(1)[u"first"_s].toInt(), 3);
        QCOMPARE(browser->blameBlock(1)[u"count"_s].toInt(), 2);
        QCOMPARE(browser->blameBlock(1)[u"previousPath"_s].toString(), u"old.cpp"_s);
        QCOMPARE(browser->blameBlock(1)[u"age"_s].toDouble(), 1.0);
        QCOMPARE(browser->blameBlock(0)[u"age"_s].toDouble(), 0.0);
        QVERIFY(browser->blameBlock(0)[u"previousHash"_s].toString().isEmpty());
        QCOMPARE(browser->blameAt(4), 1);
        QCOMPARE(browser->blameAt(5), 2);
        QCOMPARE(browser->blameAt(9999), 4);

        // Each block is level with its lines, also after scrolling, and only those in view exist.
        const auto blocks = [this] {
            QList<QQuickItem *> list;
            for (QQuickItem *child : item(u"blame"_s)->childItems()) {
                if (child->objectName() == "blameBlock"_L1) {
                    list.append(child);
                }
            }
            return list;
        };
        const auto isLevel = [&](QQuickItem *block, int line) {
            QQuickItem *area = item(u"diffNew"_s);
            const int position = int(area->property("text").toString().indexOf(u"value%1;"_s.arg(line)));
            QRectF place;
            QMetaObject::invokeMethod(area, "positionToRectangle", Q_RETURN_ARG(QRectF, place), Q_ARG(int, position));
            return std::abs(area->mapToScene(place.topLeft()).y() - block->mapToScene({}).y()) < 1.5;
        };
        QTRY_COMPARE(blocks().size(), 3);
        QVERIFY(isLevel(blocks()[1], 3));
        QVERIFY(isLevel(blocks()[2], 5));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-blame.png"_L1)));
        }
        QQuickItem *scroller = item(u"blame"_s)->parentItem()->parentItem();
        scroller->setProperty("contentY", blocks()[1]->height() / 2 * 195);
        QTRY_COMPARE(blocks().size(), 3);
        QTRY_VERIFY(isLevel(blocks()[1], 200));

        // To the commit, and to the file as it was before, under its old name
        QMetaObject::invokeMethod(blocks()[1], "clicked");
        auto *menu = root->findChild<QObject *>(u"blameMenu"_s);
        QTRY_VERIFY(menu->property("visible").toBool());
        QMetaObject::invokeMethod(menu, "close");
        QMetaObject::invokeMethod(menu->findChild<QObject *>(u"blameCommit"_s), "triggered");
        QTRY_VERIFY(item(u"commits"_s));
        QTRY_COMPARE(backend->history()->commits()->rowCount(), 1);
        QTRY_COMPARE(backend->history()->commit()[u"subject"_s].toString(), u"Make some longer"_s);
        QTest::keyClick(root, Qt::Key_3, Qt::ControlModifier);
        QMetaObject::invokeMethod(menu->findChild<QObject *>(u"blameBefore"_s), "triggered");
        QTRY_COMPARE(browser->content()->diffPath(), u"old.cpp"_s);
        QTRY_COMPARE(browser->blameCount(), 1);
        QCOMPARE(browser->blameBlock(0)[u"count"_s].toInt(), 300);

        QMetaObject::invokeMethod(item(u"backButton"_s), "clicked");
        QTRY_COMPARE(browser->content()->diffPath(), u"code.cpp"_s);
        QCOMPARE(browser->placeName(), u"main"_s);

        // It stays when another file is chosen, and is remembered.
        browser->open(u"a.txt"_s);
        QTRY_COMPARE(browser->content()->diffPath(), u"a.txt"_s);
        QTRY_COMPARE(browser->blameCount(), 1);
        QVERIFY(FileBrowser().showsBlame());
        QMetaObject::invokeMethod(item(u"showBlame"_s), "click");
        QTRY_VERIFY(!item(u"blame"_s));
        QCOMPARE(browser->blameCount(), 0);
    }

    void periodOfTheHistory()
    {
        HistoryController *history = backend->history();
        const auto count = [this] {
            return item(u"commits"_s) ? item(u"commits"_s)->property("count").toInt() : -1;
        };
        test->git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Old"_s, u"--date"_s, u"2020-01-05T12:00:00"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(count(), 2);
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"historyPeriod"_s) && !item(u"historySince"_s));
        history->setPeriod(1);
        QTRY_COMPARE(count(), 1);
        history->setPeriod(4);
        QTRY_VERIFY(item(u"historySince"_s) && item(u"historyUntil"_s));
        // The order does not matter.
        history->setDays(QDate(2020, 1, 6).startOfDay(), QDate(2020, 1, 5).startOfDay());
        QTRY_COMPARE(history->commit().value(u"subject"_s).toString(), u"Old"_s);
        QCOMPARE(count(), 1);
        QMetaObject::invokeMethod(item(u"historySince"_s), "clicked");
        const auto calendar = [this] {
            return root->findChild<QObject *>(u"calendar"_s);
        };
        QTRY_VERIFY(calendar() && calendar()->property("opened").toBool());
        QCOMPARE(calendar()->property("contentItem").value<QQuickItem *>()->property("selectedDate").toDateTime().toLocalTime().date(), QDate(2020, 1, 5));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(1000);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-dates.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!calendar());
        QTRY_VERIFY(item(u"historySearch"_s));
        // A day that is picked in the calendar
        QMetaObject::invokeMethod(item(u"historyUntil"_s), "clicked");
        QTRY_VERIFY(calendar() && calendar()->property("opened").toBool());
        QMetaObject::invokeMethod(calendar()->property("contentItem").value<QQuickItem *>(), "datePicked", Q_ARG(QDateTime, QDate(2020, 1, 9).startOfDay()));
        QTRY_COMPARE(history->until().date(), QDate(2020, 1, 9));
        QTRY_VERIFY(!calendar());
        // Closing the search shows all commits again.
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"historySearch"_s)->hasActiveFocus());
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item(u"historySearch"_s));
        QCOMPARE(history->period(), 0);
        QTRY_COMPARE(count(), 2);

        // A search from elsewhere is seen in the field.
        history->setSearchField(2);
        history->setSearchText(u"b.txt"_s);
        QTRY_VERIFY(item(u"historySearch"_s));
        QCOMPARE(item(u"historySearch"_s)->property("text").toString(), u"b.txt"_s);
    }

    void filesStayUnfolded()
    {
        QByteArray large;
        for (int i = 0; i < 4000; ++i) {
            large += "x\n";
        }
        test->write(u"large.txt"_s, large);
        test->write(u"small.txt"_s, "small\n");
        test->git({u"add"_s, u"large.txt"_s, u"small.txt"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Second"_s, u"--"_s, u"large.txt"_s, u"small.txt"_s});
        HistoryController *history = backend->history();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(history->files()->rowCount(), 2);
        const auto expanded = [history] {
            int count = 0;
            for (int row = 0; row < history->files()->rowCount(); ++row) {
                count += history->files()->index(row, 0).data(CommitFileModel::ExpandedRole).toBool();
            }
            return count;
        };
        history->setCurrentIndex(1);
        QTRY_COMPARE(history->files()->rowCount(), 3);
        QCOMPARE(expanded(), 0);
        QMetaObject::invokeMethod(item(u"expandAll"_s), "clicked");
        QCOMPARE(expanded(), 3);
        // The next commit follows, but for a file that is too long.
        history->setCurrentIndex(0);
        QTRY_COMPARE(history->files()->rowCount(), 2);
        QCOMPARE(expanded(), 1);
        // Folding a single file is not a wish for all.
        history->setCurrentIndex(1);
        QTRY_COMPARE(history->files()->rowCount(), 3);
        QCOMPARE(expanded(), 3);
        history->setFileExpanded(0, false);
        history->setCurrentIndex(0);
        QTRY_COMPARE(history->files()->rowCount(), 2);
        QCOMPARE(expanded(), 1);
        history->setAllExpanded(false);
        history->setCurrentIndex(1);
        QTRY_COMPARE(history->files()->rowCount(), 3);
        QCOMPARE(expanded(), 0);
        history->setAllExpanded(true);
        QVERIFY(QSettings().value("filesExpanded"_L1).toBool());
    }

    void goingToTheLastFile()
    {
        QByteArray text;
        for (int i = 0; i < 300; ++i) {
            text += "line " + QByteArray::number(i) + '\n';
        }
        for (int i = 0; i < 30; ++i) {
            test->write(u"many/%1.txt"_s.arg(i, 2, 10, QChar(u'0')), text);
        }
        test->git({u"add"_s, u"many"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Many"_s, u"--"_s, u"many"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(backend->history()->files()->rowCount(), 30);
        for (int i = 0; i < 30; ++i) {
            QTest::keyClick(root, Qt::Key_PageDown, Qt::ControlModifier);
        }
        QTRY_VERIFY(backend->history()->allExpanded());
        // The last file is at the top of the view, with its change below it.
        QQuickItem *view = item(u"commitView"_s);
        const auto place = [&] {
            QQuickItem *header = nullptr;
            QList<QQuickItem *> found{view};
            for (qsizetype i = 0; i < found.size(); ++i) {
                if (found[i]->objectName() == "commitFile"_L1 && found[i]->property("text") == u"many/29.txt"_s) {
                    header = found[i];
                }
                found += found[i]->childItems();
            }
            return header ? header->mapToItem(view, QPointF()).y() : -1000;
        };
        QTRY_COMPARE(qRound(place()), 0);
    }

    void longHistory()
    {
        QByteArray stream;
        for (int i = 0; i < 4500; ++i) {
            stream += "commit refs/heads/long\ncommitter T <t@example.org> " + QByteArray::number(1'700'000'000 + i) + " +0000\ndata 1\nx\n";
        }
        QVERIFY(git::run(test->path(), {u"fast-import"_s, u"--quiet"_s}, stream));
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"commits"_s));
        backend->history()->setRef(u"refs/heads/long"_s);
        const auto count = [this] {
            return item(u"commits"_s)->property("count").toInt();
        };
        QTRY_VERIFY(count() >= 1000);
        // The list asks for one page ahead, but not for all of them.
        QTest::qWait(500);
        QVERIFY(count() <= 2000);
        item(u"commits"_s)->forceActiveFocus();
        for (int i = 0; i < 6 && count() < 4500; ++i) {
            const int before = count();
            QTest::keyClick(root, Qt::Key_End);
            QCOMPARE(backend->history()->currentIndex(), before - 1);
            QTRY_VERIFY(count() > before);
        }
        QCOMPARE(count(), 4500);
    }

    void splitView()
    {
        RepositoryController *repository = backend->repository();
        QByteArray before;
        QByteArray after;
        for (int i = 0; i < 60; ++i) {
            const QByteArray number = QByteArray::number(i);
            before += "int a" + number + ";\n";
            after += i == 3 ? "int 漢字😀;\nint more;\n" : i == 50 ? "int far; // " + QByteArray(300, 'x') + '\n' : "int a" + number + ";\n";
        }
        test->write(u"s.cpp"_s, before);
        test->commitAll(u"Code"_s);
        test->write(u"s.cpp"_s, after);
        repository->refresh();
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("+int more;"_L1));

        QMetaObject::invokeMethod(item(u"split"_s), "click");
        QTRY_VERIFY(backend->splitDiff() && !item(u"diff"_s));
        QQuickItem *left = item(u"diffOld"_s);
        QQuickItem *right = item(u"diffNew"_s);
        const auto text = [](const QQuickItem *area) {
            return area->property("text").toString();
        };
        QVERIFY(text(left).contains("\nint a2;\nint a3;\n\nint a4;\n"_L1));
        QVERIFY(text(right).contains(u"\nint a2;\nint 漢字😀;\nint more;\nint a4;\n"_s));
        QCOMPARE(text(left).count(u'\n'), text(right).count(u'\n'));
        // The lines stay beside each other, whatever letters they have.
        QCOMPARE(left->implicitHeight(), right->implicitHeight());
        QTRY_VERIFY(item(u"splitScrollBar"_s));

        root->requestActivate();
        QTRY_VERIFY(root->isActive());

        // Copying leaves out what is only there to fill the place.
        right->forceActiveFocus();
        QMetaObject::invokeMethod(right, "selectAll");
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QVERIFY(QGuiApplication::clipboard()->text().startsWith(u"int a0;\nint a1;\nint a2;\nint 漢字😀;\nint more;\nint a4;\n"_s));
        // Only one side has a selection.
        const int start = int(text(left).indexOf("int a3;"_L1));
        QMetaObject::invokeMethod(left, "select", Q_ARG(int, start), Q_ARG(int, start + 12));
        QTRY_VERIFY(right->property("selectedText").toString().isEmpty());
        left->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"int a3;\nint"_s);

        // Only the removed line is staged, but not the ones that replace it.
        QMetaObject::invokeMethod(left, "select", Q_ARG(int, start), Q_ARG(int, start + 7));
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(test->git({u"diff"_s, u"--cached"_s}).contains("\n-int a3;\n"_L1));
        QVERIFY(!test->git({u"diff"_s, u"--cached"_s}).contains("\n+int"_L1));

        // The same in the history, and remembered
        test->git({u"commit"_s, u"--quiet"_s, u"-am"_s, u"Changed"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(backend->history()->files()->rowCount(), 1);
        backend->history()->setAllExpanded(true);
        QTRY_VERIFY(item(u"diffOld"_s) && text(item(u"diffNew"_s)).contains("int more;"_L1));
        // Both ways to show it have a place, however narrow the window is.
        root->setWidth(root->minimumWidth());
        QTest::qWait(400);
        for (const QString &name : {u"unified"_s, u"split"_s}) {
            const QQuickItem *mode = item(name);
            QVERIFY(mode && mode->mapToScene({mode->width(), 0}).x() <= root->width());
        }
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-split.png"_L1)));
        }
        QVERIFY(Backend().splitDiff());
        QMetaObject::invokeMethod(item(u"unified"_s), "click");
        QTRY_VERIFY(item(u"diff"_s) && !item(u"diffOld"_s));
    }

    void splitInTheWindowOfTheMessage()
    {
        QTRY_VERIFY(diffText().contains("two a.txt"_L1));
        openCommitWindow();
        QTRY_VERIFY(item(u"split"_s));
        QSignalSpy redrawn(itemOf(root, u"diff"_s), SIGNAL(textChanged()));
        QMetaObject::invokeMethod(item(u"split"_s), "click");
        QTRY_VERIFY(item(u"diffNew"_s) && !item(u"diff"_s));
        QTRY_VERIFY(item(u"split"_s)->property("checked").toBool() && !item(u"unified"_s)->property("checked").toBool());
        QTest::qWait(200);
        // The main window stays as it is.
        QVERIFY(itemOf(root, u"diff"_s) && !itemOf(root, u"diffNew"_s));
        QCOMPARE(redrawn.count(), 0);
        QVERIFY(!backend->splitDiff() && backend->splitStagedDiff());
        QVERIFY(Backend().splitStagedDiff()); // It is kept.
        QMetaObject::invokeMethod(item(u"unified"_s), "click");
        QTRY_VERIFY(item(u"diff"_s) && !item(u"diffNew"_s));
        // And the other way round
        backend->setSplitDiff(true);
        QTRY_VERIFY(itemOf(root, u"diffNew"_s));
        QVERIFY(item(u"diff"_s) && !item(u"diffNew"_s));
        // Until something is chosen, both are the same.
        backend->resetSettings();
        QVERIFY(!backend->splitStagedDiff());
        backend->setSplitDiff(true);
        QVERIFY(backend->splitStagedDiff());
        backend->setSplitDiff(false);
    }

    void branches()
    {
        RepositoryController *repository = backend->repository();
        const QString main = repository->branch();
        QCOMPARE(root->title(), repository->name() + " on "_L1 + main);
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        const auto openMenu = [this](const QString &kind, const QString &menu) {
            QTRY_COMPARE(item(u"refs"_s) ? item(u"refs"_s)->property("count").toInt() : 0, 7);
            QTRY_VERIFY(item("refs-"_L1 + kind));
            QTest::qWait(300); // until the list has its place
            const QQuickItem *header = item("refs-"_L1 + kind);
            QTest::mouseClick(root, Qt::RightButton, {}, header->mapToScene(QPointF(header->width() / 2, header->height() / 2)).toPoint());
            QTRY_VERIFY(root->findChild<QObject *>(menu)->property("opened").toBool());
        };
        // The stash has its place also while it is empty.
        openMenu(u"stash"_s, u"stashMenu"_s);
        QVERIFY(root->findChild<QObject *>(u"stashHere"_s)->property("enabled").toBool());
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"stashMenu"_s), "close");
        QTRY_VERIFY(!root->findChild<QObject *>(u"stashMenu"_s)->property("visible").toBool());
        openMenu(u"remote"_s, u"remotesMenu"_s);
        QVERIFY(!root->findChild<QObject *>(u"fetchAll"_s)->property("enabled").toBool()); // There is none.
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-remotes.png"_L1)));
        }
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"remotesMenu"_s), "close");
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"addRemote"_s), "triggered");
        QTRY_VERIFY(item(u"remoteAddress"_s));
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item(u"remoteAddress"_s));
        openMenu(u"branch"_s, u"branchesMenu"_s);
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"branchesMenu"_s), "close");
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"newBranch"_s), "triggered");
        QTRY_VERIFY(item(u"refName"_s) && item(u"refName"_s)->hasActiveFocus());
        for (const char letter : "my new"_ba) {
            QTest::keyClick(root, letter);
        }
        QSignalSpy named(repository, &RepositoryController::named);
        QTest::keyClick(root, Qt::Key_Return);
        // The dialog waits for a better name.
        QTRY_COMPARE(named.count(), 1);
        QTest::qWait(500); // until the menu is gone
        QVERIFY(item(u"refName"_s)->hasActiveFocus());
        QVERIFY(!named.first().first().toString().isEmpty());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-branch.png"_L1)));
        }
        QVERIFY(item(u"refName"_s));
        item(u"refName"_s)->setProperty("text", u"new"_s);
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(repository->branch(), u"new"_s);
        QTRY_VERIFY(!item(u"refName"_s));
        QCOMPARE(root->title(), repository->name() + " on new"_L1);
        QCOMPARE(repository->stagedCount(), 2); // Changes come along.

        // The menu of a branch
        QTRY_COMPARE(item(u"refs"_s)->property("count").toInt(), 8);
        // Only the kinds have an icon, and the branches are indented below theirs.
        qreal kindStart = 0;
        qreal branchStart = 0;
        QList<QQuickItem *> found{item(u"refs"_s)};
        for (qsizetype i = 0; i < found.size(); ++i) {
            const QQuickItem *content = found[i];
            found += content->childItems();
            if (content->objectName() != "refContent"_L1 || !content->isVisible()) {
                continue;
            }
            const auto *icon = content->property("iconItem").value<QQuickItem *>();
            const auto *label = content->property("labelItem").value<QQuickItem *>();
            const qreal start = label->mapToScene({}).x();
            if (icon->isVisible()) {
                kindStart = start;
            } else if (label->property("text").toString() == main) {
                branchStart = start;
            }
        }
        QVERIFY(kindStart > 0 && branchStart > kindStart);
        QVERIFY(item(u"currentMark"_s)); // of the branch that is checked out
        choose(u"branch"_s, main, u"switchToRef"_s);
        QTRY_COMPARE(repository->branch(), main);

        // Deleting asks, and says what would be lost.
        test->git({u"switch"_s, u"--quiet"_s, u"new"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Only here"_s});
        test->git({u"switch"_s, u"--quiet"_s, main});
        repository->refresh();
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);
        auto *question = root->findChild<QObject *>(u"discardDialog"_s);
        choose(u"branch"_s, u"new"_s, u"deleteRef"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(question->property("subtitle").toString().contains("lost: 1"_L1));
        QCOMPARE(question->property("title").toString(), u"Confirm Branch Deletion"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-delete.png"_L1)));
        }
        QMetaObject::invokeMethod(question, "reject");
        QTRY_VERIFY(!question->property("visible").toBool());
        repository->confirmDiscard(); // Nothing is left to confirm.
        QTest::qWait(200);
        QVERIFY(!test->git({u"branch"_s, u"--list"_s, u"new"_s}).isEmpty());
        choose(u"branch"_s, u"new"_s, u"deleteRef"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        repository->confirmDiscard();
        QTRY_COMPARE(item(u"refs"_s)->property("count").toInt(), 7);
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 1);
    }

    void mergeWithConflicts()
    {
        RepositoryController *repository = backend->repository();
        test->git({u"reset"_s, u"--quiet"_s, u"--hard"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"other"_s});
        test->write(u"b.txt"_s, "theirs\n");
        test->write(u"a.txt"_s, "theirs\n");
        test->commitAll(u"Theirs"_s);
        test->git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test->write(u"b.txt"_s, "ours\n");
        test->commitAll(u"Ours"_s);
        repository->refresh();
        repository->setMessage(u"My draft"_s);
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(item(u"refs"_s) ? item(u"refs"_s)->property("count").toInt() : 0, 8);
        auto *question = root->findChild<QObject *>(u"discardDialog"_s);
        choose(u"branch"_s, u"other"_s, u"mergeRef"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(question->property("subtitle").toString().contains(u"“other” into “main”"_s));
        QVERIFY(!repository->isMerging());
        repository->confirmDiscard();
        QMetaObject::invokeMethod(question, "close");

        // The file with the conflict is shown.
        QTRY_COMPARE(repository->conflictCount(), 1);
        QTRY_VERIFY(item(u"allFiles"_s) && item(u"conflictMessage"_s));
        QTRY_COMPARE(repository->diffPath(), u"b.txt"_s);
        QTRY_COMPARE(repository->message(), u"Merge branch 'other'"_s);
        QTRY_COMPARE(repository->pastMessages().value(0).toMap().value(u"text"_s).toString(), u"My draft"_s);
        QVERIFY(!repository->canCommit());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTRY_VERIFY(!question->property("visible").toBool());
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-conflict.png"_L1)));
        }

        // With the marks in it, the file is not staged without a question.
        repository->toggle(repository->currentIndex());
        QTRY_VERIFY(question->property("opened").toBool());
        QMetaObject::invokeMethod(question, "reject");
        QTRY_VERIFY(!question->property("visible").toBool());
        QCOMPARE(repository->conflictCount(), 1);
        test->write(u"b.txt"_s, "ours\n");
        repository->toggle(repository->currentIndex());
        QTRY_COMPARE(repository->conflictCount(), 0);
        QVERIFY(repository->isMerging() && item(u"conflictMessage"_s));
        QTRY_VERIFY(repository->canCommit());
        repository->commit();
        QTRY_VERIFY(!repository->isMerging());
        QTRY_VERIFY(!item(u"conflictMessage"_s));
        QCOMPARE(repository->error(), QString());
        QCOMPARE(test->git({u"log"_s, u"-1"_s, u"--format=%s"_s}).trimmed(), u"Merge branch 'other'"_s);
    }

    void cherryPick()
    {
        RepositoryController *repository = backend->repository();
        HistoryController *history = backend->history();
        test->git({u"reset"_s, u"--quiet"_s, u"--hard"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"other"_s});
        test->write(u"b.txt"_s, "theirs\n");
        test->commitAll(u"Çok: iyi/güzel.."_s);
        const QString hash = test->git({u"rev-parse"_s, u"HEAD"_s}).trimmed();
        test->git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test->write(u"b.txt"_s, "ours\n");
        test->commitAll(u"Ours"_s);
        repository->refresh();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        const auto row = [&] {
            for (int i = 0; i < history->commits()->rowCount(); ++i) {
                if (history->hash(i) == hash) {
                    return i;
                }
            }
            return -1;
        };
        QTRY_VERIFY(row() >= 0);
        history->setCurrentIndex(row());
        QCOMPARE(history->patchName(row()), u"0001-Çok-iyi-güzel.patch"_s);
        QTRY_COMPARE(history->commit()[u"hash"_s].toString(), hash);
        auto *menu = root->findChild<QObject *>(u"commitMenu"_s);
        menu->setProperty("index", row());
        auto *entry = menu->findChild<QObject *>(u"pickCommit"_s);
        QTRY_VERIFY(entry->property("enabled").toBool());
        QCOMPARE(entry->property("text").toString(), u"Cherry-Pick onto “main”…"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QMetaObject::invokeMethod(menu, "popup");
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-pickmenu.png"_L1)));
            QMetaObject::invokeMethod(menu, "close");
        }

        const QString patch = settings->filePath(u"a b.patch"_s);
        repository->savePatch(hash, QUrl::fromLocalFile(patch));
        QTRY_VERIFY(QFile::exists(patch));
        repository->savePatch(hash, QUrl::fromLocalFile(settings->filePath(u"none/x.patch"_s)));
        QTRY_VERIFY(!repository->error().isEmpty());

        auto *question = root->findChild<QObject *>(u"discardDialog"_s);
        const auto confirm = [&] {
            QTRY_VERIFY(question->property("opened").toBool());
            repository->confirmDiscard();
            QMetaObject::invokeMethod(question, "close");
            QTRY_VERIFY(!question->property("visible").toBool());
        };
        QMetaObject::invokeMethod(entry, "triggered");
        confirm();
        QTRY_COMPARE(repository->conflictCount(), 1);
        QTRY_VERIFY(item(u"conflictMessage"_s));
        QTRY_COMPARE(repository->message(), u"Çok: iyi/güzel.."_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-pick.png"_L1)));
        }
        // With our version, nothing is left to commit.
        repository->resolve(repository->currentIndex(), true);
        confirm();
        QTRY_COMPARE(repository->conflictCount(), 0);
        QVERIFY(repository->isPicking() && repository->isMerging() && !repository->canCommit());
        repository->abortMerge();
        confirm();
        QTRY_VERIFY(!repository->isMerging());
        QTRY_VERIFY(!item(u"conflictMessage"_s));
        QCOMPARE(repository->message(), QString());
        QCOMPARE(repository->error(), QString());
    }

    void branchesOfRemotes()
    {
        QTemporaryDir shared;
        test->git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, shared.path()});
        for (const QString &name : {u"origin"_s, u"team"_s, u"their/fork"_s}) {
            test->git({u"remote"_s, u"add"_s, name, shared.path()});
            test->git({u"fetch"_s, u"--quiet"_s, name});
        }
        test->git({u"remote"_s, u"add"_s, u"unused"_s, shared.path()});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        backend->repository()->refresh();
        QTRY_VERIFY(item(u"refs-remote"_s));
        QVERIFY(!item(u"refs-remote/origin"_s)); // folded at first
        QMetaObject::invokeMethod(item(u"refs-remote"_s), "clicked");
        const auto entries = [this] {
            QStringList list;
            for (const QVariant &ref : backend->history()->refs()) {
                const QVariantMap map = ref.toMap();
                if (map[u"kind"_s] == u"remote"_s) {
                    list += map[u"isHeader"_s].toBool() ? map[u"name"_s].toString() + u':' : map.value(u"label"_s, map[u"name"_s]).toString();
                }
            }
            return list;
        };
        QTRY_COMPARE(entries(), QStringList({u"Remotes:"_s, u"origin:"_s, u"main"_s, u"team:"_s, u"main"_s, u"their/fork:"_s, u"main"_s, u"unused:"_s, u"Empty"_s}));
        // Each remote can be folded, and "origin" is marked.
        QTRY_VERIFY(item(u"refs-remote/origin"_s) && item(u"defaultRemote"_s) && item(u"addRemoteButton"_s));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-of-remotes.png"_L1)));
        }
        QCOMPARE(item(u"refs-remote"_s)->height(), item(u"refs-tag"_s)->height());
        QMetaObject::invokeMethod(item(u"refs-remote/team"_s), "clicked");
        QTRY_COMPARE(entries(), QStringList({u"Remotes:"_s, u"origin:"_s, u"main"_s, u"team:"_s, u"their/fork:"_s, u"main"_s, u"unused:"_s, u"Empty"_s}));

        // The menu of a remote is about this one alone.
        test->git({u"push"_s, u"--quiet"_s, shared.path(), u"HEAD:refs/heads/new"_s});
        QTest::qWait(300);
        const QQuickItem *header = item(u"refs-remote/origin"_s);
        QTest::mouseClick(root, Qt::RightButton, {}, header->mapToScene(QPointF(header->width() / 2, header->height() / 2)).toPoint());
        QObject *menu = root->findChild<QObject *>(u"remoteMenu"_s);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("name").toString(), u"origin"_s);
        QVERIFY(root->findChild<QObject *>(u"changeRemoteAddress"_s)->property("enabled").toBool());
        QMetaObject::invokeMethod(menu, "close");
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"fetchRemote"_s), "triggered");
        QTRY_COMPARE(entries().filter(u"new"_s).size(), 1);

        const QQuickItem *add = item(u"addRemoteButton"_s);
        QTest::mouseClick(root, Qt::LeftButton, {}, add->mapToScene(QPointF(add->width() / 2, add->height() / 2)).toPoint());
        QTRY_VERIFY(item(u"remoteAddress"_s));
        QVERIFY(item(u"refs-remote/origin"_s)); // The button did not fold them.
        QTRY_VERIFY(item(u"refName"_s) && item(u"refName"_s)->hasActiveFocus());
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item(u"remoteAddress"_s));
    }

    void upstreamAndRemoteDeletion()
    {
        const QString shared = settings->filePath(u"hub.git"_s);
        test->git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, shared});
        test->git({u"push"_s, u"--quiet"_s, shared, u"HEAD:refs/heads/topic"_s});
        test->git({u"remote"_s, u"add"_s, u"origin"_s, shared});
        test->git({u"fetch"_s, u"--quiet"_s, u"origin"_s});
        RepositoryController *repository = backend->repository();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        repository->refresh();
        QTRY_COMPARE(backend->history()->remoteBranches().size(), 2);
        QTRY_COMPARE(repository->remotes().size(), 1);
        QMetaObject::invokeMethod(item(u"refs-remote"_s), "clicked");
        const auto pictured = [this](const QString &name) {
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QTest::qWait(500);
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, u'-' + name + ".png"_L1)));
            }
        };

        // The one with the same name is suggested.
        choose(u"branch"_s, u"main"_s, u"setUpstream"_s);
        QTRY_VERIFY(item(u"upstreamBranch"_s));
        QCOMPARE(item(u"upstreamBranch"_s)->property("currentText").toString(), u"origin/main"_s);
        pictured(u"upstream"_s);
        QSignalSpy named(repository, &RepositoryController::named);
        QObject *dialog = root->findChild<QObject *>(u"refDialog"_s);
        for (QObject *each : root->findChildren<QObject *>(u"refDialog"_s)) {
            dialog = each->property("opened").toBool() ? each : dialog;
        }
        QMetaObject::invokeMethod(dialog, "submit");
        QTRY_COMPARE(named.count(), 1);
        QCOMPARE(named.first().first().toString(), QString());
        QTRY_COMPARE(repository->upstream(), u"origin/main"_s);
        QTRY_VERIFY(!item(u"upstreamBranch"_s));

        // Deleting there asks first.
        QObject *question = root->findChild<QObject *>(u"discardDialog"_s);
        choose(u"remote"_s, u"origin/topic"_s, u"deleteRemoteBranch"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(question->property("subtitle").toString().contains("origin/topic"_L1));
        pictured(u"deletion"_s);
        QCOMPARE(backend->history()->remoteBranches().size(), 2);
        repository->confirmDiscard();
        QMetaObject::invokeMethod(question, "close");
        QTRY_COMPARE(backend->history()->remoteBranches().size(), 1);
        QCOMPARE(repository->error(), QString());

        // The menu says from where it fetches.
        QTRY_VERIFY(!question->property("visible").toBool());
        QObject *menu = root->findChild<QObject *>(u"refMenu"_s);
        for (const QVariant &ref : backend->history()->refs()) {
            if (ref.toMap()[u"id"_s] == u"refs/heads/main"_s) {
                menu->setProperty("ref", ref);
            }
        }
        QCOMPARE(menu->findChild<QObject *>(u"fetchRefs"_s)->property("text").toString(), u"Fetch from origin"_s);
        QMetaObject::invokeMethod(menu, "popup");
        QTRY_VERIFY(menu->property("opened").toBool());
        pictured(u"menu"_s);
        QMetaObject::invokeMethod(menu, "close");
    }

    void aheadAndBehind()
    {
        QTemporaryDir remote;
        test->git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, remote.path()});
        test->git({u"remote"_s, u"add"_s, u"origin"_s, remote.path()});
        test->git({u"fetch"_s, u"--quiet"_s, u"origin"_s});
        test->git({u"branch"_s, u"--quiet"_s, u"--set-upstream-to=origin/main"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        backend->repository()->refresh();
        QTRY_VERIFY(item(u"refs"_s));
        QTest::qWait(300);
        QVERIFY(!item(u"aheadBehind"_s));
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"More"_s});
        backend->repository()->refresh();
        QTRY_VERIFY(item(u"aheadBehind"_s));
        QCOMPARE(item(u"aheadBehind"_s)->property("text").toString(), u"1 ahead"_s);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-refs.png"_L1)));
        }
    }

    void parentsOfAMerge()
    {
        test->git({u"stash"_s, u"--quiet"_s, u"--include-untracked"_s});
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"side"_s});
        test->write(u"side.txt"_s, "side\n");
        test->commitAll(u"On the side"_s);
        test->git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test->write(u"main.txt"_s, "main\n");
        test->commitAll(u"On main"_s);
        test->git({u"merge"_s, u"--quiet"_s, u"--no-edit"_s, u"side"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        const auto file = [this] {
            const QAbstractItemModel *files = backend->history()->files();
            return files->rowCount() == 1 ? files->index(0, 0).data(files->roleNames().key("path")).toString() : QString();
        };
        QTRY_COMPARE(file(), u"side.txt"_s);
        QTRY_VERIFY(item(u"parent1"_s));
        QVERIFY(item(u"parent0"_s)->property("checked").toBool());
        QVERIFY(item(u"parent0"_s)->property("text").toString().endsWith("On main"_L1));
        if (const QString picture = qEnvironmentVariable("CIVI_SCREENSHOT"); !picture.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(picture).replace(".png"_L1, "-parents.png"_L1)));
        }
        QMetaObject::invokeMethod(item(u"parent1"_s), "click");
        QTRY_COMPARE(file(), u"main.txt"_s);
        QVERIFY(item(u"parent1"_s)->property("checked").toBool());
        QVERIFY(!item(u"parent0"_s)->property("checked").toBool());

        // The next commit has one parent, and the merge starts with the first one again.
        backend->history()->setCurrentIndex(1);
        QTRY_VERIFY(!item(u"parent0"_s));
        backend->history()->setCurrentIndex(0);
        QTRY_COMPARE(file(), u"side.txt"_s);
        QVERIFY(item(u"parent0"_s)->property("checked").toBool());
    }

    void remotes()
    {
        RepositoryController *repository = backend->repository();
        auto *dialog = root->findChild<QObject *>(u"remotesDialog"_s);
        QMetaObject::invokeMethod(dialog, "open");
        QTRY_VERIFY(dialog->property("opened").toBool());
        repository->addRemote(u"origin"_s, u"https://me:secret@example.org/x.git"_s);
        QTRY_VERIFY(item(u"changeRemote"_s));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-remotes.png"_L1)));
        }
        QMetaObject::invokeMethod(item(u"changeRemote"_s), "clicked");
        QTRY_VERIFY(item(u"remoteAddress"_s) && item(u"remoteAddress"_s)->hasActiveFocus());
        QVERIFY(!item(u"refName"_s)->isEnabled());
        item(u"remoteAddress"_s)->setProperty("text", u"/new"_s);
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(repository->remotes().value(0).toMap()[u"url"_s].toString(), u"/new"_s);
        QTRY_VERIFY(!item(u"remoteAddress"_s));

        QTRY_VERIFY(item(u"removeRemote"_s));
        QMetaObject::invokeMethod(item(u"removeRemote"_s), "clicked");
        auto *question = root->findChild<QObject *>(u"discardDialog"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QCOMPARE(repository->remotes().size(), 1);
        repository->confirmDiscard();
        QTRY_COMPARE(repository->remotes().size(), 0);
        QCOMPARE(repository->error(), QString());
    }

    void stash()
    {
        RepositoryController *repository = backend->repository();
        const int files = repository->fileCount();
        auto *dialog = root->findChild<QObject *>(u"stashDialog"_s);
        QVERIFY(dialog && files == 3);
        QMetaObject::invokeMethod(dialog, "ask", Q_ARG(QString, u"stash"_s), Q_ARG(QString, QString()));
        QTRY_VERIFY(item(u"refName"_s) && item(u"refName"_s)->hasActiveFocus());
        for (const char letter : "work"_ba) {
            QTest::keyClick(root, letter);
        }
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-stash.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(repository->fileCount(), 0);
        QTRY_VERIFY(!item(u"refName"_s));
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item(u"refs-stash"_s) && !item(u"empty-stash"_s));
        QCOMPARE(item(u"refs"_s)->property("count").toInt(), 7);
        choose(u"stash"_s, {}, u"popStash"_s);
        QTRY_COMPARE(repository->fileCount(), files);
        QCOMPARE(repository->stagedCount(), 2);
        QTRY_VERIFY(item(u"empty-stash"_s));
        QCOMPARE(item(u"refs"_s)->property("count").toInt(), 7);
    }

    void missingSshKeys()
    {
        using Keys = RemoteController::SshKeys;
        const QString error = u"git@example.org: Permission denied (publickey).\nfatal: Could not read from remote repository."_s;
        QVERIFY(RemoteController::explained(error, Keys::None).startsWith("The SSH agent has no key"_L1));
        QVERIFY(RemoteController::explained(error, Keys::None).endsWith(error));
        QVERIFY(RemoteController::explained(error, Keys::NoAgent).startsWith("No SSH agent"_L1));
        QCOMPARE(RemoteController::explained(error, Keys::Unknown), error);
        QCOMPARE(RemoteController::explained(u"Permission denied"_s, Keys::None), u"Permission denied"_s);
    }

    void pullRequestAfterPushing()
    {
        const QString shared = settings->filePath(u"hub.git"_s);
        test->git({u"init"_s, u"--quiet"_s, u"--bare"_s, u"--initial-branch=main"_s, shared});
        test->git({u"remote"_s, u"add"_s, u"origin"_s, shared});
        QFile hook(shared + "/hooks/post-receive"_L1);
        QVERIFY(QDir().mkpath(shared + "/hooks"_L1) && hook.open(QIODevice::WriteOnly));
        hook.write("#!/bin/sh\necho\necho \"Create a pull request for 'main' by visiting:\"\necho '     https://example.org/pull/new/main'\necho\n");
        hook.close();
        hook.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        RemoteController *remote = backend->remote();
        backend->repository()->refresh();
        QTRY_COMPARE(backend->repository()->remotes().size(), 1);
        const auto push = [&] {
            auto *confirmation = root->findChild<QObject *>(u"discardDialog"_s);
            remote->pushCurrent();
            QTRY_VERIFY(confirmation->property("opened").toBool());
            backend->repository()->confirmDiscard();
            QMetaObject::invokeMethod(confirmation, "close");
            QTRY_VERIFY(!remote->busy() && !confirmation->property("visible").toBool());
        };
        push();
        QCOMPARE(backend->repository()->error(), QString());
        QCOMPARE(remote->requestAddress(), u"https://example.org/pull/new/main"_s);
        QTRY_VERIFY(item(u"requestMessage"_s) && item(u"openRequest"_s));
        // It does not lie over the button to commit.
        const QQuickItem *card = item(u"requestMessage"_s);
        QTRY_VERIFY(card->height() > 0 && card->mapToScene(QPointF(0, card->height())).y() <= item(u"openCommit"_s)->mapToScene({}).y());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-request.png"_L1)));
        }
        FolderHandler opener;
        QDesktopServices::setUrlHandler(u"https"_s, &opener, "open");
        QMetaObject::invokeMethod(item(u"openRequest"_s), "clicked");
        QDesktopServices::unsetUrlHandler(u"https"_s);
        QCOMPARE(opener.url, QUrl(u"https://example.org/pull/new/main"_s));
        QTRY_VERIFY(!item(u"requestMessage"_s));
        // One that says nothing
        QVERIFY(hook.remove());
        test->commitAll(u"More"_s);
        backend->repository()->refresh();
        QTRY_COMPARE(backend->repository()->fileCount(), 0);
        QSignalSpy notices(backend->repository(), &RepositoryController::noticed);
        push();
        QCOMPARE(notices.count(), 1);
        QVERIFY(remote->requestAddress().isEmpty());
    }

    void remoteWithPassword()
    {
        // Instead of ssh: asks as ssh does, and then runs the command here.
        const QString ssh = settings->filePath(u"ssh"_s);
        QFile script(ssh);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(R"sh(#!/bin/sh
[ "$1" = -G ] && exit 1
"$SSH_ASKPASS" "Are you sure you want to continue connecting (yes/no/[fingerprint])? " | grep -qx yes || { echo Unknown host >&2; exit 1; }
[ "$("$SSH_ASKPASS" "me@host's password: ")" = "s3 crët" ] || { echo Permission denied >&2; exit 1; }
for last; do :; done
eval "$last"
)sh");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QString shared = settings->filePath(u"shared.git"_s);
        test->git({u"init"_s, u"--quiet"_s, u"--bare"_s, u"--initial-branch=main"_s, shared});
        test->git({u"config"_s, u"core.sshCommand"_s, ssh});

        RepositoryController *repository = backend->repository();
        RemoteController *remote = backend->remote();
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"stashDialog"_s), "ask", Q_ARG(QString, u"remote"_s), Q_ARG(QString, QString()));
        QTRY_VERIFY(item(u"refName"_s) && item(u"remoteAddress"_s));
        QCOMPARE(item(u"refName"_s)->property("text").toString(), u"origin"_s);
        item(u"remoteAddress"_s)->setProperty("text", "ssh://me@host"_L1 + shared);
        item(u"remoteAddress"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(repository->remotes().value(0).toMap()[u"name"_s].toString(), u"origin"_s);
        QTRY_VERIFY(!item(u"refName"_s));

        // Pushing asks first, then ssh does.
        auto *confirmation = root->findChild<QObject *>(u"discardDialog"_s);
        const auto push = [&] {
            remote->pushCurrent();
            QTRY_VERIFY(confirmation->property("opened").toBool());
            QVERIFY(!remote->busy());
            repository->confirmDiscard();
            QMetaObject::invokeMethod(confirmation, "close");
            QVERIFY(remote->busy());
        };
        const QPointF place = item(u"allFiles"_s)->mapToScene({});
        const qreal height = item(u"allFiles"_s)->height();
        push();
        QTRY_VERIFY(item(u"question"_s));
        QCOMPARE(remote->questionKind(), 2);
        QVERIFY(!item(u"answer"_s) && item(u"remoteMessage"_s));
        const QQuickItem *bar = item(u"remoteMessage"_s);
        // It floats at the bottom, and nothing moves.
        QTRY_VERIFY(bar->height() > 0 && bar->mapToScene(QPointF(0, bar->height())).y() > root->height() - 20);
        QVERIFY(bar->mapToScene({}).y() > root->height() / 2);
        QCOMPARE(item(u"allFiles"_s)->mapToScene({}), place);
        QCOMPARE(item(u"allFiles"_s)->height(), height);
        const QQuickItem *cancel = item(u"cancelRemote"_s);
        QTRY_VERIFY(cancel->mapToScene(QPointF(cancel->width(), 0)).x() > root->width() - 40);
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"questionDialog"_s), "submit");
        QTRY_VERIFY(item(u"answer"_s) && item(u"answer"_s)->hasActiveFocus());
        QCOMPARE(item(u"question"_s)->property("text").toString(), u"Password for me@host"_s);
        QCOMPARE(item(u"answer"_s)->property("echoMode").toInt(), 2); // TextInput.Password
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-password.png"_L1)));
        }
        // It keeps the focus once the dialog has come up.
        auto *dialog = root->findChild<QObject *>(u"questionDialog"_s);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QTest::qWait(100);
        QVERIFY(item(u"answer"_s)->hasActiveFocus());
        item(u"answer"_s)->setProperty("text", u"wrong"_s);
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_VERIFY(!remote->busy());
        QVERIFY2(repository->error().contains("Permission denied"_L1), qPrintable(repository->error()));
        QTRY_VERIFY(!item(u"question"_s));

        push();
        QTRY_COMPARE(remote->questionKind(), 2);
        QTRY_VERIFY(item(u"question"_s));
        remote->answer(u"yes"_s);
        QTRY_COMPARE(remote->questionKind(), 1);
        remote->answer(u"s3 crët"_s);
        QTRY_VERIFY(!remote->busy());
        QCOMPARE(repository->error(), QString());
        QTRY_COMPARE(repository->upstream(), u"origin/main"_s);

        // Without an answer, it ends.
        QTRY_VERIFY(!dialog->property("visible").toBool());
        remote->fetch();
        QTRY_VERIFY(dialog->property("opened").toBool());
        QMetaObject::invokeMethod(dialog, "close");
        QTRY_VERIFY(!remote->busy());
        QVERIFY(!repository->error().isEmpty());
        remote->fetch();
        QTRY_VERIFY(item(u"question"_s) && !remote->question().isEmpty());
        remote->cancel();
        QTRY_VERIFY(!remote->busy());
        QCOMPARE(repository->error(), QString());
        QTRY_VERIFY(!item(u"question"_s));
    }

    void pullAndClone()
    {
        RepositoryController *repository = backend->repository();
        RemoteController *remote = backend->remote();
        const QString shared = settings->filePath(u"shared.git"_s);
        test->git({u"init"_s, u"--quiet"_s, u"--bare"_s, u"--initial-branch=main"_s, shared});
        test->git({u"remote"_s, u"add"_s, u"origin"_s, shared});
        test->git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, u"origin"_s, u"main"_s});
        const TestRepository other;
        other.git({u"pull"_s, u"--quiet"_s, shared, u"main"_s});
        other.write(u"theirs.txt"_s, "theirs\n");
        other.commitAll(u"Theirs"_s);
        other.git({u"push"_s, u"--quiet"_s, shared, u"HEAD:main"_s});
        repository->refresh();
        QTRY_COMPARE(repository->upstream(), u"origin/main"_s);
        const int files = repository->fileCount();
        remote->fetch();
        QTRY_COMPARE(repository->behind(), 1);
        QTRY_VERIFY(!remote->busy());
        // Pulling is in the menu of the current branch.
        trigger(u"showHistory"_s);
        QTRY_VERIFY(item(u"refs"_s) && !backend->history()->refs().isEmpty());
        QObject *menu = root->findChild<QObject *>(u"refMenu"_s);
        QQuickItem *main = nullptr;
        const auto findMain = [&] {
            QList<QQuickItem *> items{item(u"refs"_s)};
            for (int n = 0; n < items.size(); ++n) {
                if (items[n]->property("modelData").toMap()[u"isCurrent"_s].toBool()) {
                    main = items[n];
                }
                items += items[n]->childItems();
            }
            return main != nullptr;
        };
        QTRY_VERIFY(findMain());
        QTest::qWait(200);
        QTest::mouseClick(root, Qt::RightButton, {}, main->mapToScene(QPointF(40, main->height() / 2)).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        const auto *pull = menu->findChild<QQuickItem *>(u"pullRef"_s);
        QTRY_VERIFY(pull->isEnabled() && pull->property("text").toString().contains("(1)"_L1));
        const auto *push = menu->findChild<QQuickItem *>(u"pushRef"_s);
        QTRY_VERIFY(pull->isVisible() && pull->height() > 10 && push->y() >= pull->y() + pull->height());
        QTRY_VERIFY(menu->property("height").toReal() > push->y());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-pull.png"_L1)));
        }
        QMetaObject::invokeMethod(menu, "close");
        choose(u"branch"_s, u"main"_s, u"pullRef"_s);
        QTRY_VERIFY(QFile::exists(test->path() + "/theirs.txt"_L1));
        QTRY_COMPARE(repository->behind(), 0);
        QCOMPARE(repository->fileCount(), files); // Changes stay.
        QCOMPARE(repository->error(), QString());

        repository->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"cloneDialog"_s), "open");
        QTRY_VERIFY(item(u"cloneAddress"_s) && item(u"cloneAddress"_s)->hasActiveFocus());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-clone.png"_L1)));
        }
        root->findChild<QObject *>(u"cloneDialog"_s)->setProperty("parentFolder", QUrl::fromLocalFile(settings->path()));
        item(u"cloneAddress"_s)->setProperty("text", shared);
        QTest::keyClick(root, Qt::Key_Return);
        // It is only added to the list.
        QTRY_COMPARE(backend->recentRepositories().size(), 2);
        QCOMPARE(QFileInfo(backend->recentRepositories().first()).fileName(), u"shared"_s);
        QVERIFY(!repository->isOpen() && item(u"welcomePage"_s));
        repository->openPath(backend->recentRepositories().first());
        QTRY_COMPARE(repository->name(), u"shared"_s);
        QTRY_COMPARE(repository->branch(), u"main"_s);
    }

    void optionsForChanges()
    {
        RepositoryController *repository = backend->repository();
        test->write(u"c.txt"_s, "  one\n");
        repository->refresh();
        repository->setCurrentIndex(2);
        QTRY_VERIFY(diffText().contains("+  one"_L1));
        QVERIFY(repository->canChangeLines());
        QMetaObject::invokeMethod(item(u"openDiffOptions"_s), "clicked");
        QTRY_VERIFY(root->findChild<QObject *>(u"diffOptions"_s));
        auto *menu = root->findChild<QObject *>(u"diffOptions"_s);
        QTRY_VERIFY(menu->property("opened").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-options.png"_L1)));
        }
        QMetaObject::invokeMethod(menu, "close");
        backend->setIgnoreWhitespace(true);
        QTRY_COMPARE(repository->diff(), QString());
        QVERIFY(!repository->canChangeLines());
        QVERIFY(item(u"openDiffOptions"_s) && !item(u"split"_s)); // It can be turned off again.
        // What is not seen is not staged either.
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::qWait(200);
        QCOMPARE(test->git({u"diff"_s, u"--cached"_s, u"--name-only"_s}), u"a.txt\nb.txt\n"_s);
        // Nothing is staged with a text that is no patch.
        test->write(u"c.txt"_s, "  one\ntwo\n");
        repository->refresh();
        QTRY_VERIFY(repository->hasHunks());
        QVERIFY(!repository->canChangeLines());
        repository->toggleLines(0, 0);
        QTest::qWait(200);
        QCOMPARE(test->git({u"diff"_s, u"--cached"_s, u"--name-only"_s}), u"a.txt\nb.txt\n"_s);
        backend->setIgnoreWhitespace(false);
        QTRY_VERIFY(repository->canChangeLines());
        QCOMPARE(repository->error(), QString());

        const qreal tab = item(u"diff"_s)->property("tabStopDistance").toReal();
        backend->setTabWidth(4);
        QVERIFY(qAbs(item(u"diff"_s)->property("tabStopDistance").toReal() - tab / 2) < 1);
        backend->setContextLines(-1);
        QCOMPARE(Backend().contextLines(), -1); // It is kept.

        // An unfolded file of a commit changes, too.
        QByteArray lines;
        for (int i = 0; i < 40; ++i) {
            lines += QByteArray::number(i) + '\n';
        }
        test->write(u"long.txt"_s, lines);
        test->commitAll(u"Long"_s);
        test->write(u"long.txt"_s, lines + "end\n");
        test->commitAll(u"Longer"_s);
        repository->refresh();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        HistoryController *history = backend->history();
        QTRY_COMPARE(history->files()->rowCount(), 1);
        history->setFileExpanded(0, true);
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("\n 0\n"_L1));
        backend->setContextLines(3);
        QTRY_VERIFY(!diffText().contains("\n 0\n"_L1));
        QVERIFY(diffText().contains("+end"_L1));
    }

    void pictures()
    {
        RepositoryController *repository = backend->repository();
        const auto draw = [&](const QString &name, const QSize &size, const QColor &color) {
            QImage image(size, QImage::Format_ARGB32);
            image.fill(Qt::transparent);
            for (int y = 10; y < size.height() - 10; ++y) {
                for (int x = 10; x < size.width() - 10; ++x) {
                    image.setPixelColor(x, y, color);
                }
            }
            QVERIFY(image.save(test->path() + u'/' + name));
        };
        draw(u"0.png"_s, {200, 100}, Qt::red);
        test->write(u"0.svg"_s, "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><rect width='5' height='10'/></svg>\n");
        test->commitAll(u"Pictures"_s);
        draw(u"0.png"_s, {300, 150}, Qt::blue);
        test->write(u"0.svg"_s, "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><rect width='9' height='10'/></svg>\n");
        test->write(u"1.png"_s, "no picture\0at all"_ba);
        repository->refresh();
        QTRY_COMPARE(repository->fileCount(), 3);
        repository->setCurrentIndex(0);
        QTRY_COMPARE(repository->diffPath(), u"0.png"_s);
        QCOMPARE(repository->oldImageSize(), QSize(200, 100));
        QCOMPARE(repository->newImageSize(), QSize(300, 150));
        QVERIFY(repository->newImageInfo().startsWith(u"300 × 150, PNG"_s));
        QTRY_VERIFY(item(u"imageDiff"_s) && item(u"oldImage"_s) && item(u"newImage"_s));
        QVERIFY(!item(u"diff"_s));
        QTest::qWait(300);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-pictures.png"_L1)));
        }
        QMetaObject::invokeMethod(item(u"imagesOverlaid"_s), "clicked");
        QTRY_VERIFY(item(u"overlay"_s) && !item(u"oldImage"_s));
        // On the left the old one, on the right the new one
        const auto colorAt = [&](qreal part) {
            const QQuickItem *overlay = item(u"overlay"_s);
            const QRectF place = overlay->property("place").toRectF();
            const QPointF point = overlay->mapToScene({place.x() + part * place.width(), place.center().y()});
            const QImage picture = root->grabWindow();
            return picture.pixelColor((point * picture.devicePixelRatio()).toPoint());
        };
        QTRY_COMPARE(colorAt(0.4), QColor(Qt::red));
        QCOMPARE(colorAt(0.6), QColor(Qt::blue));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-overlaid.png"_L1)));
        }
        item(u"imageSlider"_s)->setProperty("value", 1.0);
        QTRY_COMPARE(colorAt(0.6), QColor(Qt::red));

        QMetaObject::invokeMethod(item(u"imagesDifference"_s), "clicked");
        QTRY_VERIFY(item(u"imageDifference"_s) && !item(u"overlay"_s));
        const QQuickItem *difference = item(u"imageDifference"_s);
        QVERIFY(!difference->property("isSame").toBool());
        const auto colorInTheMiddle = [&] {
            const QPointF middle = difference->mapToScene(difference->property("place").toRectF().center());
            const QImage picture = root->grabWindow();
            return picture.pixelColor((middle * picture.devicePixelRatio()).toPoint());
        };
        QTRY_COMPARE(colorInTheMiddle(), QColor(Qt::magenta)); // red and blue
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-difference.png"_L1)));
        }
        ImageView same;
        QImage clear(4, 4, QImage::Format_ARGB32);
        clear.fill(Qt::transparent);
        QImage black(4, 4, QImage::Format_ARGB32);
        black.fill(Qt::black);
        same.setProperty("frame", QSize(4, 4));
        same.setProperty("image", clear);
        same.setProperty("other", clear);
        QVERIFY(same.property("isSame").toBool());
        same.setProperty("other", black);
        QVERIFY(!same.property("isSame").toBool());

        // A drawing is text at first.
        repository->setCurrentIndex(1);
        QTRY_COMPARE(repository->diffPath(), u"0.svg"_s);
        QTRY_VERIFY(item(u"diff"_s) && item(u"showImages"_s) && !item(u"imageDiff"_s));
        QMetaObject::invokeMethod(item(u"showImages"_s), "toggle");
        QTRY_VERIFY(item(u"imageDiff"_s) && !item(u"diff"_s));

        // What cannot be read stays a binary file.
        repository->setCurrentIndex(2);
        QTRY_COMPARE(repository->diffPath(), u"1.png"_s);
        QVERIFY(!repository->hasImages());
        QTRY_VERIFY(item(u"diff"_s) && diffText().contains("Binary"_L1));

        // Neither has lines, so the button is about the whole file.
        const auto staged = [&] {
            return test->git({u"diff"_s, u"--cached"_s, u"--name-only"_s}).trimmed();
        };
        for (const QString &name : {u"1.png"_s, u"0.png"_s}) {
            repository->setCurrentIndex(name == "1.png"_L1 ? 2 : 0);
            QTRY_COMPARE(repository->diffPath(), name);
            QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE(repository->stagedCount(), 1);
            QCOMPARE(staged(), name);
            repository->setCurrentIndex(0);
            QTRY_VERIFY(repository->diffPath() == name && repository->diffIsStaged());
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QTest::qWait(300);
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-staged-"_L1 + name)));
            }
            QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE(repository->stagedCount(), 0);
            QCOMPARE(staged(), QString());
        }

        test->remove(u"1.png"_s);
        test->git({u"checkout"_s, u"--quiet"_s, u"0.svg"_s});
        test->commitAll(u"Blue"_s);
        repository->refresh();
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        HistoryController *history = backend->history();
        QTRY_COMPARE(history->files()->rowCount(), 1);
        history->setFileExpanded(0, true);
        QTRY_VERIFY(item(u"oldImage"_s) && item(u"newImage"_s));
        QTest::qWait(300);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-commitpicture.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_3, Qt::ControlModifier);
        backend->browser()->open(u"0.png"_s);
        QTRY_VERIFY(item(u"newImage"_s) && !item(u"oldImage"_s));
    }

    void submodules()
    {
        qputenv("GIT_ALLOW_PROTOCOL", "file");
        const auto cleanup = qScopeGuard([] {
            qunsetenv("GIT_ALLOW_PROTOCOL");
        });
        const TestRepository library;
        library.write(u"lib.txt"_s, "one\n");
        library.commitAll(u"Library"_s);
        test->git({u"submodule"_s, u"--quiet"_s, u"add"_s, library.path(), u"lib"_s});
        test->commitAll(u"Submodule"_s);
        RepositoryController *repository = backend->repository();
        test->write(u"lib/lib.txt"_s, "two\n");
        repository->refresh();
        QTRY_VERIFY(repository->hasSubmodules() && repository->fileCount() == 1);
        QSignalSpy notices(repository, &RepositoryController::noticed);
        repository->toggle(0);
        QCOMPARE(notices.size(), 1);
        QTRY_VERIFY(!item(u"noSubmodules"_s) && !item(u"stageSubmodules"_s) && item(u"noStagedFiles"_s) && item(u"noUnstagedFiles"_s) && item(u"noUntrackedFiles"_s));
        QVERIFY(!repository->canChangeAny({0}));
        // The files that have changed in it are shown.
        const auto changes = [this] {
            return item(u"submoduleView"_s) && item(u"diff"_s) ? diffText() : QString();
        };
        QTRY_VERIFY(changes().contains("+two"_L1));
        test->write(u"lib/lib.txt"_s, "three\n");
        repository->refresh();
        QTRY_VERIFY(changes().contains("+three"_L1));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-changedmodule.png"_L1)));
        }
        // The groups are in the same order, whatever is in them.
        test->write(u"0.txt"_s, "new\n");
        test->write(u"patches/surf.patch"_s, "new\n");
        test->write(u"z.txt"_s, "new\n");
        test->git({u"add"_s, u"z.txt"_s});
        repository->refresh();
        QTRY_COMPARE(repository->fileCount(), 4);
        QTest::qWait(300);
        QStringList paths;
        QList<QQuickItem *> items{item(u"files"_s)};
        for (qsizetype i = 0; i < items.size(); ++i) {
            if (items[i]->objectName() == "filePath"_L1) {
                paths.append(items[i]->property("text").toString());
            }
            items += items[i]->childItems();
        }
        QVERIFY(paths.contains(u"patches/surf.patch"_s)); // with its folder, in one line
        double last = -1;
        for (const QString &name : {u"stagedGroup"_s, u"unstagedGroup"_s, u"noUnstagedFiles"_s, u"untrackedGroup"_s, u"submoduleGroup"_s}) {
            QVERIFY2(item(name), qPrintable(name));
            const double place = item(name)->mapToScene({}).y();
            QVERIFY2(place > last, qPrintable(name));
            last = place;
        }
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-groups.png"_L1)));
        }
        test->git({u"rm"_s, u"--quiet"_s, u"--cached"_s, u"z.txt"_s});
        QFile::remove(test->path() + "/z.txt"_L1);
        QFile::remove(test->path() + "/0.txt"_L1);
        QFile::remove(test->path() + "/patches/surf.patch"_L1);
        QVERIFY(git::run(test->path() + "/lib"_L1, {u"commit"_s, u"--quiet"_s, u"--all"_s, u"-m"_s, u"Better library"_s}));
        repository->refresh();
        // Its history, as far as the commit that is checked out
        HistoryController *history = backend->submodule()->history();
        QTRY_VERIFY(item(u"commits"_s) && item(u"commits"_s)->property("count").toInt() == 1);
        QTRY_COMPARE(history->commit()[u"subject"_s].toString(), u"Better library"_s);
        QCOMPARE(history->files()->rowCount(), 1);
        QVERIFY(item(u"submoduleCommits"_s)->property("text").toString().contains(history->hash(0).left(7)));
        // A newer commit is seen, and one on another branch is not.
        const auto inLibrary = [&](const QStringList &command) {
            return git::run(test->path() + "/lib"_L1, command).has_value();
        };
        QVERIFY(inLibrary({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Even better"_s}));
        repository->refresh();
        QTRY_COMPARE(history->commit()[u"subject"_s].toString(), u"Even better"_s);
        QVERIFY(inLibrary({u"branch"_s, u"later"_s}) && inLibrary({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD^"_s}));
        repository->refresh();
        QTRY_COMPARE(history->commit()[u"subject"_s].toString(), u"Better library"_s);
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 1);
        // Any of the new commits can be staged, and the last ones of them unstaged again.
        QVERIFY(inLibrary({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"later"_s}));
        repository->refresh();
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);
        const QString newest = history->hash(0);
        const QString better = history->hash(1);
        const auto stagedCommit = [&] {
            return test->git({u"rev-parse"_s, u":lib"_s}).trimmed();
        };
        const auto useMenu = [&](int row) {
            QObject *menu = item(u"submoduleView"_s)->findChild<QObject *>(u"commitMenu"_s);
            QVERIFY(menu);
            menu->setProperty("index", row);
            QMetaObject::invokeMethod(menu, "open");
            QTRY_VERIFY(menu->property("opened").toBool());
            QObject *entry = menu->findChild<QObject *>(u"stageCommit"_s);
            QVERIFY(entry && entry->property("visible").toBool());
            QMetaObject::invokeMethod(menu, "close");
            QTRY_VERIFY(!menu->property("visible").toBool());
            QMetaObject::invokeMethod(entry, "triggered");
        };
        useMenu(1);
        QTRY_COMPARE(repository->fileCount(), 2);
        QCOMPARE(stagedCommit(), better);
        repository->setCurrentIndex(1);
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 1); // The rest is not staged.
        QTRY_COMPARE(history->hash(0), newest);
        useMenu(0);
        QTRY_COMPARE(repository->fileCount(), 1);
        QCOMPARE(stagedCommit(), newest);
        repository->setCurrentIndex(0);
        QTRY_VERIFY(repository->diffIsStaged() && item(u"commits"_s) && item(u"commits"_s)->property("count").toInt() == 2);
        useMenu(0);
        QTRY_COMPARE(repository->fileCount(), 2);
        QCOMPARE(stagedCommit(), better);
        repository->setCurrentIndex(0);
        QTRY_VERIFY(repository->diffIsStaged());
        QTRY_VERIFY(history->hash(0) == better && item(u"commits"_s)->property("count").toInt() == 1);
        useMenu(0); // the only one, so nothing is staged then
        QTRY_COMPARE(repository->stagedCount(), 0);
        QTRY_COMPARE(repository->fileCount(), 1);
        QCOMPARE(repository->error(), QString());
        QTRY_COMPARE(item(u"commits"_s)->property("count").toInt(), 2);
        // Another commit can be staged, so it is with the unstaged files, as in gitg.
        QTRY_VERIFY(item(u"stageAll"_s) && item(u"noSubmodules"_s) && !item(u"noUnstagedFiles"_s));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-othercommit.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(repository->stagedCount(), 1);
        // The window for the message shows the same, but changes nothing.
        openCommitWindow();
        QVERIFY(!QTest::currentTestFailed());
        QTRY_VERIFY(itemOf(commitWindow(), u"commits"_s) && itemOf(commitWindow(), u"commits"_s)->property("count").toInt() == 2);
        QObject *menu = itemOf(commitWindow(), u"submoduleView"_s)->findChild<QObject *>(u"commitMenu"_s);
        QMetaObject::invokeMethod(menu, "open");
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(!menu->findChild<QObject *>(u"stageCommit"_s)->property("visible").toBool());
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(!menu->property("visible").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-modulecommit.png"_L1)));
        }
        commitWindow()->close();
        QTRY_VERIFY(!commitWindow()->isVisible());
        QMetaObject::invokeMethod(item(u"unstageAll"_s), "clicked");
        QTRY_COMPARE(repository->stagedCount(), 0);

        auto *dialog = root->findChild<QObject *>(u"submodulesDialog"_s);
        QMetaObject::invokeMethod(dialog, "open");
        QTRY_VERIFY(item(u"submoduleName"_s) && item(u"openSubmodule"_s)->isEnabled());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-submodules.png"_L1)));
        }
        const QString before = repository->submodules().value(0).toMap()[u"state"_s].toString();
        backend->remote()->updateSubmodules();
        auto *question = root->findChild<QObject *>(u"discardDialog"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(!backend->remote()->busy());
        repository->confirmDiscard();
        QMetaObject::invokeMethod(question, "close");
        QTRY_COMPARE(repository->fileCount(), 0);
        QTRY_VERIFY(repository->submodules().value(0).toMap()[u"state"_s].toString() != before);
        QCOMPARE(repository->error(), QString());
        QTRY_VERIFY(item(u"noSubmodules"_s)); // but it still has one

        QMetaObject::invokeMethod(item(u"openSubmodule"_s), "clicked");
        QTRY_COMPARE(repository->name(), u"lib"_s);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QTRY_VERIFY(!repository->hasSubmodules());
    }

    void toolBar()
    {
        const auto rightEnd = [](const QQuickItem *item) {
            return item->mapToScene({item->width(), 0}).x();
        };
        constexpr int IconOnly = 0; // AbstractButton.IconOnly
        // A remote repository adds no buttons.
        test->git({u"remote"_s, u"add"_s, u"origin"_s, u"/nowhere"_s});
        test->git({u"update-ref"_s, u"refs/remotes/origin/main"_s, u"HEAD"_s});
        test->git({u"branch"_s, u"--quiet"_s, u"--set-upstream-to=origin/main"_s});
        QSignalSpy refreshed(backend->repository(), &RepositoryController::refreshed);
        QTest::keyClick(root, Qt::Key_F5);
        QTRY_VERIFY(!refreshed.isEmpty());
        QTRY_VERIFY(!backend->repository()->upstream().isEmpty());
        for (const int width : {1440, 648}) {
            for (const bool text : {true, false}) {
                backend->setShowActionText(text);
                root->setWidth(width);
                QTest::qWait(400);
                for (const QString &name : {u"showChanges"_s, u"showHistory"_s, u"showFiles"_s, u"menuButton"_s}) {
                    QVERIFY2(button(name), qPrintable(name));
                    QVERIFY(rightEnd(button(name)) <= width);
                    if (!text || width > 1400) {
                        QCOMPARE(button(name)->property("display").toInt() == IconOnly, !text);
                    }
                }
                QVERIFY(!button(u"searchButton"_s)); // The changes have their own field.
                QVERIFY(rightEnd(button(u"showHistory"_s)) < rightEnd(button(u"showChanges"_s)));
                QVERIFY(rightEnd(button(u"showChanges"_s)) < rightEnd(button(u"showFiles"_s)));
                QVERIFY(rightEnd(button(u"showFiles"_s)) < rightEnd(button(u"menuButton"_s)));
                QVERIFY(rightEnd(button(u"menuButton"_s)) > width - 20); // Nothing comes after it.
                QTest::mouseClick(root, Qt::LeftButton, {}, button(u"menuButton"_s)->mapToScene(QPointF(10, 10)).toPoint());
                QTest::qWait(400);
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, u"-bar%1%2.png"_s.arg(width).arg(text ? u"t"_s : u"i"_s))));
                }
                QTest::keyClick(root, Qt::Key_Escape);
                QTest::qWait(200);
            }
        }
        // The theme can be changed at the top of the menu, which stays open.
        QTest::mouseClick(root, Qt::LeftButton, {}, button(u"menuButton"_s)->mapToScene(QPointF(10, 10)).toPoint());
        QTRY_VERIFY(item(u"quick-dark"_s));
        QTest::qWait(300);
        QVERIFY(item(u"quick-system"_s)->property("checked").toBool());
        for (const QString &id : {u"dark"_s, u"light"_s, u"system"_s, u"dark"_s}) {
            QQuickItem *choice = item("quick-"_L1 + id);
            QVERIFY(choice);
            QTest::mouseClick(root, Qt::LeftButton, {}, choice->mapToScene(QPointF(choice->width() / 2, choice->height() / 2)).toPoint());
            QTRY_COMPARE(backend->colorThemes()->current(), id);
            QTRY_VERIFY(item("quick-"_L1 + id) && item("quick-"_L1 + id)->property("checked").toBool());
        }
        QVERIFY(!item(u"quick-system"_s)->property("checked").toBool());
        // Another dark theme is the one of this button from then on.
        backend->colorThemes()->setCurrent(u"dracula"_s);
        QTRY_VERIFY(item(u"quick-dark"_s)->property("checked").toBool());
        for (const QString &id : {u"light"_s, u"dark"_s}) {
            QMetaObject::invokeMethod(item("quick-"_L1 + id), "click");
        }
        QCOMPARE(backend->colorThemes()->current(), u"dracula"_s);
        QTRY_VERIFY(item(u"diff"_s)->property("dark").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-quickdark.png"_L1)));
        }
        backend->colorThemes()->setCurrent(u"system"_s);
        QTest::keyClick(root, Qt::Key_Escape);
        QTest::qWait(200);
        QVERIFY(!Backend().showActionText()); // It is kept.
        // The buttons below the change always have text.
        const double width = item(u"openCommit"_s)->width();
        backend->setShowActionText(true);
        QTest::qWait(200);
        QCOMPARE(item(u"openCommit"_s)->width(), width);
        QMetaObject::invokeMethod(item(u"openCommit"_s), "clicked");
        QTRY_VERIFY(commitWindow() && commitWindow()->isVisible());
    }

    void buttonsBelowTheDiff()
    {
        // c.txt is not staged, so all of them are there.
        backend->repository()->setCurrentIndex(2);
        QTRY_VERIFY(diffText().contains("three"_L1));
        const auto visibleButtons = [&] {
            QList<QQuickItem *> buttons;
            QList<QQuickItem *> found{item(u"diffButtons"_s)};
            for (qsizetype i = 0; i < found.size(); ++i) {
                if (found[i]->isVisible() && found[i]->property("action").value<QObject *>()) {
                    buttons.append(found[i]);
                }
                found += found[i]->childItems();
            }
            std::ranges::sort(buttons, {}, [](const QQuickItem *button) { return button->mapToScene({}).x(); });
            return buttons;
        };
        for (const bool selected : {false, true}) {
            if (selected) {
                QMetaObject::invokeMethod(item(u"diff"_s), "selectAll");
            }
            for (const int width : {1440, 1100, 900, 760, 648}) {
                root->setWidth(width);
                QTest::qWait(300);
                const QList<QQuickItem *> buttons = visibleButtons();
                QCOMPARE(buttons.size(), 2);
                const QRectF bar = item(u"diffButtons"_s)->mapRectToScene(item(u"diffButtons"_s)->boundingRect());
                const QQuickItem *commit = item(u"openCommit"_s);
                QList<QRectF> places{commit->mapRectToScene(commit->boundingRect())};
                for (const QQuickItem *button : buttons) {
                    const QRectF place = button->mapRectToScene(button->boundingRect());
                    QVERIFY(std::ranges::none_of(places, [&](const QRectF &other) { return other.intersects(place); }));
                    QVERIFY(bar.contains(place) && bar.right() <= width && bar.bottom() <= root->height());
                    QCOMPARE(button->property("display").toInt(), 1 /* only the text */);
                    places.append(place);
                }
                // Committing is at the edge and staging beside it; what has no room goes below.
                QVERIFY(places.first().right() > width - 20);
                const auto stage = std::ranges::find_if(buttons, [this](const QQuickItem *button) {
                    return button->property("text").toString().remove(u'&') == backend->i18n(u"Stage Selection"_s);
                });
                QVERIFY(stage != buttons.end());
                const QRectF staging = (*stage)->mapRectToScene((*stage)->boundingRect());
                QCOMPARE(staging.y(), places.first().y());
                QVERIFY(staging.right() > places.first().left() - 20);
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, u"-below%1%2.png"_s.arg(width).arg(selected))));
                }
            }
        }
    }

    void themesInWelcomeMenu()
    {
        QMetaObject::invokeMethod(item(u"backButton"_s), "clicked");
        QTRY_VERIFY(item(u"welcomePage"_s) && !backend->repository()->isOpen());
        QTest::qWait(500);
        // The toolbar of this page is made by Kirigami. An earlier page can still have such an action.
        QQuickItem *menu = nullptr;
        QList<QQuickItem *> found{root->contentItem()};
        for (int i = 0; i < found.size() && !menu; ++i) {
            const auto *action = found[i]->property("action").value<QObject *>();
            if (found[i]->isVisible() && action && action->objectName() == "welcomeMenu"_L1) {
                menu = found[i];
            }
            found += found[i]->childItems();
        }
        QVERIFY(menu);
        QTest::mouseClick(root, Qt::LeftButton, {}, menu->mapToScene(QPointF(10, 10)).toPoint());
        QTRY_VERIFY(item(u"quick-light"_s));
        QTest::qWait(300);
        const QQuickItem *light = item(u"quick-light"_s);
        QTest::mouseClick(root, Qt::LeftButton, {}, light->mapToScene(QPointF(light->width() / 2, light->height() / 2)).toPoint());
        QTRY_COMPARE(backend->colorThemes()->current(), u"light"_s);
        QTRY_VERIFY(item(u"quick-light"_s) && item(u"quick-light"_s)->property("checked").toBool());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(400);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-quickwelcome.png"_L1)));
        }
        backend->colorThemes()->setCurrent(u"system"_s);
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item(u"quick-light"_s));
    }

    void backAndDefaultView()
    {
        RepositoryController *repository = backend->repository();
        const auto reopen = [&] {
            QMetaObject::invokeMethod(item(u"backButton"_s), "clicked");
            QTRY_VERIFY(item(u"welcomePage"_s) && !repository->isOpen());
            repository->openPath(test->path());
            QTRY_VERIFY(repository->isOpen());
        };
        // The last view is remembered, also for the next start.
        trigger(u"showHistory"_s);
        QTRY_VERIFY(item(u"commits"_s) && item(u"refs"_s) && !item(u"allFiles"_s));
        QCOMPARE(Backend().lastView(), 2);
        reopen();
        QTRY_VERIFY(item(u"commits"_s) && item(u"refs"_s) && !item(u"allFiles"_s));
        QTRY_VERIFY(backend->history()->commits()->rowCount() > 0);
        // Conflicts are shown among the changes, but that is not what the user has chosen.
        Q_EMIT repository->conflicted();
        QTRY_VERIFY(item(u"allFiles"_s) && !item(u"commits"_s));
        QCOMPARE(backend->lastView(), 2);
        // Or it is always the same one.
        backend->setStartView(int(Backend::StartView::Changes));
        QCOMPARE(Backend().startView(), 1);
        reopen();
        QTRY_VERIFY(item(u"allFiles"_s) && !item(u"commits"_s) && !item(u"refs"_s));
        backend->setStartView(int(Backend::StartView::History));
        trigger(u"showChanges"_s);
        reopen();
        QTRY_VERIFY(item(u"commits"_s) && !item(u"allFiles"_s));
        backend->setStartView(int(Backend::StartView::Files));
        reopen();
        QTRY_VERIFY(item(u"fileTree"_s) && !item(u"commits"_s));
        // The buttons do not move when the view changes. Those of the page before go a little later.
        QTRY_VERIFY(button(u"showFiles"_s));
        QTest::qWait(300);
        QVERIFY(item(u"browserSearch"_s) && !button(u"searchButton"_s)); // The field is always there.
        const double place = button(u"showFiles"_s)->mapToScene({}).x();
        trigger(u"showHistory"_s);
        QTRY_VERIFY(item(u"commits"_s) && !item(u"fileTree"_s));
        QTest::qWait(300);
        QCOMPARE(button(u"showFiles"_s)->mapToScene({}).x(), place);
        QVERIFY(button(u"searchButton"_s)->mapToScene({}).x() < place);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-refs.png"_L1)));
            repository->close();
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-welcome.png"_L1)));
        }
    }

    void dialogs()
    {
        const std::pair<QString, QString> dialogs[] = {{u"aboutAction"_s, u"aboutPage"_s}, {u"settingsAction"_s, u"settingsPage"_s}, {u"shortcutsAction"_s, u"shortcutsPage"_s}};
        for (const auto &[action, name] : dialogs) {
            trigger(action);
            QTRY_VERIFY(root->findChild<QQuickItem *>(name));
            auto *page = root->findChild<QQuickItem *>(name);
            QTRY_VERIFY(page->window() && page->window() != root && page->window()->isVisible());
            if (name == "settingsPage"_L1) {
                QTRY_VERIFY(itemOf(page->window(), u"languageSetting"_s));
                QVERIFY(!itemOf(page->window(), u"theme-dracula"_s));
                QVERIFY(!backend->repository()->signOff());
                QVERIFY(!itemOf(page->window(), u"signOffSetting"_s));
                QMetaObject::invokeMethod(itemOf(page->window(), u"dateSetting"_s), "activated", Q_ARG(int, 0));
                QVERIFY(!itemOf(page->window(), u"customDate"_s));
                backend->setDateFormat(u"dd/MM"_s);
                itemOf(page->window(), u"settingsTabs"_s)->setProperty("currentIndex", 1);
                QTRY_VERIFY(itemOf(page->window(), u"schemeSetting"_s) && itemOf(page->window(), u"contextSetting"_s));
                QVERIFY(!itemOf(page->window(), u"fontSetting"_s));
                QMetaObject::invokeMethod(itemOf(page->window(), u"systemFontSetting"_s), "click");
                QVERIFY(!backend->usesSystemFont());
                QTRY_VERIFY(itemOf(page->window(), u"fontSetting"_s));
                QMetaObject::invokeMethod(itemOf(page->window(), u"fontSetting"_s), "click");
                QTRY_VERIFY(fontDialog() && fontDialog()->isVisible());
                QCOMPARE(fontDialog()->windowHandle()->transientParent(), page->window());
                fontDialog()->reject();
                QTRY_VERIFY(!fontDialog());
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settingschanges.png"_L1)));
                }
                QMetaObject::invokeMethod(itemOf(page->window(), u"highlightSetting"_s), "click");
                QVERIFY(!backend->highlightCode());
                QTRY_VERIFY(!itemOf(page->window(), u"schemeSetting"_s));
                backend->setHighlightCode(true);
                itemOf(page->window(), u"settingsTabs"_s)->setProperty("currentIndex", 2);
                QTRY_VERIFY(itemOf(page->window(), u"signOffSetting"_s) && !itemOf(page->window(), u"languageSetting"_s));
                QVERIFY(!itemOf(page->window(), u"subjectColumnSetting"_s));
                QMetaObject::invokeMethod(itemOf(page->window(), u"subjectGuideSetting"_s), "click");
                QVERIFY(backend->showSubjectGuide());
                QTRY_VERIFY(itemOf(page->window(), u"subjectColumnSetting"_s));
                QVERIFY(itemOf(page->window(), u"spellingLanguageSetting"_s));
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settingscommits.png"_L1)));
                }
                QMetaObject::invokeMethod(itemOf(page->window(), u"signOffSetting"_s), "click");
                QVERIFY(backend->repository()->signOff());
                QQuickItem *tabs = itemOf(page->window(), u"settingsTabs"_s);
                // The tabs stay above the settings when the window gets larger.
                // They are as wide as these, with and without a scroll bar.
                const auto checkEdges = [&](const QString &setting) {
                    const auto matches = [&] {
                        const QQuickItem *item = itemOf(page->window(), setting);
                        const double left = tabs->mapToScene({0, 0}).x();
                        return item && std::abs(item->mapToScene({0, 0}).x() - left) < 3 && std::abs(item->mapToScene({item->width(), 0}).x() - left - tabs->width()) < 3;
                    };
                    QTRY_VERIFY(matches());
                };
                for (const auto &[tab, setting] : {std::pair(0, u"actionTextSetting"_s), std::pair(1, u"highlightSetting"_s), std::pair(3, u"headerSetting"_s)}) {
                    tabs->setProperty("currentIndex", tab);
                    checkEdges(setting);
                }
                tabs->setProperty("currentIndex", 2);
                const int width = page->window()->width();
                page->window()->setWidth(1800);
                const auto middle = [](const QQuickItem *item) {
                    return item->mapToScene({item->width() / 2, 0}).x();
                };
                QTRY_VERIFY(page->window()->contentItem()->width() == 1800 && std::abs(middle(tabs) - 900) < 2);
                checkEdges(u"signOffSetting"_s);
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settingswide.png"_L1)));
                }
                page->window()->setWidth(width);
                QCOMPARE(tabs->property("count").toInt(), 6);
                backend->setDateFormat({});
                tabs->setProperty("currentIndex", 0);
                QTRY_VERIFY(itemOf(page->window(), u"languageSetting"_s));
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settingsgeneral.png"_L1)));
                }
                // The general settings need no scrolling, and each tab starts at its top.
                auto *flickable = page->property("flickable").value<QQuickItem *>();
                const auto top = [flickable] {
                    return flickable->property("originY").toDouble() - flickable->property("topMargin").toDouble();
                };
                const auto isWhole = [flickable] {
                    return flickable->property("contentHeight").toDouble() + flickable->property("topMargin").toDouble() + flickable->property("bottomMargin").toDouble() <= flickable->height() + 1;
                };
                QTRY_VERIFY(isWhole());
                const int height = page->window()->height();
                page->window()->setHeight(400);
                QTRY_VERIFY(!isWhole());
                flickable->setProperty("contentY", top() + 100);
                tabs->setProperty("currentIndex", 3);
                page->window()->setHeight(height);
                QTRY_VERIFY(itemOf(page->window(), u"mainlineSetting"_s) && !itemOf(page->window(), u"signOffSetting"_s));
                QVERIFY(itemOf(page->window(), u"collapseAfterSetting"_s));
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settingshistory.png"_L1)));
                }
                QTRY_VERIFY(itemOf(page->window(), u"moveUp-hash"_s));
                const auto clickBox = [page] {
                    const QQuickItem *box = itemOf(page->window(), u"showColumn-hash"_s);
                    QVERIFY(box && box->mapToScene({0, box->height()}).y() < page->window()->height());
                    QTest::mouseClick(page->window(), Qt::LeftButton, {}, box->mapToScene({10, box->height() / 2}).toPoint());
                };
                QMetaObject::invokeMethod(itemOf(page->window(), u"moveUp-hash"_s), "click");
                QCOMPARE(backend->history()->columns().indexOf(u"-hash"_s), 4);
                QTest::qWait(100); // until it is at its new place
                clickBox();
                QCOMPARE(backend->history()->columns().indexOf(u"hash"_s), 4);
                QTRY_VERIFY(itemOf(page->window(), u"showColumn-hash"_s)->property("checked").toBool());
                QVERIFY(!itemOf(page->window(), u"showColumn-commitTime"_s)->property("checked").toBool());
                clickBox();
                QCOMPARE(backend->history()->columns().indexOf(u"-hash"_s), 4);
                QMetaObject::invokeMethod(itemOf(page->window(), u"collapseSetting"_s), "click");
                QVERIFY(!backend->history()->collapsesLines());
                QTRY_VERIFY(!itemOf(page->window(), u"collapseAfterSetting"_s));
                page->window()->setHeight(400);
                tabs->setProperty("currentIndex", 4);
                QTRY_COMPARE(flickable->property("contentY").toDouble(), top());
                page->window()->setHeight(height);
                QTRY_VERIFY(itemOf(page->window(), u"theme-dracula"_s) && !itemOf(page->window(), u"signOffSetting"_s));
                QMetaObject::invokeMethod(itemOf(page->window(), u"theme-dracula"_s), "click");
                QTRY_COMPARE(item(u"diff"_s)->property("codeTheme").toString(), u"Dracula"_s);
                QTRY_VERIFY(item(u"diff"_s)->property("dark").toBool());
                Backend other;
                QCOMPARE(other.colorThemes()->current(), u"dracula"_s);
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-dark.png"_L1)));
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-settings.png"_L1)));
                }
                // Light and dark bring back what was chosen last, also at the next start.
                tabs->setProperty("currentIndex", 0);
                QTRY_VERIFY(itemOf(page->window(), u"languageSetting"_s));
                QVERIFY(!itemOf(page->window(), u"restartButton"_s));
                backend->setLanguage(u"en"_s);
                QTRY_VERIFY(itemOf(page->window(), u"restartButton"_s));
                if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                    QTest::qWait(500);
                    QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-language.png"_L1)));
                }
                backend->setLanguage({});
                QTRY_VERIFY(!itemOf(page->window(), u"restartButton"_s));
                QCOMPARE(backend->colorThemes()->mode(), u"dark"_s);
                backend->colorThemes()->setMode(u"light"_s);
                QCOMPARE(backend->colorThemes()->current(), u"light"_s);
                backend->colorThemes()->setCurrent(u"solarized-light"_s);
                backend->colorThemes()->setMode(u"dark"_s);
                QCOMPARE(backend->colorThemes()->current(), u"dracula"_s);
                backend->colorThemes()->setMode(u"system"_s);
                QCOMPARE(backend->colorThemes()->current(), u"system"_s);
                Backend next;
                next.colorThemes()->setMode(u"dark"_s);
                QCOMPARE(next.colorThemes()->current(), u"dracula"_s);
                next.colorThemes()->setMode(u"light"_s);
                QCOMPARE(next.colorThemes()->current(), u"solarized-light"_s);
                backend->colorThemes()->setCurrent(u"system"_s);
            }
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); name == "shortcutsPage"_L1 && !file.isEmpty()) {
                QTest::qWait(500);
                QVERIFY(page->window()->grabWindow().save(QString(file).replace(".png"_L1, "-shortcuts.png"_L1)));
            }
            page->window()->close();
            QTRY_VERIFY(!root->findChild<QQuickItem *>(name));
        }
    }

    void authorDetails()
    {
        // Never the user's own settings
        qputenv("GIT_CONFIG_GLOBAL", settings->filePath(u"gitconfig"_s).toUtf8());
        const auto show = [&] {
            trigger(u"authorAction"_s);
            QTRY_VERIFY(root->findChild<QObject *>(u"authorDialog"_s)->property("opened").toBool());
            QTRY_VERIFY(item(u"authorName"_s) && item(u"authorName"_s)->hasActiveFocus());
        };
        const auto save = [&](const QString &name, const QString &email) {
            item(u"authorName"_s)->setProperty("text", name);
            item(u"authorEmail"_s)->setProperty("text", email);
            item(u"authorEmail"_s)->forceActiveFocus(); // A click on the tick box has taken it.
            QTest::keyClick(root, Qt::Key_Return);
        };
        show();
        save(u"Everywhere"_s, QString());
        QTest::qWait(100);
        QVERIFY(item(u"authorName"_s)); // The address is missing.
        save(u"Everywhere"_s, u"all@example.org"_s);
        QTRY_VERIFY(!item(u"authorName"_s));
        QCOMPARE(test->git({u"config"_s, u"--global"_s, u"user.name"_s}), u"Everywhere\n"_s);

        show();
        QCOMPARE(item(u"authorName"_s)->property("text").toString(), u"Everywhere"_s);
        QMetaObject::invokeMethod(item(u"authorOnlyHere"_s), "click");
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-author.png"_L1)));
        }
        save(u"Only Here"_s, u"here@example.org"_s);
        QTRY_VERIFY(!item(u"authorName"_s));
        QCOMPARE(test->git({u"config"_s, u"user.name"_s}), u"Only Here\n"_s);
        QCOMPARE(test->git({u"config"_s, u"--global"_s, u"user.name"_s}), u"Everywhere\n"_s);

        // Without the tick, it is as everywhere again.
        show();
        QCOMPARE(item(u"authorEmail"_s)->property("text").toString(), u"here@example.org"_s);
        QMetaObject::invokeMethod(item(u"authorOnlyHere"_s), "click");
        QCOMPARE(item(u"authorEmail"_s)->property("text").toString(), u"all@example.org"_s);
        item(u"authorEmail"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_VERIFY(!item(u"authorName"_s));
        QCOMPARE(test->git({u"config"_s, u"user.name"_s}), u"Everywhere\n"_s);

        // Also without a repository
        backend->repository()->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        show();
        QVERIFY(!item(u"authorOnlyHere"_s));
        QCOMPARE(item(u"authorName"_s)->property("text").toString(), u"Everywhere"_s);
    }

    void severalWindows()
    {
        Windows windows;
        Backend *first = windows.open();
        QVERIFY(first);
        const auto main = [](const QWindowList &others) {
            QWindow *found = nullptr;
            for (QWindow *window : QGuiApplication::topLevelWindows()) {
                if (window->inherits("QQuickApplicationWindow") && !window->transientParent() && window->isVisible() && !others.contains(window)) {
                    found = window;
                }
            }
            return found;
        };
        first->newWindow();
        QCOMPARE(windows.count(), 2);
        first->repository()->openPath(test->path());
        QTRY_VERIFY(first->repository()->isOpen());
        QVERIFY(first->recentRepositories().contains(test->path()));
        QWindow *second = main({root});
        QVERIFY(second);
        second->close();
        QTRY_COMPARE(windows.count(), 1);
        QTest::qWait(100);
        QVERIFY(root->isVisible() && backend->repository()->isOpen());
    }

    void startingWithARepository()
    {
        QSettings().setValue("startView"_L1, int(Backend::StartView::History));
        Windows windows;
        const QWindowList others = QGuiApplication::topLevelWindows();
        Backend *first = windows.open(test->path());
        // At once, without waiting: the list of repositories must not be seen before.
        QVERIFY(first && first->repository()->isOpen());
        QQuickWindow *window = nullptr;
        for (QWindow *candidate : QGuiApplication::topLevelWindows()) {
            if (candidate->inherits("QQuickApplicationWindow") && !candidate->transientParent() && candidate->isVisible() && !others.contains(candidate)) {
                window = qobject_cast<QQuickWindow *>(candidate);
            }
        }
        QVERIFY(window);
        QCOMPARE(window->property("view").toInt(), 2);
        QVERIFY(!itemOf(window, u"welcomePage"_s));
        QTRY_VERIFY(itemOf(window, u"commits"_s));
        QCOMPARE(first->recentRepositories().first(), test->path());
    }

    void noChangesOnlyWhenRead()
    {
        RepositoryController *repository = backend->repository();
        backend->setStartView(int(Backend::StartView::Changes));
        int wrong = 0;
        const auto look = [&] {
            wrong += item(u"noStagedFiles"_s) || item(u"noUnstagedFiles"_s) || item(u"noDiff"_s);
        };
        // At every step until the change is there
        for (auto signal : {&RepositoryController::repositoryChanged, &RepositoryController::readChanged, &RepositoryController::statusChanged, &RepositoryController::refreshed}) {
            connect(repository, signal, this, look);
        }
        repository->openNow(test->path());
        QVERIFY(!repository->isRead());
        look();
        QTRY_VERIFY(repository->isRead());
        look();
        QTRY_VERIFY(diffText().contains("two a.txt"_L1));
        look();
        QCOMPARE(wrong, 0);
        disconnect(repository, nullptr, this, nullptr);
        // Without changes it says so.
        test->commitAll(u"All"_s);
        repository->openNow(test->path());
        QVERIFY(!item(u"noStagedFiles"_s) && !item(u"noUnstagedFiles"_s) && !item(u"noDiff"_s));
        QTRY_VERIFY(item(u"noStagedFiles"_s) && item(u"noUnstagedFiles"_s) && item(u"noDiff"_s));
    }

    void allChangesOfAGroup()
    {
        RepositoryController *repository = backend->repository();
        const auto texts = [this] {
            QStringList found;
            QList<QQuickItem *> items{item(u"changesOverview"_s)};
            for (qsizetype i = 0; i < items.size(); ++i) {
                if (items[i]->objectName() == "diff"_L1 && items[i]->isVisible()) {
                    found.append(items[i]->property("text").toString());
                }
                items += items[i]->childItems();
            }
            return found.join(u'\n');
        };
        const auto click = [this](const QString &name) {
            QQuickItem *header = item(name);
            QTest::mouseClick(root, Qt::LeftButton, {}, header->mapToScene({20, header->height() / 2}).toPoint());
        };
        test->write(u"d.txt"_s, "new d\n");
        repository->refresh();
        QTRY_COMPARE(repository->fileCount(), 4);
        QVERIFY(!item(u"changesOverview"_s));
        QTRY_VERIFY(item(u"stagedGroup"_s));
        click(u"stagedGroup"_s);
        QCOMPARE(repository->overview(), int(FileChange::Group::Staged));
        QTRY_VERIFY(item(u"changesOverview"_s) && texts().contains("two a.txt"_L1) && texts().contains("two b.txt"_L1));
        QVERIFY(!texts().contains("+three"_L1));
        click(u"unstagedGroup"_s);
        QTRY_VERIFY(texts().contains("+three"_L1) && !texts().contains("new d"_L1) && !texts().contains("two a.txt"_L1));
        click(u"untrackedGroup"_s);
        QTRY_VERIFY(texts().contains("new d"_L1) && !texts().contains("+three"_L1));
        QVERIFY(!item(u"submoduleGroup"_s)); // This repository has none.
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-overview.png"_L1)));
        }
        // What the filter hides in the list is hidden here, too.
        item(u"fileSearch"_s)->setProperty("text", u"d.txt"_s);
        QTRY_VERIFY(texts().contains("new d"_L1));
        QTRY_VERIFY(item(u"noStagedFiles"_s) && item(u"noUnstagedFiles"_s)); // none that is found
        item(u"fileSearch"_s)->setProperty("text", QString());
        // It follows the files.
        test->write(u"d.txt"_s, "other d\n");
        test->write(u"0.txt"_s, "zero\n");
        repository->refresh();
        QTRY_VERIFY(texts().contains("other d"_L1) && texts().contains("zero"_L1));
        // A file that is selected is shown alone, also the one from before.
        repository->setCurrentIndex(repository->currentIndex());
        QCOMPARE(repository->overview(), -1);
        QTRY_VERIFY(!item(u"changesOverview"_s) && item(u"diffButtons"_s));
        // Ctrl+A in the list does the same as a click. Without files, it ends.
        repository->setCurrentIndex(repository->fileCount() - 1);
        item(u"files"_s)->forceActiveFocus();
        QTest::keyClick(root, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(repository->overview(), int(FileChange::Group::Untracked));
        QMetaObject::invokeMethod(item(u"stageUntracked"_s), "clicked");
        QTRY_COMPARE(repository->overview(), -1);
        // The other groups stay as they are.
        QTRY_VERIFY(item(u"noUntrackedFiles"_s) && !item(u"noStagedFiles"_s) && item(u"stageAll"_s));
        repository->showOverview(int(FileChange::Group::Untracked));
        QCOMPARE(repository->overview(), -1);
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QMetaObject::invokeMethod(item(u"unstageAll"_s), "clicked");
            QTRY_COMPARE(repository->stagedCount(), 0);
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-unstaged.png"_L1)));
        }
    }

    void openingTheFolder()
    {
        FolderHandler handler;
        QDesktopServices::setUrlHandler(u"file"_s, &handler, "open");
        trigger(u"folderAction"_s);
        QDesktopServices::unsetUrlHandler(u"file"_s);
        QCOMPARE(handler.url, QUrl::fromLocalFile(test->path()));
    }

    void searchingRepositories()
    {
        const TestRepository others[2];
        backend->repository()->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        // Another Civi, which a file manager started
        {
            Backend other;
            other.addRepositories({others[0].path(), others[1].path()});
        }
        backend->readRecentRepositories();
        QCOMPARE(backend->recentRepositories(), QStringList({others[0].path(), others[1].path(), test->path()}));

        QQuickItem *list = item(u"recentRepositories"_s);
        const auto search = [&](const QString &text) {
            QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
            QTRY_VERIFY(item(u"repositorySearch"_s) && item(u"repositorySearch"_s)->hasActiveFocus());
            item(u"repositorySearch"_s)->setProperty("text", text);
        };
        list->setProperty("currentIndex", 2);
        search(u"civi-"_s); // all of them
        QTRY_COMPARE(list->property("currentIndex").toInt(), 0);
        QCOMPARE(list->property("count").toInt(), 3);
        QTest::keyClick(root, Qt::Key_Down);
        QTest::keyClick(root, Qt::Key_Down);
        QTest::keyClick(root, Qt::Key_Down); // stays at the last
        QCOMPARE(list->property("currentIndex").toInt(), 2);
        QTest::keyClick(root, Qt::Key_Up);
        QCOMPARE(list->property("currentIndex").toInt(), 1);
        QVERIFY(item(u"repositorySearch"_s)->hasActiveFocus());
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(400);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-search.png"_L1)));
        }
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(backend->repository()->folder(), others[1].path());
        // The one used last is the first.
        backend->repository()->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        QCOMPARE(backend->recentRepositories(), QStringList({others[1].path(), others[0].path(), test->path()}));
        list = item(u"recentRepositories"_s);
        search(test->path());
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTest::keyClick(root, Qt::Key_Return);
        QTRY_COMPARE(backend->repository()->folder(), test->path());
        QCOMPARE(backend->recentRepositories().first(), test->path());
        for (const TestRepository &other : others) {
            backend->forgetRepository(other.path());
        }
    }

    void recentRepositories()
    {
        QCOMPARE(backend->recentRepositories(), QStringList{test->path()});
        test->write(u"tool.py"_s, "");
        test->git({u"add"_s, u"tool.py"_s});
        backend->repository()->close();
        QTRY_VERIFY(item(u"welcomePage"_s));
        QTRY_VERIFY(item(u"repositoryLanguage"_s));
        QCOMPARE(item(u"repositoryLanguage"_s)->property("text").toString(), u"Python"_s);
        // The list stays in the middle, whatever the width, and all entries are as wide.
        const int width = root->width();
        const TestRepository others[3];
        for (const TestRepository &other : others) {
            backend->repository()->openPath(other.path());
            QTRY_VERIFY(backend->repository()->isOpen());
            backend->repository()->close();
        }
        QTRY_VERIFY(item(u"welcomePage"_s));
        const auto entries = [this] {
            QList<QRectF> places;
            QList<QQuickItem *> found{root->contentItem()};
            for (qsizetype i = 0; i < found.size(); ++i) {
                if (found[i]->objectName() == "repositoryEntry"_L1 && found[i]->isVisible()) {
                    places.append(found[i]->mapRectToScene(found[i]->boundingRect()));
                }
                found += found[i]->childItems();
            }
            return places;
        };
        for (const int size : {1900, 1000, 800, 650, 1300}) {
            root->setWidth(size);
            QTest::qWait(400);
            const QList<QRectF> places = entries();
            QCOMPARE(places.size(), 4);
            for (const QRectF &place : places) {
                QVERIFY2(std::abs(place.left() - (size - place.right())) < 2, qPrintable(QString::number(size)));
                QVERIFY(place.width() > 600 && place.width() < 700);
            }
            // The frame is around all of them, with space above it.
            const QQuickItem *frame = item(u"repositoryFrame"_s);
            QVERIFY(frame);
            const QRectF around = frame->mapRectToScene(frame->boundingRect());
            QVERIFY(around.contains(places.first()) && around.contains(places.last()));
            QVERIFY(around.height() < 4 * places.first().height() + 60);
            QVERIFY(item(u"recentRepositories"_s)->mapFromScene(around.topLeft()).y() > 20);
            if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
                QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, u"-wide%1.png"_s.arg(size))));
            }
        }
        for (const TestRepository &other : others) {
            backend->forgetRepository(other.path());
        }
        root->setWidth(width);
        QTRY_COMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 1);
        // An error floats over the window, and moves nothing.
        const QQuickItem *list = item(u"recentRepositories"_s);
        QTRY_COMPARE(list->width(), width);
        const QRectF before = list->mapRectToScene(list->boundingRect());
        backend->repository()->openPath(settings->path());
        QTRY_VERIFY(!backend->repository()->error().isEmpty());
        QTRY_VERIFY(item(u"errorMessage"_s));
        QTest::qWait(300);
        QCOMPARE(list->mapRectToScene(list->boundingRect()), before);
        const QQuickItem *error = item(u"errorMessage"_s);
        QVERIFY(before.contains(error->mapRectToScene(error->boundingRect())));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-error.png"_L1)));
        }
        QMetaObject::invokeMethod(item(u"closeError"_s), "click");
        QTRY_VERIFY(!item(u"errorMessage"_s));
        // Adding one shows it in the list, and does not leave it.
        const TestRepository added;
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"repositorySearch"_s));
        item(u"repositorySearch"_s)->setProperty("text", u"nothing like this"_s);
        backend->repository()->add(QUrl::fromLocalFile(added.path()));
        QTRY_COMPARE(backend->recentRepositories(), QStringList({added.path(), test->path()}));
        QTRY_COMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 2);
        QCOMPARE(backend->repository()->error(), QString());
        QTest::qWait(200);
        QVERIFY(!backend->repository()->isOpen() && item(u"welcomePage"_s));
        backend->forgetRepository(added.path());

        // Of a folder with several, one chooses which to add.
        const QTemporaryDir several;
        for (const QString &name : {u"one"_s, u"two"_s, u"group/three"_s}) {
            QVERIFY(QDir().mkpath(several.filePath(name)));
            test->git({u"init"_s, u"--quiet"_s, several.filePath(name)});
        }
        backend->addRepositories({several.filePath(u"two"_s)});
        backend->repository()->add(QUrl::fromLocalFile(several.path()));
        auto *choice = root->findChild<QObject *>(u"addSeveralDialog"_s);
        QTRY_VERIFY(choice->property("opened").toBool());
        QCOMPARE(choice->property("chosen").toStringList(), QStringList({several.filePath(u"one"_s), several.filePath(u"group/three"_s)}));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(400);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-several.png"_L1)));
        }
        QMetaObject::invokeMethod(item(u"chooseAll"_s), "click");
        QTRY_VERIFY(choice->property("chosen").toStringList().isEmpty());
        QMetaObject::invokeMethod(item(u"foundRepository"_s), "click"); // the first
        QTRY_COMPARE(choice->property("chosen").toStringList(), QStringList{several.filePath(u"one"_s)});
        QMetaObject::invokeMethod(item(u"chooseAll"_s), "click");
        QTRY_COMPARE(choice->property("chosen").toStringList().size(), 2);
        QMetaObject::invokeMethod(root->findChild<QObject *>(u"addChosen"_s), "trigger");
        QCOMPARE(backend->recentRepositories(), QStringList({several.filePath(u"one"_s), several.filePath(u"group/three"_s), several.filePath(u"two"_s), test->path()}));
        QTRY_VERIFY(!choice->property("visible").toBool());
        QVERIFY(!backend->repository()->isOpen());
        for (const QString &name : {u"one"_s, u"two"_s, u"group/three"_s}) {
            backend->forgetRepository(several.filePath(name));
        }
        // The search looks at the path, too.
        QVERIFY(!item(u"repositorySearch"_s));
        QTest::keyClick(root, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(item(u"repositorySearch"_s) && item(u"repositorySearch"_s)->hasActiveFocus());
        item(u"repositorySearch"_s)->setProperty("text", u"nothing like this"_s);
        QTRY_COMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 0);
        item(u"repositorySearch"_s)->setProperty("text", test->path().toUpper());
        QTRY_COMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 1);
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item(u"repositorySearch"_s));
        // Adding is on the left, the menu on the right.
        const auto place = [this](const QString &name) {
            QList<QQuickItem *> found{root->contentItem()};
            for (qsizetype i = 0; i < found.size(); ++i) {
                const auto *action = found[i]->property("action").value<QObject *>();
                if (found[i]->isVisible() && action && action->objectName() == name) {
                    return found[i]->mapToScene({}).x();
                }
                found += found[i]->childItems();
            }
            return -1.0;
        };
        QTRY_VERIFY(place(u"cloneButton"_s) >= 0 && place(u"addButton"_s) > place(u"cloneButton"_s));
        QVERIFY(place(u"addButton"_s) < root->width() / 2);
        QVERIFY(place(u"searchRepositories"_s) > root->width() / 2 && place(u"welcomeMenu"_s) > place(u"searchRepositories"_s));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(400);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-repositories.png"_L1)));
        }
        // What the button did before is in the menu, and deleting asks first.
        auto *menu = root->findChild<QObject *>(u"repositoryMenu"_s);
        QTest::mouseClick(root, Qt::RightButton, {}, item(u"repositoryEntry"_s)->mapToScene({200, 20}).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("folder").toString(), test->path());
        QVERIFY(menu->findChild<QObject *>(u"deleteSources"_s)->property("enabled").toBool());
        QMetaObject::invokeMethod(menu->findChild<QObject *>(u"deleteSources"_s), "triggered");
        QMetaObject::invokeMethod(menu, "close");
        auto *question = root->findChild<QObject *>(u"deleteSourcesDialog"_s);
        QTRY_VERIFY(question->property("opened").toBool());
        QVERIFY(question->property("subtitle").toString().contains(test->path()));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-sources.png"_L1)));
        }
        QMetaObject::invokeMethod(question, "reject");
        QTRY_VERIFY(!question->property("visible").toBool());
        QVERIFY(QDir(test->path()).exists());
        QCOMPARE(backend->recentRepositories().size(), 1);
        backend->forgetRepository(test->path());
        QCOMPARE(item(u"recentRepositories"_s)->property("count").toInt(), 0);
    }

    /// Set CIVI_SCREENSHOT to a file to see the window.
    void barBelowTheMessage()
    {
        openCommitWindow();
        backend->repository()->setMessage(u"A first line"_s); // its length is in the bar, too
        const auto edge = [&](const QString &name) {
            const QQuickItem *button = item(name);
            return button->mapToScene(QPointF(button->width(), 0)).x();
        };
        const auto isOneLine = [&] {
            const QQuickItem *options = item(u"commitOptions"_s);
            return item(u"commit"_s)->mapToScene(QPointF()).y() < options->mapToScene(QPointF(0, options->height())).y();
        };
        // The buttons stay beside the changes, also in the smallest window.
        for (const int width : {1100, 860, commitWindow()->minimumWidth()}) {
            commitWindow()->resize(width, 600);
            QTRY_COMPARE(commitWindow()->contentItem()->width(), width);
            QTRY_VERIFY2(edge(u"commit"_s) <= item(u"stagedFiles"_s)->mapToScene(QPointF()).x(), qPrintable(QString::number(width)));
            QVERIFY(edge(u"commitOptions"_s) <= item(u"stagedFiles"_s)->mapToScene(QPointF()).x());
            QVERIFY(item(u"amend"_s)->width() >= item(u"amend"_s)->implicitWidth());
        }
        QVERIFY(!isOneLine());
        // All options can be seen without a menu.
        for (const QString &name : {u"amend"_s, u"signOff"_s, u"sign"_s, u"skipHooks"_s}) {
            QVERIFY2(item(name) && item(name)->width() >= item(name)->implicitWidth(), qPrintable(name));
            QVERIFY(edge(name) <= item(u"stagedFiles"_s)->mapToScene(QPointF()).x());
        }
        QMetaObject::invokeMethod(item(u"signOff"_s), "click");
        QVERIFY(backend->repository()->signOff());
        QMetaObject::invokeMethod(item(u"signOff"_s), "click");
        commitWindow()->resize(1300, 600);
        QTRY_VERIFY(isOneLine()); // beside the options, if there is room
    }

    void toolBarOfTheMessage()
    {
        openCommitWindow();
        // Every button has its text, also in the smallest window and without the changes.
        for (const bool changes : {true, false}) {
            backend->setShowStagedChanges(changes);
            for (const int width : {1100, 843, commitWindow()->minimumWidth()}) {
                commitWindow()->resize(width, 600);
                QTRY_COMPARE(commitWindow()->contentItem()->width(), width);
                for (const QString &name : {u"messageBar"_s, u"changesBar"_s}) {
                    QTRY_VERIFY2(item(name)->width() >= item(name)->property("maximumContentWidth").toReal(), qPrintable(name + QString::number(width)));
                }
            }
        }
        backend->setShowStagedChanges(true);
    }

    void nothingToCommit()
    {
        openCommitWindow();
        RepositoryController *repository = backend->repository();
        QVERIFY(!item(u"nothingToCommit"_s));
        test->git({u"reset"_s, u"--quiet"_s});
        repository->refresh();
        QTRY_VERIFY(item(u"nothingToCommit"_s));
        if (const QString file = qEnvironmentVariable("CIVI_SCREENSHOT"); !file.isEmpty()) {
            backend->setShowStagedChanges(false);
            commitWindow()->resize(843, 500);
            QTest::qWait(500);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-nothing.png"_L1)));
            commitWindow()->resize(commitWindow()->minimumWidth(), 500);
            backend->setShowStagedChanges(true);
            QTest::qWait(500);
            QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-small.png"_L1)));
        }
        repository->setAmend(true);
        QTRY_VERIFY(!item(u"nothingToCommit"_s));
        repository->setAmend(false);
        QTRY_VERIFY(item(u"nothingToCommit"_s));
    }

    void screenshot()
    {
        const QString file = qEnvironmentVariable("CIVI_SCREENSHOT");
        if (file.isEmpty()) {
            QSKIP("Not asked for");
        }
        const QByteArray text = "#include <vector>\n\n/* Adds up\n   all numbers. */\nint sum(const std::vector<int> &numbers)\n{\n"
                                "    int result = 0;\n    for (int number : numbers) {\n        result += number;\n    }\n    return result; // done\n}\n";
        test->write(u"src/sum.cpp"_s, text);
        test->commitAll(u"Example"_s);
        test->write(u"src/sum.cpp"_s, QByteArray(text).replace("    int result = 0;\n", "    if (numbers.empty()) {\n        return -1; // \"none\"\n    }\n    int result = 0;\n"));
        test->write(u"new.txt"_s, "x\n");
        test->git({u"add"_s, u"src/sum.cpp"_s});
        backend->repository()->refresh();
        backend->repository()->setMessage(u"Replace one with two\n\nThe diff stays in view while this is written."_s);
        QTest::qWait(500);
        QVERIFY(root->grabWindow().save(file));
        test->git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"feature"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Return early without numbers\n\nThe loop is not needed then."_s});
        test->git({u"switch"_s, u"--quiet"_s, u"main"_s});
        test->git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Meanwhile on main"_s});
        test->git({u"merge"_s, u"--quiet"_s, u"-m"_s, u"Merge the branch feature"_s, u"feature"_s});
        test->git({u"tag"_s, u"v1.0"_s});
        test->write(u"src/sum.cpp"_s, text);
        test->git({u"add"_s, u"src/sum.cpp"_s});
        QTest::keyClick(root, Qt::Key_2, Qt::ControlModifier);
        QTest::qWait(1000);
        QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-log.png"_L1)));
        backend->history()->setCurrentIndex(2);
        QTest::qWait(500);
        backend->history()->setAllExpanded(true);
        QTest::qWait(500);
        QVERIFY(root->grabWindow().save(QString(file).replace(".png"_L1, "-log2.png"_L1)));
        QTest::keyClick(root, Qt::Key_1, Qt::ControlModifier);
        backend->repository()->refresh();
        openCommitWindow();
        QTest::qWait(500);
        QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-commit.png"_L1)));
        QTest::keyClick(commitWindow(), Qt::Key_H, Qt::ControlModifier);
        QTest::qWait(500);
        QVERIFY(commitWindow()->grabWindow().save(QString(file).replace(".png"_L1, "-history.png"_L1)));
    }
};

int main(int argc, char **argv)
{
    // git and ssh start this program to ask for a password, as they start Civi.
    if (const auto code = Askpass::runAsClient(argc, argv)) {
        return *code;
    }
    setupStyle();
    QApplication app(argc, argv);
    setupApplication();
    UiTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "uitest.moc"
