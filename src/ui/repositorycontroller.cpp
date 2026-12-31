#include "repositorycontroller.h"

#include "core/i18n.h"
#include "core/sandbox.h"

#include <QDesktopServices>
#include <QDir>
#include <QSaveFile>
#include <QtConcurrentRun>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

// As in gitg; the user can set less or more.
constexpr int MaxPastMessages = 100;
constexpr int MaxPastDays = 365;
// Of all files together, so that the window does not stop; as in the history
constexpr int MaxOverviewLines = 3000;

using FileContent = std::pair<git::Expected<QByteArray>, Images>;

FileContent readChange(const Repository &repository, const FileChange &file, const DiffOptions &options)
{
    Images images;
    if (isImage(file.path)) {
        images = readImages(repository.versions(file));
        images.isConflict = file.kind == FileChange::Kind::Conflicted;
    }
    return {repository.diff(file, options), images};
}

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
    , m_maxPastMessages(std::clamp(m_settings.value("maxPastMessages"_L1, MaxPastMessages).toInt(), 1, 100000))
    , m_maxPastDays(std::clamp(m_settings.value("maxPastDays"_L1, MaxPastDays).toInt(), 1, 36500))
{
    m_draftTimer.setSingleShot(true);
    m_draftTimer.setInterval(1000);
    connect(&m_draftTimer, &QTimer::timeout, this, &RepositoryController::saveDraft);
    connect(this, &RepositoryController::messageChanged, &m_draftTimer, qOverload<>(&QTimer::start));
    m_pool.setMaxThreadCount(1);
    // Not with QFileSystemWatcher: in a Flatpak the folder comes from the document portal, which
    // does not tell about what other programs do.
    m_watchTimer.setInterval(2000);
    connect(&m_watchTimer, &QTimer::timeout, this, &RepositoryController::look);
    if (m_settings.value("watchRepository"_L1, true).toBool()) {
        m_watchTimer.start();
    }
    connect(&m_overviewFiles, &CommitFileModel::diffWanted, this, &RepositoryController::loadOverviewDiff);
    connect(this, &RepositoryController::statusChanged, this, &RepositoryController::canCommitChanged);
    for (const auto signal : {&RepositoryController::statusChanged, &RepositoryController::currentIndexChanged, &RepositoryController::overviewChanged}) {
        connect(this, signal, this, &RepositoryController::chosenChanged);
    }
    connect(this, &RepositoryController::messageChanged, this, &RepositoryController::canCommitChanged);
    connect(this, &RepositoryController::amendChanged, this, &RepositoryController::canCommitChanged);
}

