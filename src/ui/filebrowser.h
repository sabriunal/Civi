#pragma once

#include "commitfilemodel.h"
#include "committreemodel.h"
#include "core/repository.h"

#include <QSettings>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>

namespace civi {

/// All files of a branch, a tag or a commit, for QML: a tree, and the content of one of them.
/// It shows what is committed, not what is in the folder.
class FileBrowser : public QObject
{
    Q_OBJECT
    /// Whether it is shown. It is only read then.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    /// Branches and tags: maps with `id`, `name` and `kind`
    Q_PROPERTY(QVariantList refs READ refs NOTIFY refsChanged)
    /// The one whose files are shown; empty for a commit that is none of them
    Q_PROPERTY(QString ref READ ref NOTIFY refsChanged)
    /// The name of the branch or tag, or the short hash of the commit
    Q_PROPERTY(QString placeName READ placeName NOTIFY refsChanged)
    /// Whether there is a commit
    Q_PROPERTY(bool hasFiles READ hasFiles NOTIFY refsChanged)
    /// Whether only the files that the commit has changed are in the tree; see showCommit(). This is remembered.
    Q_PROPERTY(bool onlyChanged READ onlyChanged WRITE setOnlyChanged NOTIFY onlyChangedChanged)
    Q_PROPERTY(bool hasChanged READ hasChanged NOTIFY refsChanged)
    Q_PROPERTY(QAbstractItemModel *tree READ tree CONSTANT)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    /// The paths that contain all words of the text
    Q_PROPERTY(QStringList found READ found NOTIFY foundChanged)
    /// The file that is shown; empty if there is none
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(civi::FileDiff *content READ content CONSTANT)
    /// The last commit that changed the file: a map with `hash`, `subject`, `author` and `time`
    Q_PROPERTY(QVariantMap lastChange READ lastChange NOTIFY lastChangeChanged)
    /// Whether it is wanted who changed each line last. This is remembered.
    Q_PROPERTY(bool showsBlame READ showsBlame WRITE setShowsBlame NOTIFY showsBlameChanged)
    /// How many blocks of lines there are; 0 until they are known
    Q_PROPERTY(int blameCount READ blameCount NOTIFY blameChanged)
    Q_PROPERTY(QString blameError READ blameError NOTIFY blameChanged)

public:
    /// Who decides what is shown: the user, who chooses a branch, or showCommit()
    enum class Place { Chosen, GivenCommit };

    explicit FileBrowser(Place place = Place::Chosen);
    ~FileBrowser() override;

    void setRepository(const Repository &repository);
    /// Looks for new commits, if the files are shown.
    void refresh();

    bool active() const { return m_active; }
    void setActive(bool active);
    QVariantList refs() const;
    QString ref() const;
    QString placeName() const;
    bool hasFiles() const { return !m_tip.isEmpty(); }
    bool onlyChanged() const { return m_onlyChanged; }
    void setOnlyChanged(bool only);
    bool hasChanged() const { return !m_changed.isEmpty(); }
    /// Shows the files of a commit, or none for an empty hash. `changed` are the paths of those that it has changed.
    void showCommit(const QString &hash, const QStringList &changed);
    QAbstractItemModel *tree() { return &m_tree; }
    QString searchText() const { return m_searchText; }
    void setSearchText(const QString &text);
    QStringList found() const { return m_found; }
    QString path() const { return m_path; }
    FileDiff *content() { return &m_content; }
    QVariantMap lastChange() const { return m_lastChange; }
    bool showsBlame() const { return m_showsBlame; }
    void setShowsBlame(bool shows);
    int blameCount() const { return int(m_blame.size()); }
    QString blameError() const { return m_blameError; }

    /// The block that a line belongs to; for one after the end, it is the last one.
    Q_INVOKABLE int blameAt(int line) const;
    /// A map with `first`, `count`, `hash`, `author`, `email`, `time`, `subject`, `previousHash`,
    /// `previousPath` and `age`, from 0 for the oldest change of the file to 1 for the newest
    Q_INVOKABLE QVariantMap blameBlock(int index) const;

    /// Shows the files of a branch or tag. The current branch is followed when it changes.
    Q_INVOKABLE void chooseRef(const QString &id);
    Q_INVOKABLE void chooseCommit(const QString &hash);
    /// What is shown, for restore()
    Q_INVOKABLE QVariantMap place() const;
    Q_INVOKABLE void restore(const QVariantMap &place);
    /// Shows a file as it was after a commit.
    Q_INVOKABLE void openAt(const QString &hash, const QString &path);
    /// Shows a file, and unfolds the folders that it is in.
    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void toggle(int row) { m_tree.toggle(row); }
    Q_INVOKABLE int rowOf(const QString &path) const { return m_tree.rowOf(path); }

Q_SIGNALS:
    void activeChanged();
    void refsChanged();
    void onlyChangedChanged();
    void searchTextChanged();
    void foundChanged();
    void pathChanged();
    void lastChangeChanged();
    void showsBlameChanged();
    void blameChanged();

private:
    template<typename Work, typename Done>
    void run(Work work, Done done, QThreadPool *pool = nullptr);
    /// Shows the files of what is chosen, if these are not there already.
    void load();
    void loadFolder(const QString &path, const QString &hash, int generation);
    void loadFile();
    void loadBlame();
    void clearBlame();
    void showReadme();
    void find();
    void setPath(const QString &path);

    const Place m_place;
    QThreadPool m_pool;
    Repository m_repository;
    int m_generation = 0; // counts the repositories
    bool m_active = false;
    Refs m_refs;
    QString m_ref; // empty for what is checked out
    QString m_commit; // or this one
    QString m_tip; // the hash of the commit whose files are there
    CommitTreeModel m_tree;
    QString m_readme;
    QString m_searchText;
    QTimer m_searchTimer;
    QStringList m_all; // paths; only read for a search
    QString m_allOf; // the commit that these belong to
    QStringList m_found;
    QString m_path;
    QTimer m_fileTimer;
    std::shared_ptr<int> m_request; // Work for an older one is left out.
    FileDiff m_content;
    QVariantMap m_lastChange;
    QSettings m_settings;
    bool m_showsBlame;
    bool m_onlyChanged;
    QStringList m_changed;
    QThreadPool m_blamePool; // of its own, because it can take long
    std::shared_ptr<git::Task> m_blameTask;
    QList<BlameBlock> m_blame;
    QString m_blameError;
};

} // namespace civi
