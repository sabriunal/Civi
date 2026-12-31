#include "application.h"

#include "authorpicture.h"
#include "commitgraph.h"
#include "diffhighlighter.h"
#include "difflines.h"
#include "filefilter.h"
#include "imageview.h"
#include "messagehighlighter.h"

#include <QApplication>
#include <QIcon>
#include <QLocale>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QWindow>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// KDE Frameworks load their translations when the interface loads the libraries. That is too late
// for the first window, whose tooltips and menus would stay English.
void loadLibraryTranslations()
{
    for (const QString &catalog : {u"libkirigami6_qt"_s, u"qqc2desktopstyle_qt"_s}) {
        for (QString language : QLocale().uiLanguages()) {
            language.replace(u'-', u'_');
            const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"locale/%1/LC_MESSAGES/%2.qm"_s.arg(language, catalog));
            auto translator = std::make_unique<QTranslator>();
            if (!file.isEmpty() && translator->load(file)) {
                translator->setParent(qApp);
                QCoreApplication::installTranslator(translator.release());
                break;
            }
        }
    }
}

} // namespace

void civi::setupStyle()
{
    // The sandbox hides the disks, which Solid reports whenever it looks for them.
    // QT_LOGGING_RULES can still turn the message on.
    QLoggingCategory::setFilterRules(u"kf.solid.backends.udisks2.warning=false"_s);
    // Qt keeps compiled QML and tells by the time of a file whether it has changed. In a
    // Flatpak all files have the same time, so after an update the old ones would be used.
    // What Kirigami and others have compiled in advance is still used.
    if (qEnvironmentVariableIsEmpty("QML_DISK_CACHE")) {
        qputenv("QML_DISK_CACHE", "aot");
    }
    // Plasma sets this by itself; other desktops need the hint.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }
}

void civi::setupApplication()
{
    setupTranslations();
    loadLibraryTranslations();

    KAboutData about(u"civi"_s, _("Civi"), QStringLiteral(VERSION), _("Write commits with the changes in view"), KAboutLicense::GPL_V3, u"© 2026 Sabri Ünal"_s);
    about.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    about.setHomepage(u"https://github.com/sabriunal/Civi"_s);
    about.setBugAddress("https://github.com/sabriunal/Civi/issues");
    about.setDesktopFileName(QStringLiteral(APP_ID));
    about.addAuthor(u"Sabri Ünal"_s);
    KAboutData::setApplicationData(about);

    // Path of the settings: ~/.config/civi/civi.conf
    QCoreApplication::setOrganizationName(u"civi"_s);
    QCoreApplication::setApplicationName(u"civi"_s);
    QIcon::setFallbackThemeName(u"breeze"_s);
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(APP_ID)));
}

std::unique_ptr<QQmlApplicationEngine> civi::createEngine(Backend &backend)
{
    qmlRegisterType<AuthorPicture>("io.github.sabriunal.Civi", 1, 0, "AuthorPicture");
    qmlRegisterType<CommitGraph>("io.github.sabriunal.Civi", 1, 0, "CommitGraph");
    qmlRegisterType<DiffHighlighter>("io.github.sabriunal.Civi", 1, 0, "DiffHighlighter");
    qmlRegisterType<FileFilter>("io.github.sabriunal.Civi", 1, 0, "FileFilter");
    qmlRegisterType<ImageView>("io.github.sabriunal.Civi", 1, 0, "ImageView");
    qmlRegisterType<DiffLines>("io.github.sabriunal.Civi", 1, 0, "DiffLines");
    qmlRegisterType<MessageHighlighter>("io.github.sabriunal.Civi", 1, 0, "MessageHighlighter");
    auto engine = std::make_unique<QQmlApplicationEngine>();
    // The context object provides `repository`, `i18n()` and the rest to every QML file.
    engine->rootContext()->setContextObject(&backend);
    engine->load(QUrl(u"qrc:/qml/Main.qml"_s));
    return engine;
}

civi::Backend *civi::Windows::open(const QString &folder)
{
    auto backend = std::make_unique<Backend>();
    if (!folder.isEmpty()) {
        backend->repository()->openNow(folder);
    }
    auto engine = createEngine(*backend);
    if (engine->rootObjects().isEmpty()) {
        return nullptr;
    }
    Backend *result = backend.get();
    for (const Window &window : m_windows) {
        window.backend->shareSettings(*result);
        result->shareSettings(*window.backend);
    }
    QObject::connect(result, &Backend::windowRequested, result, [this] {
        open();
    });
    // The window with the message goes with it and does not stay alone.
    auto *window = qobject_cast<QWindow *>(engine->rootObjects().first());
    QObject::connect(window, &QWindow::visibleChanged, result, [this, result](bool isVisible) {
        if (!isVisible) {
            // Later, because this comes from the window.
            QTimer::singleShot(0, result, [this, result] {
                close(result);
            });
        }
    });
    m_windows.push_back({std::move(backend), std::move(engine)});
    return result;
}

void civi::Windows::close(const Backend *backend)
{
    const auto window = std::ranges::find(m_windows, backend, [](const Window &window) {
        return window.backend.get();
    });
    if (window == m_windows.end()) {
        return;
    }
    const Window closed = std::move(*window); // until the end of this function
    m_windows.erase(window);
    if (m_windows.empty()) {
        QCoreApplication::quit();
    }
}
