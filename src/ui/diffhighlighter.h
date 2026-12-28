#pragma once

#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QVariantList>

namespace civi {

/// Colors the code of a diff after the language of the file. The old and the new text are
/// read as two texts, because each has its own open comments and strings.
class DiffHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)

public:
    explicit DiffHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const { return m_document; }
    void setTextDocument(QQuickTextDocument *document);

    /// Call before the document gets the diff. Coloring text that is already there takes
    /// very long, but none while the document changes. `theme` is one of
    /// KSyntaxHighlighting, empty for the usual one, or "none" for no colors. `side`
    /// is 0 or 1 if the document will get only the old or the new text. Returns whether the colors differ
    /// from before, so that the same text has to be set again.
    Q_INVOKABLE bool prepare(const QString &diff, const QString &path, const QString &theme, bool dark, int side = -1);

    /// The themes for a dark or a light background, with `value` and `text`
    static QVariantList schemes(bool dark);

    /// Gives all lines that are added to the empty document the same height, whatever
    /// letters they have.
    Q_INVOKABLE void evenLines();

Q_SIGNALS:
    void textDocumentChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Part {
        int start = 0;
        int length = 0;
        QTextCharFormat format;
    };

    QPointer<QQuickTextDocument> m_document;
    QString m_diff;
    QString m_path;
    QString m_theme;
    bool m_dark = false;
    int m_side = -1;
    QList<QList<Part>> m_lines;
};

} // namespace civi
