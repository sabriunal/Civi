#pragma once

#include "askpass.h"
#include "core/git.h"

#include <QThreadPool>
#include <QUrl>

#include <memory>

namespace civi {

class RepositoryController;

/// What needs the network, for QML. One thing at a time, in a thread of its own, so that
/// files can still be staged meanwhile.
class RemoteController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    /// What is being done
    Q_PROPERTY(QString text READ text NOTIFY busyChanged)
    /// Of the current step; -1 if it is not known
    Q_PROPERTY(int percent READ percent NOTIFY percentChanged)
    /// What git or ssh wants to know; empty if nothing
    Q_PROPERTY(QString question READ question NOTIFY questionChanged)
    /// 0: text, 1: secret text, 2: yes or no, 3: only something to read
    Q_PROPERTY(int questionKind READ questionKind NOTIFY questionChanged)

public:
    /// Whether ssh can use keys here
    enum class SshKeys { Unknown, NoAgent, None };
    /// Adds what to do to an error of ssh, if it is about missing keys.
    static QString explained(const QString &error, SshKeys keys);

    explicit RemoteController(RepositoryController &repository);
    ~RemoteController() override;

    bool busy() const { return m_task != nullptr; }
    QString text() const { return m_text; }
    int percent() const { return m_percent; }
    QString question() const { return m_question; }
    int questionKind() const { return int(m_questionKind); }

    /// Gets what is new in all remotes, but changes no branch of the user.
    Q_INVOKABLE void fetch();
    /// Fetches, and merges the branch that the current one follows.
    Q_INVOKABLE void pull();
    /// Takes the id of a branch or tag. Asks first, because it cannot be taken back.
    Q_INVOKABLE void push(const QString &id);
    Q_INVOKABLE void pushCurrent();
    /// Clones into a new folder in `parent`, and adds it to the list.
    Q_INVOKABLE void clone(const QString &url, const QUrl &parent);
    /// Asks first, because the submodules may be at other commits that nothing else points to.
    Q_INVOKABLE void updateSubmodules();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void answer(const QString &text);
    Q_INVOKABLE void refuse();

Q_SIGNALS:
    void busyChanged();
    void percentChanged();
    void questionChanged();

private:
    template<typename Work, typename Done>
    void run(const QString &text, Work work, Done done);
    void setQuestion(const QString &question, Askpass::Kind kind);

    RepositoryController &m_repository;
    Askpass m_askpass;
    QThreadPool m_pool;
    std::shared_ptr<git::Task> m_task;
    QString m_text;
    int m_percent = -1;
    QString m_question;
    Askpass::Kind m_questionKind = Askpass::Kind::Text;
};

} // namespace civi
