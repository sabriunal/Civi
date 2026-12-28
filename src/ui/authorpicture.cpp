#include "authorpicture.h"

#include <QCryptographicHash>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace civi {
namespace {

constexpr int Size = 128; // enough for a large icon on a screen with a high resolution

QUrl server(u"https://gravatar.com/avatar/"_s);

QString hashOf(const QString &email)
{
    return QString::fromLatin1(QCryptographicHash::hash(email.trimmed().toLower().toUtf8(), QCryptographicHash::Sha256).toHex());
}

/// By the hash; null for those who have no picture
QHash<QString, QImage> &known()
{
    static QHash<QString, QImage> pictures;
    return pictures;
}

QNetworkAccessManager &network()
{
    static QPointer<QNetworkAccessManager> manager;
    if (!manager) {
        manager = new QNetworkAccessManager(qApp);
        auto *cache = new QNetworkDiskCache(manager);
        cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/authors"_L1);
        cache->setMaximumCacheSize(10 * 1024 * 1024);
        manager->setCache(cache);
        manager->setTransferTimeout(10s);
    }
    return *manager;
}

} // namespace

AuthorPicture::AuthorPicture(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    // Not for every commit that someone only goes past
    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &AuthorPicture::load);
}

AuthorPicture::~AuthorPicture()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

void AuthorPicture::setServer(const QUrl &url)
{
    server = url;
    known().clear();
}

void AuthorPicture::setEmail(const QString &email)
{
    if (email == m_email) {
        return;
    }
    m_email = email;
    Q_EMIT emailChanged();
    if (m_reply) {
        m_reply->abort();
    }
    const QString hash = hashOf(email);
    setPicture(email.isEmpty() ? QImage() : known().value(hash));
    // An address without an "@" is none.
    if (email.contains(u'@') && !known().contains(hash)) {
        m_timer.start();
    } else {
        m_timer.stop();
    }
}

void AuthorPicture::load()
{
    const QString hash = hashOf(m_email);
    // "404" instead of a picture that Gravatar makes up
    QNetworkRequest request(server.resolved(QUrl(hash + "?d=404&s="_L1 + QString::number(Size))));
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    QNetworkReply *reply = network().get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, hash] {
        reply->deleteLater();
        const bool hasNone = reply->error() == QNetworkReply::ContentNotFoundError;
        // Without a connection, it is tried again the next time.
        if (reply->error() == QNetworkReply::NoError || hasNone) {
            known().insert(hash, hasNone ? QImage() : QImage::fromData(reply->readAll()));
        }
        if (hash == hashOf(m_email)) {
            setPicture(known().value(hash));
        }
    });
}

void AuthorPicture::setPicture(const QImage &picture)
{
    if (picture.isNull() && m_picture.isNull()) {
        return;
    }
    m_picture = picture;
    update();
    Q_EMIT pictureChanged();
}

void AuthorPicture::paint(QPainter *painter)
{
    if (m_picture.isNull()) {
        return;
    }
    QPainterPath circle;
    circle.addEllipse(boundingRect());
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter->setClipPath(circle);
    painter->drawImage(boundingRect(), m_picture);
}

} // namespace civi
