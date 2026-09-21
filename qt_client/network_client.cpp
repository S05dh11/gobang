//网络模块实现：复用服务端现有 JSON 协议，并在 WebSocket 握手时携带 Cookie
#include "network_client.h"

#include <QJsonDocument>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>

//初始化，url为服务器开放端口，默认socket类型为无
NetworkClient::NetworkClient(QObject *parent)
    : QObject(parent),
      _server_url("http://127.0.0.1:8888"),
      _socket_type(SOCKET_NONE)
{
    //CookieJar 自动保存登录响应中的 SSID，后续 HTTP 请求会自动携带
    _manager.setCookieJar(new QNetworkCookieJar(&_manager));

    connect(&_websocket, &QWebSocket::connected, this, [this]() {
        emit socketStateChanged(true, "WebSocket连接成功");
    });
    connect(&_websocket, &QWebSocket::disconnected, this, [this]() {
        emit socketStateChanged(false, "WebSocket连接已断开");
    });
    connect(&_websocket, &QWebSocket::textMessageReceived,
            this, [this](const QString &text) {
        bool ok = false;
        QJsonObject message = parseReply(text.toUtf8(), ok);
        if(!ok)
        {
            emit socketStateChanged(false, "服务器返回的消息不是合法JSON");
            return;
        }
        if(_socket_type == SOCKET_HALL) { emit hallMessage(message); }
        else if(_socket_type == SOCKET_ROOM) { emit roomMessage(message); }
    });
    connect(&_websocket,
            QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error),
            this, [this](QAbstractSocket::SocketError) {
        emit socketStateChanged(false, _websocket.errorString());
    });
}

void NetworkClient::setServerUrl(const QString &url)
{
    //补全用户未填写的协议，并清理结尾斜杠
    QString value = url.trimmed();
    if(!value.startsWith("http://") && !value.startsWith("https://"))
    {
        value.prepend("http://");
    }
    while(value.endsWith('/')) { value.chop(1); }
    _server_url = QUrl(value);
}

void NetworkClient::login(const QString &username, const QString &password)
{
    QJsonObject json;
    json["username"] = username;
    json["password"] = password;
    postJson("/login", json, false);
}

void NetworkClient::registerUser(const QString &username, const QString &password)
{
    QJsonObject json;
    json["username"] = username;
    json["password"] = password;
    postJson("/reg", json, true);
}

void NetworkClient::postJson(const QString &path, const QJsonObject &json, bool isRegister)
{
    //登录和注册共用相同的 JSON POST 流程
    QNetworkRequest request(httpUrl(path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = _manager.post(request, QJsonDocument(json).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, isRegister]() {
        bool ok = false;
        QJsonObject response = parseReply(reply->readAll(), ok);
        bool result = ok && response.value("result").toBool(false);
        QString reason = ok ? response.value("reason").toString() : reply->errorString();
        if(isRegister) { emit registerFinished(result, reason); }
        else { emit loginFinished(result, reason); }
        reply->deleteLater();
    });
}

void NetworkClient::getUserInfo()
{
    //CookieJar 会自动将登录时保存的 SSID 加到该请求中
    QNetworkReply *reply = _manager.get(QNetworkRequest(httpUrl("/info")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        bool ok = false;
        QJsonObject response = parseReply(reply->readAll(), ok);
        bool result = ok && reply->error() == QNetworkReply::NoError && response.contains("id");
        QString reason = result ? QString() : response.value("reason").toString(reply->errorString());
        emit userInfoFinished(result, response, reason);
        reply->deleteLater();
    });
}

void NetworkClient::connectHall()
{
    openSocket("/hall", SOCKET_HALL);
}

void NetworkClient::connectRoom()
{
    openSocket("/room", SOCKET_ROOM);
}

void NetworkClient::openSocket(const QString &path, SocketType type)
{
    //Qt 的 WebSocket 不会自动复用 QNetworkAccessManager 的 Cookie，需要手动添加请求头
    _websocket.abort();
    _socket_type = type;
    QNetworkRequest request(websocketUrl(path));
    QList<QNetworkCookie> cookies = _manager.cookieJar()->cookiesForUrl(_server_url);
    QByteArray cookie_header;
    for(const QNetworkCookie &cookie : cookies)
    {
        if(!cookie_header.isEmpty()) { cookie_header += "; "; }
        cookie_header += cookie.toRawForm(QNetworkCookie::NameAndValueOnly);
    }
    if(!cookie_header.isEmpty()) { request.setRawHeader("Cookie", cookie_header); }
    _websocket.open(request);
}

void NetworkClient::sendJson(const QJsonObject &json)
{
    //只有连接建立后才发送，避免窗口快速点击导致消息丢失
    if(_websocket.state() != QAbstractSocket::ConnectedState)
    {
        emit socketStateChanged(false, "WebSocket尚未连接");
        return;
    }
    _websocket.sendTextMessage(QString::fromUtf8(
        QJsonDocument(json).toJson(QJsonDocument::Compact)));
}

void NetworkClient::closeSocket()
{
    _socket_type = SOCKET_NONE;
    //使用 abort() 立即断开连接，确保服务端能尽快收到断开通知并清理在线状态；
    //close() 的优雅关闭握手耗时较长（需等待服务端回包），返回大厅时容易
    //让新的大厅连接先于旧房间连接的断开到达服务端，被误判为"重复登录"
    _websocket.abort();
}

QJsonObject NetworkClient::parseReply(const QByteArray &body, bool &ok) const
{
    QJsonParseError error;
    QJsonDocument document = QJsonDocument::fromJson(body, &error);
    ok = error.error == QJsonParseError::NoError && document.isObject();
    return ok ? document.object() : QJsonObject();
}

QUrl NetworkClient::httpUrl(const QString &path) const
{
    QUrl url = _server_url;
    url.setPath(path);
    return url;
}

QUrl NetworkClient::websocketUrl(const QString &path) const
{
    QUrl url = httpUrl(path);
    url.setScheme(_server_url.scheme() == "https" ? "wss" : "ws");
    return url;
}
