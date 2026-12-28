#pragma once

#include "filebrowser.h"
#include "historycontroller.h"
#include "remotecontroller.h"
#include "repositorycontroller.h"

#include <KAboutData>

#include <QSettings>
#include <QVariantList>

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
    void diffOptionsChanged();
    void viewChanged();
    void showActionTextChanged();

private:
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