RepositoryController::~RepositoryController()
{
    saveDraft();
    ++m_overviewRound;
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

int RepositoryController::conflictCount() const
{
    return int(std::ranges::count(m_status.files, FileChange::Kind::Conflicted, &FileChange::kind));
}

bool RepositoryController::isConflicted(int index) const
{
    return index >= 0 && index < m_status.files.size() && m_status.files[index].kind == FileChange::Kind::Conflicted;
}

bool RepositoryController::canCommit() const
{
    return isOpen() && !m_committing && !m_message.trimmed().isEmpty() && (m_amend || stagedCount() > 0 || m_status.isMerging) && conflictCount() == 0;
}

void RepositoryController::openPath(const QString &folder)
{
    run(
        [folder](const Repository &) {
            return Repository::open(folder);
        },
        [this](const git::Expected<Repository> &result) {
            use(result);
        });
}

void RepositoryController::addPath(const QString &folder)
{
    run(
        [folder](const Repository &) -> git::Expected<QStringList> {
            const auto repository = Repository::open(folder);
            if (repository) {
                return QStringList{repository->root()};
            }
            const QStringList found = Repository::repositoriesIn(folder);
            return found.isEmpty() ? git::Expected<QStringList>(std::unexpected(repository.error())) : found;
        },
        [this](const git::Expected<QStringList> &result) {
            setError(result ? QString() : result.error());
            if (result && result->size() == 1) {
                Q_EMIT added(result->first());
            } else if (result) {
                Q_EMIT severalFound(*result);
            }
        });
}

void RepositoryController::openNow(const QString &folder)
{
    use(Repository::open(folder));
}

void RepositoryController::use(const git::Expected<Repository> &result)
{
    if (!result) {
        setError(result.error());
        return;
    }
    setRepository(*result);
    Q_EMIT opened(folder());
    refresh();
    if (sandbox::isActive()) {
        run(
            [](const Repository &repository) {
                return repository.missingIgnoreFile();
            },
            [this](const QString &file) {
                if (!file.isEmpty()) {
                    Q_EMIT noticed(QString(_("Civi may not read “{file}”, so files that it ignores are shown as new.")).replace("{file}"_L1, file));
                }
            });
    }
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
    m_stamp.clear();
    m_isLooking = false;
    m_discard = nullptr;
    m_mergeMessage.clear();
    m_selectConflict = false;
    m_committing = false;
    setError({});
    setAmend(false);
    setSkipHooks(false);
    setMessage(isOpen() ? m_settings.value(settingsKey("drafts"_L1)).toString() : QString());
    m_pastMessages.clear();
    m_submodules.clear();
    Q_EMIT submodulesChanged();
    Q_EMIT pastMessagesChanged();
    setRead(false);
    setStatus({});
    Q_EMIT repositoryChanged();
}

void RepositoryController::setRead(bool read)
{
    if (read != m_isRead) {
        m_isRead = read;
        Q_EMIT readChanged();
    }
}

void RepositoryController::setWatched(bool watched)
{
    if (watched != isWatched()) {
        watched ? m_watchTimer.start() : m_watchTimer.stop();
        m_settings.setValue("watchRepository"_L1, watched);
        Q_EMIT watchedChanged();
    }
}

void RepositoryController::look()
{
    if (!isOpen() || m_isLooking || m_stamp.isEmpty()) {
        return;
    }
    m_isLooking = true;
    run(
        [](const Repository &repository) {
            return repository.stamp();
        },
        [this](const QByteArray &stamp) {
            m_isLooking = false;
            if (stamp != m_stamp) {
                refresh();
            }
        });
}

void RepositoryController::refresh()
{
    if (!isOpen()) {
        return;
    }
    run(
        [](const Repository &repository) {
            // Before, so that nothing is missed in between
            const QByteArray stamp = repository.stamp();
            return std::pair(repository.status(), stamp);
        },
        [this](const std::pair<git::Expected<Status>, QByteArray> &found) {
            const auto &[result, stamp] = found;
            m_stamp = stamp;
            if (result) {
                setStatus(*result);
                setRead(true);
            } else {
                setError(result.error());
            }
            Q_EMIT refreshed();
        });
}

// The file to go on with after the one at index is gone from its group, such as when it was staged: the next
// one of the group, or else the one before it. If the group is empty now, the next one of any other group.
static int successor(const QList<FileChange> &before, int index, const QList<FileChange> &now)
{
    const auto placeOf = [&](const FileChange &file) {
        const auto found = std::ranges::find_if(now, [&](const FileChange &other) {
            return other.path == file.path && other.group() == file.group();
        });
        return found == now.end() ? -1 : int(found - now.begin());
    };
    for (const bool sameGroup : {true, false}) {
        const auto fits = [&](int i) {
            return (before[i].group() == before[index].group()) == sameGroup ? placeOf(before[i]) : -1;
        };
        for (int i = index + 1; i < before.size(); ++i) {
            if (const int place = fits(i); place >= 0) {
                return place;
            }
        }
        for (int i = index - 1; i >= 0; --i) {
            if (const int place = fits(i); place >= 0) {
                return place;
            }
        }
    }
    return std::min(index, int(now.size()) - 1);
}

void RepositoryController::setStatus(const Status &status)
{
    if (status != m_status) {
        const bool hadFile = m_index >= 0;
        const QList<FileChange> before = m_status.files;
        const FileChange selected = hadFile ? before[m_index] : FileChange();
        const bool sameFiles = status.files == m_status.files;
        const bool wasMerging = isMerging();
        m_status = status;
        const bool mergeStarted = isMerging() && !wasMerging;
        const bool mergeEnded = !isMerging() && wasMerging;
        // A reset makes the list jump.
        if (!sameFiles) {
            m_files.setFiles(status.files);
            const auto same = std::ranges::find_if(m_status.files, [&](const FileChange &file) {
                return file.path == selected.path && file.staged == selected.staged;
            });
            if (!hadFile) {
                m_index = std::min(0, int(m_status.files.size()) - 1);
            } else {
                m_index = same != m_status.files.end() ? int(same - m_status.files.begin()) : successor(before, m_index, m_status.files);
            }
            Q_EMIT currentIndexChanged();
        }
        Q_EMIT statusChanged();
        if (mergeStarted) {
            setAmend(false); // which git does not do now
            suggestMergeMessage(false);
        } else if (mergeEnded && !m_mergeMessage.isEmpty()) {
            if (m_message == m_mergeMessage) {
                setMessage({});
            }
            m_mergeMessage.clear();
        }
    }
    if (std::exchange(m_selectConflict, false)) {
        const auto conflict = std::ranges::find(m_status.files, FileChange::Kind::Conflicted, &FileChange::kind);
        if (conflict != m_status.files.end()) {
            m_index = int(conflict - m_status.files.begin());
            setOverview(-1);
            Q_EMIT currentIndexChanged();
        }
    }
    loadDiff(); // The content may be another one, although the status is the same.
    updateOverview();
}

void RepositoryController::setCurrentIndex(int index)
{
    setOverview(-1); // also for the file that was selected before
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
        setDiff({}, {}, {}, {});
        return;
    }
    using Result = FileContent;
    run(
        [file = m_status.files[m_index], options = m_diffOptions](const Repository &repository) {
            return readChange(repository, file, options);
        },
        [this, request, file = m_status.files[m_index], ignoresWhitespace = m_diffOptions.ignoresWhitespace](const Result &result) {
            if (request != m_diffRequest) {
                return;
            }
            const auto &[diff, images] = result;
            const bool wasIgnoring = std::exchange(m_diffIgnoresWhitespace, ignoresWhitespace);
            setDiff(file, diff.value_or(QByteArray()), diff ? QString() : diff.error(), file.staged ? u"staged"_s : QString(), images);
            if (wasIgnoring != ignoresWhitespace) {
                Q_EMIT diffChanged(); // The text may be the same.
            }
        });
}

