#include "git.h"

#include "i18n.h"
#include "sandbox.h"

#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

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
        // The files of the user can only be read, so git gets one that includes them.
        if (civi::sandbox::isActive() && !result.contains(u"GIT_CONFIG_GLOBAL"_s)) {
            static const QString config = civi::sandbox::gitConfig(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/git"_L1, QDir::homePath(), result.value(u"XDG_CONFIG_HOME"_s));
            result.insert(u"GIT_CONFIG_GLOBAL"_s, config);
        }
    }
    return result;
}

/// The result of a git that has ended
civi::git::Expected<QByteArray> resultOf(const QProcess &process, const QByteArray &output, const QString &messages, int highestGoodCode)
{
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() <= highestGoodCode) {
        return output;
    }
    // "nothing to commit" is not in stderr.
    const QString message = messages.isEmpty() ? QString::fromUtf8(output).trimmed() : messages;
    return std::unexpected(message.isEmpty() ? civi::_("Git failed without a message") : message);
}

QString couldNotStart(const QString &folder)
{
    return QDir(folder).exists() ? civi::_("Git could not be started") : civi::_("The folder does not exist");
}

} // namespace

civi::git::Expected<QByteArray> civi::git::run(const QString &folder, const QStringList &arguments, const QByteArray &input, int highestGoodCode)
{
    QProcess process;
    process.setProcessEnvironment(environment());
    process.setWorkingDirectory(folder);
    process.start(u"git"_s, arguments);
    if (!process.waitForStarted()) {
        return std::unexpected(couldNotStart(folder));
    }
    process.write(input);
    process.closeWriteChannel();
    process.waitForFinished(-1); // a hook may take its time
    const QByteArray output = process.readAllStandardOutput();
    return resultOf(process, output, QString::fromUtf8(process.readAllStandardError()).trimmed(), highestGoodCode);
}

civi::git::Expected<QByteArray> civi::git::run(const QString &folder, const QStringList &arguments, Task &task, int highestGoodCode)
{
    QProcess process;
    QProcessEnvironment variables = environment();
    for (const auto &[name, value] : task.environment) {
        variables.insert(name, value);
    }
    process.setProcessEnvironment(variables);
    process.setWorkingDirectory(folder);
    process.start(u"git"_s, arguments);
    if (!process.waitForStarted()) {
        return std::unexpected(couldNotStart(folder));
    }
    process.closeWriteChannel();
    process.setReadChannel(QProcess::StandardError);

    // "Receiving objects:  45% (9/20)", again and again in the same line
    static const QRegularExpression step(u"^(?:remote: )?[A-Z][a-z]+(?: [a-z]+)*: +(?:(\\d+)% \\(|\\d+(?:, done\\.)?$)"_s);
    static const QRegularExpression lineEnd(u"[\\r\\n]"_s);
    QByteArray rest;
    QStringList messages;
    const auto read = [&](bool isLast) {
        rest += process.readAllStandardError();
        const qsizetype end = isLast ? rest.size() : std::max(rest.lastIndexOf('\r'), rest.lastIndexOf('\n')) + 1;
        const QString lines = QString::fromUtf8(rest.first(end));
        rest = rest.sliced(end);
        for (const QString &line : lines.split(lineEnd, Qt::SkipEmptyParts)) {
            const auto match = step.match(line);
            if (!match.hasMatch()) {
                messages.append(line);
            } else if (match.hasCaptured(1) && task.progress) {
                task.progress(match.captured(1).toInt());
            }
        }
    };
    bool isStopping = false;
    while (process.state() != QProcess::NotRunning) {
        process.waitForReadyRead(100);
        read(false);
        if (task.isCancelled && !isStopping) {
            isStopping = true;
            process.terminate(); // Git takes away what it has not finished.
            if (!process.waitForFinished(5000)) {
                process.kill();
            }
        }
    }
    read(true);
    task.messages = messages.join(u'\n').trimmed();
    if (task.isCancelled) {
        return std::unexpected(_("Cancelled"));
    }
    return resultOf(process, process.readAllStandardOutput(), task.messages, highestGoodCode);
}
