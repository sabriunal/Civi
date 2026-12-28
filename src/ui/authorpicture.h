#pragma once

#include <QImage>
#include <QNetworkReply>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QUrl>

namespace civi {

/// The picture that the owner of an e-mail address has at Gravatar, as a circle. Gravatar gets the
/// SHA-256 of the address, so nothing may be asked for unless the user wants it.
class AuthorPicture : public QQuickPaintedItem
{
    Q_OBJECT
    /// Empty for no picture
    Q_PROPERTY(QString email READ email WRITE setEmail NOTIFY emailChanged)
    /// Whether there is a picture. Many have none.
    Q_PROPERTY(bool isThere READ isThere NOTIFY pictureChanged)

public:
    explicit AuthorPicture(QQuickItem *parent = nullptr);
    ~AuthorPicture() override;

    QString email() const { return m_email; }
    void setEmail(const QString &email);
    bool isThere() const { return !m_picture.isNull(); }

    void paint(QPainter *painter) override;

    /// For tests, which must not ask the real one
    static void setServer(const QUrl &server);

Q_SIGNALS:
    void emailChanged();
    void pictureChanged();

private:
    void load();
    void setPicture(const QImage &picture);

    QString m_email;
    QImage m_picture;
    QTimer m_timer;
    QPointer<QNetworkReply> m_reply;
};

} // namespace civi