void RepositoryController::setDiffOptions(const DiffOptions &options)
{
    m_diffOptions = options;
    loadDiff();
    updateOverview();
}

void RepositoryController::showOverview(int group)
{
    if (std::ranges::contains(m_status.files, FileChange::Group(group), &FileChange::group)) {
        setOverview(group);
    }
}

QList<int> RepositoryController::chosen() const
{
    if (m_overview < 0) {
        return m_index < 0 ? QList<int>() : QList{m_index};
    }
    QList<int> rows;
    for (int row = 0; row < m_status.files.size(); ++row) {
        const FileChange &file = m_status.files[row];
        if (m_overview == ChosenFiles ? m_chosen.contains(file) : int(file.group()) == m_overview) {
            rows.append(row);
        }
    }
    return rows;
}

void RepositoryController::choose(const QList<int> &rows, int current)
{
    if (current < 0 || current >= m_status.files.size()) {
        return;
    }
    QList<FileChange> files;
    for (int row = 0; row < m_status.files.size(); ++row) {
        if (rows.contains(row) && m_status.files[row].staged == m_status.files[current].staged) {
            files.append(m_status.files[row]);
        }
    }
    if (files.size() < 2) {
        setCurrentIndex(current);
        return;
    }
    if (current != m_index) {
        m_index = current;
        Q_EMIT currentIndexChanged();
        loadDiff();
    }
    m_chosen = files;
    if (m_overview == ChosenFiles) {
        updateOverview();
    } else {
        setOverview(ChosenFiles);
    }
}

void RepositoryController::setOverview(int overview)
{
    if (overview != m_overview) {
        m_overview = overview;
        m_overviewFiles.setFiles({}); // The other files are not kept.
        Q_EMIT overviewChanged();
        updateOverview();
    }
}

void RepositoryController::updateOverview()
{
    ++m_overviewRound;
    if (m_overview < 0) {
        return;
    }
    if (m_overview == ChosenFiles) {
        // Those that are still there, although something else may have happened to them
        QList<FileChange> left;
        for (const FileChange &file : m_status.files) {
            const bool wasChosen = std::ranges::any_of(m_chosen, [&](const FileChange &other) {
                return other.path == file.path && other.staged == file.staged;
            });
            if (wasChosen) {
                left.append(file);
            }
        }
        m_chosen = left;
        if (left.size() < 2) {
            const int last = left.isEmpty() ? m_index : int(m_status.files.indexOf(left.first()));
            setOverview(-1);
            setCurrentIndex(last);
            return;
        }
    }
    QList<CommitFile> files;
    for (const int row : chosen()) {
        files.append({.change = m_status.files[row]});
    }
    if (files.isEmpty()) {
        setOverview(-1); // such as after "Stage All"
        return;
    }
    m_overviewFiles.updateFiles(files);
    m_overviewFiles.loadAll();
    Q_EMIT overviewChanged();
}

