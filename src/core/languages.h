// The programming languages of a repository
#pragma once

#include <QStringList>

namespace civi {

/// Those that a DOAP file in the folder names, or else the one that most of the files are written
/// in. Empty if there is no code. Runs git, so call this in a background thread.
QStringList languagesOf(const QString &folder);

/// The language that most of these files are written in, without markup, data and the like
QString mostUsedLanguage(const QStringList &files);

} // namespace civi
