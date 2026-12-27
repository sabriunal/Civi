#pragma once

#include "core/repository.h"
#include "filemodel.h"
#include "core/diff.h"

#include <QSettings>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <functional>

namespace civi {

/// The open repository, for QML. Runs git in one background thread, in the order
/// of the calls.
class RepositoryController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY repositoryChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY repositoryChanged)
    Q_PROPERTY(QString name READ name NOTIFY repositoryChanged)
    /// Empty if HEAD is detached
    Q_PROPERTY(QString branch READ branch NOTIFY statusChanged)
    Q_PROPERTY(bool hasCommits READ hasCommits NOTIFY statusChanged)
    Q_PROPERTY(int stagedCount READ stagedCount NOTIFY statusChanged)
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// The row whose diff is shown; -1 if there is none
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool currentIsStaged READ currentIsStaged NOTIFY currentIndexChanged)
    Q_PROPERTY(QString diff READ diff NOTIFY diffChanged)
    Q_PROPERTY(QString diffError READ diffError NOTIFY diffChanged)
    /// The file that `diff` belongs to
    Q_PROPERTY(QString diffPath READ diffPath NOTIFY diffChanged)
    Q_PROPERTY(bool diffIsStaged READ diffIsStaged NOTIFY diffChanged)
    /// Whether a part of the diff can be staged or unstaged, and discarded
    Q_PROPERTY(bool canChangeLines READ canChangeLines NOTIFY diffChanged)
    Q_PROPERTY(bool canDiscardLines READ canDiscardLines NOTIFY diffChanged)
    Q_PROPERTY(QString message READ message WRITE setMessage NOTIFY messageChanged)
    /// Maps with `text`, `subject` and `time`, the newest first; see loadPastMessages()
    Q_PROPERTY(QVariantList pastMessages READ pastMessages NOTIFY pastMessagesChanged)
    Q_PROPERTY(bool amend READ amend WRITE setAmend NOTIFY amendChanged)
    Q_PROPERTY(bool signOff READ signOff WRITE setSignOff NOTIFY commitOptionsChanged)
    Q_PROPERTY(bool sign READ sign WRITE setSign NOTIFY commitOptionsChanged)
    /// Only for the next commit
    Q_PROPERTY(bool skipHooks READ skipHooks WRITE setSkipHooks NOTIFY commitOptionsChanged)
    Q_PROPERTY(bool canCommit READ canCommit NOTIFY canCommitChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    RepositoryController();
    ~RepositoryController() override;

    bool isOpen() const { return !m_repository.isNull(); }
    QString folder() const { return m_repository.root(); }
    QString name() const;
    QString branch() const { return m_status.branch; }
    bool hasCommits() const { return m_status.hasCommits; }
    int stagedCount() const;
    QAbstractItemModel *files() { return &m_files; }
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int index);
    bool currentIsStaged() const { return m_index >= 0 && m_status.files[m_index].staged; }
    QString diff() const;
    QString diffError() const { return m_diffError; }
    QString diffPath() const { return m_diffFile.path; }
    bool diffIsStaged() const { return m_diffFile.staged; }
    bool canChangeLines() const { return m_diff.startsWith(QLatin1String("@@ ")); }
    bool canDiscardLines() const { return canChangeLines() && Repository::canDiscard(m_diffFile); }
    QString message() const { return m_message; }
    void setMessage(const QString &message);
    QVariantList pastMessages() const { return m_pastMessages; }
    bool amend() const { return m_amend; }
    void setAmend(bool amend);
    bool signOff() const { return m_signOff; }
    void setSignOff(bool signOff);
    bool sign() const { return m_sign; }
    void setSign(bool sign);
    bool skipHooks() const { return m_skipHooks; }
    void setSkipHooks(bool skip);
    bool canCommit() const;
    QString error() const { return m_error; }

    Q_INVOKABLE void open(const QUrl &folder) { openPath(folder.toLocalFile()); }
    Q_INVOKABLE void openPath(const QString &folder);
    Q_INVOKABLE void close();
    Q_INVOKABLE void refresh();
    /// Stages an unstaged file, or the other way around.
    Q_INVOKABLE void toggle(int index);
    /// Stages the files in these rows, but not those with conflicts, or unstages them.
    Q_INVOKABLE void changeAll(const QList<int> &rows, bool stage);
    // Positions in the text of the diff. If nothing is selected, `start` is the same as
    // `end` and the hunk around it is meant.
    /// Stages lines, or unstages them if the diff is that of a staged file.
    Q_INVOKABLE void toggleLines(int start, int end);
    /// These ask with discardRequested(); confirmDiscard() then does it.
    Q_INVOKABLE void discardLines(int start, int end);
    Q_INVOKABLE void discardFile(int index);
    Q_INVOKABLE void confirmDiscard();
    Q_INVOKABLE void cancelDiscard() { m_discard = nullptr; }
    Q_INVOKABLE bool canDiscard(int index) const;
    /// Where the next (1) or previous (-1) hunk starts; -1 if there is none
    Q_INVOKABLE int hunkFrom(int position, int step) const;
    /// The code in a part of the diff, without signs, or the text as it is if the part
    /// has no code, such as the function in the header of a hunk.
    Q_INVOKABLE QString code(int start, int end) const;
    Q_INVOKABLE QString path(int index) const;
    Q_INVOKABLE void openFile(int index) const;
    Q_INVOKABLE void copyText(const QString &text) const;

    /// Selects the next (1) or previous (-1) staged file.
    Q_INVOKABLE void selectStaged(int step);
    Q_INVOKABLE void commit();
    /// Those that were committed with Civi, also if the commit is gone, and those of the
    /// user's other commits
    Q_INVOKABLE void loadPastMessages();
    Q_INVOKABLE void clearError() { setError({}); }
    /// Copies a part of the diff, given by positions in its text.
    Q_INVOKABLE void copy(int start, int end, bool withSigns) const;

