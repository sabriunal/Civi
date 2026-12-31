#include "historycontroller.h"

#include "core/i18n.h"

#include <QRegularExpression>
#include <QtConcurrentRun>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr int PageSize = 1000;
// So that going through the commits does not stop at a very large one
constexpr int MaxExpandedLines = 3000;

/// Each column once, whatever the settings say
QStringList validColumns(const QStringList &wanted)
{
    const QStringList all{u"subject"_s, u"author"_s, u"time"_s, u"-committer"_s, u"-commitTime"_s, u"-hash"_s};
    const auto nameOf = [](const QString &column) {
        return column.startsWith(u'-') ? column.sliced(1) : column;
    };
    QStringList names;
    for (const QString &column : all) {
        names.append(nameOf(column));
    }
    QStringList columns;
    for (const QString &column : wanted + all) {
        const QString name = nameOf(column);
        if (names.removeOne(name)) {
            columns.append(name == "subject"_L1 ? name : column);
        }
    }
    return columns;
}

} // namespace

HistoryController::HistoryController()
    : m_defaultSelection(std::clamp(m_settings.value("historySelection"_L1, 0).toInt(), 0, 1))
    , m_sortsByActivity(m_settings.value("sortByActivity"_L1, true).toBool())
    , m_showsUpstream(m_settings.value("showUpstream"_L1, true).toBool())
    , m_isTopological(m_settings.value("topologicalOrder"_L1, false).toBool())
    , m_collapsesLines(m_settings.value("collapseLines"_L1, true).toBool())
    , m_collapseAfter(std::clamp(m_settings.value("collapseAfter"_L1, 30).toInt(), 5, 55))
    , m_keepsMainline(m_settings.value("keepMainline"_L1, true).toBool())
    , m_columns(validColumns(m_settings.value("historyColumns"_L1).toStringList()))
    , m_showsHeader(m_settings.value("historyHeader"_L1, false).toBool())
    , m_bodyExpanded(m_settings.value("bodyExpanded"_L1, true).toBool())
    , m_showsCommit(m_settings.value("showsCommit"_L1, true).toBool())
    , m_filesExpanded(m_settings.value("filesExpanded"_L1, false).toBool())
    // There may be hundreds of these.
    , m_foldedRefs(m_settings.value("foldedRefs"_L1, QStringList{u"remote"_s, u"tag"_s}).toStringList())
{
    m_pool.setMaxThreadCount(1);
    // Not for every letter, nor for every commit while an arrow key is held
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(300);
    connect(&m_searchTimer, &QTimer::timeout, this, &HistoryController::load);
    m_commitTimer.setSingleShot(true);
    m_commitTimer.setInterval(50);
    connect(&m_commitTimer, &QTimer::timeout, this, &HistoryController::loadCommit);
    connect(&m_commits, &CommitModel::moreWanted, this, &HistoryController::loadMore);
    connect(&m_files, &CommitFileModel::diffWanted, this, &HistoryController::loadDiff);
}

HistoryController::~HistoryController()
{
    m_pool.clear();
    m_pool.waitForDone();
}

template<typename Work, typename Done>
void HistoryController::run(Work work, Done done)
{
    QtConcurrent::run(&m_pool, [work, repository = m_repository] {
        return work(repository);
    }).then(this, [this, done, generation = m_generation](const std::invoke_result_t<Work, const Repository &> &result) {
        if (generation == m_generation) {
            done(result);
        }
    });
}

void HistoryController::setRepository(const Repository &repository)
{
    ++m_generation;
    m_repository = repository;
    m_refs = {};
    m_ref.clear();
    m_wantsDefault = true;
    m_searchText.clear();
    m_period = Period::Any;
    m_since = {};
    m_until = {};
    m_searchTimer.stop();
    m_query = {};
    m_commits.reset({}, true, false);
    m_commits.setRefs({});
    select(-1);
    setLoading(false);
    Q_EMIT refsChanged();
    Q_EMIT refChanged();
    Q_EMIT searchChanged();
    refresh();
}

