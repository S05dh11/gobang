//主窗口实现：通过信号槽驱动登录、匹配、落子和聊天流程
#include "widget.h"
#include "chess_board.h"
#include "network_client.h"
#include "ui_widget.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

Widget::Widget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Widget)
    , _client(new NetworkClient(this))
    , _pages(new QStackedWidget(this))
    , _login_page(nullptr)
    , _hall_page(nullptr)
    , _matching(false)
    , _room_page(nullptr)
    , _room_id(0)
    , _uid(0)
    , _white_id(0)
    , _black_id(0)
    , _my_turn(false)
    , _game_over(false)
{
    ui->setupUi(this);
    setWindowTitle("网络五子棋");
    resize(980, 680);

    //原 ui 文件作为空白容器，具体控件由代码创建，便于理解信号槽关系
    QVBoxLayout *root_layout = new QVBoxLayout(this);
    root_layout->setContentsMargins(0, 0, 0, 0);
    root_layout->addWidget(_pages);
    buildLoginPage();
    buildHallPage();
    buildRoomPage();
    connectNetworkSignals();
    showLoginPage();

    setStyleSheet(
        "QWidget { font-size: 15px; color: #202124; }"
        "QLineEdit, QTextEdit { border: 1px solid #b8bdc5; padding: 8px; background: white; }"
        "QPushButton { min-height: 38px; padding: 0 18px; border: 0; background: #1f6f54; color: white; }"
        "QPushButton:hover { background: #185b45; }"
        "QPushButton:disabled { background: #a7aca9; }"
    );
}

Widget::~Widget()
{
    _client->closeSocket();
    delete ui;
}

void Widget::buildLoginPage()
{
    //登录页同时提供注册入口，服务器地址可填写云服务器公网地址
    _login_page = new QWidget;
    QVBoxLayout *outer = new QVBoxLayout(_login_page);
    outer->setContentsMargins(220, 90, 220, 90);
    outer->setSpacing(18);

    QLabel *title = new QLabel("网络五子棋");
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 30px; font-weight: 700;");
    outer->addWidget(title);

    QFormLayout *form = new QFormLayout;
    form->setSpacing(14);
    _server_input = new QLineEdit("http://127.0.0.1:8888");
    _server_input->setPlaceholderText("例如：http://云服务器IP:8888");
    _username_input = new QLineEdit;
    _username_input->setMaxLength(32);
    _password_input = new QLineEdit;
    _password_input->setEchoMode(QLineEdit::Password);
    _password_input->setMaxLength(128);
    form->addRow("服务器", _server_input);
    form->addRow("用户名", _username_input);
    form->addRow("密码", _password_input);
    outer->addLayout(form);

    QHBoxLayout *buttons = new QHBoxLayout;
    _login_button = new QPushButton("登录");
    _register_button = new QPushButton("注册");
    _register_button->setStyleSheet("background: #4f5965;");
    buttons->addWidget(_login_button);
    buttons->addWidget(_register_button);
    outer->addLayout(buttons);

    _login_status = new QLabel;
    _login_status->setAlignment(Qt::AlignCenter);
    outer->addWidget(_login_status);
    outer->addStretch();
    _pages->addWidget(_login_page);

    connect(_login_button, &QPushButton::clicked, this, [this]() {
        QString username = _username_input->text().trimmed();
        QString password = _password_input->text();
        if(username.isEmpty() || password.isEmpty())
        {
            _login_status->setText("请输入用户名和密码");
            return;
        }
        _client->setServerUrl(_server_input->text());
        _login_button->setEnabled(false);
        _register_button->setEnabled(false);
        _login_status->setText("正在登录...");
        _client->login(username, password);
    });

    connect(_register_button, &QPushButton::clicked, this, [this]() {
        QString username = _username_input->text().trimmed();
        QString password = _password_input->text();
        if(username.isEmpty() || password.isEmpty())
        {
            _login_status->setText("请输入用户名和密码");
            return;
        }
        _client->setServerUrl(_server_input->text());
        _login_button->setEnabled(false);
        _register_button->setEnabled(false);
        _login_status->setText("正在注册...");
        _client->registerUser(username, password);
    });
}

void Widget::buildHallPage()
{
    //大厅页显示个人信息，并用一个按钮切换开始匹配和取消匹配状态
    _hall_page = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout(_hall_page);
    layout->setContentsMargins(180, 90, 180, 90);
    layout->setSpacing(20);

    QLabel *title = new QLabel("游戏大厅");
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-size: 28px; font-weight: 700;");
    _user_info_label = new QLabel;
    _user_info_label->setAlignment(Qt::AlignCenter);
    _user_info_label->setStyleSheet("font-size: 18px; padding: 28px; background: #f1f3f4;");
    _hall_status = new QLabel("等待连接大厅...");
    _hall_status->setAlignment(Qt::AlignCenter);
    _match_button = new QPushButton("开始匹配");
    _match_button->setEnabled(false);

    layout->addWidget(title);
    layout->addWidget(_user_info_label);
    layout->addWidget(_hall_status);
    layout->addWidget(_match_button);
    layout->addStretch();
    _pages->addWidget(_hall_page);

    connect(_match_button, &QPushButton::clicked, this, [this]() {
        QJsonObject request;
        request["optype"] = _matching ? "match_stop" : "match_start";
        _client->sendJson(request);
    });
}

