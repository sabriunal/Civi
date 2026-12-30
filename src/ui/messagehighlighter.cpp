#include "messagehighlighter.h"

#include <Sonnet/GuessLanguage>

#include <QRegularExpression>
#include <QTextDocument>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace civi {
namespace {

constexpr auto Pause = 1500ms;

struct Word {
    int start;
    QString text;
};

/// The words of a language, without names of files, addresses, options and code
QList<Word> wordsOf(const QString &text)
{
    static const QRegularExpression piece(u"\\S+"_s);
    static const QRegularExpression code(u"[\\d_/\\\\@#<>=`$~|{}]|^-|\\w[.:]+\\w|\\(\\)"_s, QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression word(u"\\p{L}[\\p{L}\\p{M}]*(?:['’][\\p{L}\\p{M}]+)*"_s);
    QList<Word> words;
    for (const auto &found : piece.globalMatch(text)) {
        if (found.capturedView().contains(code)) {
            continue;
        }
        for (const auto &match : word.globalMatch(found.captured())) {
            const QString letters = match.captured();
            // Abbreviations, and names like QString or fileName
            const bool isName = std::any_of(letters.begin() + 1, letters.end(), [](QChar letter) {
                return letter.isUpper();
            });
            if (letters.size() > 1 && !isName) {
                words.append({int(found.capturedStart() + match.capturedStart()), letters});
            }
        }
    }
    return words;
}

bool touches(const Word &word, int position)
{
    return position >= word.start && position <= word.start + word.text.size();
}

} // namespace

MessageHighlighter::MessageHighlighter(QObject *parent)
    : QSyntaxHighlighter(parent)
{
    m_pause.setSingleShot(true);
    m_pause.setInterval(Pause);
    connect(&m_pause, &QTimer::timeout, this, &MessageHighlighter::check);
}

void MessageHighlighter::setTextDocument(QQuickTextDocument *document)
{
    if (document == m_document) {
        return;
    }
    if (m_document) {
        m_document->textDocument()->disconnect(this);
    }
    m_document = document;
    setDocument(document ? document->textDocument() : nullptr);
    if (document) {
        connect(document->textDocument(), &QTextDocument::contentsChanged, this, [this] {
            // Marking a word is a change of the document, too.
            if (const QString text = this->document()->toPlainText(); text != m_text) {
                m_text = text;
                if (m_checks) {
                    m_pause.start();
                }
            }
        });
        m_text = document->textDocument()->toPlainText();
        check();
    }
    Q_EMIT changed();
}

void MessageHighlighter::setChecksSpelling(bool checks)
{
    if (checks != m_checks) {
        m_checks = checks;
        check();
        Q_EMIT changed();
    }
}

void MessageHighlighter::setLanguage(const QString &language)
{
    if (language != m_language) {
        m_language = language;
        m_wrong.clear();
        check();
        Q_EMIT changed();
    }
}

void MessageHighlighter::setMisspelledColor(const QColor &color)
{
    if (color != m_color) {
        m_color = color;
        rehighlight();
        Q_EMIT changed();
    }
}

void MessageHighlighter::setCursorPosition(int position)
{
    if (position != m_cursor) {
        m_cursor = position;
        if (m_waits && !m_pause.isActive()) {
            m_pause.start();
        }
        Q_EMIT changed();
    }
}

void MessageHighlighter::check()
{
    m_pause.stop();
    m_waits = false;
    if (!document()) {
        return;
    }
    QSet<QString> wrong;
    const QList<Word> words = m_checks ? wordsOf(document()->toPlainText()) : QList<Word>();
    if (!words.isEmpty()) {
        if (!m_speller) {
            m_speller = std::make_unique<Sonnet::Speller>();
        }
        QStringList languages{m_language};
        if (m_language.isEmpty()) {
            // Short texts are often taken for another language, so the one that knows most words wins.
            languages = {Sonnet::GuessLanguage().identify(m_text), m_speller->defaultLanguage(), u"en_US"_s};
        }
        const QStringList available = m_speller->availableLanguages();
        QString best;
        for (const QString &language : std::as_const(languages)) {
            if (!available.contains(language)) {
                continue;
            }
            m_speller->setLanguage(language);
            QSet<QString> found;
            for (const Word &word : words) {
                if (m_speller->isMisspelled(word.text)) {
                    found.insert(word.text);
                }
            }
            if (best.isEmpty() || found.size() < wrong.size()) {
                best = language;
                wrong = found;
            }
        }
        if (!best.isEmpty()) {
            m_speller->setLanguage(best); // for the suggestions
        }
        for (const Word &word : words) {
            if (touches(word, m_cursor) && wrong.contains(word.text) && !m_wrong.contains(word.text)) {
                wrong.remove(word.text);
                m_waits = true;
            }
        }
    }
    m_wrong = wrong;
    rehighlight();
}

QVariantMap MessageHighlighter::misspelledAt(int position) const
{
    if (m_wrong.isEmpty() || !document()) {
        return {};
    }
    const QList<Word> words = wordsOf(document()->toPlainText());
    for (const Word &word : words) {
        if (touches(word, position) && m_wrong.contains(word.text)) {
            return {{u"word"_s, word.text},
                    {u"start"_s, word.start},
                    {u"end"_s, word.start + int(word.text.size())},
                    {u"suggestions"_s, m_speller->suggest(word.text).mid(0, 6)}};
        }
    }
    return {};
}

void MessageHighlighter::accept(const QString &word, bool forEver)
{
    if (!m_speller) {
        return;
    }
    if (forEver) {
        m_speller->addToPersonal(word);
    } else {
        m_speller->addToSession(word);
    }
    check();
}

void MessageHighlighter::highlightBlock(const QString &text)
{
    QTextCharFormat format;
    if (currentBlock().blockNumber() == 0) {
        format.setFontWeight(QFont::Bold);
        setFormat(0, int(text.size()), format);
    }
    if (!m_checks || m_wrong.isEmpty()) {
        return;
    }
    format.setFontUnderline(true);
    format.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
    format.setUnderlineColor(m_color);
    format.setForeground(m_color);
    const QList<Word> words = wordsOf(text);
    for (const Word &word : words) {
        if (m_wrong.contains(word.text)) {
            setFormat(word.start, int(word.text.size()), format);
        }
    }
}

} // namespace civi