void HistoryController::setActive(bool active)
{
    if (active != m_active) {
        m_active = active;
        Q_EMIT activeChanged();
        refresh();
    }
}

void HistoryController::refresh()
{
    if (!m_active || m_repository.isNull()) {
        return;
    }
    if (m_commits.rowCount() == 0) {
        setLoading(true);
    }
    run(
        [](const Repository &repository) {
            return repository.refs();
        },
        [this](const git::Expected<Refs> &result) {
            if (!result) {
                setLoading(false, result.error());
                return;
            }
            if (*result != m_refs) {
                const auto wasCurrent = std::ranges::find(m_refs.list, true, &Ref::isCurrent);
                const bool showedCurrent = wasCurrent != m_refs.list.end() && wasCurrent->id == m_ref;
                m_refs = *result;
                m_commits.setRefs(m_refs);
                Q_EMIT refsChanged();
                if (!std::ranges::contains(m_refs.list, m_ref, &Ref::id) && !m_ref.isEmpty()) {
                    m_ref.clear();
                    Q_EMIT refChanged();
                }
                // Who wants to see the current branch also wants that after switching to another one.
                m_wantsDefault = m_wantsDefault || (showedCurrent && Selection(m_defaultSelection) == Selection::CurrentBranch);
            }
            selectDefault();
            load();
        });
}

void HistoryController::selectDefault()
{
    if (!std::exchange(m_wantsDefault, false)) {
        return;
    }
    QString wanted = m_ref;
    if (Selection(m_defaultSelection) == Selection::CurrentBranch) {
        // Without one, such as during a rebase, there is no better choice than what is shown.
        const auto current = std::ranges::find(m_refs.list, true, &Ref::isCurrent);
        wanted = current == m_refs.list.end() ? m_ref : current->id;
    }
    if (wanted != m_ref) {
        m_ref = wanted;
        Q_EMIT refChanged();
    }
}

template<typename T>
bool HistoryController::set(T &member, T value, QLatin1StringView key)
{
    if (value == member) {
        return false;
    }
    member = value;
    m_settings.setValue(key, value);
    Q_EMIT optionsChanged();
    return true;
}

void HistoryController::setDefaultSelection(int selection)
{
    set(m_defaultSelection, std::clamp(selection, 0, 1), "historySelection"_L1);
}

void HistoryController::setSortsByActivity(bool sorts)
{
    if (set(m_sortsByActivity, sorts, "sortByActivity"_L1)) {
        Q_EMIT refsChanged();
    }
}

void HistoryController::setShowsUpstream(bool shows)
{
    if (set(m_showsUpstream, shows, "showUpstream"_L1)) {
        load();
    }
}

void HistoryController::setTopological(bool topological)
{
    if (set(m_isTopological, topological, "topologicalOrder"_L1)) {
        load();
    }
}

void HistoryController::setCollapsesLines(bool collapses)
{
    if (set(m_collapsesLines, collapses, "collapseLines"_L1)) {
        layOutLines();
    }
}

void HistoryController::setCollapseAfter(int rows)
{
    if (set(m_collapseAfter, std::clamp(rows, 5, 55), "collapseAfter"_L1)) {
        layOutLines();
    }
}

void HistoryController::setKeepsMainline(bool keeps)
{
    if (set(m_keepsMainline, keeps, "keepMainline"_L1)) {
        layOutLines();
    }
}

QStringList HistoryController::shownColumns() const
{
    QStringList shown = m_columns;
    shown.removeIf([](const QString &column) {
        return column.startsWith(u'-');
    });
    return shown;
}

