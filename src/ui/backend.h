#pragma once

#include "filebrowser.h"
#include "historycontroller.h"
#include "submodulecontroller.h"
#include "remotecontroller.h"
#include "repositorycontroller.h"

#include <civit/themes.h>

#include <KAboutData>

#include <optional>

#include <QDateTime>
#include <QFont>
#include <QWindow>
#include <QGuiApplication>
#include <QSettings>
#include <QVariantList>

#include <algorithm>

namespace civi {

/// Context object of the QML engine
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(civi::RepositoryController *repository READ repository CONSTANT)
    Q_PROPERTY(civi::RemoteController *remote READ remote CONSTANT)
    Q_PROPERTY(civi::HistoryController *history READ history CONSTANT)
    /// That of the selected file, if it is one
    Q_PROPERTY(civi::SubmoduleController *submodule READ submodule CONSTANT)
    Q_PROPERTY(civi::FileBrowser *browser READ browser CONSTANT)
    /// Folders, the one opened last first
    Q_PROPERTY(QStringList recentRepositories READ recentRepositories NOTIFY recentRepositoriesChanged)
    /// The programming languages of these, as lists by folder, once loadLanguages() has found them
    Q_PROPERTY(QVariantMap repositoryLanguages READ repositoryLanguages NOTIFY repositoryLanguagesChanged)
    /// Choices with `value` and `text`; an empty value is the language of the system
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Whether another language is only used after a restart
    Q_PROPERTY(bool languageNeedsRestart READ languageNeedsRestart NOTIFY languageChanged)
    /// Of the module Civit, which has the themes and what shows them
    Q_PROPERTY(civit::Themes *colorThemes READ colorThemes CONSTANT)
    /// Whether changes are shown with the old text beside the new one
    Q_PROPERTY(bool splitDiff READ splitDiff WRITE setSplitDiff NOTIFY splitDiffChanged)
    /// The same for the window with the message, which is as the others until something is chosen there
    Q_PROPERTY(bool splitStagedDiff READ splitStagedDiff WRITE setSplitStagedDiff NOTIFY splitDiffChanged)
    // The window for the commit message: lines at certain columns, for the end of the first
    // line and for the breaks of the others, and the spelling
    Q_PROPERTY(bool showSubjectGuide READ showSubjectGuide WRITE setShowSubjectGuide NOTIFY messageOptionsChanged)
    Q_PROPERTY(int subjectColumn READ subjectColumn WRITE setSubjectColumn NOTIFY messageOptionsChanged)
    Q_PROPERTY(bool showBodyGuide READ showBodyGuide WRITE setShowBodyGuide NOTIFY messageOptionsChanged)
    Q_PROPERTY(int bodyColumn READ bodyColumn WRITE setBodyColumn NOTIFY messageOptionsChanged)
    Q_PROPERTY(bool checkSpelling READ checkSpelling WRITE setCheckSpelling NOTIFY messageOptionsChanged)
    /// Empty to find it out from the text
    Q_PROPERTY(QString spellingLanguage READ spellingLanguage WRITE setSpellingLanguage NOTIFY spellingLanguageChanged)
    // What the user has chosen for the views
    /// Whether the commit is beside the list of the history, if there is room, and not below it
    Q_PROPERTY(bool historySideBySide READ historySideBySide WRITE setHistorySideBySide NOTIFY viewOptionsChanged)
    /// Whether pictures of authors are taken from Gravatar
    Q_PROPERTY(bool showAvatars READ showAvatars WRITE setShowAvatars NOTIFY viewOptionsChanged)
    /// Whether the code has the monospace font of the system, and not codeFont
    Q_PROPERTY(bool usesSystemFont READ usesSystemFont WRITE setUsesSystemFont NOTIFY viewOptionsChanged)
    Q_PROPERTY(QFont codeFont READ codeFont NOTIFY viewOptionsChanged)
    Q_PROPERTY(bool highlightCode READ highlightCode WRITE setHighlightCode NOTIFY viewOptionsChanged)
    /// Themes of KSyntaxHighlighting for light and dark interfaces; empty for that of the interface
    Q_PROPERTY(QString lightCodeScheme READ lightCodeScheme WRITE setLightCodeScheme NOTIFY viewOptionsChanged)
    Q_PROPERTY(QString darkCodeScheme READ darkCodeScheme WRITE setDarkCodeScheme NOTIFY viewOptionsChanged)
    /// For formatTime(); empty for that of the system
    Q_PROPERTY(QString dateFormat READ dateFormat WRITE setDateFormat NOTIFY dateFormatChanged)
    /// Whether the window for the commit message has the staged changes beside it
    Q_PROPERTY(bool showStagedChanges READ showStagedChanges WRITE setShowStagedChanges NOTIFY showStagedChangesChanged)
    /// What is shown when a repository opens; a StartView
    Q_PROPERTY(int startView READ startView WRITE setStartView NOTIFY viewChanged)
    /// The one that the user has chosen last; also a StartView, but not Last
    Q_PROPERTY(int lastView READ lastView WRITE setLastView NOTIFY viewChanged)
    /// Whether the buttons of the toolbars have text beside their icons
    Q_PROPERTY(bool showActionText READ showActionText WRITE setShowActionText NOTIFY showActionTextChanged)
    // How changes are shown; see DiffOptions
    Q_PROPERTY(bool ignoreWhitespace READ ignoreWhitespace WRITE setIgnoreWhitespace NOTIFY diffOptionsChanged)
    Q_PROPERTY(int contextLines READ contextLines WRITE setContextLines NOTIFY diffOptionsChanged)
    Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY diffOptionsChanged)
    /// Whether only chosen folders can be used
    Q_PROPERTY(bool isSandboxed READ isSandboxed CONSTANT)
    Q_PROPERTY(KAboutData aboutData READ aboutData CONSTANT)

