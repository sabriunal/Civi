#pragma once

#include "commitfilemodel.h"
#include "committreemodel.h"
#include "core/repository.h"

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
    Q_PROPERTY(QAbstractItemModel *tree READ tree CONSTANT)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    /// The paths that contain all words of the text
    Q_PROPERTY(QStringList found READ found NOTIFY foundChanged)
    /// The file that is shown; empty if there is none
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(civi::FileDiff *content READ content CONSTANT)
    /// The last commit that changed the file: a map with `hash`, `subject`, `author` and `time`
    Q_PROPERTY(QVariantMap lastChange READ lastChange NOTIFY lastChangeChanged)

public:
    FileBrowser();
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
    QAbstractItemModel *tree() { return &m_tree; }
    QString searchText() const { return m_searchText; }
    void setSearchText(const QString &text);
    QStringList found() const { return m_found; }
    QString path() const { return m_path; }
    FileDiff *content() { return &m_content; }
    QVariantMap lastChange() const { return m_lastChange; }

    /// Shows the files of a branch or tag. The current branch is followed when it changes.
    Q_INVOKABLE void chooseRef(const QString &id);
    Q_INVOKABLE void chooseCommit(const QString &hash);
    /// Shows a file, and unfolds the folders that it is in.
    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void toggle(int row) { m_tree.toggle(row); }
    Q_INVOKABLE int rowOf(const QString &path) const { return m_tree.rowOf(path); }

Q_SIGNALS:
    void activeChanged();
    void refsChanged();
    void searchTextChanged();
    void foundChanged();
    void pathChanged();
    void lastChangeChanged();

private:
    template<typename Work, typename Done>
    void run(Work work, Done done);
    /// Shows the files of what is chosen, if these are not there already.
    void load();
    void loadFolder(const QString &path, const QString &hash, int generation);
    void loadFile();
    void showReadme();
    void find();
    void setPath(const QString &path);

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
};

} // namespace civi
