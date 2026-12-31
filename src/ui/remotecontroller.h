#pragma once

#include "askpass.h"
#include "core/repository.h"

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
    /// After pushing: where the server says that a pull request can be made; empty if it does not
    Q_PROPERTY(QString requestAddress READ requestAddress NOTIFY requestChanged)
    /// Whether it is still to be made, and is not there already
    Q_PROPERTY(bool requestIsNew READ requestIsNew NOTIFY requestChanged)
    Q_PROPERTY(QString pushedText READ pushedText NOTIFY requestChanged)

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
    QString requestAddress() const { return m_request.url.toDisplayString(); }
    bool requestIsNew() const { return m_request.isNew; }
    QString pushedText() const { return m_pushedText; }

    /// Gets what is new in all remotes, but changes no branch of the user.
    /// From all remotes, if none is named
    Q_INVOKABLE void fetch(const QString &name = {});
    /// Fetches, and merges the branch that the current one follows.
    Q_INVOKABLE void pull();
    /// Takes the id of a branch or tag. Asks first, because it cannot be taken back.
    Q_INVOKABLE void push(const QString &id);
    Q_INVOKABLE void pushCurrent();
    /// Takes the id of a remote branch, and deletes it there. Asks first, because others use it, too.
    Q_INVOKABLE void deleteBranch(const QString &id);
    /// Clones into a new folder in `parent`, and adds it to the list.
    Q_INVOKABLE void clone(const QString &url, const QUrl &parent);
    /// Asks first, because the submodules may be at other commits that nothing else points to.
    Q_INVOKABLE void updateSubmodules();
    Q_INVOKABLE void openRequest();
    Q_INVOKABLE void dismissRequest() { setRequest({}, {}); }
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void answer(const QString &text);
    Q_INVOKABLE void refuse();

Q_SIGNALS:
    void busyChanged();
    void percentChanged();
    void questionChanged();
    void requestChanged();

private:
    template<typename Work, typename Done>
    void run(const QString &text, Work work, Done done);
    void setRequest(const RequestLink &request, const QString &text);
    void setQuestion(const QString &question, Askpass::Kind kind);

    RepositoryController &m_repository;
    Askpass m_askpass;
    QThreadPool m_pool;
    std::shared_ptr<git::Task> m_task;
    QString m_text;
    int m_percent = -1;
    QString m_question;
    RequestLink m_request;
    QString m_pushedText;
    Askpass::Kind m_questionKind = Askpass::Kind::Text;
};

} // namespace civi
