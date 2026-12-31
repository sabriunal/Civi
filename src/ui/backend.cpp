#include "backend.h"

#include "core/i18n.h"
#include "core/languages.h"
#include "core/sandbox.h"
#include "diffhighlighter.h"
#include "language.h"
#include "spelling.h"

#include <KFontChooserDialog>

#include <QApplication>
#include <QFontInfo>
#include <QFontDatabase>
#include <QDir>
#include <QKeySequence>
#include <QLocale>
#include <QRegularExpression>
#include <QtConcurrentRun>

using namespace Qt::StringLiterals;

namespace civi {

Backend::Backend()
    : m_recentRepositories(m_settings.value("recentRepositories"_L1).toStringList())
    , m_splitDiff(m_settings.value("splitDiff"_L1, false).toBool())
    , m_splitStagedDiff(m_settings.contains("splitStagedDiff"_L1) ? std::optional(m_settings.value("splitStagedDiff"_L1).toBool()) : std::nullopt)
    , m_showStagedChanges(m_settings.value("showStagedChanges"_L1, true).toBool())
    , m_tabWidth(std::clamp(m_settings.value("tabWidth"_L1, 8).toInt(), 1, 16))
    , m_startView(StartView(std::clamp(m_settings.value("startView"_L1, 0).toInt(), 0, 3)))
    , m_lastView(StartView(std::clamp(m_settings.value("lastView"_L1, 1).toInt(), 1, 3)))
    , m_showActionText(m_settings.value("showActionText"_L1, true).toBool())
{
    // Whether whitespace is ignored is not kept: hunks cannot be staged then, which would be a
    // surprise the next time.
    setDiffOptions({.context = std::max(-1, m_settings.value("contextLines"_L1, 3).toInt())});
    connect(&m_colorThemes, &civit::Themes::changed, this, [this] {
        m_colorThemes.save(m_settings);
    });
    m_colorThemes.load(m_settings);
    connect(&m_repository, &RepositoryController::repositoryChanged, this, [this] {
        m_history.setRepository(m_repository.repository());
        m_browser.setRepository(m_repository.repository());
    });
    connect(&m_repository, &RepositoryController::refreshed, &m_history, &HistoryController::refresh);
    connect(&m_repository, &RepositoryController::refreshed, &m_browser, &FileBrowser::refresh);
    connect(&m_repository, &RepositoryController::diffChanged, this, [this] {
        m_submodule.show(m_repository.folder(), m_repository.shownSubmodule());
    });
    connect(&m_repository, &RepositoryController::refreshed, &m_submodule, &SubmoduleController::refresh);
    connect(&m_history, &HistoryController::optionsChanged, this, [this] {
        m_submodule.history()->useOptionsOf(m_history);
    });
    const auto remember = [this](const QString &folder) {
        addRepositories({folder});
    };
    connect(&m_repository, &RepositoryController::opened, this, remember);
    connect(&m_repository, &RepositoryController::added, this, remember);
}

void Backend::readRecentRepositories()
{
    m_settings.sync();
    const QStringList folders = m_settings.value("recentRepositories"_L1).toStringList();
    if (folders != m_recentRepositories) {
        m_recentRepositories = folders;
        Q_EMIT recentRepositoriesChanged();
    }
}

void Backend::addRepositories(const QStringList &added)
{
    readRecentRepositories();
    constexpr qsizetype MaxRepositories = 200;
    QStringList folders = added;
    // One may be there with its real path, from a time when Civi was not in this sandbox.
    QStringList paths;
    for (const QString &folder : added) {
        paths.append(sandbox::hostPath(folder));
    }
    for (const QString &known : std::as_const(m_recentRepositories)) {
        if (!paths.contains(sandbox::hostPath(known))) {
            folders.append(known);
        }
    }
    setRecentRepositories(folders.first(std::min(folders.size(), MaxRepositories)));
}

void Backend::setRecentRepositories(const QStringList &folders)
{
    if (folders != m_recentRepositories) {
        m_recentRepositories = folders;
        m_settings.setValue("recentRepositories"_L1, folders);
        m_settings.sync();
        Q_EMIT recentRepositoriesChanged();
    }
}

void Backend::loadLanguages()
{
    QtConcurrent::run([folders = m_recentRepositories] {
        QVariantMap languages;
        for (const QString &folder : folders) {
            if (QDir(folder).exists()) {
                languages.insert(folder, languagesOf(folder));
            }
        }
        return languages;
    }).then(this, [this](const QVariantMap &languages) {
        if (languages != m_languages) {
            m_languages = languages;
            Q_EMIT repositoryLanguagesChanged();
        }
    });
}

void Backend::forgetRepository(const QString &folder)
{
    readRecentRepositories();
    QStringList folders = recentRepositories();
    folders.removeAll(folder);
    setRecentRepositories(folders);
}

void Backend::trashRepository(const QString &folder)
{
    if (!m_recentRepositories.contains(folder)) {
        return;
    }
    QtConcurrent::run([folder] {
        return sandbox::trashFolder(folder);
    }).then(this, [this, folder](const std::optional<QString> &place) {
        if (place) {
            forgetRepository(folder);
        }
        const QString text = !place ? _("“{folder}” could not be moved to the trash. Nothing was deleted.")
            : place->isEmpty()      ? _("“{folder}” is in the trash now")
                                    : _("“{folder}” is now at “{place}”");
        Q_EMIT m_repository.noticed(QString(text).replace("{folder}"_L1, QFileInfo(folder).fileName()).replace("{place}"_L1, place.value_or(QString())));
    });
}

bool Backend::showsTrashOf(const QString &folder) const
{
    return sandbox::showsTrashOf(folder);
}

bool Backend::isSandboxed() const
{
    return sandbox::isActive();
}

QString Backend::shownPath(const QString &path) const
{
    return sandbox::hostPath(path);
}

bool Backend::canReach(const QString &folder) const
{
    return QDir(folder).exists();
}

QString Backend::shortcutText(const QVariant &keys) const
{
    const bool isStandard = keys.typeId() != QMetaType::QString;
    return (isStandard ? QKeySequence(QKeySequence::StandardKey(keys.toInt())) : QKeySequence(keys.toString())).toString(QKeySequence::NativeText);
}

void Backend::shareSettings(Backend &other)
{
    // Nothing is set that is the same already, so this also works in both directions.
    connect(this, &Backend::recentRepositoriesChanged, &other, [this, &other] {
        other.setRecentRepositories(m_recentRepositories);
    });
    connect(&m_colorThemes, &civit::Themes::changed, &other, [this, &other] {
        other.m_colorThemes.setChoice(m_colorThemes.choice());
    });
    connect(this, &Backend::showActionTextChanged, &other, [this, &other] {
        other.setShowActionText(m_showActionText);
    });
    connect(this, &Backend::messageOptionsChanged, &other, [this, &other] {
        other.setShowSubjectGuide(m_showSubjectGuide);
        other.setSubjectColumn(m_subjectColumn);
        other.setShowBodyGuide(m_showBodyGuide);
        other.setBodyColumn(m_bodyColumn);
        other.setCheckSpelling(m_checkSpelling);
    });
    connect(this, &Backend::spellingLanguageChanged, &other, [this, &other] {
        other.setSpellingLanguage(m_spellingLanguage);
    });
    connect(this, &Backend::viewOptionsChanged, &other, [this, &other] {
        other.setHistorySideBySide(m_historySideBySide);
        other.setShowAvatars(m_showAvatars);
        other.setUsesSystemFont(m_usesSystemFont);
        other.set(other.m_codeFont, m_codeFont, "codeFont", &Backend::viewOptionsChanged);
        other.setHighlightCode(m_highlightCode);
        other.setLightCodeScheme(m_lightCodeScheme);
        other.setDarkCodeScheme(m_darkCodeScheme);
    });
    connect(this, &Backend::splitDiffChanged, &other, [this, &other] {
        other.setSplitDiff(m_splitDiff);
        other.setSplitStagedDiff(m_splitStagedDiff);
    });
    connect(&m_repository, &RepositoryController::watchedChanged, &other, [this, &other] {
        other.m_repository.setWatched(m_repository.isWatched());
    });
    connect(this, &Backend::dateFormatChanged, &other, [this, &other] {
        other.setDateFormat(m_dateFormat);
    });
    connect(&m_repository, &RepositoryController::commitOptionsChanged, &other, [this, &other] {
        other.m_repository.setSignOff(m_repository.signOff());
        other.m_repository.setSign(m_repository.sign());
    });
    connect(&m_repository, &RepositoryController::pastLimitsChanged, &other, [this, &other] {
        other.m_repository.setMaxPastMessages(m_repository.maxPastMessages());
        other.m_repository.setMaxPastDays(m_repository.maxPastDays());
    });
    connect(&m_history, &HistoryController::optionsChanged, &other, [this, &other] {
        other.m_history.useOptionsOf(m_history);
    });
    connect(this, &Backend::viewChanged, &other, [this, &other] {
        other.setStartView(startView());
    });
    connect(this, &Backend::diffOptionsChanged, &other, [this, &other] {
        other.setTabWidth(m_tabWidth);
        if (other.contextLines() != contextLines()) {
            other.setContextLines(contextLines());
        }
    });
}

QVariantList Backend::languages() const
{
    return language::choices();
}

void Backend::setLanguage(const QString &code)
{
    if (code != m_language) {
        m_language = code;
        m_settings.setValue("language"_L1, code);
        Q_EMIT languageChanged();
    }
}

bool Backend::languageNeedsRestart() const
{
    return m_language != language::current();
}

void Backend::restart()
{
    m_settings.sync();
    language::restart(m_repository.folder());
}

void Backend::setSplitStagedDiff(std::optional<bool> split)
{
    if (split != m_splitStagedDiff) {
        m_splitStagedDiff = split;
        if (split) {
            m_settings.setValue("splitStagedDiff"_L1, *split);
        } else {
            m_settings.remove("splitStagedDiff"_L1);
        }
        Q_EMIT splitDiffChanged();
    }
}

void Backend::setSplitDiff(bool split)
{
    if (split != m_splitDiff) {
        m_splitDiff = split;
        m_settings.setValue("splitDiff"_L1, split);
        Q_EMIT splitDiffChanged();
    }
}

void Backend::setDiffOptions(const DiffOptions &options)
{
    if (options != m_diffOptions) {
        m_diffOptions = options;
        m_repository.setDiffOptions(options);
        m_history.setDiffOptions(options);
        m_submodule.setDiffOptions(options);
        Q_EMIT diffOptionsChanged();
    }
}

void Backend::setIgnoreWhitespace(bool ignore)
{
    setDiffOptions({m_diffOptions.context, ignore});
}

void Backend::setContextLines(int lines)
{
    m_settings.setValue("contextLines"_L1, lines);
    setDiffOptions({lines, m_diffOptions.ignoresWhitespace});
}

void Backend::setTabWidth(int columns)
{
    if (columns != m_tabWidth) {
        m_tabWidth = columns;
        m_settings.setValue("tabWidth"_L1, columns);
        Q_EMIT diffOptionsChanged();
    }
}

void Backend::setStartView(int view)
{
    if (view != startView()) {
        m_startView = StartView(std::clamp(view, 0, 3));
        m_settings.setValue("startView"_L1, startView());
        Q_EMIT viewChanged();
    }
}

void Backend::setLastView(int view)
{
    if (view != lastView()) {
        m_lastView = StartView(std::clamp(view, 1, 3));
        m_settings.setValue("lastView"_L1, lastView());
        Q_EMIT viewChanged();
    }
}

void Backend::setSpellingLanguage(const QString &code)
{
    if (code != m_spellingLanguage) {
        set(m_spellingLanguage, code, "spellingLanguage", &Backend::spellingLanguageChanged);
    }
}

QVariantList Backend::dictionaries() const
{
    return spelling::dictionaries();
}

QFont Backend::codeFont() const
{
    QFont font;
    if (m_codeFont.isEmpty() || !font.fromString(m_codeFont)) {
        return QFontDatabase::systemFont(QFontDatabase::FixedFont);
    }
    return font;
}

void Backend::setCodeFont(const QFont &font)
{
    QFont readable = font;
    readable.setPointSizeF(std::clamp(font.pointSizeF(), 6.0, 48.0));
    set(m_codeFont, readable.toString(), "codeFont", &Backend::viewOptionsChanged);
}

void Backend::resetSettings()
{
    const auto forget = [this] {
        for (const char *key : {"language", "splitDiff", "splitStagedDiff", "tabWidth", "contextLines", "startView", "showActionText",
                                "showSubjectGuide", "subjectColumn", "showBodyGuide", "bodyColumn", "checkSpelling", "spellingLanguage",
                                "historySideBySide", "showAvatars", "useSystemFont", "codeFont", "highlightCode", "lightCodeScheme", "darkCodeScheme", "dateFormat",
                                "signOff", "sign", "maxPastMessages", "maxPastDays", "watchRepository",
                                "historySelection", "sortByActivity", "showUpstream", "topologicalOrder", "collapseLines", "collapseAfter", "keepMainline",
                                "historyColumns", "historyHeader"}) {
            m_settings.remove(QLatin1StringView(key));
        }
        for (const QString &key : civit::Themes::settingsKeys()) {
            m_settings.remove(key);
        }
    };
    forget();
    // Another one, which finds no settings, knows how they are at first.
    const Backend first;
    setLanguage(first.m_language);
    m_colorThemes.setChoice({});
    setSplitDiff(first.m_splitDiff);
    setSplitStagedDiff({});
    setTabWidth(first.m_tabWidth);
    if (contextLines() != first.contextLines()) {
        setContextLines(first.contextLines());
    }
    setStartView(first.startView());
    setShowActionText(first.m_showActionText);
    setShowSubjectGuide(first.m_showSubjectGuide);
    setSubjectColumn(first.m_subjectColumn);
    setShowBodyGuide(first.m_showBodyGuide);
    setBodyColumn(first.m_bodyColumn);
    setCheckSpelling(first.m_checkSpelling);
    setSpellingLanguage(first.m_spellingLanguage);
    setHistorySideBySide(first.m_historySideBySide);
    setShowAvatars(first.m_showAvatars);
    setUsesSystemFont(first.m_usesSystemFont);
    set(m_codeFont, first.m_codeFont, "codeFont", &Backend::viewOptionsChanged);
    setHighlightCode(first.m_highlightCode);
    setLightCodeScheme(first.m_lightCodeScheme);
    setDarkCodeScheme(first.m_darkCodeScheme);
    setDateFormat(first.m_dateFormat);
    m_repository.setSignOff(first.m_repository.signOff());
    m_repository.setSign(first.m_repository.sign());
    m_repository.setMaxPastMessages(first.m_repository.maxPastMessages());
    m_repository.setMaxPastDays(first.m_repository.maxPastDays());
    m_repository.setWatched(first.m_repository.isWatched());
    m_history.useOptionsOf(first.m_history);
    // What was not chosen may be different in a later version.
    forget();
    Q_EMIT settingsReset();
}

void Backend::chooseCodeFont(QWindow *window)
{
    auto *dialog = new KFontChooserDialog(KFontChooser::FixedFontsOnly);
    dialog->setObjectName("fontDialog"_L1);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(_("Choose a Font"));
    dialog->setFont(codeFont(), true);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        setCodeFont(dialog->font());
    });
    connect(this, &QObject::destroyed, dialog, &QObject::deleteLater);
    dialog->winId(); // makes windowHandle()
    dialog->windowHandle()->setTransientParent(window);
    dialog->open();
}

