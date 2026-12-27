#include "ui/application.h"
#include "ui/askpass.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QLibraryInfo>
#include <QTranslator>

int main(int argc, char **argv)
{
    if (const auto code = civi::Askpass::runAsClient(argc, argv)) {
        return *code;
    }
    civi::setupStyle();
    // The org.kde.desktop style draws with QStyle, so QGuiApplication is not enough.
    QApplication app(argc, argv);
    civi::setupApplication();

    // Qt's own button and dialog texts
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(&translator);
    }

    QCommandLineParser parser;
    KAboutData about = KAboutData::applicationData();
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(QStringLiteral("folder"), civi::_("Folder of the repository to open"), QStringLiteral("[folder]"));
    parser.process(app);
    about.processCommandLine(&parser);

    civi::Backend backend;
    const auto engine = civi::createEngine(backend);
    if (engine->rootObjects().isEmpty()) {
        qCritical("The interface could not be loaded. Is Kirigami installed?");
        return 1;
    }
    const QStringList folders = parser.positionalArguments();
    if (!folders.isEmpty()) {
        backend.repository()->open(QUrl::fromUserInput(folders.first(), QDir::currentPath(), QUrl::AssumeLocalFile));
    }
    return QCoreApplication::exec();
}