void HistoryController::showColumn(const QString &name, bool show)
{
    QStringList columns = m_columns;
    const qsizetype index = columns.indexOf(show ? u'-' + name : name);
    if (index >= 0 && name != "subject"_L1) {
        columns[index] = show ? name : u'-' + name;
        set(m_columns, columns, "historyColumns"_L1);
    }
}

void HistoryController::moveColumn(const QString &name, int step)
{
    QStringList columns = m_columns;
    const qsizetype index = std::max(columns.indexOf(name), columns.indexOf(u'-' + name));
    if (index >= 0 && index + step >= 0 && index + step < columns.size()) {
        columns.move(index, index + step);
        set(m_columns, columns, "historyColumns"_L1);
    }
}

void HistoryController::setShowsCommit(bool shows)
{
    set(m_showsCommit, shows, "showsCommit"_L1);
}

void HistoryController::setShowsHeader(bool shows)
{
    set(m_showsHeader, shows, "historyHeader"_L1);
}

void HistoryController::useOptionsOf(const HistoryController &other)
{
    setDefaultSelection(other.m_defaultSelection);
    set(m_columns, other.m_columns, "historyColumns"_L1);
    setShowsHeader(other.m_showsHeader);
    setSortsByActivity(other.m_sortsByActivity);
    setShowsUpstream(other.m_showsUpstream);
    setTopological(other.m_isTopological);
    setCollapsesLines(other.m_collapsesLines);
    setCollapseAfter(other.m_collapseAfter);
    setKeepsMainline(other.m_keepsMainline);
}

QString HistoryController::hashOf(const QString &id) const
{
    const auto ref = std::ranges::find(m_refs.list, id, &Ref::id);
    return ref == m_refs.list.end() ? QString() : ref->hash;
}

void HistoryController::layOutLines()
{
    QStringList mainlines;
    const auto add = [&](const QString &hash) {
        // Room is only kept for what will surely come.
        if (m_query.tips.contains(hash) && !mainlines.contains(hash)) {
            mainlines.append(hash);
        }
    };
    for (const QString &id : std::as_const(m_refs.mainline)) {
        add(hashOf(id));
    }
    if (m_keepsMainline) {
        add(m_refs.head);
    }
    if (!m_ref.isEmpty()) {
        add(hashOf(m_ref));
    }
    m_commits.setGraphOptions({.mainlines = mainlines, .collapseAfter = m_collapsesLines ? m_collapseAfter : 0});
}

