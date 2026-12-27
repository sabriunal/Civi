// Runs the git program
#pragma once

#include <QByteArray>
#include <QStringList>

#include <expected>

namespace civi::git {

template<typename T>
using Expected = std::expected<T, QString>; // or a message for the user

/// Runs git in a folder and waits for it, so call this in a background thread.
/// Exit codes above `highestGoodCode` are errors.
Expected<QByteArray> run(const QString &folder, const QStringList &arguments, const QByteArray &input = {}, int highestGoodCode = 0);

} // namespace civi::git
