#include "diff.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace {

/// The number of signs before each line after this header; 0 if it is not a header.
/// `@@` has one, and `@@@` of a merge has two.
qsizetype signsAfter(QStringView line)
{
    qsizetype count = 0;
    while (count < line.size() && line[count] == u'@') {
        ++count;
    }
    return count >= 2 && line.sliced(count).startsWith(" -"_L1) ? count - 1 : 0;
}

struct HunkStart {
    int oldStart = 0;
    int oldCount = 1;
    int newStart = 0;
    int newCount = 1;
};

std::optional<HunkStart> parseHunkStart(const QString &line)
{
    static const QRegularExpression expression(u"^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@"_s);
    const auto match = expression.match(line);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const auto count = [&](int group) {
        return match.hasCaptured(group) ? match.captured(group).toInt() : 1;
    };
    return HunkStart{match.captured(1).toInt(), count(2), match.captured(3).toInt(), count(4)};
}

/// `a/name` for `b/name` and the other way around; the name may be in quotes.
QByteArray otherSide(QByteArray name)
{
    const qsizetype position = name.startsWith('"') ? 1 : 0;
    name[position] = name[position] == 'a' ? 'b' : 'a';
    return name;
}

/// The lines before the hunks of a patch
QByteArray patchHeader(const QByteArray &header, bool isWhole, bool reverse)
{
    QByteArray oldName;
    QByteArray newName;
    QByteArray mode;
    for (const QByteArray &line : header.split('\n')) {
        if (line.startsWith("--- ")) {
            oldName = line.sliced(4);
        } else if (line.startsWith("+++ ")) {
            newName = line.sliced(4);
        } else if (line.startsWith("new file mode ") || line.startsWith("deleted file mode ")) {
            mode = line + '\n';
        }
    }
    if (oldName.isEmpty() || newName.isEmpty()) {
        return {};
    }
    const bool isNew = oldName == "/dev/null";
    const bool isDeleted = newName == "/dev/null";
    const QByteArray name = isDeleted ? otherSide(oldName) : newName; // b/...
    // A part of a new file can be added, but taking back a part does not remove the
    // file. For a deleted file it is the other way around.
    const bool keepsMode = (isNew && (!reverse || isWhole)) || (isDeleted && (reverse || isWhole));
    // A tab ends names with spaces, but only in the lines with --- and +++.
    const auto bare = [](const QByteArray &text) {
        return text.endsWith('\t') ? text.chopped(1) : text;
    };
    QByteArray result = "diff --git " + bare(otherSide(name)) + ' ' + bare(name) + '\n';
    if (keepsMode) {
        result += mode + "--- " + oldName + "\n+++ " + newName + '\n';
    } else {
        // Leaves out a renaming, which is not a part of any line.
        result += "--- " + otherSide(name) + "\n+++ " + name + '\n';
    }
    return result;
}

} // namespace

QString civi::diff::withoutHeader(const QString &diff)
{
    if (diff.startsWith("@@"_L1)) {
        return diff;
    }
    const qsizetype start = diff.indexOf("\n@@"_L1);
    return start < 0 ? diff : diff.sliced(start + 1);
}

QString civi::diff::toDisplay(const QString &diff)
{
    QString text = diff;
    text.replace(u'\r', u'\u240D'); // a changed line ending has to be visible
    text.replace(QChar::Null, u'\u2400');
    return text;
}

QString civi::diff::codeIn(const QString &diff, qsizetype start, qsizetype end)
{
    QString code;
    qsizetype signs = 0;
    for (qsizetype lineStart = 0; lineStart < diff.size() && lineStart < end;) {
        const qsizetype newline = diff.indexOf(u'\n', lineStart);
        const qsizetype next = newline < 0 ? diff.size() : newline + 1;
        const QStringView line = QStringView(diff).sliced(lineStart, next - lineStart);
        const qsizetype found = signsAfter(line);
        // A line of code starts with a sign, so that a header cannot be mistaken for one.
        if (found > 0) {
            signs = found;
        }
        const bool isCode = found == 0 && !line.startsWith(u'\\'); // "\ No newline at end of file"
        const qsizetype from = std::max(start, lineStart + signs);
        const qsizetype to = std::min(end, next);
        if (isCode && from < to) {
            code += QStringView(diff).sliced(from, to - from);
        }
        lineStart = next;
    }
    return code;
}

