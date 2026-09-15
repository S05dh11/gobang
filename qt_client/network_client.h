//网络模块：统一处理 HTTP、Cookie、大厅和房间 WebSocket 通信
#ifndef NETWORK_CLIENT_H
#define NETWORK_CLIENT_H

#include <QObject>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QUrl>
#include <QWebSocket>

class NetworkClient : public QObject
{
    Q_OBJECT

public:
    explicit NetworkClient(QObject *parent = nullptr);

    void setServerUrl(const QString &url);
    void login(const QString &username, const QString &password);
    void registerUser(const QString &username, const QString &password);
    void getUserInfo();
    void connectHall();
    void connectRoom();
    void sendJson(const QJsonObject &json);
    void closeSocket();

signals:
    void loginFinished(bool result, const QString &reason);
    void registerFinished(bool result, const QString &reason);
    void userInfoFinished(bool result, const QJsonObject &user, const QString &reason);
    void hallMessage(const QJsonObject &message);
    void roomMessage(const QJsonObject &message);
    void socketStateChanged(bool connected, const QString &reason);

private:
    enum SocketType
    {
        SOCKET_NONE,
        SOCKET_HALL,
        SOCKET_ROOM
    };

    void postJson(const QString &path, const QJsonObject &json, bool isRegister);
    void openSocket(const QString &path, SocketType type);
    QJsonObject parseReply(const QByteArray &body, bool &ok) const;
    QUrl httpUrl(const QString &path) const;
    QUrl websocketUrl(const QString &path) const;

private:
    QUrl _server_url;
    QNetworkAccessManager _manager;
    QWebSocket _websocket;
    SocketType _socket_type;
};

#endif // NETWORK_CLIENT_H
