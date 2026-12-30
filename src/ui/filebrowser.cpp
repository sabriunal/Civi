#include "filebrowser.h"

#include <QtConcurrentRun>

#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr qsizetype MaxFound = 200;

} // namespace

FileBrowser::FileBrowser(Place place)
    : m_place(place)
    , m_showsBlame(m_settings.value("showsBlame"_L1, false).toBool())
    , m_onlyChanged(m_settings.value("onlyChangedFiles"_L1, false).toBool())
{
    m_pool.setMaxThreadCount(1);
    m_blamePool.setMaxThreadCount(1);
    // Not for every letter, nor for every file while an arrow key is held
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(150);
    connect(&m_searchTimer, &QTimer::timeout, this, &FileBrowser::find);
    m_fileTimer.setSingleShot(true);
    m_fileTimer.setInterval(50);
    connect(&m_fileTimer, &QTimer::timeout, this, &FileBrowser::loadFile);
    connect(&m_tree, &CommitTreeModel::folderWanted, this, &FileBrowser::loadFolder);
}

FileBrowser::~FileBrowser()
{
    clearBlame();
    m_blamePool.clear();
    m_blamePool.waitForDone();
    m_pool.clear();
    m_pool.waitForDone();
}

template<typename Work, typename Done>
void FileBrowser::run(Work work, Done done, QThreadPool *pool)
{
    QtConcurrent::run(pool ? pool : &m_pool, [work, repository = m_repository] {
        return work(repository);
    }).then(this, [this, done, generation = m_generation](const std::invoke_result_t<Work, const Repository &> &result) {
        if (generation == m_generation) {
            done(result);
        }
    });
}

void FileBrowser::setRepository(const Repository &repository)
{
    ++m_generation;
    m_repository = repository;
    m_refs = {};
    m_ref.clear();
    m_commit.clear();
    m_changed.clear();
    m_tip.clear();
    m_readme.clear();
    m_all.clear();
    m_allOf.clear();
    m_tree.forget();
    m_tree.setCommit({});
    setSearchText({});
    setPath({});
    Q_EMIT refsChanged();
    refresh();
}

void FileBrowser::setActive(bool active)
{
    if (active != m_active) {
        m_active = active;
        Q_EMIT activeChanged();
        refresh();
    }
}

void FileBrowser::refresh()
{
    if (!m_active || m_repository.isNull()) {
        return;
    }
    if (m_place == Place::GivenCommit) {
        load();
        return;
    }
    run(
        [](const Repository &repository) {
            return repository.refs();
        },
        [this](const git::Expected<Refs> &result) {
            if (result) {
                m_refs = *result;
                if (!std::ranges::contains(m_refs.list, m_ref, &Ref::id)) {
                    m_ref.clear();
                }
                load();
            }
        });
}

QVariantList FileBrowser::refs() const
{
    QVariantList list;
    for (const Ref &ref : m_refs.list) {
        if (ref.kind != Ref::Kind::Stash) {
            const QString kind = ref.kind == Ref::Kind::Branch ? u"branch"_s : ref.kind == Ref::Kind::Tag ? u"tag"_s : u"remote"_s;
            list.append(QVariantMap{{u"id"_s, ref.id}, {u"name"_s, ref.name}, {u"kind"_s, kind}});
        }
    }
    return list;
}

QString FileBrowser::ref() const
{
    if (!m_commit.isEmpty() || !m_ref.isEmpty()) {
        return m_commit.isEmpty() ? m_ref : QString();
    }
    const auto current = std::ranges::find(m_refs.list, true, &Ref::isCurrent);
    return current == m_refs.list.end() ? QString() : current->id;
}

QString FileBrowser::placeName() const
{
    const auto shown = std::ranges::find(m_refs.list, ref(), &Ref::id);
    return shown == m_refs.list.end() ? m_tip.first(std::min<qsizetype>(m_tip.size(), 10)) : shown->name;
}

void FileBrowser::chooseRef(const QString &id)
{
    const auto ref = std::ranges::find(m_refs.list, id, &Ref::id);
    m_commit.clear();
    m_ref = ref == m_refs.list.end() || ref->isCurrent ? QString() : id;
    load();
}

void FileBrowser::chooseCommit(const QString &hash)
{
    m_commit = hash;
    load();
}

void FileBrowser::showCommit(const QString &hash, const QStringList &changed)
{
    if (hash != m_commit || changed != m_changed) {
        m_commit = hash;
        m_changed = changed;
        load();
    }
}

