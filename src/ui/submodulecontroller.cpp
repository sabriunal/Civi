#include "submodulecontroller.h"

#include <QDir>
#include <QtConcurrentRun>

#include <algorithm>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace civi {

SubmoduleController::SubmoduleController()
{
    m_pool.setMaxThreadCount(1);
    m_history.setActive(true); // It has no repository while nothing is shown.
    connect(&m_files, &CommitFileModel::diffWanted, this, &SubmoduleController::loadDiff);
}

SubmoduleController::~SubmoduleController()
{
    ++m_round;
    m_pool.clear();
    m_pool.waitForDone();
}

template<typename Work, typename Done>
void SubmoduleController::run(Work work, Done done)
{
    using Result = std::invoke_result_t<Work>;
    // The destructor waits for the thread.
    QtConcurrent::run(&m_pool, [this, work, round = m_round.load()]() -> std::optional<Result> {
        return round == m_round ? std::optional(work()) : std::nullopt;
    }).then(this, [this, done, round = m_round.load()](const std::optional<Result> &result) {
        if (result && round == m_round) {
            done(*result);
        }
    });
}

void SubmoduleController::show(const QString &folder, const FileChange &file)
{
    const FileChange before = std::exchange(m_file, file);
    if (folder == m_folder && file.path == before.path && file.isStale == before.isStale) {
        if (file != before) {
            refresh(); // It is at another commit, or the staged change of the same one is shown.
        }
        return;
    }
    ++m_round;
    m_folder = folder;
    m_repository = {};
    m_error.clear();
    m_hasHistory = false;
    m_history.setRepository({});
    m_files.setFiles({});
    Q_EMIT changed();
    Q_EMIT filesChanged();
    if (file.path.isEmpty()) {
        return;
    }
    run(
        [submodule = QDir(folder).filePath(file.path)] {
            return Repository::open(submodule);
        },
        [this](const git::Expected<Repository> &result) {
            if (result) {
                m_repository = *result;
                refresh();
            } else {
                m_error = result.error();
                Q_EMIT filesChanged();
            }
        });
}

void SubmoduleController::refresh()
{
    if (m_repository.isNull()) {
        return;
    }
    if (!m_file.isStale) {
        ++m_round;
        run(
            [repository = m_repository, file = m_file] {
                return repository.newCommits(file.oldCommit, file.newCommit);
            },
            [this](const git::Expected<HistoryQuery> &range) {
                m_error = range ? QString() : range.error();
                Q_EMIT filesChanged();
                if (!range) {
                    return;
                }
                m_history.setRange(*range);
                if (std::exchange(m_hasHistory, true)) {
                    m_history.refresh();
                } else {
                    m_history.setRepository(m_repository);
                }
            });
        return;
    }
    ++m_round;
    run(
        [repository = m_repository] {
            return repository.status();
        },
        [this](const git::Expected<Status> &result) {
            m_error = result ? QString() : result.error();
            const QList<FileChange> changes = result ? result->files : QList<FileChange>();
            // A new list folds everything, so not without a need.
            if (!std::ranges::equal(changes, m_files.files(), {}, {}, &CommitFile::change)) {
                QList<CommitFile> files;
                for (const FileChange &change : changes) {
                    files.append({.change = change});
                }
                m_files.setFiles(files);
            }
            m_files.loadAll();
            Q_EMIT filesChanged();
        });
}

void SubmoduleController::setDiffOptions(const DiffOptions &options)
{
    m_diffOptions = options;
    m_history.setDiffOptions(options);
    m_files.reload();
}

void SubmoduleController::showMoreFiles()
{
    m_files.showMore();
    m_files.loadAll();
    Q_EMIT filesChanged();
}

void SubmoduleController::loadDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file)
{
    const std::weak_ptr<FileDiff> target = diff;
    run(
        [repository = m_repository, file, options = m_diffOptions] {
            return readChange(repository, file, options);
        },
        [this, target, file](const FileContent &content) {
            if (const auto diff = target.lock()) {
                m_files.show(diff.get(), file, content);
            }
        });
}

} // namespace civi
