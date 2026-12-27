#pragma once

#include "core/diff.h"
#include "core/status.h"

#include <QObject>

namespace civi {

/// The change of one file, as DiffView shows it
class DiffSource : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString diff READ diff NOTIFY diffChanged)
    Q_PROPERTY(QString diffError READ diffError NOTIFY diffChanged)
    /// The file that `diff` belongs to
    Q_PROPERTY(QString diffPath READ diffPath NOTIFY diffChanged)
    /// Tells changes of the same file apart, such as those of two commits
    Q_PROPERTY(QString diffOrigin READ diffOrigin NOTIFY diffChanged)
    Q_PROPERTY(bool diffIsStaged READ diffIsStaged NOTIFY diffChanged)
    /// Whether the diff has lines with numbers
    Q_PROPERTY(bool hasHunks READ hasHunks NOTIFY diffChanged)
    /// Whether a part of the diff can be discarded
    Q_PROPERTY(bool canDiscardLines READ canDiscardLines NOTIFY diffChanged)

public:
    QString diff() const { return diff::toDisplay(m_diff); }
    QString diffError() const { return m_diffError; }
    QString diffPath() const { return m_diffFile.path; }
    QString diffOrigin() const { return m_diffOrigin; }
    bool diffIsStaged() const { return m_diffFile.staged; }
    bool hasHunks() const { return m_diff.startsWith(QLatin1String("@@ ")); }
    virtual bool canDiscardLines() const { return false; }

    // Positions in the text of the diff
    /// Where the next (1) or previous (-1) hunk starts; -1 if there is none
    Q_INVOKABLE int hunkFrom(int position, int step) const;
    /// The code in a part of the diff, without signs, or the text as it is if the part
    /// has no code, such as the function in the header of a hunk.
    Q_INVOKABLE QString code(int start, int end) const;
    Q_INVOKABLE void copy(int start, int end, bool withSigns) const;
    Q_INVOKABLE void copyText(const QString &text) const;

Q_SIGNALS:
    void diffChanged();

protected:
    void setDiff(const FileChange &file, const QByteArray &diff, const QString &error, const QString &origin);

    FileChange m_diffFile;
    QByteArray m_rawDiff; // with the header, as git wrote it
    QString m_diff;

private:
    QString m_diffError;
    QString m_diffOrigin;
};

} // namespace civi