void FileBrowser::setOnlyChanged(bool only)
{
    if (only != m_onlyChanged) {
        m_onlyChanged = only;
        m_settings.setValue("onlyChangedFiles"_L1, only);
        Q_EMIT onlyChangedChanged();
        load();
    }
}

void FileBrowser::load()
{
    if (!m_active) {
        return; // It is done when they are shown.
    }
    const auto ref = std::ranges::find(m_refs.list, m_ref, &Ref::id);
    const QString tip = !m_commit.isEmpty() || m_place == Place::GivenCommit ? m_commit : ref != m_refs.list.end() ? ref->hash : m_refs.head;
    const bool isOther = tip != m_tip;
    m_tip = tip;
    Q_EMIT refsChanged();
    const bool isFiltered = m_place == Place::GivenCommit && m_onlyChanged;
    const bool hasOtherFilter = m_tree.setOnly(isFiltered ? std::optional(m_changed) : std::nullopt);
    if (isOther || hasOtherFilter) {
        m_readme.clear();
        m_tree.setCommit(tip);
    }
    if (isFiltered && !m_path.isEmpty() && !m_changed.contains(m_path)) {
        setPath({}); // It is not in the tree.
    }
    if (isOther) {
        find();
        if (!m_path.isEmpty()) {
            loadFile(); // the same one, as it was then
        }
    }
}

void FileBrowser::loadFolder(const QString &path, const QString &hash, int generation)
{
    run(
        [hash](const Repository &repository) {
            return repository.tree(hash);
        },
        [this, path, generation, hash](const git::Expected<QList<TreeEntry>> &result) {
            const auto entries = result.value_or(QList<TreeEntry>());
            // A commit in the history is not there to be read from the start.
            if (path.isEmpty() && hash == m_tip && m_place == Place::Chosen) {
                const auto readme = std::ranges::find_if(entries, [](const TreeEntry &entry) {
                    return entry.kind == TreeEntry::Kind::File && entry.name.startsWith("readme"_L1, Qt::CaseInsensitive);
                });
                m_readme = readme == entries.end() ? QString() : readme->name;
            }
            m_tree.setFolder(path, generation, entries);
            if (m_path.isEmpty()) {
                showReadme();
            }
        });
}

void FileBrowser::showReadme()
{
    if (!m_readme.isEmpty()) {
        open(m_readme);
    }
}

void FileBrowser::open(const QString &path)
{
    m_tree.reveal(path);
    if (path != m_path) {
        setPath(path);
        m_fileTimer.start();
    }
}

void FileBrowser::openAt(const QString &hash, const QString &path)
{
    chooseCommit(hash);
    open(path);
}

QVariantMap FileBrowser::place() const
{
    return {{u"ref"_s, m_ref}, {u"commit"_s, m_commit}, {u"path"_s, m_path}};
}

void FileBrowser::restore(const QVariantMap &place)
{
    m_ref = place[u"ref"_s].toString();
    m_commit = place[u"commit"_s].toString();
    load();
    if (const QString path = place[u"path"_s].toString(); !path.isEmpty()) {
        open(path);
    }
}

void FileBrowser::setPath(const QString &path)
{
    clearBlame();
    m_request.reset();
    m_fileTimer.stop();
    m_path = path;
    Q_EMIT pathChanged();
    if (!m_lastChange.isEmpty()) {
        m_lastChange.clear();
        Q_EMIT lastChangeChanged();
    }
    if (path.isEmpty()) {
        m_content.setContent({}, QByteArray(), {});
    }
}

void FileBrowser::loadFile()
{
    clearBlame();
    m_request = std::make_shared<int>();
    const std::weak_ptr<int> request = m_request;
    struct File {
        bool exists = false;
        git::Expected<QByteArray> content;
        Images images;
        QString hash;
    };
    run(
        [request, tip = m_tip, path = m_path](const Repository &repository) -> File {
            if (request.expired()) {
                return {};
            }
            const auto entry = repository.entry(tip, path);
            if (!entry || entry->kind == TreeEntry::Kind::Folder || entry->kind == TreeEntry::Kind::Submodule) {
                return {};
            }
            return {true, repository.content(*entry), isImage(path) ? readImages({{}, repository.blob(entry->hash)}) : Images(), entry->hash};
        },
        [this, request, path = m_path](const File &file) {
            if (request.expired()) {
                return;
            }
            if (file.exists) {
                m_content.setContent(path, file.content, file.hash, file.images);
                loadBlame();
            } else {
                // It is not in this branch.
                setPath({});
                showReadme();
            }
        });
    // On its own, because it may have to go through many commits
    run(
        [request, tip = m_tip, path = m_path](const Repository &repository) {
            return request.expired() ? std::nullopt : repository.lastChange(tip, path);
        },
        [this, request](const std::optional<Commit> &commit) {
            if (!request.expired() && commit) {
                m_lastChange = {{u"hash"_s, commit->hash}, {u"subject"_s, commit->subject}, {u"author"_s, commit->author}, {u"time"_s, commit->time}};
                Q_EMIT lastChangeChanged();
            }
        });
}

