#pragma once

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
    /// Folders, the one opened last first
    Q_PROPERTY(QStringList recentRepositories READ recentRepositories NOTIFY recentRepositoriesChanged)
    /// Groups of choices for colorTheme; empty if Breeze is not installed.
    /// Each choice has the previews to draw: two for the one that follows the system.
    Q_PROPERTY(QVariantList colorThemes READ colorThemes CONSTANT)
    Q_PROPERTY(QString colorTheme READ colorTheme WRITE setColorTheme NOTIFY colorThemeChanged)
    /// Empty for the usual one, light or dark as the interface
    Q_PROPERTY(QString syntaxTheme READ syntaxTheme NOTIFY colorThemeChanged)
    /// Whether changes are shown with the old text beside the new one
    Q_PROPERTY(bool splitDiff READ splitDiff WRITE setSplitDiff NOTIFY splitDiffChanged)
    Q_PROPERTY(KAboutData aboutData READ aboutData CONSTANT)

public:
    Backend();

    RepositoryController *repository() { return &m_repository; }
    RemoteController *remote() { return &m_remote; }
    HistoryController *history() { return &m_history; }
    QStringList recentRepositories() const;
    QVariantList colorThemes() const;
    QString colorTheme() const { return m_theme; }
    void setColorTheme(const QString &id);
    QString syntaxTheme() const;
    bool splitDiff() const { return m_splitDiff; }
    void setSplitDiff(bool split);
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;
    Q_INVOKABLE void forgetRepository(const QString &folder);

Q_SIGNALS:
    void recentRepositoriesChanged();
    void colorThemeChanged();
    void splitDiffChanged();

private:
    void setRecentRepositories(const QStringList &folders);

    QSettings m_settings;
    QString m_theme;
    bool m_splitDiff;
    RepositoryController m_repository;
    RemoteController m_remote{m_repository};
    HistoryController m_history;
};

} // namespace civi
