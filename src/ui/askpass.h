// How git and ssh ask for passwords. They start a program for each question, which is Civi
// itself. It passes the question on to the running Civi through a socket and prints the answer.
// Nothing of this is written to the disk or to a log.
#pragma once

#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>

#include <optional>

namespace civi {

class Askpass : public QObject
{
    Q_OBJECT

public:
    enum class Kind { Text, Secret, Confirmation, Notice };

    /// Call first in main(). Returns the exit code if this process was only started to ask.
    static std::optional<int> runAsClient(int argc, char **argv);

    Askpass();

    /// Accepts questions until stop(). Returns the environment that makes git ask here.
    QList<std::pair<QString, QString>> start();
    void stop();
    void answer(const QString &text);
    void refuse();

Q_SIGNALS:
    void asked(const QString &text, civi::Askpass::Kind kind);
    /// The question needs no answer any more.
    void ended();

private:
    void next();
    void read();
    void reply(const QByteArray &data);

    QLocalServer m_server;
    QPointer<QLocalSocket> m_client;
};

} // namespace civi
