#include "difflines.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

using namespace Qt::StringLiterals;

namespace civi {

DiffLines::DiffLines(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &DiffLines::changed, this, [this] {
        update();
    });
}

void DiffLines::setDocument(QQuickTextDocument *document)
{
    if (document == m_document) {
        return;
    }
    if (m_document) {
        m_document->textDocument()->disconnect(this);
    }
    m_document = document;
    if (document) {
        connect(document->textDocument(), &QTextDocument::contentsChanged, this, [this] {
            update();
        });
    }
    Q_EMIT changed();
}

void DiffLines::setDiff(const QString &diff)
{
    if (diff == m_diff) {
        return;
    }
    m_diff = diff;
    readLines();
}

void DiffLines::setSide(int side)
{
    if (side != m_side) {
        m_side = side;
        readLines();
    }
}

void DiffLines::readLines()
{
    m_lines = m_side < 0 ? diff::lines(m_diff) : diff::linesOfSide(m_diff, m_side == 0 ? diff::Side::Old : diff::Side::New);
    int highest = 0;
    for (const diff::Line &line : std::as_const(m_lines)) {
        highest = std::max({highest, line.oldNumber, line.newNumber});
    }
    m_digits = int(QString::number(highest).size());
    Q_EMIT changed();
}

QRectF DiffLines::rect(const QTextBlock &block) const
{
    const QRectF rect = m_document->textDocument()->documentLayout()->blockBoundingRect(block);
    return QRectF(0, rect.top() + m_offset, width(), rect.height());
}

QTextBlock DiffLines::firstVisible() const
{
    const QTextDocument *document = m_document->textDocument();
    int low = 0;
    int high = document->blockCount() - 1;
    while (low < high) {
        const int middle = (low + high) / 2;
        if (rect(document->findBlockByNumber(middle)).bottom() < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return document->findBlockByNumber(low);
}

diff::Range DiffLines::currentHunk() const
{
    const auto isHeader = [this](qsizetype line) {
        return m_lines[line].kind == diff::Line::Kind::Header;
    };
    if (m_cursor < 0) {
        return {0, -1};
    }
    diff::Range range{std::clamp<qsizetype>(m_document->textDocument()->findBlock(m_cursor).blockNumber(), 0, m_lines.size() - 1), 0};
    while (range.first > 0 && !isHeader(range.first)) {
        --range.first;
    }
    if (!isHeader(range.first)) {
        return {0, -1}; // no hunks at all
    }
    range.last = range.first;
    while (range.last + 1 < m_lines.size() && !isHeader(range.last + 1)) {
        ++range.last;
    }
    return range;
}

void DiffLines::paint(QPainter *painter)
{
    if (!m_document || m_diff.isEmpty()) {
        return;
    }
    const diff::Range current = currentHunk();
    painter->setFont(m_font);
    for (QTextBlock block = firstVisible(); block.isValid() && block.blockNumber() < m_lines.size(); block = block.next()) {
        const QRectF area = rect(block);
        if (area.top() > height()) {
            break;
        }
        const diff::Line &line = m_lines[block.blockNumber()];
        const bool isCurrent = block.blockNumber() >= current.first && block.blockNumber() <= current.last;
        const bool isSelected = block.position() < m_selectionEnd && block.position() + block.length() > m_selectionStart;
        if (isSelected) {
            painter->fillRect(area, m_selectionColor);
        }
        if (m_numbers) {
            painter->setPen(isSelected ? m_selectedTextColor : m_color);
            // The empty line at the end of the text belongs to no hunk.
            if (isCurrent && (m_side >= 0 || block.length() > 1)) {
                painter->fillRect(QRectF(0, area.top(), 3, area.height()), m_currentColor);
            }
            const qreal half = width() / 2;
            // A long line may be wrapped.
            const QTextLayout *layout = block.layout();
            const qreal lineHeight = layout && layout->lineCount() > 1 ? layout->lineAt(0).height() : area.height();
            const auto write = [&](int number, qreal left) {
                if (number > 0) {
                    painter->drawText(QRectF(left, area.top(), half - 6, lineHeight), Qt::AlignRight | Qt::AlignVCenter, QString::number(number));
                }
            };
            if (m_side < 0) {
                write(line.oldNumber, 0);
                write(line.newNumber, half);
                continue;
            }
            // One column, and then the sign that the text does not have
            const qreal signWidth = QFontMetricsF(m_font).horizontalAdvance(u'+');
            const int number = m_side == 0 ? line.oldNumber : line.newNumber;
            if (number > 0) {
                painter->drawText(QRectF(0, area.top(), width() - signWidth - 10, area.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(number));
            }
            if (line.kind == diff::Line::Kind::Added || line.kind == diff::Line::Kind::Removed) {
                painter->drawText(QRectF(0, area.top(), width() - 3, area.height()), Qt::AlignRight | Qt::AlignVCenter, line.kind == diff::Line::Kind::Added ? u"+"_s : u"-"_s);
            }
        } else if (isSelected) {
            continue;
        } else if (line.kind == diff::Line::Kind::Added) {
            painter->fillRect(area, m_addedColor);
        } else if (line.kind == diff::Line::Kind::Removed) {
            painter->fillRect(area, m_removedColor);
        } else if (line.kind == diff::Line::Kind::Filler) {
            painter->fillRect(area, m_headerColor);
        } else if (line.kind == diff::Line::Kind::Header) {
            QColor color = m_currentColor;
            color.setAlphaF(0.25F);
            painter->fillRect(area, isCurrent ? color : m_headerColor);
        }
    }
}

} // namespace civi
