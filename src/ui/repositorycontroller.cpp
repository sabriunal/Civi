#include "repositorycontroller.h"

#include "core/i18n.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QtConcurrentRun>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr int MaxPastMessages = 100;

/// Git adds this line when signing off, so it does not make another message.
QString withoutSignOff(const QString &message)
{
    QStringList lines = message.split(u'\n');
    while (!lines.isEmpty() && (lines.last().trimmed().isEmpty() || lines.last().startsWith("Signed-off-by: "_L1))) {
        lines.removeLast();
    }
    return lines.join(u'\n');
}

} // namespace

RepositoryController::RepositoryController()
    : m_signOff(m_settings.value("signOff"_L1).toBool())
    , m_sign(m_settings.value("sign"_L1).toBool())
{
    m_draftTimer.setSingleShot(true);
    m_draftTimer.setInterval(1000);
    connect(&m_draftTimer, &QTimer::timeout, this, &RepositoryController::saveDraft);
    connect(this, &RepositoryController::messageChanged, &m_draftTimer, qOverload<>(&QTimer::start));
    m_pool.setMaxThreadCount(1);
    connect(this, &RepositoryController::statusChanged, this, &RepositoryController::canCommitChanged);
    connect(this, &RepositoryController::messageChanged, this, &RepositoryController::canCommitChanged);
    connect(this, &RepositoryController::amendChanged, this, &RepositoryController::canCommitChanged);
}

RepositoryController::~RepositoryController()
{
    saveDraft();
    // Not in the middle of a commit
    m_pool.waitForDone();
}

template<typename Work, typename Done>
void RepositoryController::run(Work work, Done done)
{
    QtConcurrent::run(&m_pool, [work, repository = m_repository] {
        return work(repository);
    }).then(this, [this, done, generation = m_generation](const std::invoke_result_t<Work, const Repository &> &result) {
        if (generation == m_generation) {
            done(result);
        }
    });
}

QString RepositoryController::name() const
{
    return QDir(folder()).dirName();
}

int RepositoryController::stagedCount() const
{
    return int(std::ranges::count(m_status.files, true, &FileChange::staged));
}

bool RepositoryController::canCommit() const
{
    return isOpen() && !m_committing && !m_message.trimmed().isEmpty() && (m_amend || stagedCount() > 0);
}

void RepositoryController::openPath(const QString &folder)
{
    run(
        [folder](const Repository &) {
            return Repository::open(folder);
        },
        [this](const git::Expected<Repository> &result) {
            if (!result) {
                setError(result.error());
                return;
            }
            setRepository(*result);
            Q_EMIT opened(this->folder());
            refresh();
        });
}

void RepositoryController::close()
{
    setRepository({});
}

void RepositoryController::setRepository(const Repository &repository)
{
    saveDraft();
    ++m_generation;
    m_repository = repository;
    m_discard = nullptr;
    m_committing = false;
    setError({});
    setAmend(false);
    setSkipHooks(false);
    setMessage(isOpen() ? m_settings.value(settingsKey("drafts"_L1)).toString() : QString());
    m_pastMessages.clear();
    Q_EMIT pastMessagesChanged();
    setStatus({});
    Q_EMIT repositoryChanged();
}

void RepositoryController::refresh()
{
    if (!isOpen()) {
        return;
    }
    run(
        [](const Repository &repository) {
            return repository.status();
        },
        [this](const git::Expected<Status> &result) {
            if (result) {
                setStatus(*result);
            } else {
                setError(result.error());
            }
        });
}

void RepositoryController::setStatus(const Status &status)
{
    if (status != m_status) {
        const bool hadFile = m_index >= 0;
        const FileChange selected = hadFile ? m_status.files[m_index] : FileChange();
        const bool sameFiles = status.files == m_status.files;
        m_status = status;
        // A reset makes the list jump.
        if (!sameFiles) {
            m_files.setFiles(status.files);
            const auto same = std::ranges::find_if(m_status.files, [&](const FileChange &file) {
                return file.path == selected.path && file.staged == selected.staged;
            });
            // Without the file, go on with the one that took its place.
            m_index = hadFile && same != m_status.files.end() ? int(same - m_status.files.begin())
                                                              : std::min(std::max(m_index, 0), int(m_status.files.size()) - 1);
            Q_EMIT currentIndexChanged();
        }
        Q_EMIT statusChanged();
    }
    loadDiff(); // The content may be another one, although the status is the same.
}

void RepositoryController::setCurrentIndex(int index)
{
    if (index != m_index && index >= -1 && index < m_status.files.size()) {
        m_index = index;
        Q_EMIT currentIndexChanged();
        loadDiff();
    }
}

void RepositoryController::selectStaged(int step)
{
    // The staged files come first.
    const int count = stagedCount();
    if (count > 0) {
        setCurrentIndex(std::clamp(m_index + step, 0, count - 1));
    }
}

