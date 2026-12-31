// Takes the pictures of the web page and the metainfo: screenshots FOLDER
// or those of the themes in the settings, for the README of Civit: screenshots FOLDER cards
// tools/screenshots.sh runs it in a hidden KWin, which draws the window frames.

#include "core/git.h"
#include "ui/application.h"

#include <QApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

using namespace civi;
using namespace Qt::StringLiterals;

namespace {

/// A small repository that nobody owns
class Example
{
public:
    explicit Example(const QString &folder)
        : m_folder(folder)
    {
        QDir().mkpath(folder);
        git({u"init"_s, u"--quiet"_s, u"--initial-branch=main"_s});
    }

    void write(const QString &name, const QByteArray &content) const
    {
        const QString path = m_folder + u'/' + name;
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
            qFatal("Cannot write %s", qPrintable(path));
        }
    }

    void git(const QStringList &arguments) const
    {
        if (const auto output = git::run(m_folder, arguments); !output) {
            qFatal("git: %s", qPrintable(output.error()));
        }
    }

    void as(const char *author, const char *day) const
    {
        const QByteArray time = QByteArray(day) + "T10:24:00+00:00";
        for (const char *who : {"AUTHOR", "COMMITTER"}) {
            qputenv((QByteArray("GIT_") + who + "_NAME").constData(), author);
            qputenv((QByteArray("GIT_") + who + "_EMAIL").constData(), QByteArray(author).toLower() + "@example.org");
            qputenv((QByteArray("GIT_") + who + "_DATE").constData(), time);
        }
    }

    void commit(const QString &message) const
    {
        git({u"add"_s, u"--all"_s});
        git({u"commit"_s, u"--quiet"_s, u"-m"_s, message});
    }

private:
    QString m_folder;
};

const QByteArray Readme = "# Notes\n\nA place to write things down.\n";
const QByteArray Header = R"(#pragma once

#include <QString>

class Note
{
public:
    bool save() const;

private:
    QString m_path;
    QString m_text;
};
)";
const QByteArray Source = R"(#include "note.h"

#include <QFile>

bool Note::save() const
{
    QFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(m_text.toUtf8());
    return true;
}
)";
const QByteArray SaferSource = R"(#include "note.h"

#include <QSaveFile>

// The old note stays until the new one is complete.
bool Note::save() const
{
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(m_text.toUtf8());
    return file.commit();
}
)";
const QByteArray Search = R"(#include "search.h"

QList<Note> search(const QList<Note> &notes, const QString &words)
{
    QList<Note> found;
    for (const Note &note : notes) {
        if (note.contains(words)) {
            found.append(note);
        }
    }
    return found;
}
)";

void fill(const Example &example)
{
    example.as("Robin", "2026-11-02");
    example.write(u"README.md"_s, Readme);
    example.write(u"src/note.h"_s, Header);
    example.commit(u"Start with a note"_s);
    example.as("Deniz", "2026-11-04");
    example.write(u"src/note.cpp"_s, Source);
    example.commit(u"Save a note to a file"_s);
    example.git({u"tag"_s, u"0.1.0"_s});
    example.git({u"switch"_s, u"--quiet"_s, u"-c"_s, u"search"_s});
    example.as("Robin", "2026-11-09");
    example.write(u"src/search.cpp"_s, QByteArray(Search).replace("note.contains(words)", "note.text() == words"));
    example.commit(u"Find notes by their text"_s);
    example.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    example.as("Deniz", "2026-11-10");
    example.write(u"README.md"_s, Readme + "\n## Building\n\n    meson setup build\n    meson compile -C build\n");
    example.commit(u"Tell how to build it"_s);
    example.git({u"switch"_s, u"--quiet"_s, u"search"_s});
    example.as("Robin", "2026-11-12");
    example.write(u"src/search.cpp"_s, Search);
    example.commit(u"Find a note by a part of its text\n\nNobody remembers a whole note."_s);
    example.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    example.as("Deniz", "2026-11-13");
    example.git({u"merge"_s, u"--quiet"_s, u"--no-ff"_s, u"-m"_s, u"Merge the branch search"_s, u"search"_s});
    example.as("Robin", "2026-11-16");
    example.write(u"src/tags.cpp"_s, "#include \"note.h\"\n\nQStringList Note::tags() const\n{\n    return m_tags;\n}\n");
    example.commit(u"Give notes tags"_s);
    example.git({u"tag"_s, u"0.2.0"_s});
    example.git({u"branch"_s, u"pictures"_s});
    example.as("Deniz", "2026-11-18");
    // What is about to be committed, and something that is not
    example.write(u"src/note.cpp"_s, SaferSource);
    example.write(u"CHANGELOG.md"_s, "# Changelog\n\n## Unreleased\n\n- A note is not lost if the disk is full\n");
    example.git({u"add"_s, u"--all"_s});
    example.write(u"README.md"_s, Readme + "\n## Building\n\n    meson setup build\n    meson compile -C build\n    meson test -C build\n");
}

QQuickItem *itemOf(const QQuickWindow *window, const QString &name)
{
    QList<QQuickItem *> found{window->contentItem()};
    for (qsizetype i = 0; i < found.size(); ++i) {
        if (found[i]->objectName() == name) {
            return found[i];
        }
        found += found[i]->childItems();
    }
    return nullptr;
}