void RepositoryController::showMoreOverview()
{
    m_overviewFiles.showMore();
    ++m_overviewRound;
    m_overviewFiles.loadAll();
    Q_EMIT overviewChanged();
}

void RepositoryController::loadOverviewDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file)
{
    const std::weak_ptr<FileDiff> target = diff;
    run(
        [this, file, options = m_diffOptions, round = m_overviewRound.load()](const Repository &repository) -> std::optional<FileContent> {
            // The destructor waits for this thread.
            if (round != m_overviewRound) {
                return std::nullopt;
            }
            return readChange(repository, file, options);
        },
        [this, target, file](const std::optional<FileContent> &result) {
            const auto diff = target.lock();
            if (!diff || !result) {
                return;
            }
            const bool isFirst = !diff->isLoaded();
            diff->set(file, result->first, file.staged ? u"staged"_s : u"unstaged"_s, result->second);
            int added = 0;
            int removed = 0;
            const QStringList lines = diff->hasHunks() ? diff->diff().split(u'\n') : QStringList();
            for (const QString &line : lines) {
                added += line.startsWith(u'+');
                removed += line.startsWith(u'-');
            }
            m_overviewFiles.setCounts(diff.get(), added, removed, !diff->hasHunks());
            if (isFirst) {
                m_overviewFiles.expandWithin(diff.get(), MaxOverviewLines);
            }
        });
}

bool RepositoryController::isSubmodule(int index) const
{
    return index >= 0 && index < m_status.files.size() && m_status.files[index].isSubmodule;
}

void RepositoryController::loadSubmodules()
{
    run(
        [](const Repository &repository) {
            return repository.submodules();
        },
        [this](const git::Expected<QList<Submodule>> &result) {
            if (!result) {
                setError(result.error());
                return;
            }
            using State = Submodule::State;
            QVariantList list;
            for (const Submodule &submodule : *result) {
                const QString state = submodule.state == State::NotFetched ? _("Not fetched yet")
                    : submodule.state == State::OtherCommit                ? _("At another commit than the one that belongs to this repository")
                    : submodule.state == State::Conflicted                 ? _("Conflict")
                                                                           : _("Up to date");
                list.append(QVariantMap{{u"path"_s, submodule.path}, {u"state"_s, state}, {u"isFetched"_s, submodule.state != State::NotFetched}});
            }
            if (list != m_submodules) {
                m_submodules = list;
                Q_EMIT submodulesChanged();
            }
        });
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
    if (isConflicted(index)) {
        run(
            [file = m_status.files[index]](const Repository &repository) {
                return repository.hasConflictMarks(file);
            },
            [this, file = m_status.files[index]](bool hasMarks) {
                const Change work = [file](const Repository &repository) {
                    return repository.stage({file});
                };
                if (!hasMarks) {
                    change(work);
                    return;
                }
                ask(_("Conflict"), QString(_("The file “{file}” still has lines that mark a conflict. Do you want to stage it with them?")).replace("{file}"_L1, file.path),
                    _("Stage"), u"go-up"_s, [this, work] {
                        change(work);
                    });
            });
        return;
    }
    if (m_status.files[index].isStale) {
        Q_EMIT noticed(_("Only files in this submodule have changed. Open it and commit them there first."));
        return;
    }
    change([file = m_status.files[index]](const Repository &repository) {
        return file.staged ? repository.unstage({file}) : repository.stage({file});
    });
}

bool RepositoryController::canChangeAny(const QList<int> &rows) const
{
    return std::ranges::any_of(rows, [this](int row) {
        return row >= 0 && row < m_status.files.size() && !isConflicted(row) && !m_status.files[row].isStale;
    });
}

bool RepositoryController::canDiscardAny(const QList<int> &rows) const
{
    return std::ranges::any_of(rows, [this](int row) {
        return canDiscard(row);
    });
}

