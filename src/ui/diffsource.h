#pragma once

#include "core/diff.h"
#include "core/status.h"
#include "images.h"

#include <QObject>

#include <array>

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
    /// Whether a part of the diff can be staged or unstaged
    Q_PROPERTY(bool canChangeLines READ canChangeLines NOTIFY diffChanged)
    /// Whether a part of the diff can be discarded
    Q_PROPERTY(bool canDiscardLines READ canDiscardLines NOTIFY diffChanged)

    /// Whether there is a picture. A drawing may have lines, too.
    Q_PROPERTY(bool hasImages READ hasImages NOTIFY diffChanged)
    Q_PROPERTY(QImage oldImage READ oldImage NOTIFY diffChanged)
    Q_PROPERTY(QImage newImage READ newImage NOTIFY diffChanged)
    Q_PROPERTY(QSize oldImageSize READ oldImageSize NOTIFY diffChanged)
    Q_PROPERTY(QSize newImageSize READ newImageSize NOTIFY diffChanged)
    Q_PROPERTY(QString oldImageTitle READ oldImageTitle NOTIFY diffChanged)
    Q_PROPERTY(QString newImageTitle READ newImageTitle NOTIFY diffChanged)
    Q_PROPERTY(QString oldImageInfo READ oldImageInfo NOTIFY diffChanged)
    Q_PROPERTY(QString newImageInfo READ newImageInfo NOTIFY diffChanged)

public:
    QString diff() const { return diff::toDisplay(m_diff); }
    QString diffError() const { return m_diffError; }
    QString diffPath() const { return m_diffFile.path; }
    QString diffOrigin() const { return m_diffOrigin; }
    bool diffIsStaged() const { return m_diffFile.staged; }
    bool hasHunks() const { return m_diff.startsWith(QLatin1String("@@ ")); }
    virtual bool canChangeLines() const { return false; }
    virtual bool canDiscardLines() const { return false; }

    bool hasImages() const { return !m_images.isEmpty(); }
    QImage oldImage() const { return m_images.before; }
    QImage newImage() const { return m_images.after; }
    QSize oldImageSize() const { return m_images.before.size(); }
    QSize newImageSize() const { return m_images.after.size(); }
    QString oldImageTitle() const;
    QString newImageTitle() const;
    QString oldImageInfo() const { return m_images.beforeInfo; }
    QString newImageInfo() const { return m_images.afterInfo; }

    // Positions in the text of the diff
    /// The code in a part of the diff, without signs, or the text as it is if the part
    /// has no code, such as the function in the header of a hunk.
    Q_INVOKABLE QString code(int start, int end) const;
    Q_INVOKABLE void copy(int start, int end, bool withSigns) const;

    // For a view with the old text (side 0) and the new one (side 1) beside each other
    Q_INVOKABLE QString sideText(int side) const;
    /// A position in the diff for one in the text of a side, and the other way around. Where
    /// a side has no such line, it is the one before.
    Q_INVOKABLE int fromSide(int side, int position) const;
    Q_INVOKABLE int toSide(int side, int position) const;
    Q_INVOKABLE QString sideCode(int side, int start, int end) const;
    Q_INVOKABLE void copySide(int side, int start, int end, bool withSigns) const;

    // For choosing whole lines; `side` is -1 for the diff itself
    Q_INVOKABLE int lineStart(int side, int position) const;
    /// Before the line break
    Q_INVOKABLE int lineEnd(int side, int position) const;
    /// Whether the line was added or removed
    Q_INVOKABLE bool isChange(int side, int position) const;

    Q_INVOKABLE void copyText(const QString &text) const;

Q_SIGNALS:
    void diffChanged();

protected:
    void setDiff(const FileChange &file, const QByteArray &diff, const QString &error, const QString &origin, const Images &images = {});

    /// The lines of the diff that are meant by a selection. `side` is -1 for the diff itself.
    diff::Range linesOf(int start, int end, int side) const;

    FileChange m_diffFile;
    QByteArray m_rawDiff; // with the header, as git wrote it
    QString m_diff;

private:
    const diff::SideText &side(int side) const;
    QString partOfSide(int side, int start, int end, bool withSigns) const;

    mutable std::array<std::optional<diff::SideText>, 2> m_sides; // made when they are wanted
    QString m_diffError;
    Images m_images;
    QString m_diffOrigin;
};

} // namespace civi
