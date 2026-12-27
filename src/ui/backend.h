#pragma once

#include "repositorycontroller.h"

#include <KAboutData>

#include <QSettings>

namespace civi {

/// Context object of the QML engine
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(civi::RepositoryController *repository READ repository CONSTANT)
    /// Folders, the one opened last first
    Q_PROPERTY(QStringList recentRepositories READ recentRepositories NOTIFY recentRepositoriesChanged)
    Q_PROPERTY(KAboutData aboutData READ aboutData CONSTANT)

public:
    Backend();

    RepositoryController *repository() { return &m_repository; }
    QStringList recentRepositories() const;
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;
    Q_INVOKABLE void forgetRepository(const QString &folder);

Q_SIGNALS:
    void recentRepositoriesChanged();

private:
    void setRecentRepositories(const QStringList &folders);

    QSettings m_settings;
    RepositoryController m_repository;
};

} // namespace civi
