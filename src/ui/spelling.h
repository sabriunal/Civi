// The dictionaries for the commit message.
#pragma once

#include <QVariantList>

namespace civi::spelling {

/// What can be chosen, each with a `value` and a `text`: first an empty value, with which the
/// language is found out from the text, and then the dictionaries that are installed.
QVariantList dictionaries();

} // namespace civi::spelling