public:
    enum class StartView { Last, Changes, History, Files };

    Backend();

    RepositoryController *repository() { return &m_repository; }
    RemoteController *remote() { return &m_remote; }
    HistoryController *history() { return &m_history; }
    SubmoduleController *submodule() { return &m_submodule; }
    FileBrowser *browser() { return &m_browser; }
    QStringList recentRepositories() const { return m_recentRepositories; }
    QVariantMap repositoryLanguages() const { return m_languages; }
    Q_INVOKABLE void loadLanguages();
    QVariantList languages() const;
    QString language() const { return m_language; }
    void setLanguage(const QString &code);
    bool languageNeedsRestart() const;
    civit::Themes *colorThemes() { return &m_colorThemes; }
    bool splitDiff() const { return m_splitDiff; }
    bool showStagedChanges() const { return m_showStagedChanges; }
    void setShowStagedChanges(bool show);
    void setSplitDiff(bool split);
    bool splitStagedDiff() const { return m_splitStagedDiff.value_or(m_splitDiff); }
    void setSplitStagedDiff(std::optional<bool> split);
    int startView() const { return int(m_startView); }
    void setStartView(int view);
    int lastView() const { return int(m_lastView); }
    void setLastView(int view);
    bool showSubjectGuide() const { return m_showSubjectGuide; }
    void setShowSubjectGuide(bool show) { set(m_showSubjectGuide, show, "showSubjectGuide", &Backend::messageOptionsChanged); }
    int subjectColumn() const { return m_subjectColumn; }
    void setSubjectColumn(int column) { set(m_subjectColumn, column, "subjectColumn", &Backend::messageOptionsChanged); }
    bool showBodyGuide() const { return m_showBodyGuide; }
    void setShowBodyGuide(bool show) { set(m_showBodyGuide, show, "showBodyGuide", &Backend::messageOptionsChanged); }
    int bodyColumn() const { return m_bodyColumn; }
    void setBodyColumn(int column) { set(m_bodyColumn, column, "bodyColumn", &Backend::messageOptionsChanged); }
    bool checkSpelling() const { return m_checkSpelling; }
    void setCheckSpelling(bool check) { set(m_checkSpelling, check, "checkSpelling", &Backend::messageOptionsChanged); }
    QString spellingLanguage() const { return m_spellingLanguage; }
    void setSpellingLanguage(const QString &code);
    bool historySideBySide() const { return m_historySideBySide; }
    void setHistorySideBySide(bool beside) { set(m_historySideBySide, beside, "historySideBySide", &Backend::viewOptionsChanged); }
    bool showAvatars() const { return m_showAvatars; }
    void setShowAvatars(bool show) { set(m_showAvatars, show, "showAvatars", &Backend::viewOptionsChanged); }
    bool usesSystemFont() const { return m_usesSystemFont; }
    void setUsesSystemFont(bool uses) { set(m_usesSystemFont, uses, "useSystemFont", &Backend::viewOptionsChanged); }
    QFont codeFont() const;
    void setCodeFont(const QFont &font);
    /// All settings as they were at first. The details of the author, which belong to git, stay, and so
    /// do the list of repositories, drafts and earlier messages.
    Q_INVOKABLE void resetSettings();
    /// Opens the font dialog of KDE above `window`.
    Q_INVOKABLE void chooseCodeFont(QWindow *window);
    /// Such as "Hack Bold 11"
    Q_INVOKABLE static QString fontName(const QFont &font);
    bool highlightCode() const { return m_highlightCode; }
    void setHighlightCode(bool highlight) { set(m_highlightCode, highlight, "highlightCode", &Backend::viewOptionsChanged); }
    QString lightCodeScheme() const { return m_lightCodeScheme; }
    void setLightCodeScheme(const QString &name) { set(m_lightCodeScheme, name, "lightCodeScheme", &Backend::viewOptionsChanged); }
    QString darkCodeScheme() const { return m_darkCodeScheme; }
    void setDarkCodeScheme(const QString &name) { set(m_darkCodeScheme, name, "darkCodeScheme", &Backend::viewOptionsChanged); }
    QString dateFormat() const { return m_dateFormat; }
    void setDateFormat(const QString &format) { set(m_dateFormat, format, "dateFormat", &Backend::dateFormatChanged); }
    bool showActionText() const { return m_showActionText; }
    void setShowActionText(bool show);
    bool ignoreWhitespace() const { return m_diffOptions.ignoresWhitespace; }
    void setIgnoreWhitespace(bool ignore);
    int contextLines() const { return m_diffOptions.context; }
    void setContextLines(int lines);
    int tabWidth() const { return m_tabWidth; }
    void setTabWidth(int columns);
    bool isSandboxed() const;
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;
    Q_INVOKABLE void restart();
    /// What can be chosen as spellingLanguage, with `value` and `text`
    Q_INVOKABLE QVariantList dictionaries() const;
    /// What can be chosen for the schemes, with `value` and `text`
    Q_INVOKABLE QVariantList codeSchemes(bool dark) const;
    /// A time as the user wants to read it. QML gives dateFormat, to notice when it changes.
    Q_INVOKABLE QString formatTime(const QDateTime &time, const QString &format) const;
    /// Only the day, where there is no room for more
    Q_INVOKABLE QString formatDay(const QDateTime &time, const QString &format) const;
    /// Reads the list again. Another Civi may have changed it, such as one that a file manager has started:
    /// in the sandbox, that is a process of its own.
    Q_INVOKABLE void readRecentRepositories();
    /// Puts them at the top of the list, without opening one.
    Q_INVOKABLE void addRepositories(const QStringList &folders);
    Q_INVOKABLE void forgetRepository(const QString &folder);
    /// Moves a repository of the list to the trash, with all its files. Ask before.
    Q_INVOKABLE void trashRepository(const QString &folder);
    Q_INVOKABLE bool showsTrashOf(const QString &folder) const;
    /// The keys as the user reads them; takes a text or a StandardKey.
    Q_INVOKABLE QString shortcutText(const QVariant &keys) const;
    /// Those that are held now, which the signal "clicked" of a button does not tell
    Q_INVOKABLE static int keyboardModifiers() { return QGuiApplication::keyboardModifiers().toInt(); }
    /// The path as the user knows it
    Q_INVOKABLE QString shownPath(const QString &path) const;
    /// Whether the folder is there, and may be used
    Q_INVOKABLE bool canReach(const QString &folder) const;
    Q_INVOKABLE void newWindow() { Q_EMIT windowRequested(); }

    /// Lets the window of `other` use what is set in the one of this.
    void shareSettings(Backend &other);

