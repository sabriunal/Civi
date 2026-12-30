#include "spelling.h"

#include "core/i18n.h"

#include <Sonnet/Speller>

using namespace Qt::StringLiterals;

namespace civi::spelling {

QVariantList dictionaries()
{
    const auto choice = [](const QString &value, const QString &text) {
        return QVariantMap{{u"value"_s, value}, {u"text"_s, text}};
    };
    QVariantList list{choice({}, _("Detect from the text"))};
    const QMap<QString, QString> found = Sonnet::Speller().availableDictionaries();
    for (const auto &[name, code] : found.asKeyValueRange()) {
        list.append(choice(code, name));
    }
    return list;
}

} // namespace civi::spelling