Q_SIGNALS:
    void opened(const QString &folder);
    void repositoryChanged();
    void statusChanged();
    void currentIndexChanged();
    void diffChanged();
    void messageChanged();
    void pastMessagesChanged();
    void amendChanged();
    void canCommitChanged();
    void errorChanged();
    void commitOptionsChanged();
    void discardRequested(const QString &question);
    void committed();

private:
    /// Runs `work` in the background and gives its result to `done`, unless another
    /// repository was opened meanwhile.
    template<typename Work, typename Done>
    void run(Work work, Done done);
    /// Changes the index, then shows the new status.
    using Change = std::function<git::Expected<void>(const Repository &)>;
    void change(Change work);
    void requestDiscard(const QString &question, Change work);
    std::optional<diff::Patch> patch(int start, int end, bool reverse);
    /// The message is kept until it is committed, also if Civi is closed.
    void saveDraft();
    /// Keeps the message of a commit for loadPastMessages().
    void remember(const QString &message);
    /// A name in the settings that belongs to this repository
    QString settingsKey(QLatin1StringView group) const;
    void setRepository(const Repository &repository);
    void setStatus(const Status &status);
    void setDiff(const FileChange &file, const QByteArray &diff, const QString &error);
    void setError(const QString &error);
    void loadDiff();

    QThreadPool m_pool;
    Repository m_repository;
    int m_generation = 0; // counts the repositories
    int m_diffRequest = 0;
    Status m_status;
    FileModel m_files;
    int m_index = -1;
    FileChange m_diffFile;
    QByteArray m_rawDiff; // with the header, as git wrote it
    QString m_diff;
    QString m_diffError;
    QString m_message;
    QSettings m_settings;
    QTimer m_draftTimer;
    QString m_amendedMessage; // that of the last commit, if it was filled in
    Change m_discard;
    QVariantList m_pastMessages;
    bool m_amend = false;
    bool m_signOff = false;
    bool m_sign = false;
    bool m_skipHooks = false;
    bool m_committing = false;
    QString m_error;
};

} // namespace civi
