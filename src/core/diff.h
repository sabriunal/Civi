// The text of a diff, what to copy of it, and patches with a part of it
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

namespace civi::diff {

/// Leaves out the lines before the first hunk, unless there is nothing else.
QString withoutHeader(const QString &diff);

/// For the view. Every character keeps its position, so that a selection can be
/// looked up in the original.
QString toDisplay(const QString &diff);

/// The selected code without the signs at the start of the lines and without the
/// headers of the hunks.
QString codeIn(const QString &diff, qsizetype start, qsizetype end);

struct Line {
    enum class Kind { Header, Context, Added, Removed, Note, Filler };
    Kind kind = Kind::Note;
    int oldNumber = 0; // 0 if the line is not in the old file
    int newNumber = 0;
};
/// One for each line of a diff without its header
QList<Line> lines(const QString &diff);

/// The old or the new text alone, for a view with both beside each other
enum class Side { Old, New };
struct SideText {
    QString text; // without signs; a line that only the other side has is empty here
    QList<int> lines; // for each line, which one of the diff it is; -1 for such a filler
};
SideText sideOf(const QString &diff, Side side);
/// Like lines(), for the lines of one side
QList<Line> linesOfSide(const QString &diff, Side side);

/// The first and last of some lines, counted from 0
struct Range {
    qsizetype first = 0;
    qsizetype last = 0;
};
/// The lines of a selection, or the hunk around the cursor if nothing is selected
Range linesOf(const QString &diff, qsizetype start, qsizetype end);

struct Patch {
    QByteArray data;
    bool isWhole = false; // whether all changes of the diff are in it
};
/// A patch with only the changes in some lines, which are counted without the header.
/// It works on bytes, because a file may have another encoding than UTF-8.
/// `side` takes only the removed or only the added ones of these lines.
/// `reverse` is for a patch that `git apply --reverse` will take back.
/// Empty if there is no change in the lines, or no patch can have only these.
std::optional<Patch> patchOf(const QByteArray &diff, Range range, bool reverse, std::optional<Side> side = {});

} // namespace civi::diff