QVariantList HistoryController::refs() const
{
    QList<Ref> sorted = m_refs.list;
    if (m_sortsByActivity) {
        std::ranges::stable_sort(sorted, [](const Ref &a, const Ref &b) {
            const auto isBranch = [](const Ref &ref) {
                return ref.kind == Ref::Kind::Branch || ref.kind == Ref::Kind::RemoteBranch;
            };
            // The others are sorted already: the newest first.
            return a.kind == b.kind && isBranch(a) ? a.time > b.time : a.kind < b.kind;
        });
    }
    QVariantList list{QVariantMap{{u"id"_s, QString()}, {u"name"_s, _("All Commits")}, {u"kind"_s, QString()}, {u"isCurrent"_s, false}, {u"isHeader"_s, false}}};
    const std::tuple<Ref::Kind, QString, QString> kinds[] = {
        {Ref::Kind::Branch, u"branch"_s, _("Branches")},
        {Ref::Kind::RemoteBranch, u"remote"_s, _("Remotes")},
        {Ref::Kind::Tag, u"tag"_s, _("Tags")},
        {Ref::Kind::Stash, u"stash"_s, _("Stash")},
    };
    const auto addHeader = [&](const QString &kind, const QString &title, const QString &fold, const QString &remote = {}) {
        const bool expanded = !m_foldedRefs.contains(fold);
        list.append(QVariantMap{{u"id"_s, QString()}, {u"name"_s, title}, {u"kind"_s, kind}, {u"isCurrent"_s, false}, {u"isHeader"_s, true},
                                {u"expanded"_s, expanded}, {u"fold"_s, fold}, {u"remote"_s, remote}});
        return expanded;
    };
    // A branch is fetched from where the one is that it follows.
    const auto remoteOf = [&](const Ref &ref) {
        const auto upstream = std::ranges::find(m_refs.list, ref.upstream, &Ref::id);
        return ref.kind != Ref::Kind::Branch || ref.upstream.isEmpty() || upstream == m_refs.list.end() ? ref.remote : upstream->remote;
    };
    const auto addBranches = [&](Ref::Kind kind, const QString &name, const QString &remote = {}) {
        const qsizetype before = list.size();
        for (const Ref &ref : std::as_const(sorted)) {
            if (ref.kind == kind && ref.remote == remote) {
                list.append(QVariantMap{{u"id"_s, ref.id}, {u"name"_s, ref.name}, {u"label"_s, remote.isEmpty() ? ref.name : ref.name.sliced(remote.size() + 1)},
                                        {u"hash"_s, ref.hash}, {u"kind"_s, name}, {u"isCurrent"_s, ref.isCurrent}, {u"isHeader"_s, false}, {u"remote"_s, remote},
                                        {u"upstream"_s, ref.upstream}, {u"fetchedFrom"_s, remoteOf(ref)}, {u"isMainline"_s, m_refs.mainline.contains(ref.id)}});
            }
        }
        return list.size() > before;
    };
    const auto addPlaceholder = [&](const QString &kind, const QString &remote = {}) {
        // Or it would look as if unfolding did not work
        list.append(QVariantMap{{u"id"_s, QString()}, {u"name"_s, _("Empty")}, {u"kind"_s, kind}, {u"isCurrent"_s, false}, {u"isHeader"_s, false},
                                {u"isPlaceholder"_s, true}, {u"remote"_s, remote}});
    };
    for (const auto &[kind, name, title] : kinds) {
        if (!addHeader(name, title, name)) {
            continue;
        }
        bool hasAny = false;
        if (kind == Ref::Kind::RemoteBranch) {
            QStringList remotes = m_refs.remotes;
            for (const Ref &ref : m_refs.list) {
                if (!ref.remote.isEmpty() && !remotes.contains(ref.remote)) {
                    remotes.append(ref.remote);
                }
            }
            remotes.sort(Qt::CaseInsensitive);
            for (const QString &remote : std::as_const(remotes)) {
                if (addHeader(name, remote, "remote/"_L1 + remote, remote) && !addBranches(kind, name, remote)) {
                    addPlaceholder(name, remote);
                }
            }
            hasAny = !remotes.isEmpty();
        }
        if (!addBranches(kind, name) && !hasAny) {
            addPlaceholder(name);
        }
    }
    return list;
}

QVariantList HistoryController::remoteBranches() const
{
    QVariantList list;
    for (const Ref &ref : m_refs.list) {
        if (ref.kind == Ref::Kind::RemoteBranch) {
            list.append(QVariantMap{{u"id"_s, ref.id}, {u"name"_s, ref.name}});
        }
    }
    return list;
}

QString HistoryController::parentInList(int index) const
{
    const QString parent = m_commits.commits().value(index).parents.value(0);
    return std::ranges::contains(m_commits.commits(), parent, &Commit::hash) ? parent : QString();
}