void FileBrowser::setShowsBlame(bool shows)
{
    if (shows != m_showsBlame) {
        m_showsBlame = shows;
        m_settings.setValue("showsBlame"_L1, shows);
        Q_EMIT showsBlameChanged();
        clearBlame();
        // Otherwise it is loaded after the content.
        if (m_content.diffPath() == m_path) {
            loadBlame();
        }
    }
}

void FileBrowser::clearBlame()
{
    if (m_blameTask) {
        m_blameTask->isCancelled = true;
        m_blameTask.reset();
    }
    if (!m_blame.isEmpty() || !m_blameError.isEmpty()) {
        m_blame.clear();
        m_blameError.clear();
        Q_EMIT blameChanged();
    }
}

void FileBrowser::loadBlame()
{
    clearBlame();
    if (!m_showsBlame || m_path.isEmpty() || !m_content.hasHunks()) {
        return;
    }
    m_blameTask = std::make_shared<git::Task>();
    run(
        [task = m_blameTask, tip = m_tip, path = m_path](const Repository &repository) -> git::Expected<QList<BlameBlock>> {
            if (task->isCancelled) {
                return {};
            }
            return repository.blame(tip, path, *task);
        },
        [this, task = m_blameTask](const git::Expected<QList<BlameBlock>> &result) {
            if (task == m_blameTask) {
                m_blameTask.reset();
                m_blame = result.value_or(QList<BlameBlock>());
                m_blameError = result ? QString() : result.error();
                Q_EMIT blameChanged();
            }
        },
        &m_blamePool);
}

int FileBrowser::blameAt(int line) const
{
    const auto next = std::ranges::upper_bound(m_blame, line, {}, &BlameBlock::first);
    return std::max(0, int(next - m_blame.begin()) - 1);
}

QVariantMap FileBrowser::blameBlock(int index) const
{
    if (index < 0 || index >= m_blame.size()) {
        return {};
    }
    const BlameBlock &block = m_blame[index];
    const auto time = [](const BlameBlock &block) {
        return block.commit.time;
    };
    const auto [oldest, newest] = std::ranges::minmax(m_blame | std::views::transform(time));
    const double span = double(oldest.secsTo(newest));
    return {{u"first"_s, block.first},
            {u"count"_s, block.count},
            {u"hash"_s, block.commit.hash},
            {u"author"_s, block.commit.author},
            {u"email"_s, block.commit.email},
            {u"time"_s, block.commit.time},
            {u"subject"_s, block.commit.subject},
            {u"previousHash"_s, block.previousHash},
            {u"previousPath"_s, block.previousPath},
            {u"age"_s, span > 0 ? double(oldest.secsTo(block.commit.time)) / span : 1.0}};
}

void FileBrowser::setSearchText(const QString &text)
{
    if (text != m_searchText) {
        m_searchText = text;
        Q_EMIT searchTextChanged();
        m_searchTimer.start();
    }
}

void FileBrowser::find()
{
    m_searchTimer.stop();
    const QStringList words = m_searchText.split(u' ', Qt::SkipEmptyParts);
    if (!words.isEmpty() && m_allOf != m_tip) {
        run(
            [tip = m_tip](const Repository &repository) {
                return repository.filePaths(tip);
            },
            [this, tip = m_tip](const QStringList &paths) {
                if (tip == m_tip) {
                    m_all = paths;
                    m_allOf = tip;
                    find();
                }
            });
        return;
    }
    // Those whose name has the first word come before those that are only in such a folder.
    QStringList byName;
    QStringList others;
    for (const QString &path : words.isEmpty() ? QStringList() : m_all) {
        const bool matches = std::ranges::all_of(words, [&](const QString &word) {
            return path.contains(word, Qt::CaseInsensitive);
        });
        if (matches) {
            const bool inName = QStringView(path).sliced(path.lastIndexOf(u'/') + 1).contains(words.first(), Qt::CaseInsensitive);
            (inName ? byName : others).append(path);
        }
    }
    byName += others;
    m_found = byName.first(std::min(byName.size(), MaxFound));
    Q_EMIT foundChanged();
}

} // namespace civi
