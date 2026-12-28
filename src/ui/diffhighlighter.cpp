#include "diffhighlighter.h"

#include "core/diff.h"

#include <KSyntaxHighlighting/AbstractHighlighter>
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/State>
#include <KSyntaxHighlighting/Theme>

#include <QFileInfo>
#include <QFontMetricsF>
#include <QTextCursor>
#include <QTextDocument>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

// The window does not answer while the colors are found: half a second for this much.
constexpr qsizetype MaxCharacters = 100'000;
constexpr qsizetype MaxLineLength = 5'000;

KSyntaxHighlighting::Repository &definitions()
{
    static KSyntaxHighlighting::Repository repository; // reads its files once
    return repository;
}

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

QVariantList DiffHighlighter::schemes(bool dark)
{
    QVariantList list;
    for (const KSyntaxHighlighting::Theme &theme : definitions().themes()) {
        if ((QColor::fromRgb(theme.editorColor(KSyntaxHighlighting::Theme::BackgroundColor)).lightness() < 128) == dark) {
            list.append(QVariantMap{{u"value"_s, theme.name()}, {u"text"_s, theme.translatedName()}});
        }
    }
    return list;
}

bool DiffHighlighter::prepare(const QString &diff, const QString &path, const QString &theme, bool dark, int side)
{
    if (diff == m_diff && path == m_path && theme == m_theme && dark == m_dark && side == m_side) {
        return false;
    }
    m_diff = diff;
    m_path = path;
    m_theme = theme;
    m_dark = dark;
    m_side = side;
    m_lines.clear();
    // The diff of a merge has several signs in each line, and is not colored.
    if (!diff.startsWith("@@ "_L1) || diff.size() > MaxCharacters || theme == "none"_L1) {
        return true;
    }
    const auto &repository = definitions();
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
            const bool isOld = kind == Kind::Removed || (kind == Kind::Context && side == 0);
            if (kind == Kind::Context) {
                reader.read(code, isOld ? newState : oldState);
            }
            for (const auto &[start, length, format] : reader.read(code, isOld ? oldState : newState)) {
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
                    parts.append({start + (side < 0 ? 1 : 0), length, text}); // after the sign
                }
            }
        }
        m_lines.append(parts);
    }
    if (side >= 0) {
        QList<QList<Part>> rows;
        for (const int line : diff::sideOf(diff, side == 0 ? diff::Side::Old : diff::Side::New).lines) {
            rows.append(line < 0 ? QList<Part>() : m_lines[line]);
        }
        m_lines = rows;
    }
    return true;
}

void DiffHighlighter::evenLines()
{
    if (!document()) {
        return;
    }
    // New lines take over the format of the one where they are added.
    QTextBlockFormat format;
    format.setLineHeight(std::ceil(QFontMetricsF(document()->defaultFont()).lineSpacing()), QTextBlockFormat::FixedHeight);
    QTextCursor(document()).mergeBlockFormat(format);
}

void DiffHighlighter::highlightBlock(const QString &)
{
    for (const Part &part : m_lines.value(currentBlock().blockNumber())) {
        setFormat(part.start, part.length, part.format);
    }
}

} // namespace civi