void RepositoryController::changeAll(const QList<int> &rows, bool stage)
{
    QList<FileChange> files;
    if (stage && !rows.isEmpty() && std::ranges::all_of(rows, [this](int row) {
            return m_status.files.value(row).isStale;
        })) {
        Q_EMIT noticed(_("Only files in these submodules have changed. Open them and commit there first."));
        return;
    }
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

QString RepositoryController::path(int index) const
{
    return m_status.files.value(index).path;
}

void RepositoryController::openFile(int index)
{
    openFileAt(path(index));
}

void RepositoryController::openFileAt(const QString &path)
{
    if (path.isEmpty() || !isOpen()) {
        return;
    }
    const QString file = QDir(folder()).filePath(path);
    if (QFile::exists(file + "/.git"_L1)) {
        openPath(file);
    } else if (std::ranges::any_of(m_status.files, [&path](const auto &changed) { return changed.isSubmodule && changed.path == path; })) {
        // Without a repository of its own there, git would find this one.
        Q_EMIT noticed(_("This submodule is not fetched yet"));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(file));
    }
}

bool RepositoryController::hasFile(const QString &path) const
{
    return isOpen() && !path.isEmpty() && QFileInfo::exists(QDir(folder()).filePath(path));
}

void RepositoryController::openFolderOf(const QString &path) const
{
    if (!isOpen()) {
        return;
    }
    // The folder may be gone, too.
    const QString top = QDir(folder()).absolutePath();
    QString place = QFileInfo(QDir(top).filePath(path)).absolutePath();
    while (place.size() > top.size() && !QFileInfo::exists(place)) {
        place = QFileInfo(place).absolutePath();
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(place));
}

void RepositoryController::openFolder() const
{
    if (isOpen()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder()));
    }
}

QVariantMap RepositoryController::author(bool onlyHere) const
{
    const Author author = onlyHere && !isOpen() ? Author() : Repository::author(isOpen() ? folder() : QDir::homePath(), onlyHere).value_or(Author());
    return {{u"name"_s, author.name}, {u"email"_s, author.email}};
}

QString RepositoryController::setAuthor(const QString &name, const QString &email, bool onlyHere)
{
    auto done = Repository::setAuthor(isOpen() ? folder() : QDir::homePath(), onlyHere, {name, email});
    if (done && !onlyHere && isOpen()) {
        done = Repository::setAuthor(folder(), true, {});
    }
    return done ? QString() : done.error();
}

std::optional<diff::Patch> RepositoryController::patch(int start, int end, int side, bool reverse)
{
    // Without a selection, it is about the whole hunk.
    const auto only = side < 0 || start >= end ? std::nullopt : std::optional(side == 0 ? diff::Side::Old : diff::Side::New);
    const auto result = diff::patchOf(m_rawDiff, linesOf(start, end, side), reverse, only);
    if (!result) {
        setError(_("These lines cannot be taken alone. Select changed lines, and all of them if the end of the file has no line break."));
    }
    return result;
}

void RepositoryController::toggleShown()
{
    // While the change of another file is read, the one selected is not the one that is seen.
    if (m_index >= 0 && m_status.files[m_index] == m_diffFile) {
        toggle(m_index);
    }
}

void RepositoryController::toggleLines(int start, int end, int side)
{
    if (!canChangeLines()) {
        return;
    }
    const bool unstage = m_diffFile.staged;
    if (const auto part = patch(start, end, side, unstage)) {
        change([data = part->data, unstage](const Repository &repository) {
            return unstage ? repository.unstagePatch(data) : repository.stagePatch(data);
        });
    }
}

bool RepositoryController::canDiscard(int index) const
{
    return index >= 0 && index < m_status.files.size() && Repository::canDiscard(m_status.files[index]);
}

void RepositoryController::requestDiscard(const QString &title, const QString &question, const QString &action, Change work)
{
    ask(title, question, action, u"edit-delete"_s, [this, work = std::move(work)] {
        change(work);
    });
}

void RepositoryController::ask(const QString &title, const QString &question, const QString &action, const QString &icon, std::function<void()> work)
{
    // What was asked for is kept, because another file may be selected by the answer.
    m_discard = std::move(work);
    Q_EMIT discardRequested(title, question, action, icon);
}

