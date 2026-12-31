#pragma once

#include "commitfilemodel.h"
#include "core/repository.h"
#include "historycontroller.h"

#include <QThreadPool>

#include <atomic>

namespace civi {

/// What is in the submodule that is selected among the changed files, for QML: the commits
/// that are new, or the files that have changed in it. The second is for one that has no other commit.
class SubmoduleController : public QObject
{
    Q_OBJECT
    /// As in the repository that it belongs to; empty if no submodule is shown
    Q_PROPERTY(QString path READ path NOTIFY changed)
    /// Whether its files are shown, and not its history
    Q_PROPERTY(bool showsFiles READ showsFiles NOTIFY changed)
    Q_PROPERTY(civi::HistoryController *history READ history CONSTANT)
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// How many files are not in the list; see showMoreFiles()
    Q_PROPERTY(int hiddenFiles READ hiddenFiles NOTIFY filesChanged)
    Q_PROPERTY(QString error READ error NOTIFY filesChanged)

public:
    SubmoduleController();
    ~SubmoduleController() override;

    /// `file` is in the folder of the other repository. Shows nothing if its path is empty.
    void show(const QString &folder, const FileChange &file);
    /// Looks for what is new.
    void refresh();
    void setDiffOptions(const DiffOptions &options);

    QString path() const { return m_file.path; }
    bool showsFiles() const { return m_file.isStale; }
    HistoryController *history() { return &m_history; }
    QAbstractItemModel *files() { return &m_files; }
    int hiddenFiles() const { return int(m_files.files().size()) - m_files.rowCount(); }
    QString error() const { return m_error; }
    Q_INVOKABLE void setFileExpanded(int row, bool expanded) { m_files.setExpanded(row, expanded); }
    Q_INVOKABLE void showMoreFiles();
    /// The commit to stage instead, so that one of the history and all after it are not staged; empty if nothing is left
    Q_INVOKABLE QString commitBefore(int index) const { return m_history.parentInList(index); }

Q_SIGNALS:
    void changed();
    void filesChanged();

private:
    template<typename Work, typename Done>
    void run(Work work, Done done);
    void loadDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file);

    QThreadPool m_pool;
    QString m_folder;
    FileChange m_file;
    bool m_hasHistory = false; // whether m_history has the repository
    std::atomic_int m_round = 0; // counts what was asked for; nothing older is read or shown any more
    Repository m_repository;
    HistoryController m_history;
    CommitFileModel m_files;
    DiffOptions m_diffOptions;
    QString m_error;
};

} // namespace civi
