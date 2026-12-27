#include "git.h"

#include "i18n.h"

#include <QDir>
#include <QProcess>

using namespace Qt::StringLiterals;

namespace {

QProcessEnvironment environment()
{
    auto result = QProcessEnvironment::systemEnvironment();
    // Nobody can answer a question in a terminal.
    result.insert(u"GIT_TERMINAL_PROMPT"_s, u"0"_s);
    result.insert(u"GIT_EDITOR"_s, u"true"_s);
    // Names of files such as "*.txt" are not patterns.
    result.insert(u"GIT_LITERAL_PATHSPECS"_s, u"1"_s);
    // Looking at a repository must not get in the way of git in a terminal.
    result.insert(u"GIT_OPTIONAL_LOCKS"_s, u"0"_s);
    // Set by a hook or `git difftool` that started us, these would choose another repository.
    for (const QString &name : {u"GIT_DIR"_s, u"GIT_WORK_TREE"_s, u"GIT_INDEX_FILE"_s, u"GIT_PREFIX"_s}) {
        result.remove(name);
    }
    // In the sandbox this points to a folder of our own, without the user's git/config.
    if (result.contains(u"FLATPAK_ID"_s)) {
        result.insert(u"XDG_CONFIG_HOME"_s, result.value(u"HOST_XDG_CONFIG_HOME"_s, QDir::homePath() + "/.config"_L1));
    }
    return result;
}

} // namespace

civi::git::Expected<QByteArray> civi::git::run(const QString &folder, const QStringList &arguments, const QByteArray &input, int highestGoodCode)
{
    QProcess process;
    process.setProcessEnvironment(environment());
    process.setWorkingDirectory(folder);
    process.start(u"git"_s, arguments);
    if (!process.waitForStarted()) {
        return std::unexpected(QDir(folder).exists() ? _("Git could not be started") : _("The folder does not exist"));
    }
    process.write(input);
    process.closeWriteChannel();
    process.waitForFinished(-1); // a hook may take its time
    const QByteArray output = process.readAllStandardOutput();
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() <= highestGoodCode) {
        return output;
    }
    QString message = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (message.isEmpty()) {
        message = QString::fromUtf8(output).trimmed(); // "nothing to commit" is not in stderr
    }
    return std::unexpected(message.isEmpty() ? _("Git failed without a message") : message);
}
