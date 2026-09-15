//主窗口：管理登录、大厅和游戏房间三个页面及其状态切换
#ifndef WIDGET_H
#define WIDGET_H

#include <QWidget>
#include <QJsonObject>

QT_BEGIN_NAMESPACE
namespace Ui { class Widget; }
QT_END_NAMESPACE

class ChessBoard;
class NetworkClient;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTextEdit;

class Widget : public QWidget
{
    Q_OBJECT

public:
    Widget(QWidget *parent = nullptr);
    ~Widget();

private:
    void buildLoginPage();
    void buildHallPage();
    void buildRoomPage();
    void connectNetworkSignals();
    void showLoginPage();
    void showHallPage(const QJsonObject &user);
    void showRoomPage();
    void setRoomTurn(bool myTurn);
    void appendChat(const QString &name, const QString &message);

private:
    Ui::Widget *ui;
    NetworkClient *_client;
    QStackedWidget *_pages;

    QWidget *_login_page;
    QLineEdit *_server_input;
    QLineEdit *_username_input;
    QLineEdit *_password_input;
    QPushButton *_login_button;
    QPushButton *_register_button;
    QLabel *_login_status;

    QWidget *_hall_page;
    QLabel *_user_info_label;
    QLabel *_hall_status;
    QPushButton *_match_button;
    bool _matching;

    QWidget *_room_page;
    ChessBoard *_chess_board;
    QLabel *_room_status;
    QTextEdit *_chat_show;
    QLineEdit *_chat_input;
    QPushButton *_chat_button;
    QPushButton *_back_button;
    quint64 _room_id;
    quint64 _uid;
    quint64 _white_id;
    quint64 _black_id;
    bool _my_turn;
    bool _game_over;
};
#endif // WIDGET_H