QList<civi::diff::Line> civi::diff::lines(const QString &diff)
{
    QList<Line> result;
    qsizetype signs = 0;
    int oldNumber = 0;
    int newNumber = 0;
    for (const QStringView line : QStringTokenizer(diff, u'\n')) {
        if (const qsizetype found = signsAfter(line); found > 0) {
            signs = found;
            const auto start = parseHunkStart(line.toString());
            oldNumber = start ? start->oldStart : 0;
            newNumber = start ? start->newStart : 0;
            result.append({Line::Kind::Header});
        } else if (signs == 0 || line.isEmpty() || line.startsWith(u'\\')) {
            result.append({Line::Kind::Note});
        } else {
            const QStringView sign = line.first(std::min(signs, line.size()));
            const auto kind = sign.contains(u'+') ? Line::Kind::Added : sign.contains(u'-') ? Line::Kind::Removed : Line::Kind::Context;
            // The numbers of a merge would need a column for each parent.
            const bool numbered = signs == 1;
            result.append({kind, numbered && kind != Line::Kind::Added ? oldNumber++ : 0, numbered && kind != Line::Kind::Removed ? newNumber++ : 0});
        }
    }
    return result;
}

civi::diff::SideText civi::diff::sideOf(const QString &diff, Side side)
{
    using Kind = Line::Kind;
    const QList<Line> all = lines(diff);
    const QList<QStringView> texts = QStringView(diff).split(u'\n');
    SideText result;
    // Lines that were replaced stand beside those that took their place.
    QList<int> removed;
    QList<int> added;
    const auto finish = [&] {
        const qsizetype height = std::max(removed.size(), added.size());
        QList<int> &ours = side == Side::Old ? removed : added;
        ours.resize(height, -1);
        result.lines += ours;
        removed.clear();
        added.clear();
    };
    Kind last = Kind::Context;
    for (int i = 0; i < all.size(); ++i) {
        const Kind kind = all[i].kind;
        if (kind == Kind::Note && i == all.size() - 1 && texts[i].isEmpty()) {
            break; // only the end of the last line
        }
        // That there is no line break belongs to the line before.
        const Kind place = kind == Kind::Note ? last : kind;
        if (place == Kind::Removed) {
            removed.append(i);
        } else if (place == Kind::Added) {
            added.append(i);
        } else {
            finish();
            result.lines.append(i);
        }
        last = place;
    }
    finish();
    QStringList rows;
    for (const int line : std::as_const(result.lines)) {
        const bool hasSign = line >= 0 && all[line].kind != Kind::Header && all[line].kind != Kind::Note;
        rows.append(line < 0 ? QString() : texts[line].sliced(hasSign ? 1 : 0).toString());
    }
    result.text = rows.join(u'\n');
    return result;
}

QList<civi::diff::Line> civi::diff::linesOfSide(const QString &diff, Side side)
{
    const QList<Line> all = lines(diff);
    QList<Line> result;
    for (const int line : sideOf(diff, side).lines) {
        result.append(line < 0 ? Line{Line::Kind::Filler} : all[line]);
    }
    return result;
}

civi::diff::Range civi::diff::linesOf(const QString &diff, qsizetype start, qsizetype end)
{
    const auto lineAt = [&](qsizetype position) {
        return QStringView(diff).first(std::clamp<qsizetype>(position, 0, diff.size())).count(u'\n');
    };
    if (start < end) {
        // The line break at the end does not select the next line.
        return {lineAt(start), lineAt(end - 1)};
    }
    const QList<Line> all = lines(diff);
    const auto isHeader = [&](qsizetype line) {
        return all[line].kind == Line::Kind::Header;
    };
    Range range{lineAt(start), 0};
    while (range.first > 0 && !isHeader(range.first)) {
        --range.first;
    }
    range.last = range.first;
    while (range.last + 1 < all.size() && !isHeader(range.last + 1)) {
        ++range.last;
    }
    return range;
}

