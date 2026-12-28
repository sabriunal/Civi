// The dictionaries for the commit message. The text area of the style checks with them.
#pragma once

#include <QVariantList>

namespace civi::spelling {

/// What can be chosen, each with a `value` and a `text`: first an empty value, with which the
/// language is found out from the text, and then the dictionaries that are installed.
QVariantList dictionaries();

/// Uses a dictionary for everything that starts to check from now on. The settings of the
/// desktop stay as they are.
void use(const QString &code);

} // namespace civi::spelling
