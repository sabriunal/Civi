#include "askpass.h"

#include "core/i18n.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QUuid>

#include <cstdio>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr char SocketVariable[] = "CIVI_ASKPASS";

/// The usual questions in the language of the user
QString translated(const QString &question)
{
    static const QRegularExpression name(u"^Username for '(.+)': ?$"_s);
    static const QRegularExpression password(u"^Password for '(.+)': ?$"_s);
    static const QRegularExpression sshPassword(u"^(\\S+)'s password: ?$"_s);
    static const QRegularExpression passphrase(u"^Enter passphrase for (?:key )?[\"']?(.+?)[\"']?: ?$"_s);
    const std::pair<const QRegularExpression &, QString> known[] = {
        {name, _("User name for {place}")},
        {password, _("Password for {place}")},
        {sshPassword, _("Password for {place}")},
        {passphrase, _("Passphrase of the key {place}")},
    };
    for (const auto &[expression, text] : known) {
        if (const auto match = expression.match(question); match.hasMatch()) {
            return QString(text).replace("{place}"_L1, match.captured(1));
        }
    }
    return question.trimmed();
}

} // namespace

std::optional<int> Askpass::runAsClient(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty(SocketVariable) || argc != 2) {
        return std::nullopt;
    }
    const QCoreApplication app(argc, argv);
    QLocalSocket socket;
    socket.connectToServer(qEnvironmentVariable(SocketVariable));
    if (!socket.waitForConnected()) {
        return 1;
    }
    // ssh says so if no text is wanted.
    socket.write(qgetenv("SSH_ASKPASS_PROMPT") + '\n' + argv[1] + '\0');
    socket.flush();
    QByteArray answer;
    while (socket.waitForReadyRead(-1)) {
        answer += socket.readAll();
    }
    answer += socket.readAll();
    if (!answer.startsWith('+')) {
        return 1;
    }
    std::puts(answer.constData() + 1);
    return 0;
}

Askpass::Askpass()
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &Askpass::next);
}

QList<std::pair<QString, QString>> Askpass::start()
{
    stop();
    if (!m_server.listen("civi-"_L1 + QUuid::createUuid().toString(QUuid::WithoutBraces))) {
        return {};
    }
    const QString program = QCoreApplication::applicationFilePath();
    return {
        {u"GIT_ASKPASS"_s, program},
        {u"SSH_ASKPASS"_s, program},
        {u"SSH_ASKPASS_REQUIRE"_s, u"force"_s}, // also if Civi was started in a terminal
        {QString::fromLatin1(SocketVariable), m_server.fullServerName()},
    };
}

void Askpass::stop()
{
    m_server.close();
    if (m_client) {
        m_client->abort();
    }
}

void Askpass::next()
{
    if (m_client || !m_server.hasPendingConnections()) {
        return;
    }
    m_client = m_server.nextPendingConnection();
    connect(m_client, &QLocalSocket::readyRead, this, &Askpass::read);
    connect(m_client, &QLocalSocket::disconnected, this, [this, client = m_client.get()] {
        client->deleteLater();
        if (client == m_client) {
            m_client = nullptr;
            Q_EMIT ended();
            next();
        }
    });
    read();
}

void Askpass::read()
{
    if (!m_client || !m_client->peek(m_client->bytesAvailable()).contains('\0')) {
        return;
    }
    const QByteArray data = m_client->readAll();
    const qsizetype line = data.indexOf('\n');
    const QByteArray hint = data.first(line);
    const QString question = QString::fromUtf8(data.sliced(line + 1).chopped(1));
    if (hint == "none") {
        Q_EMIT asked(question.trimmed(), Kind::Notice);
    } else if (hint == "confirm") {
        Q_EMIT asked(question.trimmed(), Kind::Confirmation);
    } else if (question.contains("(yes/no"_L1)) {
        Q_EMIT asked(QString(_("This server is not known yet. Compare its fingerprint with the one that its owner has published.")) + "\n\n"_L1 + question.trimmed(),
                     Kind::Confirmation);
    } else {
        Q_EMIT asked(translated(question), question.startsWith("Username for "_L1) ? Kind::Text : Kind::Secret);
    }
}

void Askpass::reply(const QByteArray &data)
{
    if (m_client) {
        m_client->write(data);
        m_client->disconnectFromServer(); // after all is written
    }
}

void Askpass::answer(const QString &text)
{
    reply('+' + text.toUtf8());
}

void Askpass::refuse()
{
    reply("-");
}

} // namespace civi