std::optional<civi::diff::Patch> civi::diff::patchOf(const QByteArray &diff, Range range, bool reverse, std::optional<Side> side)
{
    const qsizetype bodyStart = diff.startsWith("@@") ? 0 : diff.indexOf("\n@@") + 1;
    if (bodyStart == 0 || !diff.sliced(bodyStart).startsWith("@@ ")) {
        return std::nullopt; // no hunks, or a merge
    }

    Patch patch;
    patch.isWhole = true;
    QByteArray hunks;
    int difference = 0; // lines that the hunks before have added

    struct Hunk {
        HunkStart start;
        QByteArray body;
        int oldCount = 0;
        int newCount = 0;
        bool hasChange = false;
        bool oldEnded = false; // had its last line, without a line break
        bool newEnded = false;
    } hunk;
    const auto finish = [&] {
        if (!hunk.hasChange) {
            return;
        }
        // The side that git will find is numbered as in the diff; the other one follows
        // from it. An empty side has the number of the line before.
        const auto index = [](int start, int count) {
            return count > 0 ? start - 1 : start;
        };
        const auto number = [](int index, int count) {
            return QByteArray::number(count > 0 ? index + 1 : index) + ',' + QByteArray::number(count);
        };
        const int oldIndex = reverse ? index(hunk.start.newStart, hunk.start.newCount) - difference : index(hunk.start.oldStart, hunk.start.oldCount);
        const int newIndex = oldIndex + difference;
        hunks += "@@ -" + number(oldIndex, hunk.oldCount) + " +" + number(newIndex, hunk.newCount) + " @@\n" + hunk.body;
        difference += hunk.newCount - hunk.oldCount;
    };

    QList<QByteArray> all = diff.sliced(bodyStart).split('\n');
    if (all.last().isEmpty()) {
        all.removeLast();
    }
    bool wasKept = false;
    char lastSign = ' ';
    for (qsizetype i = 0; i < all.size(); ++i) {
        const QByteArray &line = all[i];
        if (line.startsWith("@@")) {
            finish();
            const auto start = parseHunkStart(QString::fromLatin1(line));
            if (!start) {
                return std::nullopt;
            }
            hunk = Hunk{*start};
            continue;
        }
        if (line.startsWith('\\')) { // no line break at the end of the line before
            if (wasKept) {
                hunk.body += line + '\n';
                hunk.oldEnded |= lastSign != '+';
                hunk.newEnded |= lastSign != '-';
            }
            continue;
        }
        char sign = line.isEmpty() ? ' ' : line[0];
        wasKept = true;
        if (sign != ' ') {
            if (i >= range.first && i <= range.last && (!side || (*side == Side::New) == (sign == '+'))) {
                hunk.hasChange = true;
            } else {
                patch.isWhole = false;
                // What is not taken stays as it is on the side that git will find.
                wasKept = sign == (reverse ? '+' : '-');
                sign = ' ';
            }
        }
        if (!wasKept) {
            continue;
        }
        if ((sign != '+' && hunk.oldEnded) || (sign != '-' && hunk.newEnded)) {
            return std::nullopt; // Two lines would become one.
        }
        lastSign = sign;
        hunk.body += sign + line.sliced(std::min<qsizetype>(1, line.size())) + '\n';
        hunk.oldCount += sign != '+';
        hunk.newCount += sign != '-';
    }
    finish();
    if (hunks.isEmpty()) {
        return std::nullopt;
    }
    const QByteArray header = patchHeader(diff.first(bodyStart), patch.isWhole, reverse);
    if (header.isEmpty()) {
        return std::nullopt;
    }
    patch.data = header + hunks;
    return patch;
}
