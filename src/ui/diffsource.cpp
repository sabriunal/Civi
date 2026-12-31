#include "diffsource.h"

#include "core/i18n.h"

#include <QClipboard>
#include <QGuiApplication>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

int lineAt(const QString &text, qsizetype position)
{
    return int(QStringView(text).first(std::clamp<qsizetype>(position, 0, text.size())).count(u'\n'));
}

qsizetype startOf(const QString &text, int line)
{
    qsizetype start = 0;
    for (; line > 0; --line) {
        start = text.indexOf(u'\n', start) + 1;
    }
    return start;
}

bool hasSign(diff::Line::Kind kind)
{
    using Kind = diff::Line::Kind;
    return kind == Kind::Context || kind == Kind::Added || kind == Kind::Removed;
}

} // namespace

void DiffSource::setDiff(const FileChange &file, const QByteArray &diff, const QString &error, const QString &origin, const Images &images)
{
    // Setting the same text again would drop the selection.
    if (file != m_diffFile || diff != m_rawDiff || error != m_diffError || origin != m_diffOrigin || images != m_images) {
        m_diffFile = file;
        m_rawDiff = diff;
        m_diff = diff::withoutHeader(QString::fromUtf8(diff));
        m_sides = {};
        m_diffError = error;
        m_diffOrigin = origin;
        m_images = images;
        Q_EMIT diffChanged();
    }
}

QString DiffSource::oldImageTitle() const
{
    return m_images.isConflict ? _("This Branch") : _("Before");
}

QString DiffSource::newImageTitle() const
{
    return m_images.isConflict ? _("Incoming") : _("After");
}

QString DiffSource::code(int start, int end) const
{
    const QString text = diff::codeIn(m_diff, start, end);
    return text.isEmpty() ? m_diff.sliced(start, end - start) : text;
}

void DiffSource::copy(int start, int end, bool withSigns) const
{
    // From m_diff, because the text in the view has other characters for some.
    copyText(withSigns ? m_diff.sliced(start, end - start) : code(start, end));
}

const diff::SideText &DiffSource::side(int side) const
{
    auto &text = m_sides[side == 0 ? 0 : 1];
    if (!text) {
        text = diff::sideOf(m_diff, side == 0 ? diff::Side::Old : diff::Side::New);
    }
    return *text;
}

QString DiffSource::sideText(int side) const
{
    return diff::toDisplay(this->side(side).text);
}

int DiffSource::fromSide(int side, int position) const
{
    const auto &[text, lines] = this->side(side);
    int row = lineAt(text, position);
    qsizetype column = position - startOf(text, row);
    while (row > 0 && lines.value(row, -1) < 0) {
        --row;
        column = 0;
    }
    const int line = lines.value(row, -1);
    if (line < 0) {
        return 0;
    }
    const bool sign = hasSign(diff::lines(m_diff)[line].kind);
    return int(std::min(startOf(m_diff, line) + column + (sign ? 1 : 0), m_diff.size()));
}

int DiffSource::toSide(int side, int position) const
{
    const auto &[text, lines] = this->side(side);
    const int wanted = lineAt(m_diff, position);
    int found = 0;
    for (int row = 0; row < lines.size() && lines[row] <= wanted; ++row) {
        if (lines[row] >= 0) {
            found = row;
        }
    }
    return int(startOf(text, found));
}

int DiffSource::lineStart(int side, int position) const
{
    const QString &text = side < 0 ? m_diff : this->side(side).text;
    return position <= 0 ? 0 : int(text.lastIndexOf(u'\n', position - 1)) + 1;
}

int DiffSource::lineEnd(int side, int position) const
{
    const QString &text = side < 0 ? m_diff : this->side(side).text;
    const qsizetype newline = text.indexOf(u'\n', position);
    return int(newline < 0 ? text.size() : newline);
}

bool DiffSource::isChange(int side, int position) const
{
    const auto lines = side < 0 ? diff::lines(m_diff) : diff::linesOfSide(m_diff, side == 0 ? diff::Side::Old : diff::Side::New);
    const auto kind = lines.value(lineAt(side < 0 ? m_diff : this->side(side).text, position)).kind;
    return kind == diff::Line::Kind::Added || kind == diff::Line::Kind::Removed;
}

diff::Range DiffSource::linesOf(int start, int end, int side) const
{
    if (side < 0) {
        return diff::linesOf(m_diff, start, end);
    }
    if (start >= end) {
        const int position = fromSide(side, start);
        return diff::linesOf(m_diff, position, position);
    }
    const auto &[text, lines] = this->side(side);
    diff::Range range{0, -1};
    // The line break at the end does not select the next line.
    for (int row = lineAt(text, start); row <= lineAt(text, end - 1); ++row) {
        if (const int line = lines.value(row, -1); line >= 0) {
            range = {range.last < 0 ? line : range.first, line};
        }
    }
    return range;
}

QString DiffSource::partOfSide(int side, int start, int end, bool withSigns) const
{
    const auto &[text, lines] = this->side(side);
    const QList<diff::Line> kinds = diff::lines(m_diff);
    QString part;
    qsizetype rowStart = 0;
    for (const int line : lines) {
        const qsizetype newline = text.indexOf(u'\n', rowStart);
        const qsizetype next = newline < 0 ? text.size() : newline + 1;
        const qsizetype from = std::max<qsizetype>(start, rowStart);
        const qsizetype to = std::min<qsizetype>(end, next);
        if (from < to && line >= 0 && (withSigns || hasSign(kinds[line].kind))) {
            if (withSigns && from == rowStart && hasSign(kinds[line].kind)) {
                part += m_diff[startOf(m_diff, line)];
            }
            part += QStringView(text).sliced(from, to - from);
        }
        rowStart = next;
    }
    return part;
}

QString DiffSource::sideCode(int side, int start, int end) const
{
    const QString part = partOfSide(side, start, end, false);
    return part.isEmpty() ? this->side(side).text.sliced(start, end - start) : part;
}

void DiffSource::copySide(int side, int start, int end, bool withSigns) const
{
    copyText(withSigns ? partOfSide(side, start, end, true) : sideCode(side, start, end));
}

void DiffSource::copyText(const QString &text) const
{
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
    }
}

} // namespace civi
