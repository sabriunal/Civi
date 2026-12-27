#include "diffsource.h"

#include <QClipboard>
#include <QGuiApplication>

using namespace Qt::StringLiterals;

namespace civi {

void DiffSource::setDiff(const FileChange &file, const QByteArray &diff, const QString &error, const QString &origin)
{
    // Setting the same text again would drop the selection.
    if (file != m_diffFile || diff != m_rawDiff || error != m_diffError || origin != m_diffOrigin) {
        m_diffFile = file;
        m_rawDiff = diff;
        m_diff = diff::withoutHeader(QString::fromUtf8(diff));
        m_diffError = error;
        m_diffOrigin = origin;
        Q_EMIT diffChanged();
    }
}

int DiffSource::hunkFrom(int position, int step) const
{
    int previous = -1;
    for (qsizetype start = 0; start >= 0 && start < m_diff.size();) {
        if (QStringView(m_diff).sliced(start).startsWith("@@"_L1)) {
            if (step > 0 && start > position) {
                return int(start);
            }
            if (step < 0 && start < position) {
                previous = int(start);
            }
        }
        const qsizetype newline = m_diff.indexOf(u'\n', start);
        start = newline < 0 ? -1 : newline + 1;
    }
    return previous;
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

void DiffSource::copyText(const QString &text) const
{
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
    }
}

} // namespace civi
