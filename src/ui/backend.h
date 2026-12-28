#pragma once

#include "filebrowser.h"
#include "historycontroller.h"
#include "remotecontroller.h"
#include "repositorycontroller.h"

#include <KAboutData>

#include <QDateTime>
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
    Q_PROPERTY(civi::FileBrowser *browser READ browser CONSTANT)
    /// Folders, the one opened last first
    Q_PROPERTY(QStringList recentRepositories READ recentRepositories NOTIFY recentRepositoriesChanged)
    /// Choices with `value` and `text`; an empty value is the language of the system
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Whether another language is only used after a restart
    Q_PROPERTY(bool languageNeedsRestart READ languageNeedsRestart NOTIFY languageChanged)
    /// Groups of choices, empty if Breeze is not installed: first those for colorMode, whose
    /// previews are in modePreviews, then the dark and the light ones for colorTheme.
    Q_PROPERTY(QVariantList colorThemes READ colorThemes CONSTANT)
    /// "system", "light" or "dark". The last two bring back the theme of this kind chosen last.
    Q_PROPERTY(QString colorMode READ colorMode WRITE setColorMode NOTIFY colorThemeChanged)
    /// What to draw for each mode: two previews for the one that follows the system
    Q_PROPERTY(QVariantMap modePreviews READ modePreviews NOTIFY colorThemeChanged)
    Q_PROPERTY(QString colorTheme READ colorTheme WRITE setColorTheme NOTIFY colorThemeChanged)
    /// Empty for the usual one, light or dark as the interface
    Q_PROPERTY(QString syntaxTheme READ syntaxTheme NOTIFY colorThemeChanged)
    /// Whether changes are shown with the old text beside the new one
    Q_PROPERTY(bool splitDiff READ splitDiff WRITE setSplitDiff NOTIFY splitDiffChanged)
    // The window for the commit message: lines at certain columns, for the end of the first
    // line and for the breaks of the others, and the spelling
    Q_PROPERTY(bool showSubjectGuide READ showSubjectGuide WRITE setShowSubjectGuide NOTIFY messageOptionsChanged)
    Q_PROPERTY(int subjectColumn READ subjectColumn WRITE setSubjectColumn NOTIFY messageOptionsChanged)
    Q_PROPERTY(bool showBodyGuide READ showBodyGuide WRITE setShowBodyGuide NOTIFY messageOptionsChanged)
    Q_PROPERTY(int bodyColumn READ bodyColumn WRITE setBodyColumn NOTIFY messageOptionsChanged)
    Q_PROPERTY(bool checkSpelling READ checkSpelling WRITE setCheckSpelling NOTIFY messageOptionsChanged)
    /// Empty to find it out from the text
    Q_PROPERTY(QString spellingLanguage READ spellingLanguage WRITE setSpellingLanguage NOTIFY spellingLanguageChanged)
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
    FileBrowser *browser() { return &m_browser; }
    QStringList recentRepositories() const { return m_recentRepositories; }
    QVariantList languages() const;
    QString language() const { return m_language; }
    void setLanguage(const QString &code);
    bool languageNeedsRestart() const;
    QVariantList colorThemes() const;
    QString colorMode() const;
    void setColorMode(const QString &mode);
    QVariantMap modePreviews() const;
    QString colorTheme() const { return m_theme; }
    void setColorTheme(const QString &id);
    QString syntaxTheme() const;
    bool splitDiff() const { return m_splitDiff; }
    bool showStagedChanges() const { return m_showStagedChanges; }
    void setShowStagedChanges(bool show);
    void setSplitDiff(bool split);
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
    /// A time as the user wants to read it. QML gives dateFormat, to notice when it changes.
    Q_INVOKABLE QString formatTime(const QDateTime &time, const QString &format) const;
    /// Only the day, where there is no room for more
    Q_INVOKABLE QString formatDay(const QDateTime &time, const QString &format) const;
    Q_INVOKABLE void forgetRepository(const QString &folder);
    /// The keys as the user reads them; takes a text or a StandardKey.
    Q_INVOKABLE QString shortcutText(const QVariant &keys) const;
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
    void languageChanged();
    void colorThemeChanged();
    void splitDiffChanged();
    void showStagedChangesChanged();
    void messageOptionsChanged();
    void spellingLanguageChanged();
    void dateFormatChanged();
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
    void rememberTheme();
    void setDiffOptions(const DiffOptions &options);
    void setRecentRepositories(const QStringList &folders);

    QSettings m_settings;
    QStringList m_recentRepositories;
    QString m_language = m_settings.value("language").toString();
    QString m_theme;
    // Chosen last, for colorMode
    QString m_lightTheme;
    QString m_darkTheme;
    bool m_splitDiff;
    bool m_showStagedChanges;
    bool m_showSubjectGuide = m_settings.value("showSubjectGuide", false).toBool();
    int m_subjectColumn = std::clamp(m_settings.value("subjectColumn", 50).toInt(), 1, 999);
    bool m_showBodyGuide = m_settings.value("showBodyGuide", false).toBool();
    int m_bodyColumn = std::clamp(m_settings.value("bodyColumn", 72).toInt(), 1, 999);
    bool m_checkSpelling = m_settings.value("checkSpelling", true).toBool();
    QString m_spellingLanguage = m_settings.value("spellingLanguage").toString();
    QString m_dateFormat = m_settings.value("dateFormat").toString();
    DiffOptions m_diffOptions;
    int m_tabWidth;
    StartView m_startView;
    StartView m_lastView;
    bool m_showActionText;
    RepositoryController m_repository;
    RemoteController m_remote{m_repository};
    HistoryController m_history;
    FileBrowser m_browser;
};

} // namespace civi
