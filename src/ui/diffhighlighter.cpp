#include "diffhighlighter.h"

#include "core/diff.h"

#include <KSyntaxHighlighting/AbstractHighlighter>
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/State>
#include <KSyntaxHighlighting/Theme>

#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

// The window does not answer while the colors are found: half a second for this much.
constexpr qsizetype MaxCharacters = 100'000;
constexpr qsizetype MaxLineLength = 5'000;

/// Collects what KSyntaxHighlighting finds in one line.
class Reader : public KSyntaxHighlighting::AbstractHighlighter
{
public:
    struct Found {
        int start;
        int length;
        KSyntaxHighlighting::Format format;
    };

    QList<Found> read(QStringView line, KSyntaxHighlighting::State &state)
    {
        m_found.clear();
        state = highlightLine(line, state);
        return m_found;
    }

protected:
    void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override
    {
        if (length > 0) {
            m_found.append({offset, length, format});
        }
    }

private:
    QList<Found> m_found;
};

} // namespace

DiffHighlighter::DiffHighlighter(QObject *parent)
    : QSyntaxHighlighter(parent)
{
}

void DiffHighlighter::setTextDocument(QQuickTextDocument *document)
{
    if (document != m_document) {
        m_document = document;
        setDocument(document ? document->textDocument() : nullptr);
        Q_EMIT textDocumentChanged();
    }
}

bool DiffHighlighter::prepare(const QString &diff, const QString &path, const QString &theme, bool dark)
{
    if (diff == m_diff && path == m_path && theme == m_theme && dark == m_dark) {
        return false;
    }
    m_diff = diff;
    m_path = path;
    m_theme = theme;
    m_dark = dark;
    m_lines.clear();
    // The diff of a merge has several signs in each line, and is not colored.
    if (!diff.startsWith("@@ "_L1) || diff.size() > MaxCharacters) {
        return true;
    }
    static KSyntaxHighlighting::Repository repository; // reads its files once
    const auto definition = repository.definitionForFileName(QFileInfo(path).fileName());
    if (!definition.isValid()) {
        return true;
    }
    const auto named = repository.theme(theme);
    const auto colors = named.isValid() ? named : repository.defaultTheme(dark ? KSyntaxHighlighting::Repository::DarkTheme : KSyntaxHighlighting::Repository::LightTheme);
    Reader reader;
    reader.setDefinition(definition);
    reader.setTheme(colors);

    using Kind = diff::Line::Kind;
    const QList<diff::Line> kinds = diff::lines(diff);
    KSyntaxHighlighting::State oldState;
    KSyntaxHighlighting::State newState;
    qsizetype number = 0;
    for (const QStringView line : QStringTokenizer(diff, u'\n')) {
        QList<Part> parts;
        const Kind kind = kinds[number++].kind;
        if (kind == Kind::Header) {
            // What comes before a hunk is not known.
            oldState = {};
            newState = {};
        } else if (kind != Kind::Note && line.size() <= MaxLineLength) {
            const QStringView code = line.sliced(1);
            if (kind == Kind::Context) {
                reader.read(code, oldState);
            }
            for (const auto &[start, length, format] : reader.read(code, kind == Kind::Removed ? oldState : newState)) {
                QTextCharFormat text;
                if (format.hasTextColor(colors)) {
                    text.setForeground(format.textColor(colors));
                }
                if (format.isBold(colors)) {
                    text.setFontWeight(QFont::Bold);
                }
                if (format.isItalic(colors)) {
                    text.setFontItalic(true);
                }
                if (!text.isEmpty()) {
                    parts.append({start + 1, length, text});
                }
            }
        }
        m_lines.append(parts);
    }
    return true;
}

void DiffHighlighter::highlightBlock(const QString &)
{
    for (const Part &part : m_lines.value(currentBlock().blockNumber())) {
        setFormat(part.start, part.length, part.format);
    }
}

} // namespace civi