void Widget::buildRoomPage()
{
    //房间页左侧棋盘、右侧聊天，避免网络逻辑直接操作棋盘内部数组
    _room_page = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(_room_page);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(20);

    QVBoxLayout *game_layout = new QVBoxLayout;
    _chess_board = new ChessBoard;
    _room_status = new QLabel("正在连接游戏房间...");
    _room_status->setAlignment(Qt::AlignCenter);
    _room_status->setMinimumHeight(42);
    _back_button = new QPushButton("返回大厅");
    _back_button->setEnabled(false);
    game_layout->addWidget(_chess_board, 1);
    game_layout->addWidget(_room_status);
    game_layout->addWidget(_back_button);

    QVBoxLayout *chat_layout = new QVBoxLayout;
    QLabel *chat_title = new QLabel("对局聊天");
    chat_title->setStyleSheet("font-size: 20px; font-weight: 700;");
    _chat_show = new QTextEdit;
    _chat_show->setReadOnly(true);
    _chat_input = new QLineEdit;
    _chat_input->setMaxLength(512);
    _chat_input->setPlaceholderText("输入聊天内容");
    _chat_button = new QPushButton("发送");
    chat_layout->addWidget(chat_title);
    chat_layout->addWidget(_chat_show, 1);
    chat_layout->addWidget(_chat_input);
    chat_layout->addWidget(_chat_button);

    layout->addLayout(game_layout, 3);
    layout->addLayout(chat_layout, 2);
    _pages->addWidget(_room_page);

    connect(_chess_board, &ChessBoard::cellClicked, this, [this](int row, int col) {
        if(_room_id == 0 || !_my_turn || _game_over) { return; }
        QJsonObject request;
        request["optype"] = "put_chess";
        request["room_id"] = static_cast<qint64>(_room_id);
        request["uid"] = static_cast<qint64>(_uid);
        request["row"] = row;
        request["col"] = col;
        _chess_board->setEnabledForTurn(false);
        _client->sendJson(request);
    });

    connect(_chat_button, &QPushButton::clicked, this, [this]() {
        QString message = _chat_input->text().trimmed();
        if(message.isEmpty() || _room_id == 0) { return; }
        QJsonObject request;
        request["optype"] = "chat";
        request["room_id"] = static_cast<qint64>(_room_id);
        request["uid"] = static_cast<qint64>(_uid);
        request["message"] = message;
        _client->sendJson(request);
    });

    connect(_chat_input, &QLineEdit::returnPressed, _chat_button, &QPushButton::click);
    connect(_back_button, &QPushButton::clicked, this, [this]() {
        _client->closeSocket();
        _matching = false;
        _match_button->setText("开始匹配");
        _pages->setCurrentWidget(_hall_page);
        //稍等服务端处理房间断开，再刷新资料并由 showHallPage 建立一次大厅连接
        _hall_status->setText("正在返回大厅...");
        QTimer::singleShot(300, _client, &NetworkClient::getUserInfo);
    });
}

