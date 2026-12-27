// Runs the git program
#pragma once

#include <QByteArray>
#include <QStringList>

#include <atomic>
#include <expected>
#include <functional>

namespace civi::git {

template<typename T>
using Expected = std::expected<T, QString>; // or a message for the user

/// Runs git in a folder and waits for it, so call this in a background thread.
/// Exit codes above `highestGoodCode` are errors.
Expected<QByteArray> run(const QString &folder, const QStringList &arguments, const QByteArray &input = {}, int highestGoodCode = 0);

/// Something that takes long. It is shared between the thread that runs it and the one that
/// started it, which may only set `isCancelled`.
struct Task {
    std::atomic<bool> isCancelled = false;
    std::function<void(int percent)> progress; // called in the thread that runs it
    QList<std::pair<QString, QString>> environment;
    QString messages; // what git wrote to stderr, without the progress
};
Expected<QByteArray> run(const QString &folder, const QStringList &arguments, Task &task, int highestGoodCode = 0);

} // namespace civi::git
