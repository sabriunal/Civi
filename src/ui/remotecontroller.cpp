#include "remotecontroller.h"

#include "core/i18n.h"
#include "repositorycontroller.h"

#include <QDesktopServices>
#include <QFile>
#include <QProcess>
#include <QtConcurrentRun>

using namespace Qt::StringLiterals;

namespace civi {

namespace {

bool isAboutKeys(const QString &error)
{
    return error.contains("Permission denied (publickey"_L1);
}

/// In the Flatpak, ssh gets the keys only from the agent. Elsewhere it also reads their files.
RemoteController::SshKeys sshKeys()
{
    using enum RemoteController::SshKeys;
    if (!QFile::exists(u"/.flatpak-info"_s)) {
        return Unknown;
    }
    QProcess process;
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(u"ssh-add"_s, {u"-l"_s});
    if (!process.waitForFinished(5000) || process.exitStatus() != QProcess::NormalExit) {
        return Unknown;
    }
    return process.exitCode() == 1 ? None : process.exitCode() == 2 ? NoAgent : Unknown;
}

} // namespace

QString RemoteController::explained(const QString &error, SshKeys keys)
{
    if (!isAboutKeys(error) || keys == SshKeys::Unknown) {
        return error;
    }
    return (keys == SshKeys::None ? _("The SSH agent has no key, and Civi cannot read the files of your keys. Run “ssh-add” in a terminal, and try again.")
                                  : _("No SSH agent is running, and Civi cannot read the files of your keys. Start an agent, add your key with “ssh-add”, and restart Civi."))
        + "\n\n"_L1 + error;
}

RemoteController::RemoteController(RepositoryController &repository)
    : m_repository(repository)
{
    m_pool.setMaxThreadCount(1);
    connect(&m_askpass, &Askpass::asked, this, &RemoteController::setQuestion);
    connect(&m_askpass, &Askpass::ended, this, [this] {
        setQuestion({}, Askpass::Kind::Text);
    });
    // It belongs to the repository that is not there any more.
    connect(&repository, &RepositoryController::repositoryChanged, this, &RemoteController::cancel);
    connect(&repository, &RepositoryController::repositoryChanged, this, &RemoteController::dismissRequest);
}

RemoteController::~RemoteController()
{
    disconnect(&m_askpass, nullptr, this, nullptr);
    cancel();
    m_pool.waitForDone();
}

template<typename Work, typename Done>
void RemoteController::run(const QString &text, Work work, Done done)
{
    if (busy()) {
        return;
    }
    const auto task = std::make_shared<git::Task>();
    task->environment = m_askpass.start();
    task->progress = [this, weak = std::weak_ptr(task)](int percent) {
        QMetaObject::invokeMethod(this, [this, weak, percent] {
            if (m_task && weak.lock() == m_task && percent != m_percent) {
                m_percent = percent;
                Q_EMIT percentChanged();
            }
        }, Qt::QueuedConnection);
    };
    m_task = task;
    m_text = text;
    m_percent = -1;
    m_repository.clearError();
    dismissRequest();
    Q_EMIT busyChanged();
    Q_EMIT percentChanged();
    QtConcurrent::run(&m_pool, [work, task, repository = m_repository.repository()] {
        auto result = work(repository, *task);
        if (!result && isAboutKeys(result.error())) {
            result = std::unexpected(explained(result.error(), sshKeys()));
        }
        return result;
    }).then(this, [this, done, task, folder = m_repository.folder()](const std::invoke_result_t<Work, const Repository &, git::Task &> &result) {
        m_askpass.stop();
        m_task = nullptr;
        Q_EMIT busyChanged();
        if (folder != m_repository.folder()) {
            return;
        }
        if (result) {
            done(*result);
        } else if (!task->isCancelled) {
            m_repository.setError(result.error());
        }
        m_repository.refresh();
    });
}

void RemoteController::fetch(const QString &name)
{
    run(
        name.isEmpty() ? _("Fetching from all remotes…") : QString(_("Fetching from “{name}”…")).replace("{name}"_L1, name),
        [name](const Repository &repository, git::Task &task) {
            return repository.fetch(name, task).transform([] {
                return true;
            });
        },
        [this](bool) {
            Q_EMIT m_repository.noticed(_("Everything new was fetched"));
        });
}

void RemoteController::pull()
{
    run(
        QString(_("Pulling from “{name}”…")).replace("{name}"_L1, m_repository.upstream()),
        [](const Repository &repository, git::Task &task) -> git::Expected<QString> {
            const auto upstream = repository.upstream();
            if (!upstream) {
                return std::unexpected(upstream.error());
            }
            if (const auto done = repository.fetch(upstream->remote, task); !done) {
                return std::unexpected(done.error());
            }
            return upstream->id;
        },
        [this](const QString &id) {
            m_repository.mergeNow(id);
        });
}

void RemoteController::pushCurrent()
{
    if (!m_repository.branch().isEmpty()) {
        push("refs/heads/"_L1 + m_repository.branch());
    }
}

void RemoteController::deleteBranch(const QString &id)
{
    if (busy()) {
        return;
    }
    const auto refs = m_repository.repository().refs(); // only reads, and at once
    const auto lost = m_repository.repository().commitsOnlyIn(id);
    if (!refs || !lost) {
        m_repository.setError(refs ? lost.error() : refs.error());
        return;
    }
    const auto ref = std::ranges::find(refs->list, id, &Ref::id);
    if (ref == refs->list.end() || !refs->remotes.contains(ref->remote)) {
        return;
    }
    const auto text = [ref = *ref](const QString &text) {
        return QString(text).replace("{name}"_L1, ref.name.sliced(ref.remote.size() + 1)).replace("{remote}"_L1, ref.remote);
    };
    QString question = QString(_("Are you sure that you want to permanently delete the remote branch “{name}”?")).replace("{name}"_L1, ref->name);
    question += "\n\n"_L1 + text(_("It is deleted in the repository “{remote}”, for everyone who uses it."));
    if (*lost > 0) {
        question += "\n\n"_L1 + QString(_("Commits that are nowhere else and would be lost: {count}")).replace("{count}"_L1, QString::number(*lost));
    }
    m_repository.ask(_("Confirm Remote Branch Deletion"), question, _("Delete"), u"edit-delete"_s, [this, ref = *ref, text] {
        run(
            text(_("Deleting branch “{name}” from “{remote}”…")),
            [ref](const Repository &repository, git::Task &task) {
                return repository.deleteRemoteBranch(ref, task).transform([] {
                    return true;
                });
            },
            [this, text](bool) {
                Q_EMIT m_repository.noticed(text(_("Branch “{name}” was deleted from “{remote}”")));
            });
    });
}

void RemoteController::push(const QString &id)
{
    if (busy()) {
        return;
    }
    const auto target = m_repository.repository().pushTarget(id); // only reads, and at once
    if (!target) {
        m_repository.setError(target.error());
        return;
    }
    const QString name = id.section(u'/', 2);
    const bool isTag = id.startsWith("refs/tags/"_L1);
    const QString place = isTag ? target->remote : target->remote + u'/' + target->ref.section(u'/', 2);
    const auto text = [name, place](const QString &text) {
        return QString(text).replace("{name}"_L1, name).replace("{place}"_L1, place);
    };
    if (!isTag && !target->isNew && target->commits == 0) {
        Q_EMIT m_repository.noticed(text(_("“{place}” already has everything of “{name}”")));
        return;
    }
    QString question = text(isTag ? _("Do you want to push the tag “{name}” to “{place}”?") : _("Do you want to push “{name}” to “{place}”?"));
    if (!isTag) {
        question += "\n\n"_L1 + QString(_("Commits to push: {count}")).replace("{count}"_L1, QString::number(target->commits));
        if (target->isNew) {
            question += u'\n' + QString(_("The branch does not exist there yet."));
        }
    }
    m_repository.ask(_("Push"), question, _("Push"), u"vcs-push"_s, [this, id, target = *target, text] {
        run(
            text(_("Pushing “{name}” to “{place}”…")),
            [id, target](const Repository &repository, git::Task &task) {
                return repository.push(id, target, task).transform([&task] {
                    return requestLinkIn(task.messages);
                });
            },
            [this, text](const RequestLink &request) {
                const QString pushed = text(_("“{name}” was pushed to “{place}”"));
                if (request.url.isEmpty()) {
                    Q_EMIT m_repository.noticed(pushed);
                } else {
                    setRequest(request, pushed);
                }
            });
    });
}

void RemoteController::setRequest(const RequestLink &request, const QString &text)
{
    m_request = request;
    m_pushedText = text;
    Q_EMIT requestChanged();
}

void RemoteController::openRequest()
{
    QDesktopServices::openUrl(m_request.url);
    dismissRequest();
}

void RemoteController::clone(const QString &url, const QUrl &parent)
{
    run(
        QString(_("Cloning “{url}”…")).replace("{url}"_L1, Remote{{}, url}.address()),
        [url, folder = parent.toLocalFile()](const Repository &, git::Task &task) {
            return Repository::clone(url, folder, task);
        },
        [this](const QString &folder) {
            m_repository.addPath(folder);
        });
}

void RemoteController::updateSubmodules()
{
    m_repository.ask(_("Update Submodules"),
                     _("Do you want to bring all submodules to the commits that belong to this repository? Changes in their files are kept, but commits in them that are on no branch are hard to find afterwards."),
                     _("Update"), u"download"_s, [this] {
                         run(
                             _("Updating submodules…"),
                             [](const Repository &repository, git::Task &task) {
                                 return repository.updateSubmodules(task).transform([] {
                                     return true;
                                 });
                             },
                             [this](bool) {
                                 Q_EMIT m_repository.noticed(_("The submodules are up to date"));
                             });
                     });
}

void RemoteController::cancel()
{
    if (m_task) {
        m_task->isCancelled = true;
        m_askpass.stop();
    }
}

void RemoteController::answer(const QString &text)
{
    m_askpass.answer(text);
}

void RemoteController::refuse()
{
    m_askpass.refuse();
}

void RemoteController::setQuestion(const QString &question, Askpass::Kind kind)
{
    m_question = question;
    m_questionKind = kind;
    Q_EMIT questionChanged();
}

} // namespace civi
