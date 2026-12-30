#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTimer>

#include <Sonnet/Speller>

#include <memory>

namespace civi {

/// Makes the first line of a commit message bold and marks the words that are spelled wrong.
/// It only looks for them after a pause, and leaves the word alone that is being written.
class MessageHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY changed)
    Q_PROPERTY(bool checksSpelling MEMBER m_checks WRITE setChecksSpelling NOTIFY changed)
    /// The code of a dictionary; empty to find out the language from the text
    Q_PROPERTY(QString language MEMBER m_language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(QColor misspelledColor MEMBER m_color WRITE setMisspelledColor NOTIFY changed)
    /// Where someone writes, or -1
    Q_PROPERTY(int cursorPosition MEMBER m_cursor WRITE setCursorPosition NOTIFY changed)

public:
    explicit MessageHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const { return m_document; }
    void setTextDocument(QQuickTextDocument *document);
    void setChecksSpelling(bool checks);
    void setLanguage(const QString &language);
    void setMisspelledColor(const QColor &color);
    void setCursorPosition(int position);

    /// The marked word at a position, with `word`, `start`, `end` and `suggestions`; empty if there is none
    Q_INVOKABLE QVariantMap misspelledAt(int position) const;
    /// Takes a word as right, for now or, in the user's dictionary, for ever.
    Q_INVOKABLE void accept(const QString &word, bool forEver);

Q_SIGNALS:
    void changed();

protected:
    void highlightBlock(const QString &text) override;

private:
    void check();

    QPointer<QQuickTextDocument> m_document;
    std::unique_ptr<Sonnet::Speller> m_speller; // reads its dictionary when it is needed first
    QSet<QString> m_wrong;
    QString m_text;
    QString m_language;
    QTimer m_pause;
    QColor m_color;
    int m_cursor = -1;
    bool m_checks = false;
    bool m_waits = false; // for the cursor to leave a word
};

} // namespace civi