void RepositoryController::loadDiff()
{
    const int request = ++m_diffRequest;
    if (m_index < 0) {
        setDiff({}, {}, {});
        return;
    }
    run(
        [file = m_status.files[m_index]](const Repository &repository) {
            return repository.diff(file);
        },
        [this, request, file = m_status.files[m_index]](const git::Expected<QByteArray> &result) {
            if (request == m_diffRequest) {
                setDiff(file, result.value_or(QByteArray()), result ? QString() : result.error());
            }
        });
}

QString RepositoryController::diff() const
{
    return diff::toDisplay(m_diff);
}

void RepositoryController::setDiff(const FileChange &file, const QByteArray &diff, const QString &error)
{
    // Setting the same text again would drop the selection.
    if (file != m_diffFile || diff != m_rawDiff || error != m_diffError) {
        m_diffFile = file;
        m_rawDiff = diff;
        m_diff = diff::withoutHeader(QString::fromUtf8(diff));
        m_diffError = error;
        Q_EMIT diffChanged();
    }
}

void RepositoryController::setError(const QString &error)
{
    if (error != m_error) {
        m_error = error;
        Q_EMIT errorChanged();
    }
}

void RepositoryController::change(Change work)
{
    run(std::move(work), [this](const git::Expected<void> &result) {
        setError(result ? QString() : result.error());
        refresh();
    });
}

void RepositoryController::toggle(int index)
{
    if (index < 0 || index >= m_status.files.size()) {
        return;
    }
    change([file = m_status.files[index]](const Repository &repository) {
        return file.staged ? repository.unstage({file}) : repository.stage({file});
    });
}

void RepositoryController::changeAll(const QList<int> &rows, bool stage)
{
    QList<FileChange> files;
    for (const int row : rows) {
        const FileChange file = m_status.files.value(row);
        if (!file.path.isEmpty() && file.staged != stage && file.kind != FileChange::Kind::Conflicted) {
            files.append(file);
        }
    }
    change([files, stage](const Repository &repository) {
        return stage ? repository.stage(files) : repository.unstage(files);
    });
}

void RepositoryController::setMessage(const QString &message)
{
    if (message != m_message) {
        m_message = message;
        Q_EMIT messageChanged();
    }
}

void RepositoryController::setAmend(bool amend)
{
    if (amend == m_amend) {
        return;
    }
    m_amend = amend;
    Q_EMIT amendChanged();
    if (!amend && !m_amendedMessage.isEmpty() && m_message == m_amendedMessage) {
        setMessage({}); // It belongs to the last commit, not to a new one.
    }
    m_amendedMessage.clear();
    if (amend && m_message.trimmed().isEmpty()) {
        run(
            [](const Repository &repository) {
                return repository.lastMessage();
            },
            [this](const git::Expected<QString> &result) {
                // Something may have been typed meanwhile.
                if (result && m_amend && m_message.trimmed().isEmpty()) {
                    m_amendedMessage = *result;
                    setMessage(*result);
                }
            });
    }
}

void RepositoryController::commit()
{
    if (!canCommit()) {
        return;
    }
    m_committing = true;
    Q_EMIT canCommitChanged();
    run(
        [message = m_message, options = CommitOptions{m_amend, m_signOff, m_sign, m_skipHooks}](const Repository &repository) {
            return repository.commit(message, options);
        },
        [this, message = m_message](const git::Expected<void> &result) {
            m_committing = false;
            setError(result ? QString() : result.error());
            if (result) {
                // Keep what was typed while a hook was running.
                if (m_message == message) {
                    setMessage({});
                }
                setAmend(false);
                setSkipHooks(false);
                saveDraft();
                remember(message);
                Q_EMIT committed();
            }
            Q_EMIT canCommitChanged();
            refresh();
        });
}

QString RepositoryController::code(int start, int end) const
{
    const QString text = diff::codeIn(m_diff, start, end);
    return text.isEmpty() ? m_diff.sliced(start, end - start) : text;
}

void RepositoryController::copy(int start, int end, bool withSigns) const
{
    // From m_diff, because the text in the view has other characters for some.
    copyText(withSigns ? m_diff.sliced(start, end - start) : code(start, end));
}

void RepositoryController::copyText(const QString &text) const
{
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
    }
}

QString RepositoryController::path(int index) const
{
    return m_status.files.value(index).path;
}

void RepositoryController::openFile(int index) const
{
    if (const QString file = path(index); !file.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(folder()).filePath(file)));
    }
}

int RepositoryController::hunkFrom(int position, int step) const
{
    int previous = -1;
    for (qsizetype start = 0; start >= 0 && start < m_diff.size();) {
        if (QStringView(m_diff).sliced(start).startsWith("@@"_L1)) {
            if (step > 0 && start > position) {
                return int(start);
            }
            if (step < 0 && start < position) {
                previous = int(start);
            }
        }
        const qsizetype newline = m_diff.indexOf(u'\n', start);
        start = newline < 0 ? -1 : newline + 1;
    }
    return previous;
}

std::optional<diff::Patch> RepositoryController::patch(int start, int end, bool reverse)
{
    const auto result = diff::patchOf(m_rawDiff, diff::linesOf(m_diff, start, end), reverse);
    if (!result) {
        setError(_("These lines cannot be taken alone. Select changed lines, and all of them if the end of the file has no line break."));
    }
    return result;
}

