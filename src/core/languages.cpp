#include "languages.h"

#include "git.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace civi {
namespace {

constexpr qint64 MaxDoapSize = 1'000'000;

QStringList languagesOfDoap(const QString &folder)
{
    QStringList languages;
    const QFileInfoList files = QDir(folder).entryInfoList({u"*.doap"_s}, QDir::Files);
    for (const QFileInfo &info : files) {
        QFile file(info.filePath());
        if (info.size() > MaxDoapSize || !file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QXmlStreamReader xml(&file);
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == "programming-language"_L1) {
                const QString language = xml.readElementText(QXmlStreamReader::SkipChildElements).simplified();
                if (!language.isEmpty() && !languages.contains(language)) {
                    languages.append(language);
                }
            }
        }
    }
    return languages;
}

} // namespace

QString mostUsedLanguage(const QStringList &files)
{
    static const QHash<QString, QString> languages = [] {
        const std::pair<QString, QString> known[] = {
            {u"Ada"_s, u"adb ads"_s},
            {u"C"_s, u"c"_s},
            {u"C#"_s, u"cs"_s},
            {u"C++"_s, u"cpp cc cxx c++ hpp hh hxx"_s},
            {u"Clojure"_s, u"clj cljs"_s},
            {u"D"_s, u"d"_s},
            {u"Dart"_s, u"dart"_s},
            {u"Elixir"_s, u"ex exs"_s},
            {u"Erlang"_s, u"erl"_s},
            {u"Fortran"_s, u"f f90 f95"_s},
            {u"Go"_s, u"go"_s},
            {u"Haskell"_s, u"hs"_s},
            {u"Java"_s, u"java"_s},
            {u"JavaScript"_s, u"js mjs cjs jsx"_s},
            {u"Julia"_s, u"jl"_s},
            {u"Kotlin"_s, u"kt kts"_s},
            {u"Lua"_s, u"lua"_s},
            {u"Nim"_s, u"nim"_s},
            {u"Objective-C"_s, u"m mm"_s},
            {u"OCaml"_s, u"ml mli"_s},
            {u"Pascal"_s, u"pas pp"_s},
            {u"Perl"_s, u"pl pm"_s},
            {u"PHP"_s, u"php"_s},
            {u"Python"_s, u"py pyw"_s},
            {u"QML"_s, u"qml"_s},
            {u"R"_s, u"r"_s},
            {u"Ruby"_s, u"rb"_s},
            {u"Rust"_s, u"rs"_s},
            {u"Scala"_s, u"scala"_s},
            {u"Shell"_s, u"sh bash zsh fish"_s},
            {u"Swift"_s, u"swift"_s},
            {u"TypeScript"_s, u"ts tsx mts"_s},
            {u"Vala"_s, u"vala"_s},
            {u"Zig"_s, u"zig"_s},
        };
        QHash<QString, QString> map;
        for (const auto &[language, endings] : known) {
            const QStringList list = endings.split(u' ');
            for (const QString &ending : list) {
                map.insert(ending, language);
            }
        }
        return map;
    }();
    QHash<QString, int> counts;
    int headers = 0;
    for (const QString &file : files) {
        const qsizetype dot = file.lastIndexOf(u'.');
        if (dot <= file.lastIndexOf(u'/') + 1) {
            continue; // no ending, or a hidden file
        }
        const QString ending = file.sliced(dot + 1).toLower();
        if (ending == "h"_L1) {
            ++headers;
        } else if (const QString language = languages.value(ending); !language.isEmpty()) {
            ++counts[language];
        }
    }
    if (headers > 0) {
        // These may be of any of the three.
        const QString objective = u"Objective-C"_s;
        const QString plus = u"C++"_s;
        const QString c = u"C"_s;
        const int most = std::max({counts.value(objective), counts.value(plus), counts.value(c)});
        counts[most == 0 || most == counts.value(c) ? c : most == counts.value(plus) ? plus : objective] += headers;
    }
    QString best;
    for (const auto &[language, count] : counts.asKeyValueRange()) {
        // The same one each time, also if two have as many
        if (best.isEmpty() || count > counts[best] || (count == counts[best] && language < best)) {
            best = language;
        }
    }
    return best;
}

QStringList languagesOf(const QString &folder)
{
    if (const QStringList named = languagesOfDoap(folder); !named.isEmpty()) {
        return named;
    }
    const auto files = git::run(folder, {u"ls-files"_s, u"-z"_s});
    const QString language = files ? mostUsedLanguage(QString::fromUtf8(*files).split(QChar(0), Qt::SkipEmptyParts)) : QString();
    return language.isEmpty() ? QStringList() : QStringList{language};
}

} // namespace civi
