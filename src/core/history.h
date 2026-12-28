// Commits, the names that point to them, and the lines that connect them
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace civi {

struct Commit {
    QString hash;
    QStringList parents;
    QString author;
    QString email;
    QDateTime time; // when it was written, not when it was last amended
    QString subject;
};

struct Ref {
    enum class Kind { Branch, RemoteBranch, Tag, Stash };

    Kind kind = Kind::Branch;
    QString name; // as the user knows it; the message of a stash
    QString id; // unique, such as "refs/heads/main"
    QString hash; // of the commit
    bool isCurrent = false; // whether it is the branch that is checked out

    bool operator==(const Ref &) const = default;
};

struct Refs {
    QString head; // the commit that is checked out; empty before the first one
    QList<Ref> list;

    bool operator==(const Refs &) const = default;
};

struct HistoryQuery {
    enum class Field { Message, Author, Path };

    QStringList tips; // hashes; what can be reached from them is found
    bool firstParentOnly = false;
    Field field = Field::Message;
    QString text; // to search for; empty for all commits
    // The first and the last day on which commits were written; invalid for no limit
    QDate since;
    QDate until;

    /// Whether some commits may be left out, so that the others do not belong together
    bool isFiltered() const { return !text.isEmpty() || since.isValid() || until.isValid(); }

    bool operator==(const HistoryQuery &) const = default;
};

/// Reads `git log -z` with this format.
inline constexpr char LogFormat[] = "--format=%H%x00%P%x00%an%x00%ae%x00%at%x00%s";
QList<Commit> parseLog(const QByteArray &output);

/// Lines of a file that follow each other and were changed last by the same commit
struct BlameBlock {
    Commit commit; // without its parents
    int first = 0; // line, counted from 0
    int count = 0;
    // The file before that change; empty if the commit added it
    QString previousHash;
    QString previousPath;
};

/// Reads `git blame --porcelain`.
QList<BlameBlock> parseBlame(const QByteArray &output);

/// How the lines run through the row of one commit
struct GraphRow {
    struct Line {
        int from = 0; // lanes, counted from the left
        int to = 0;
        bool lower = false; // in the lower half of the row, away from the commit
        int color = 0;

        bool operator==(const Line &) const = default;
    };

    int lane = 0; // where the commit is
    int color = 0;
    int width = 1; // how many lanes there are
    QList<Line> lines;
};

/// Lays out the lines, row by row, so that more commits can be added later. Children have
/// to come before their parents.
class Graph
{
public:
    GraphRow add(const Commit &commit);

private:
    struct Lane {
        QString awaited; // the commit that the line goes to; empty if the lane is free
        int color = 0;
    };
    int freeLane();
    int laneOf(const QString &hash) const;

    QList<Lane> m_lanes;
    int m_nextColor = 0;
};

} // namespace civi
