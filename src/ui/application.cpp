#include "application.h"

#include "difflines.h"

#include <QApplication>
#include <QIcon>
#include <QLoggingCategory>
#include <QQmlContext>

using namespace Qt::StringLiterals;

void civi::setupStyle()
{
    // The sandbox hides the disks, which Solid reports whenever it looks for them.
    // QT_LOGGING_RULES can still turn the message on.
    QLoggingCategory::setFilterRules(u"kf.solid.backends.udisks2.warning=false"_s);
    // Plasma sets this by itself; other desktops need the hint.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }
}

void civi::setupApplication()
{
    setupTranslations();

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
    qmlRegisterType<DiffLines>("io.github.sabriunal.civi", 1, 0, "DiffLines");
    auto engine = std::make_unique<QQmlApplicationEngine>();
    // The context object provides `repository`, `i18n()` and the rest to every QML file.
    engine->rootContext()->setContextObject(&backend);
    engine->load(QUrl(u"qrc:/qml/Main.qml"_s));
    return engine;
}