/// The active window with its frame and shadow, as KWin draws it
QImage capture()
{
    QTest::qWait(1200);
    int ends[2];
    if (pipe(ends) != 0) {
        qFatal("There is no pipe");
    }
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin.ScreenShot2"_s, u"/org/kde/KWin/ScreenShot2"_s, u"org.kde.KWin.ScreenShot2"_s, u"CaptureActiveWindow"_s);
    call << QVariantMap{{u"include-decoration"_s, true}, {u"include-shadow"_s, true}, {u"native-resolution"_s, true}}
         << QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]));
    close(ends[1]);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call);
    call = {}; // holds the other end of the pipe
    QFile file;
    if (reply.type() != QDBusMessage::ReplyMessage || !file.open(ends[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        qFatal("KWin gave no picture (%s). Run tools/screenshots.sh.", qPrintable(reply.errorMessage()));
    }
    const QByteArray data = file.readAll();
    const QVariantMap image = qdbus_cast<QVariantMap>(reply.arguments().first());
    const auto number = [&](const QString &key) {
        return image[key].toInt();
    };
    if (data.isEmpty() || data.size() < qsizetype(number(u"stride"_s)) * number(u"height"_s)) {
        qFatal("The picture is not whole");
    }
    return QImage(reinterpret_cast<const uchar *>(data.constData()), number(u"width"_s), number(u"height"_s), number(u"stride"_s), QImage::Format(number(u"format"_s)))
        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

/// Two in a row, close enough for their shadows to overlap
QImage collage(const QList<QImage> &images, int windowWidth)
{
    constexpr int Gap = 40;
    const QSize size = images.first().size();
    const int shadow = size.width() - windowWidth;
    const QSize step = size - QSize(shadow - Gap, shadow - Gap);
    const int rows = int(images.size() + 1) / 2;
    QImage result(size + QSize(step.width(), step.height() * (rows - 1)), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    for (int i = 0; i < images.size(); ++i) {
        painter.drawImage(i % 2 * step.width(), i / 2 * step.height(), images[i]);
    }
    painter.end();
    return result.scaledToWidth(2000, Qt::SmoothTransformation);
}

} // namespace

int main(int argc, char **argv)
{
    setupStyle();
    QApplication app(argc, argv);
    setupApplication();
    if (argc < 2) {
        return 2;
    }
    const QString folder = app.arguments().at(1);
    // Leave the settings of the user alone, those of git too.
    const QTemporaryDir temporary;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
    qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
    qputenv("GIT_CONFIG_NOSYSTEM", "1");
    const QString path = temporary.filePath(u"notes"_s);
    fill(Example(path));

    Backend backend;
    const auto engine = createEngine(backend);
    if (engine->rootObjects().isEmpty()) {
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
    backend.repository()->openPath(path);
    window->resize(1100, 700);
    QTest::qWait(2000);
    auto *commitWindow = window->findChild<QQuickWindow *>(u"commitWindow"_s); // comes with the repository

    const auto save = [&](const QString &name) {
        for (const QString &theme : {u"light"_s, u"dark"_s}) {
            backend.colorThemes()->setCurrent(theme);
            if (!capture().save(folder + u'/' + name + u'-' + theme + ".png"_L1)) {
                qFatal("Cannot write to %s", qPrintable(folder));
            }
        }
    };

    if (app.arguments().value(2) == "cards"_L1) {
        QMetaObject::invokeMethod(window->findChild<QObject *>(u"settingsAction"_s), "trigger");
        QTest::qWait(1000);
        auto *page = window->findChild<QQuickItem *>(u"settingsPage"_s);
        auto *tabs = page ? itemOf(page->window(), u"settingsTabs"_s) : nullptr;
        if (!tabs || !QTest::qWaitForWindowActive(page->window())) {
            qFatal("The settings did not open");
        }
        // Each kind has a tab of its own.
        const auto show = [&](const QString &theme, int tab, int height, const QString &name) {
            backend.colorThemes()->setCurrent(theme);
            tabs->setProperty("currentIndex", tab);
            page->window()->resize(640, height);
            return capture().save(folder + u'/' + name);
        };
        return show(u"dracula"_s, 4, 830, u"dark.png"_s) && show(u"catppuccin-latte"_s, 5, 510, u"light.png"_s) ? 0 : 1;
    }

    QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
    QTest::qWait(1500);
    backend.history()->setCurrentIndex(2);
    QTest::qWait(500);
    backend.history()->setAllExpanded(true);
    save(u"history"_s);

    QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
    QTest::qWait(1000);
    QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
    if (!commitWindow || !QTest::qWaitForWindowActive(commitWindow)) {
        qFatal("The window for the message did not open");
    }
    // The same in both languages, because people write their messages in English mostly
    backend.repository()->setMessage(u"Keep the old note until the new one is saved\n\nQFile empties the file before it writes. If the disk\nis full, neither the old text nor the new one is left.\n\nQSaveFile writes beside it, and commit() puts the new\nfile in its place."_s);
    commitWindow->resize(1100, 640);
    QTest::qWait(500);
    // Of the staged files, the code is the one to see.
    for (int i = 0; i < backend.repository()->stagedCount() && !backend.repository()->path(backend.repository()->currentIndex()).endsWith("note.cpp"_L1); ++i) {
        backend.repository()->selectStaged(1);
    }
    save(u"commit"_s);

    commitWindow->resize(1040, 600);
    QList<QImage> images;
    for (const QString &theme : {u"dracula"_s, u"solarized-light"_s, u"catppuccin-latte"_s, u"nord"_s}) {
        backend.colorThemes()->setCurrent(theme);
        images.append(capture());
    }
    return collage(images, commitWindow->width()).save(folder + "/themes.png"_L1) ? 0 : 1;
}