void RepositoryController::toggleLines(int start, int end)
{
    if (!canChangeLines()) {
        return;
    }
    const bool unstage = m_diffFile.staged;
    if (const auto part = patch(start, end, unstage)) {
        change([data = part->data, unstage](const Repository &repository) {
            return unstage ? repository.unstagePatch(data) : repository.stagePatch(data);
        });
    }
}

bool RepositoryController::canDiscard(int index) const
{
    return index >= 0 && index < m_status.files.size() && Repository::canDiscard(m_status.files[index]);
}

void RepositoryController::requestDiscard(const QString &question, Change work)
{
    // What was asked for is kept, because another file may be selected by the answer.
    m_discard = std::move(work);
    Q_EMIT discardRequested(question);
}

void RepositoryController::discardLines(int start, int end)
{
    if (!canDiscardLines()) {
        return;
    }
    const auto part = patch(start, end, true);
    if (!part) {
        return;
    }
    if (part->isWhole && m_diffFile.kind == FileChange::Kind::Untracked) {
        discardFile(m_index); // to the trash, instead of deleting it
        return;
    }
    requestDiscard(_("Do you want to permanently discard the selected changes?"), [data = part->data](const Repository &repository) {
        return repository.discardPatch(data);
    });
}

void RepositoryController::discardFile(int index)
{
    if (!canDiscard(index)) {
        return;
    }
    const FileChange file = m_status.files[index];
    const QString question = file.kind == FileChange::Kind::Untracked ? _("Do you want to move the new file “{file}” to the trash?")
                                                                      : _("Do you want to permanently discard all unstaged changes of the file “{file}”?");
    requestDiscard(QString(question).replace("{file}"_L1, file.path), [file](const Repository &repository) {
        return repository.discard(file);
    });
}

void RepositoryController::confirmDiscard()
{
    if (m_discard) {
        change(std::exchange(m_discard, nullptr));
    }
}

void RepositoryController::setSignOff(bool signOff)
{
    if (signOff != m_signOff) {
        m_signOff = signOff;
        m_settings.setValue("signOff"_L1, signOff);
        Q_EMIT commitOptionsChanged();
    }
}

void RepositoryController::setSign(bool sign)
{
    if (sign != m_sign) {
        m_sign = sign;
        m_settings.setValue("sign"_L1, sign);
        Q_EMIT commitOptionsChanged();
    }
}

void RepositoryController::setSkipHooks(bool skip)
{
    if (skip != m_skipHooks) {
        m_skipHooks = skip;
        Q_EMIT commitOptionsChanged();
    }
}

QString RepositoryController::settingsKey(QLatin1StringView group) const
{
    // A slash would make a group.
    return group + u'/' + QString::fromLatin1(QUrl::toPercentEncoding(folder()));
}

void RepositoryController::saveDraft()
{
    m_draftTimer.stop();
    // The message of an amended commit must not come back as that of a new one.
    if (!isOpen() || m_amend) {
        return;
    }
    if (m_message.trimmed().isEmpty()) {
        m_settings.remove(settingsKey("drafts"_L1));
    } else {
        m_settings.setValue(settingsKey("drafts"_L1), m_message);
    }
}

void RepositoryController::remember(const QString &message)
{
    // Each entry is the time in seconds, a space and the text.
    const QString key = settingsKey("messages"_L1);
    QStringList entries = m_settings.value(key).toStringList();
    entries.prepend(QString::number(QDateTime::currentSecsSinceEpoch()) + u' ' + message.trimmed());
    m_settings.setValue(key, entries.first(std::min<qsizetype>(entries.size(), MaxPastMessages)));
}

void RepositoryController::loadPastMessages()
{
    run(
        [](const Repository &repository) {
            return repository.pastMessages(MaxPastMessages);
        },
        [this](const git::Expected<QList<PastMessage>> &result) {
            QList<PastMessage> messages;
            for (const QString &entry : m_settings.value(settingsKey("messages"_L1)).toStringList()) {
                const qsizetype space = entry.indexOf(u' ');
                messages.append({QDateTime::fromSecsSinceEpoch(QStringView(entry).first(std::max<qsizetype>(space, 0)).toLongLong()), entry.sliced(space + 1)});
            }
            messages += result.value_or(QList<PastMessage>()); // An empty repository has none.
            std::ranges::stable_sort(messages, std::ranges::greater(), &PastMessage::time);

            QVariantList list;
            QSet<QString> known;
            for (const PastMessage &message : std::as_const(messages)) {
                const QString text = withoutSignOff(message.text);
                if (!text.isEmpty() && !known.contains(text)) {
                    known.insert(text);
                    list.append(QVariantMap{{u"text"_s, text}, {u"subject"_s, text.section(u'\n', 0, 0)}, {u"time"_s, message.time}});
                }
            }
            if (list != m_pastMessages) {
                m_pastMessages = list;
                Q_EMIT pastMessagesChanged();
            }
        });
}

} // namespace civi
