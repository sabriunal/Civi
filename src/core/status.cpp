#include "status.h"

#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

using Kind = civi::FileChange::Kind;

Kind kindOf(char letter)
{
    switch (letter) {
    case 'A':
        return Kind::Added;
    case 'D':
        return Kind::Deleted;
    case 'R':
        return Kind::Renamed;
    case 'C':
        return Kind::Copied;
    case 'T':
        return Kind::TypeChanged;
    default:
        return Kind::Modified;
    }
}

/// What follows after `count` fields; only the path at the end may have spaces.
QString pathAfter(const QByteArray &record, int count)
{
    qsizetype start = 0;
    for (int i = 0; i < count; ++i) {
        start = record.indexOf(' ', start) + 1;
    }
    return QString::fromUtf8(record.sliced(start));
}

} // namespace

QString civi::Remote::address() const
{
    // Something like "host:folder" is no URL, and has no password.
    const QUrl parsed(url);
    return parsed.password().isEmpty() ? url : parsed.toDisplayString();
}

civi::FileChange::Group civi::FileChange::group() const
{
    if (staged) {
        return Group::Staged;
    }
    if (kind == Kind::Conflicted) {
        return Group::Unstaged;
    }
    return isStale ? Group::Submodule : kind == Kind::Untracked ? Group::Untracked : Group::Unstaged;
}

civi::Status civi::parseStatus(const QByteArray &output)
{
    Status status;
    QList<FileChange> unstaged;
    const QList<QByteArray> records = output.split('\0');
    for (qsizetype i = 0; i < records.size(); ++i) {
        const QByteArray &record = records[i];
        if (record.startsWith("# branch.oid ")) {
            status.hasCommits = !record.endsWith("(initial)");
        } else if (record.startsWith("# branch.head ")) {
            const QString name = pathAfter(record, 2);
            status.branch = name == "(detached)"_L1 ? QString() : name;
        } else if (record.startsWith("# branch.upstream ")) {
            status.upstream = pathAfter(record, 2);
        } else if (record.startsWith("# branch.ab ")) {
            // "+1 -2"; missing if the upstream is gone
            const QList<QByteArray> fields = record.split(' ');
            status.ahead = fields.value(2).toInt();
            status.behind = -fields.value(3).toInt();
        } else if (record.startsWith("? ")) {
            unstaged.append({pathAfter(record, 1), {}, Kind::Untracked, false});
        } else if (record.startsWith("u ")) {
            unstaged.append({pathAfter(record, 10), {}, Kind::Conflicted, false, record[5] == 'S'});
        } else if (record.startsWith("1 ") || record.startsWith("2 ")) {
            const bool renamed = record.startsWith("2 ");
            const QString path = pathAfter(record, renamed ? 9 : 8);
            const QString oldPath = renamed && i + 1 < records.size() ? QString::fromUtf8(records[++i]) : QString();
            const auto change = [&](char letter, bool staged) {
                const bool moved = letter == 'R' || letter == 'C';
                // "S", and "C" if it has another commit; otherwise "N..."
                const bool isSubmodule = record[5] == 'S';
                FileChange file{path, moved ? oldPath : QString(), kindOf(letter), staged, isSubmodule, isSubmodule && !staged && letter == 'M' && record[6] != 'C'};
                if (isSubmodule) {
                    // Those of HEAD and of the index; only zeros if there is none
                    const QList<QByteArray> fields = record.split(' ');
                    const auto commit = [&](int field) {
                        const QByteArray hash = fields.value(field);
                        return hash.count('0') == hash.size() ? QString() : QString::fromLatin1(hash);
                    };
                    file.oldCommit = commit(staged ? 6 : 7);
                    file.newCommit = staged ? commit(7) : QString();
                }
                return file;
            };
            if (record[2] != '.') {
                status.files.append(change(record[2], true));
            }
            if (record[3] != '.') {
                unstaged.append(change(record[3], false));
            }
        }
    }
    std::ranges::stable_sort(unstaged, {}, &FileChange::group);
    status.files += unstaged;
    return status;
}
