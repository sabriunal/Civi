// What is different in a Flatpak that only sees the folders that the user has chosen
#pragma once

#include <QString>

#include <optional>

namespace civi::sandbox {

/// Whether folders have to be chosen before they can be used. Not so outside of a Flatpak, or if
/// the user has given Civi all files.
bool isActive();

/// Where a chosen folder or a file in it really is. The document portal shows it at another place.
QString hostPath(const QString &path);

/// Makes the configuration that git uses as the global one, if there is none yet, and returns its
/// path. It includes that of the user, which can only be read. What Civi sets is only in this one.
QString gitConfig(const QString &folder, const QString &home, const QString &configHome);

/// Moves a file to the trash. If that is not possible, it is moved to a folder of Civi, which is
/// returned then. Returns nothing if the file is still there.
std::optional<QString> discard(const QString &file);
/// Moves a folder with all that is in it to the trash of the desktop. Never deletes anything, and
/// refuses the home folder and those above it. Returns nothing if the folder is still there, and
/// where it is now if the desktop does not show that place, see showsTrashOf().
std::optional<QString> trashFolder(const QString &folder);
/// Whether the trash for a folder is one that the desktop shows. The portal for the trash only takes
/// files, and in a sandbox, the real trash can be out of reach.
bool showsTrashOf(const QString &folder);
/// The second way of discard(); `folder` is made if needed.
bool keep(const QString &file, const QString &folder);

} // namespace civi::sandbox