Q_SIGNALS:
    void windowRequested();
    void recentRepositoriesChanged();
    void repositoryLanguagesChanged();
    void languageChanged();
    void splitDiffChanged();
    void showStagedChangesChanged();
    void messageOptionsChanged();
    void spellingLanguageChanged();
    void dateFormatChanged();
    void viewOptionsChanged();
    void settingsReset();
    void diffOptionsChanged();
    void viewChanged();
    void showActionTextChanged();

private:
    template<typename T>
    void set(T &member, const T &value, const char *key, void (Backend::*changed)())
    {
        if (value != member) {
            member = value;
            m_settings.setValue(key, value);
            Q_EMIT(this->*changed)();
        }
    }
    void setDiffOptions(const DiffOptions &options);
    void setRecentRepositories(const QStringList &folders);

    QSettings m_settings;
    QStringList m_recentRepositories;
    QVariantMap m_languages;
    QString m_language = m_settings.value("language").toString();
    civit::Themes m_colorThemes;
    bool m_splitDiff;
    std::optional<bool> m_splitStagedDiff;
    bool m_showStagedChanges;
    bool m_showSubjectGuide = m_settings.value("showSubjectGuide", false).toBool();
    int m_subjectColumn = std::clamp(m_settings.value("subjectColumn", 50).toInt(), 1, 999);
    bool m_showBodyGuide = m_settings.value("showBodyGuide", false).toBool();
    int m_bodyColumn = std::clamp(m_settings.value("bodyColumn", 72).toInt(), 1, 999);
    bool m_checkSpelling = m_settings.value("checkSpelling", true).toBool();
    QString m_spellingLanguage = m_settings.value("spellingLanguage").toString();
    bool m_historySideBySide = m_settings.value("historySideBySide", false).toBool();
    bool m_showAvatars = m_settings.value("showAvatars", false).toBool();
    bool m_usesSystemFont = m_settings.value("useSystemFont", true).toBool();
    QString m_codeFont = m_settings.value("codeFont").toString(); // see QFont::toString(); empty until one is chosen
    bool m_highlightCode = m_settings.value("highlightCode", true).toBool();
    QString m_lightCodeScheme = m_settings.value("lightCodeScheme").toString();
    QString m_darkCodeScheme = m_settings.value("darkCodeScheme").toString();
    QString m_dateFormat = m_settings.value("dateFormat").toString();
    DiffOptions m_diffOptions;
    int m_tabWidth;
    StartView m_startView;
    StartView m_lastView;
    bool m_showActionText;
    RepositoryController m_repository;
    RemoteController m_remote{m_repository};
    HistoryController m_history;
    SubmoduleController m_submodule;
    FileBrowser m_browser;
};

} // namespace civi