void RepositoryController::discardLines(int start, int end, int side)
{
    if (!canDiscardLines()) {
        return;
    }
    const auto part = patch(start, end, side, true);
    if (!part) {
        return;
    }
    if (part->isWhole && m_diffFile.kind == FileChange::Kind::Untracked) {
        discardFile(m_index); // to the trash, instead of deleting it
        return;
    }
    requestDiscard(_("Discard changes"), _("Do you want to permanently discard the selected changes?"), _("Discard"), [data = part->data](const Repository &repository) {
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
    discard({file}, QString(question).replace("{file}"_L1, file.path));
}

void RepositoryController::discardFiles(const QList<int> &rows)
{
    QList<FileChange> files;
    bool areNew = true;
    for (const int row : rows) {
        if (canDiscard(row)) {
            files.append(m_status.files[row]);
            areNew = areNew && files.last().kind == FileChange::Kind::Untracked;
        }
    }
    if (files.size() == 1) {
        discardFile(int(m_status.files.indexOf(files.first())));
    } else if (!files.isEmpty()) {
        const QString question = areNew ? _("Do you want to move {count} new files to the trash?")
                                        : _("Do you want to permanently discard all unstaged changes of {count} files? New files among them go to the trash.");
        discard(files, QString(question).replace("{count}"_L1, QString::number(files.size())));
    }
}

void RepositoryController::discard(const QList<FileChange> &files, const QString &question)
{
    ask(_("Discard changes"), question, _("Discard"), u"edit-delete"_s, [this, files] {
        run(
            [files](const Repository &repository) {
                return repository.discardAll(files);
            },
            [this, several = files.size() > 1](const git::Expected<QString> &result) {
                setError(result ? QString() : result.error());
                if (result && !result->isEmpty()) {
                    Q_EMIT noticed(QString(several ? _("The trash cannot be used here. The new files are now in “{folder}”.")
                                                   : _("The trash cannot be used here. The file is now in “{folder}”."))
                                       .replace("{folder}"_L1, *result));
                }
                refresh();
            });
    });
}

void RepositoryController::confirmDiscard()
{
    if (m_discard) {
        std::exchange(m_discard, nullptr)();
    }
}

void RepositoryController::name(Change work)
{
    run(std::move(work), [this](const git::Expected<void> &result) {
        Q_EMIT named(result ? QString() : result.error());
        refresh();
    });
}

void RepositoryController::createBranch(const QString &name, const QString &start, bool switchTo)
{
    this->name([=](const Repository &repository) {
        return repository.createBranch(name, start, switchTo);
    });
}

void RepositoryController::createTag(const QString &name, const QString &start, const QString &message)
{
    this->name([=](const Repository &repository) {
        return repository.createTag(name, start, message);
    });
}

void RepositoryController::renameBranch(const QString &name, const QString &newName)
{
    this->name([=](const Repository &repository) {
        return repository.renameBranch(name, newName);
    });
}

void RepositoryController::switchTo(const QString &id)
{
    change([id](const Repository &repository) {
        return repository.switchTo(id);
    });
}

void RepositoryController::resolve(int index, bool withOurs)
{
    if (!isConflicted(index)) {
        return;
    }
    const FileChange file = m_status.files[index];
    const QString question = withOurs ? _("Do you want to use the version of this branch for the file “{file}”? Everything else in it is lost.")
                                      : _("Do you want to use the incoming version of the file “{file}”? Everything else in it is lost.");
    ask(_("Conflict"), QString(question).replace("{file}"_L1, file.path), _("Use"), u"dialog-ok-apply"_s, [this, file, withOurs] {
        change([file, withOurs](const Repository &repository) {
            return repository.resolve(file, withOurs);
        });
    });
}

void RepositoryController::finish(const git::Expected<Repository::Outcome> &result, const QString &conflictNotice)
{
    setError(result ? QString() : result.error());
    if (result == Repository::Outcome::Conflicts) {
        m_selectConflict = true;
        Q_EMIT conflicted();
        Q_EMIT noticed(conflictNotice);
    }
    refresh();
}

void RepositoryController::suggestMergeMessage(bool replace)
{
    run(
        [](const Repository &repository) {
            return repository.mergeMessage();
        },
        [this, replace](const QString &message) {
            const bool isEmpty = m_message.trimmed().isEmpty();
            if (message.isEmpty() || message == m_message || (!isEmpty && !replace)) {
                return;
            }
            if (!isEmpty) {
                remember(m_message); // so that it is found among the previous messages
                loadPastMessages();
            }
            m_mergeMessage = message;
            setMessage(message);
        });
}

void RepositoryController::merge(const QString &id)
{
    merge(id, true);
}

void RepositoryController::mergeNow(const QString &id)
{
    merge(id, false);
}

void RepositoryController::merge(const QString &id, bool asks)
{
    run(
        [id](const Repository &repository) {
            return repository.incomingCommits(id);
        },
        [this, id, asks](const git::Expected<int> &count) {
            const QString name = id.section(u'/', 2);
            if (!count) {
                setError(count.error());
                return;
            }
            const auto text = [name, branch = branch()](const QString &text) {
                return QString(text).replace("{name}"_L1, name).replace("{branch}"_L1, branch);
            };
            if (*count == 0) {
                Q_EMIT noticed(text(_("“{branch}” already has everything of “{name}”")));
                return;
            }
            const auto work = [this, id, text] {
                run(
                    [id](const Repository &repository) {
                        return repository.merge(id);
                    },
                    [this, text](const git::Expected<Repository::Outcome> &result) {
                        finish(result, _("The merge has conflicts"));
                        if (result == Repository::Outcome::Conflicts) {
                            suggestMergeMessage(true);
                        } else if (result) {
                            Q_EMIT noticed(text(_("“{name}” was merged into “{branch}”")));
                        }
                    });
            };
            if (!asks) {
                work();
                return;
            }
            const QString question = text(_("Do you want to merge “{name}” into “{branch}”?")) + "\n\n"_L1
                + QString(_("Commits that come with it: {count}")).replace("{count}"_L1, QString::number(*count));
            ask(_("Merge"), question, _("Merge"), u"vcs-merge"_s, work);
        });
}

void RepositoryController::pick(const QString &hash, const QString &subject)
{
    const auto text = [subject, branch = branch()](const QString &text) {
        return QString(text).replace("{branch}"_L1, branch).replace("{subject}"_L1, subject);
    };
    ask(_("Cherry-Pick"), text(_("Do you want to cherry-pick “{subject}” onto “{branch}”? Its changes become a new commit there.")), _("Cherry-Pick"), u"vcs-commit"_s, [this, hash, text] {
        run(
            [hash](const Repository &repository) {
                return repository.pick(hash);
            },
            [this, text](const git::Expected<Repository::Outcome> &result) {
                finish(result, _("The cherry-pick has conflicts"));
                if (result == Repository::Outcome::Conflicts) {
                    suggestMergeMessage(true);
                } else if (result == Repository::Outcome::Nothing) {
                    Q_EMIT noticed(text(_("“{branch}” already has the changes of “{subject}”")));
                } else if (result) {
                    Q_EMIT noticed(text(_("“{subject}” was cherry-picked onto “{branch}”")));
                }
            });
    });
}

void RepositoryController::savePatch(const QString &hash, const QUrl &file)
{
    run(
        [hash, path = file.toLocalFile()](const Repository &repository) -> git::Expected<void> {
            const auto patch = repository.patchOf(hash);
            if (!patch) {
                return std::unexpected(patch.error());
            }
            QSaveFile file(path);
            file.setDirectWriteFallback(true); // for a folder where only this file may be written
            if (!file.open(QIODevice::WriteOnly) || file.write(*patch) != patch->size() || !file.commit()) {
                return std::unexpected(file.errorString());
            }
            return {};
        },
        [this, name = file.fileName()](const git::Expected<void> &result) {
            setError(result ? QString() : result.error());
            if (result) {
                Q_EMIT noticed(QString(_("Saved as “{file}”")).replace("{file}"_L1, name));
            }
        });
}

QVariantList RepositoryController::remotes() const
{
    QVariantList list;
    for (const Remote &remote : m_status.remotes) {
        list.append(QVariantMap{{u"name"_s, remote.name}, {u"url"_s, remote.url}, {u"address"_s, remote.address()}});
    }
    return list;
}

void RepositoryController::setRemoteUrl(const QString &name, const QString &url)
{
    this->name([=](const Repository &repository) {
        return repository.setRemoteUrl(name, url);
    });
}

void RepositoryController::removeRemote(const QString &name)
{
    requestDiscard(_("Remove Remote Repository"),
                   QString(_("Do you want to remove “{name}” from this repository? Its branches are no longer listed here, but nothing is deleted there.")).replace("{name}"_L1, name),
                   _("Remove"), [name](const Repository &repository) {
                       return repository.removeRemote(name);
                   });
}

void RepositoryController::abortMerge()
{
    if (isPicking()) {
        requestDiscard(_("Abort Cherry-Pick"), _("Do you want to abort the cherry-pick? What you have resolved so far is lost."), _("Abort Cherry-Pick"), [](const Repository &repository) {
            return repository.abortPick();
        });
        return;
    }
    requestDiscard(_("Abort Merge"), _("Do you want to abort the merge? What you have resolved so far is lost."), _("Abort Merge"), [](const Repository &repository) {
        return repository.abortMerge();
    });
}

void RepositoryController::addRemote(const QString &name, const QString &url)
{
    this->name([=](const Repository &repository) {
        return repository.addRemote(name, url);
    });
}

void RepositoryController::stash(const QString &message, bool withUntracked)
{
    this->name([=](const Repository &repository) {
        return repository.stash(message, withUntracked);
    });
}

void RepositoryController::applyStash(const QString &hash, bool drop)
{
    run(
        [hash, drop](const Repository &repository) {
            return repository.applyStash(hash, drop);
        },
        [this](const git::Expected<Repository::Outcome> &result) {
            finish(result, _("The changes have conflicts. The stash was kept."));
        });
}

void RepositoryController::dropStash(const QString &hash, const QString &name)
{
    requestDiscard(_("Delete Stash"), QString(_("Do you want to permanently delete the stashed changes “{name}”?")).replace("{name}"_L1, name), _("Delete"),
                   [hash](const Repository &repository) {
                       return repository.dropStash(hash);
                   });
}

void RepositoryController::deleteRef(const QString &id)
{
    run(
        [id](const Repository &repository) {
            return repository.commitsOnlyIn(id);
        },
        [this, id](const git::Expected<int> &lost) {
            if (!lost) {
                setError(lost.error());
                return;
            }
            const bool isTag = id.startsWith("refs/tags/"_L1);
            QString question = isTag ? _("Do you want to delete the tag “{name}”?") : _("Do you want to delete the branch “{name}”?");
            question.replace("{name}"_L1, id.section(u'/', 2));
            if (*lost > 0) {
                question += "\n\n"_L1 + QString(_("Commits that are nowhere else and would be lost: {count}")).replace("{count}"_L1, QString::number(*lost));
            }
            requestDiscard(isTag ? _("Delete Tag") : _("Delete Branch"), question, _("Delete"), [id](const Repository &repository) {
                return repository.deleteRef(id);
            });
        });
}

void RepositoryController::setMaxPastMessages(int count)
{
    if (count != m_maxPastMessages) {
        m_maxPastMessages = count;
        m_settings.setValue("maxPastMessages"_L1, count);
        Q_EMIT pastLimitsChanged();
    }
}

void RepositoryController::setMaxPastDays(int days)
{
    if (days != m_maxPastDays) {
        m_maxPastDays = days;
        m_settings.setValue("maxPastDays"_L1, days);
        Q_EMIT pastLimitsChanged();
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
    return group + u'/' + QString::fromLatin1(QUrl::toPercentEncoding(sandbox::hostPath(folder())));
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
    const qint64 start = QDateTime::currentDateTime().addDays(-m_maxPastDays).toSecsSinceEpoch();
    entries.removeIf([start](const QString &entry) {
        return entry.section(u' ', 0, 0).toLongLong() < start;
    });
    m_settings.setValue(key, entries.first(std::min<qsizetype>(entries.size(), m_maxPastMessages)));
}

void RepositoryController::loadPastMessages()
{
    run(
        [count = m_maxPastMessages](const Repository &repository) {
            return repository.pastMessages(count);
        },
        [this](const git::Expected<QList<PastMessage>> &result) {
            QList<PastMessage> messages;
            for (const QString &entry : m_settings.value(settingsKey("messages"_L1)).toStringList()) {
                const qsizetype space = entry.indexOf(u' ');
                messages.append({QDateTime::fromSecsSinceEpoch(QStringView(entry).first(std::max<qsizetype>(space, 0)).toLongLong()), entry.sliced(space + 1)});
            }
            messages += result.value_or(QList<PastMessage>()); // An empty repository has none.
            std::ranges::stable_sort(messages, std::ranges::greater(), &PastMessage::time);

            const QDateTime start = QDateTime::currentDateTime().addDays(-m_maxPastDays);
            QVariantList list;
            QSet<QString> known;
            for (const PastMessage &message : std::as_const(messages)) {
                if (message.time < start || list.size() >= m_maxPastMessages) {
                    break; // The others are older.
                }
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