QString HistoryController::patchName(int index) const
{
    static const QRegularExpression others(u"[^\\w.]+|\\.{2,}"_s, QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression ends(u"^[-.]+|[-.]+$"_s);
    const QString name = m_commits.commits().value(index).subject;
    return "0001-"_L1 + QString(name).replace(others, u"-"_s).left(60).remove(ends) + ".patch"_L1;
}

void HistoryController::toggleRefs(const QString &fold)
{
    if (!m_foldedRefs.removeOne(fold)) {
        m_foldedRefs.append(fold);
    }
    m_settings.setValue("foldedRefs"_L1, m_foldedRefs);
    Q_EMIT refsChanged();
}

void HistoryController::setRef(const QString &ref)
{
    m_wantsDefault = false;
    if (ref != m_ref) {
        m_ref = ref;
        Q_EMIT refChanged();
        load();
    }
}

void HistoryController::setSearchText(const QString &text)
{
    if (text != m_searchText) {
        m_searchText = text;
        Q_EMIT searchChanged();
        m_searchTimer.start();
    }
}

void HistoryController::setSearchField(int field)
{
    if (field != searchField() && field >= 0 && field <= int(HistoryQuery::Field::Path)) {
        m_searchField = HistoryQuery::Field(field);
        Q_EMIT searchChanged();
        load();
    }
}

void HistoryController::setPeriod(int period)
{
    if (period == this->period() || period < 0 || period > int(Period::Days)) {
        return;
    }
    m_period = Period(period);
    if (m_period == Period::Days && !m_since.isValid()) {
        m_until = QDate::currentDate();
        m_since = m_until.addMonths(-1);
    }
    Q_EMIT searchChanged();
    load();
}

void HistoryController::setDays(const QDateTime &since, const QDateTime &until)
{
    if (since.isValid() && until.isValid()) {
        m_since = std::min(since, until).toLocalTime().date();
        m_until = std::max(since, until).toLocalTime().date();
        m_period = Period::Days;
        Q_EMIT searchChanged();
        load();
    }
}

HistoryQuery HistoryController::query() const
{
    HistoryQuery query;
    // Hashes instead of names, so that all pages belong together
    const auto isWanted = [this](const Ref &ref) {
        return !m_range.tips.isEmpty() ? false : m_ref.isEmpty() ? ref.kind != Ref::Kind::Stash : ref.id == m_ref;
    };
    for (const Ref &ref : m_refs.list) {
        if (isWanted(ref)) {
            query.tips.append(ref.hash);
            query.firstParentOnly = ref.kind == Ref::Kind::Stash; // The others are not for people.
            const auto upstream = std::ranges::find(m_refs.list, ref.upstream, &Ref::id);
            if (m_showsUpstream && !ref.upstream.isEmpty() && upstream != m_refs.list.end()) {
                query.tips.append(upstream->hash);
            }
        }
    }
    query.topological = m_isTopological;
    if (!m_range.tips.isEmpty()) {
        query.tips = m_range.tips;
        query.excluded = m_range.excluded;
    } else if (m_ref.isEmpty() && !m_refs.head.isEmpty()) {
        query.tips.append(m_refs.head); // which may have no name
    }
    query.tips.sort();
    query.tips.removeDuplicates();
    query.text = m_searchText.trimmed();
    if (!query.text.isEmpty()) {
        query.field = m_searchField;
        // Folders are often written with a slash at the end.
        while (query.field == HistoryQuery::Field::Path && query.text.endsWith(u'/')) {
            query.text.chop(1);
        }
    }
    const QDate today = QDate::currentDate();
    switch (m_period) {
    case Period::Any:
        break;
    case Period::Week:
        query.since = today.addDays(-6);
        break;
    case Period::Month:
        query.since = today.addDays(-29);
        break;
    case Period::Year:
        query.since = today.addYears(-1);
        break;
    case Period::Days:
        query.since = m_since;
        query.until = m_until;
        break;
    }
    // Shown with every other branch, but nobody searches in one to find commits of another.
    if (!query.isFiltered() && !query.firstParentOnly && m_range.tips.isEmpty() && !query.tips.isEmpty()) {
        for (const QString &id : std::as_const(m_refs.mainline)) {
            query.tips.append(hashOf(id));
        }
        query.tips.sort();
        query.tips.removeDuplicates();
    }
    return query;
}

void HistoryController::load()
{
    m_searchTimer.stop();
    if (!m_active || m_repository.isNull()) {
        return;
    }
    const HistoryQuery query = this->query();
    const int request = ++m_logRequest; // Also stops an older one.
    if (query == m_query && m_error.isEmpty()) {
        layOutLines(); // The current branch may be another one.
        setLoading(false);
        return;
    }
    // After a new commit, the list keeps its length and its place. Another list starts anew.
    const bool sameList = query.text == m_query.text && query.field == m_query.field && query.since == m_query.since && query.until == m_query.until && query.topological == m_query.topological && m_commits.rowCount() > 0;
    const int count = std::max(PageSize, sameList ? m_commits.rowCount() : 0);
    const bool wasFirst = m_index <= 0;
    setLoading(true);
    run(
        [query, count](const Repository &repository) {
            return repository.log(query, 0, count);
        },
        [this, request, query, count, sameList, wasFirst](const git::Expected<QList<Commit>> &result) {
            if (request != m_logRequest) {
                return;
            }
            const QString selected = hash(m_index);
            m_query = query;
            layOutLines();
            const auto commits = result.value_or(QList<Commit>());
            m_commits.reset(commits, !query.isFiltered(), commits.size() == count);
            setLoading(false, result ? QString() : result.error());
            const auto same = std::ranges::find(commits, selected, &Commit::hash);
            // Someone who looks at the newest commit wants to see the new one.
            const bool keep = same != commits.end() && !(sameList && wasFirst);
            select(commits.isEmpty() ? -1 : keep ? int(same - commits.begin()) : 0);
        });
}

void HistoryController::loadMore()
{
    run(
        [query = m_query, skip = m_commits.rowCount()](const Repository &repository) {
            return repository.log(query, skip, PageSize);
        },
        [this, query = m_query, skip = m_commits.rowCount()](const git::Expected<QList<Commit>> &result) {
            if (query == m_query && skip == m_commits.rowCount()) {
                const auto commits = result.value_or(QList<Commit>());
                m_commits.append(commits, commits.size() == PageSize);
            }
        });
}

void HistoryController::setLoading(bool loading, const QString &error)
{
    if (loading != m_loading || error != m_error) {
        m_loading = loading;
        m_error = error;
        Q_EMIT loadingChanged();
    }
}

void HistoryController::setCurrentIndex(int index)
{
    if (index != m_index && index >= 0 && index < m_commits.rowCount()) {
        select(index);
    }
}

void HistoryController::select(int index)
{
    m_index = index;
    if (hash(index) != m_shown.hash) {
        m_parent = 0;
    }
    Q_EMIT currentIndexChanged(); // also if it is the same, because the list was reset
    ++m_commitRequest;
    if (index < 0) {
        m_commitTimer.stop();
        m_shown = {};
        showCommit({}, {});
    } else if (hash(index) != m_shown.hash) {
        m_commitTimer.start();
    } else {
        m_commitTimer.stop();
    }
}

void HistoryController::loadCommit()
{
    Commit commit = m_commits.commits().value(m_index);
    QVariantList parents;
    if (commit.parents.size() > 1) {
        for (const QString &parent : std::as_const(commit.parents)) {
            const auto known = std::ranges::find(m_commits.commits(), parent, &Commit::hash);
            parents.append(QVariantMap{{u"hash"_s, parent}, {u"subject"_s, known == m_commits.commits().end() ? QString() : known->subject}});
        }
        commit.parents.move(m_parent, 0);
    }
    run(
        [commit](const Repository &repository) {
            return repository.details(commit);
        },
        [this, commit, parents, parent = m_parent, request = ++m_commitRequest](const git::Expected<CommitDetails> &result) {
            if (request != m_commitRequest) {
                return;
            }
            m_shown = commit;
            const CommitDetails details = result.value_or(CommitDetails());
            const QString message = result ? details.message : result.error();
            // As git does it, the subject goes up to the first empty line.
            const qsizetype end = message.indexOf("\n\n"_L1);
            showCommit({{u"hash"_s, commit.hash},
                        {u"author"_s, commit.author},
                        {u"email"_s, commit.email},
                        {u"time"_s, commit.time},
                        {u"isMerge"_s, commit.parents.size() > 1},
                        {u"parents"_s, parents},
                        {u"parent"_s, parent},
                        {u"committer"_s, details.committer},
                        {u"committerEmail"_s, details.committerEmail},
                        {u"commitTime"_s, details.commitTime},
                        {u"isCommittedLater"_s,
                         result && (details.committer != commit.author || details.committerEmail != commit.email || details.commitTime != commit.time)},
                        {u"subject"_s, message.first(end < 0 ? message.size() : end).simplified()},
                        {u"body"_s, end < 0 ? QString() : message.sliced(end).trimmed()},
                        {u"message"_s, message}},
                       details.files);
        });
}

void HistoryController::showCommit(const QVariantMap &commit, const QList<CommitFile> &files)
{
    m_commit = commit;
    Q_EMIT commitChanged();
    m_files.setFiles(files);
    expandAsWanted();
    Q_EMIT filesChanged();
}

void HistoryController::expandAsWanted()
{
    int lines = 0;
    for (int row = 0; m_filesExpanded && row < m_files.rowCount(); ++row) {
        const CommitFile &file = m_files.files()[row];
        if (lines + file.added + file.removed <= MaxExpandedLines) {
            lines += file.added + file.removed;
            m_files.setExpanded(row, true);
        }
    }
}

bool HistoryController::allExpanded() const
{
    for (int row = 0; row < m_files.rowCount(); ++row) {
        if (!m_files.isExpanded(row)) {
            return false;
        }
    }
    return m_files.rowCount() > 0;
}

void HistoryController::setFileExpanded(int row, bool expanded)
{
    m_files.setExpanded(row, expanded);
    Q_EMIT filesChanged();
}

void HistoryController::setAllExpanded(bool expanded)
{
    m_filesExpanded = expanded;
    m_settings.setValue("filesExpanded"_L1, expanded);
    for (int row = 0; row < m_files.rowCount(); ++row) {
        m_files.setExpanded(row, expanded);
    }
    Q_EMIT filesChanged();
}

void HistoryController::showMoreFiles()
{
    const int before = m_files.rowCount();
    m_files.showMore();
    if (m_filesExpanded && before < m_files.rowCount()) {
        expandAsWanted();
    }
    Q_EMIT filesChanged();
}

void HistoryController::compareWithParent(int index)
{
    if (index != m_parent && index >= 0 && index < m_shown.parents.size() && hash(m_index) == m_shown.hash) {
        m_parent = index;
        loadCommit();
    }
}

void HistoryController::setBodyExpanded(bool expanded)
{
    if (expanded != m_bodyExpanded) {
        m_bodyExpanded = expanded;
        m_settings.setValue("bodyExpanded"_L1, expanded);
        Q_EMIT bodyExpandedChanged();
    }
}

void HistoryController::loadDiff(const std::shared_ptr<FileDiff> &diff, const FileChange &file)
{
    const std::weak_ptr<FileDiff> target = diff; // Another commit may be shown by then.
    using Result = std::pair<git::Expected<QByteArray>, Images>;
    run(
        [commit = m_shown, file, target, options = m_diffOptions](const Repository &repository) -> Result {
            if (target.expired()) {
                return {};
            }
            return {repository.diff(commit, file, options), isImage(file.path) ? readImages(repository.versions(commit, file)) : Images()};
        },
        [target, file, origin = m_shown.hash + m_shown.parents.value(0)](const Result &result) {
            if (const auto diff = target.lock()) {
                diff->set(file, result.first, origin, result.second);
            }
        });
}

void HistoryController::setDiffOptions(const DiffOptions &options)
{
    m_diffOptions = options;
    m_files.reload();
}

} // namespace civi
