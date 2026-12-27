#include "backend.h"

#include "core/i18n.h"

using namespace Qt::StringLiterals;

namespace civi {

Backend::Backend()
{
    connect(&m_repository, &RepositoryController::opened, this, [this](const QString &folder) {
        QStringList folders = recentRepositories();
        folders.removeAll(folder);
        folders.prepend(folder);
        setRecentRepositories(folders.first(std::min<qsizetype>(folders.size(), 12)));
    });
}

QStringList Backend::recentRepositories() const
{
    return m_settings.value("recentRepositories"_L1).toStringList();
}

void Backend::setRecentRepositories(const QStringList &folders)
{
    m_settings.setValue("recentRepositories"_L1, folders);
    Q_EMIT recentRepositoriesChanged();
}

void Backend::forgetRepository(const QString &folder)
{
    QStringList folders = recentRepositories();
    folders.removeAll(folder);
    setRecentRepositories(folders);
}

QString Backend::i18n(const QString &text) const
{
    return _(text.toUtf8().constData());
}

} // namespace civi