QString Backend::fontName(const QFont &font)
{
    const QString style = QFontInfo(font).styleName();
    const bool isUsual = style.isEmpty() || (font.weight() == QFont::Normal && !font.italic());
    return font.family() + (isUsual ? QString() : u' ' + style) + u' ' + QString::number(font.pointSizeF());
}

QVariantList Backend::codeSchemes(bool dark) const
{
    QVariantList list{QVariantMap{{u"value"_s, QString()}, {u"text"_s, _("As the color theme")}}};
    return list + DiffHighlighter::schemes(dark);
}

QString Backend::formatTime(const QDateTime &time, const QString &format) const
{
    const QLocale locale;
    return format.isEmpty() ? locale.toString(time, QLocale::ShortFormat) : locale.toString(time, format);
}

QString Backend::formatDay(const QDateTime &time, const QString &format) const
{
    // What comes before the hours
    static const QRegularExpression day(u"^(?:'[^']*'|[^'hH])*"_s);
    QString shown = day.match(format).captured().trimmed();
    while (shown.endsWith(u',')) {
        shown.chop(1);
    }
    const QLocale locale;
    return shown.isEmpty() ? locale.toString(time.date(), QLocale::ShortFormat) : locale.toString(time.date(), shown);
}

void Backend::setShowStagedChanges(bool show)
{
    if (show != m_showStagedChanges) {
        m_showStagedChanges = show;
        m_settings.setValue("showStagedChanges"_L1, show);
        Q_EMIT showStagedChangesChanged();
    }
}

void Backend::setShowActionText(bool show)
{
    if (show != m_showActionText) {
        m_showActionText = show;
        m_settings.setValue("showActionText"_L1, show);
        Q_EMIT showActionTextChanged();
    }
}

QString Backend::i18n(const QString &text) const
{
    return _(text.toUtf8().constData());
}

} // namespace civi
