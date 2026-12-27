// A repository in a temporary folder
#pragma once

#include "core/git.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

class TestRepository
{
public:
    TestRepository() { git({QStringLiteral("init"), QStringLiteral("--quiet"), QStringLiteral("--initial-branch=main")}); }

    QString path() const { return QDir(m_folder.path()).canonicalPath(); }

    void write(const QString &name, const QByteArray &content) const
    {
        const QString file = m_folder.filePath(name);
        QDir().mkpath(QFileInfo(file).path());
        QFile out(file);
        if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size()) {
            qFatal("Cannot write %s", qPrintable(file));
        }
    }

    QByteArray read(const QString &name) const
    {
        QFile file(m_folder.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    void remove(const QString &name) const { QFile::remove(m_folder.filePath(name)); }

    QString git(const QStringList &arguments) const
    {
        const auto output = civi::git::run(m_folder.path(), arguments);
        if (!output) {
            qFatal("git: %s", qPrintable(output.error()));
        }
        return QString::fromUtf8(*output);
    }

    void commitAll(const QString &message) const
    {
        git({QStringLiteral("add"), QStringLiteral("--all")});
        git({QStringLiteral("commit"), QStringLiteral("--quiet"), QStringLiteral("-m"), message});
    }

private:
    QTemporaryDir m_folder;
};
