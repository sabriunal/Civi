#pragma once

#include "core/diff.h"

#include <QColor>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>

class QTextBlock;

namespace civi {

/// Tints the lines of a diff behind a TextEdit or, if `numbers` is set, writes the
/// numbers of the lines in the old and the new file beside it.
class DiffLines : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY changed)
    Q_PROPERTY(QString diff READ diff WRITE setDiff NOTIFY changed)
    /// 0 or 1 if the document is the old or the new text alone; `diff` is still all of it
    Q_PROPERTY(int side READ side WRITE setSide NOTIFY changed)
    /// Vertical position of the first line inside this item
    Q_PROPERTY(qreal offset MEMBER m_offset NOTIFY changed)
    Q_PROPERTY(bool numbers MEMBER m_numbers NOTIFY changed)
    /// The number of digits that each column needs
    Q_PROPERTY(int digits READ digits NOTIFY changed)
    /// A position in the text; the hunk around it is marked with `currentColor`, unless it
    /// is negative.
    Q_PROPERTY(int cursor MEMBER m_cursor NOTIFY changed)
    Q_PROPERTY(QColor currentColor MEMBER m_currentColor NOTIFY changed)
    /// Positions in the text; all of the lines between them is painted as selected.
    Q_PROPERTY(int selectionStart MEMBER m_selectionStart NOTIFY changed)
    Q_PROPERTY(int selectionEnd MEMBER m_selectionEnd NOTIFY changed)
    Q_PROPERTY(QColor selectionColor MEMBER m_selectionColor NOTIFY changed)
    Q_PROPERTY(QColor selectedTextColor MEMBER m_selectedTextColor NOTIFY changed)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor addedColor MEMBER m_addedColor NOTIFY changed)
    Q_PROPERTY(QColor removedColor MEMBER m_removedColor NOTIFY changed)
    Q_PROPERTY(QColor headerColor MEMBER m_headerColor NOTIFY changed)

public:
    explicit DiffLines(QQuickItem *parent = nullptr);

    QQuickTextDocument *document() const { return m_document; }
    void setDocument(QQuickTextDocument *document);
    QString diff() const { return m_diff; }
    void setDiff(const QString &diff);
    int side() const { return m_side; }
    void setSide(int side);
    int digits() const { return m_digits; }

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void changed();

private:
    void readLines();
    QRectF rect(const QTextBlock &block) const;
    QTextBlock firstVisible() const;
    diff::Range currentHunk() const;

    QPointer<QQuickTextDocument> m_document;
    QString m_diff;
    QList<diff::Line> m_lines;
    int m_side = -1;
    int m_digits = 1;
    int m_cursor = 0;
    QColor m_currentColor;
    int m_selectionStart = 0;
    int m_selectionEnd = 0;
    QColor m_selectionColor;
    QColor m_selectedTextColor;
    qreal m_offset = 0;
    bool m_numbers = false;
    QFont m_font;
    QColor m_color;
    QColor m_addedColor;
    QColor m_removedColor;
    QColor m_headerColor;
};

} // namespace civi
