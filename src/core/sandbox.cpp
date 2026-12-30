#include "sandbox.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>

#include <fcntl.h>
#include <sys/xattr.h>
#include <unistd.h>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

/// The path outside of the sandbox; empty if the file is not from the document portal
QString portalPath(const QString &path)
{
    QByteArray value(4096, '\0');
    const ssize_t size = getxattr(QFile::encodeName(path).constData(), "user.document-portal.host-path", value.data(), size_t(value.size()));
    if (size <= 0) {
        return {};
    }
    value.truncate(size);
    if (value.endsWith('\0')) {
        value.chop(1);
    }
    return QFile::decodeName(value);
}

bool trashWithPortal(const QString &file)
{
    const int descriptor = open(QFile::encodeName(file).constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (descriptor < 0) {
        return false;
    }
    auto call = QDBusMessage::createMethodCall(u"org.freedesktop.portal.Desktop"_s, u"/org/freedesktop/portal/desktop"_s, u"org.freedesktop.portal.Trash"_s, u"TrashFile"_s);
    call << QVariant::fromValue(QDBusUnixFileDescriptor(descriptor));
    close(descriptor);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call);
    return reply.type() == QDBusMessage::ReplyMessage && reply.arguments().value(0).toUInt() == 1;
}

/// In a value of git's configuration
QString quoted(QString text)
{
    return u'"' + text.replace(u'\\', "\\\\"_L1).replace(u'"', "\\\""_L1) + u'"';
}

} // namespace

bool civi::sandbox::isActive()
{
    static const bool result = [] {
        if (!QFile::exists(u"/.flatpak-info"_s)) {
            return false;
        }
        const QSettings info(u"/.flatpak-info"_s, QSettings::IniFormat);
        // QSettings splits at commas only; the entries end with semicolons.
        const QStringList folders = info.value("Context/filesystems"_L1).toStringList().join(u',').split(u';');
        return !folders.contains("host"_L1) && !folders.contains("home"_L1);
    }();
    return result;
}

QString civi::sandbox::hostPath(const QString &path)
{
    const QString host = portalPath(path);
    return host.isEmpty() ? path : host;
}

QString civi::sandbox::gitConfig(const QString &folder, const QString &home, const QString &configHome)
{
    const QString file = folder + "/gitconfig"_L1;
    if (QFile::exists(file) || !QDir().mkpath(folder)) {
        return file;
    }
    // What comes later wins: first what suits the sandbox, then the user's own, then what git
    // adds at the end for Civi.
    // - The portal gives files other numbers, so git would read all of them again each time.
    // - ssh cannot add hosts to the file of the user.
    const QString ssh = "ssh -o \"UserKnownHostsFile='"_L1 + folder + "/known_hosts' ~/.ssh/known_hosts\""_L1;
    const QString text = "[core]\n\tcheckStat = minimal\n\tsshCommand = "_L1 + quoted(ssh) + "\n[include]\n\tpath = "_L1 + quoted(configHome + "/git/config"_L1)
        + "\n\tpath = "_L1 + quoted(home + "/.gitconfig"_L1) + u'\n';
    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(text.toUtf8());
        out.commit();
    }
    return file;
}

bool civi::sandbox::keep(const QString &file, const QString &folder)
{
    const QString start = folder + u'/' + QDateTime::currentDateTime().toString(u"yyyy-MM-dd hh-mm-ss "_s);
    const QString name = QFileInfo(file).fileName();
    QString target = start + name;
    for (int i = 2; QFileInfo(target).isSymLink() || QFile::exists(target); ++i) {
        target = start + QString::number(i) + u' ' + name;
    }
    if (!QDir().mkpath(folder)) {
        return false;
    }
    const QFileInfo info(file);
    if (info.isSymLink()) {
        // Only the link, and not what it points to
        return QFile::link(info.readSymLink(), target) && QFile::remove(file);
    }
    return QFile::copy(file, target) && QFile::remove(file);
}

std::optional<QString> civi::sandbox::trashFolder(const QString &folder)
{
    const QFileInfo info(folder);
    const QString path = info.canonicalFilePath();
    if (!info.isDir() || info.isSymLink() || path.isEmpty() || path == "/"_L1) {
        return std::nullopt;
    }
    if (const QString home = QDir(QDir::homePath()).canonicalPath(); home == path || home.startsWith(path + u'/')) {
        return std::nullopt;
    }
    const bool isShown = showsTrashOf(path);
    QString place;
    if (!QFile::moveToTrash(path, &place)) {
        return std::nullopt;
    }
    return isShown ? QString() : place;
}

bool civi::sandbox::showsTrashOf(const QString &folder)
{
    if (!isActive()) {
        return true;
    }
    // Only if the whole file system is here, and not just a folder of it. The trash of the home folder
    // is never here.
    QFile mounts(u"/proc/self/mountinfo"_s);
    if (!mounts.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QString top = QStorageInfo(folder).rootPath();
    const QStringList lines = QString::fromUtf8(mounts.readAll()).split(u'\n');
    return std::ranges::any_of(lines, [&top](const QString &line) {
        const QStringList fields = line.split(u' ');
        return fields.value(3) == "/"_L1 && QString(fields.value(4)).replace("\\040"_L1, " "_L1) == top;
    });
}

std::optional<QString> civi::sandbox::discard(const QString &file)
{
    if (portalPath(QFileInfo(file).path()).isEmpty()) {
        // In a folder that the user has given to the sandbox, Qt would make a trash of its own at
        // the top of it, which the desktop does not show.
        if (isActive() && trashWithPortal(file)) {
            return QString();
        }
        return QFile::moveToTrash(file) ? std::optional(QString()) : std::nullopt;
    }
    // The trash portal refuses files in folders of the document portal at the time of writing.
    if (trashWithPortal(file)) {
        return QString();
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/discarded"_L1;
    return keep(file, folder) ? std::optional(folder) : std::nullopt;
}