void Widget::connectNetworkSignals()
{
    //网络响应只在主窗口集中处理，三个页面不直接持有网络对象
    connect(_client, &NetworkClient::loginFinished, this,
            [this](bool result, const QString &reason) {
        _login_button->setEnabled(true);
        _register_button->setEnabled(true);
        _login_status->setText(reason);
        if(result) { _client->getUserInfo(); }
    });

    connect(_client, &NetworkClient::registerFinished, this,
            [this](bool result, const QString &reason) {
        _login_button->setEnabled(true);
        _register_button->setEnabled(true);
        _login_status->setText(reason);
        if(result) { QMessageBox::information(this, "注册", "注册成功，请登录"); }
    });

    connect(_client, &NetworkClient::userInfoFinished, this,
            [this](bool result, const QJsonObject &user, const QString &reason) {
        if(!result)
        {
            if(_pages->currentWidget() == _login_page) { _login_status->setText(reason); }
            return;
        }
        showHallPage(user);
    });

    connect(_client, &NetworkClient::hallMessage, this, [this](const QJsonObject &message) {
        QString type = message.value("optype").toString();
        if(!message.value("result").toBool())
        {
            _hall_status->setText(message.value("reason").toString("大厅请求失败"));
            return;
        }
        if(type == "hall_ready")
        {
            _hall_status->setText("大厅已连接");
            _match_button->setEnabled(true);
        }
        else if(type == "match_start")
        {
            _matching = true;
            _match_button->setText("取消匹配");
            _hall_status->setText("正在匹配对手...");
        }
        else if(type == "match_stop")
        {
            _matching = false;
            _match_button->setText("开始匹配");
            _hall_status->setText("已取消匹配");
        }
        else if(type == "match_success")
        {
            _hall_status->setText("匹配成功，正在进入房间...");
            _client->closeSocket();
            showRoomPage();
            QTimer::singleShot(150, _client, &NetworkClient::connectRoom);
        }
    });

    connect(_client, &NetworkClient::roomMessage, this, [this](const QJsonObject &message) {
        QString type = message.value("optype").toString();
        if(type == "room_ready")
        {
            if(!message.value("result").toBool())
            {
                _room_status->setText(message.value("reason").toString("进入房间失败"));
                _back_button->setEnabled(true);
                return;
            }
            _room_id = message.value("room_id").toVariant().toULongLong();
            _uid = message.value("uid").toVariant().toULongLong();
            _white_id = message.value("white_id").toVariant().toULongLong();
            _black_id = message.value("black_id").toVariant().toULongLong();
            setRoomTurn(_uid == _white_id);
            return;
        }

        if(type == "put_chess")
        {
            quint64 actor = message.value("uid").toVariant().toULongLong();
            if(!message.value("result").toBool())
            {
                QMessageBox::warning(this, "落子失败", message.value("reason").toString());
                //只有自己的请求失败时才恢复自己的落子权限
                if(actor == _uid) { setRoomTurn(true); }
                return;
            }
            int row = message.value("row").toInt(-1);
            int col = message.value("col").toInt(-1);
            if(row >= 0 && col >= 0)
            {
                _chess_board->putChess(row, col, actor == _white_id ? 1 : 2);
            }
            quint64 winner = message.value("winner").toVariant().toULongLong();
            if(winner != 0)
            {
                _game_over = true;
                _chess_board->setEnabledForTurn(false);
                _room_status->setText(winner == _uid ? "你赢了" : "你输了");
                _back_button->setEnabled(true);
                return;
            }
            setRoomTurn(actor != _uid);
        }
        else if(type == "chat")
        {
            if(!message.value("result").toBool())
            {
                QMessageBox::warning(this, "发送失败", message.value("reason").toString());
                return;
            }
            quint64 actor = message.value("uid").toVariant().toULongLong();
            appendChat(actor == _uid ? "我" : "对手", message.value("message").toString());
            if(actor == _uid) { _chat_input->clear(); }
        }
    });

    connect(_client, &NetworkClient::socketStateChanged, this,
            [this](bool connected, const QString &reason) {
        if(connected) { return; }
        if(_pages->currentWidget() == _hall_page)
        {
            _match_button->setEnabled(false);
            _hall_status->setText(reason);
        }
        else if(_pages->currentWidget() == _room_page && !_game_over)
        {
            _room_status->setText(reason);
        }
    });
}

void Widget::showLoginPage()
{
    _pages->setCurrentWidget(_login_page);
    _login_status->clear();
}

void Widget::showHallPage(const QJsonObject &user)
{
    //刷新用户信息后建立大厅连接
    QString text = QString("用户：%1\n积分：%2    比赛场次：%3    获胜场次：%4")
            .arg(user.value("username").toString())
            .arg(user.value("score").toInt())
            .arg(user.value("total_count").toInt())
            .arg(user.value("win_count").toInt());
    _user_info_label->setText(text);
    _matching = false;
    _match_button->setText("开始匹配");
    _match_button->setEnabled(false);
    _hall_status->setText("正在连接大厅...");
    _pages->setCurrentWidget(_hall_page);
    _client->connectHall();
}

void Widget::showRoomPage()
{
    //每次进入房间都清理上一局的客户端状态
    _room_id = 0;
    _uid = 0;
    _white_id = 0;
    _black_id = 0;
    _my_turn = false;
    _game_over = false;
    _chess_board->clearBoard();
    _chess_board->setEnabledForTurn(false);
    _chat_show->clear();
    _chat_input->clear();
    _back_button->setEnabled(false);
    _room_status->setText("正在连接游戏房间...");
    _pages->setCurrentWidget(_room_page);
}

void Widget::setRoomTurn(bool myTurn)
{
    _my_turn = myTurn && !_game_over;
    _chess_board->setEnabledForTurn(_my_turn);
    _room_status->setText(_my_turn ? "轮到你走棋" : "等待对手走棋");
}

void Widget::appendChat(const QString &name, const QString &message)
{
    //QTextEdit 使用纯文本插入，聊天内容不会被解释为富文本
    QTextCursor cursor = _chat_show->textCursor();
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(name + "：" + message);
    cursor.insertBlock();
    _chat_show->setTextCursor(cursor);
    _chat_show->ensureCursorVisible();
}

