//棋盘控件实现：所有棋盘状态由服务器确认后再写入并重绘
#include "chess_board.h"

#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

//构造函数，存parent指针，初始化棋盘状态为不可点击
ChessBoard::ChessBoard(QWidget *parent)
    : QWidget(parent), _can_click(false)
{
    setMinimumSize(480, 480);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    clearBoard();
}

//清理棋盘状态，所有格子置为 0（空）
void ChessBoard::clearBoard()
{
    //0为空，1为白棋，2为黑棋
    for(int row = 0; row < BOARD_SIZE; ++row)
    {
        for(int col = 0; col < BOARD_SIZE; ++col) { _board[row][col] = 0; }
    }
    update(); //触发重绘
}

//下棋
void ChessBoard::putChess(int row, int col, int color)
{
    if(row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) { return; }
    if(_board[row][col] != 0) { return; }
    _board[row][col] = color;
    update();
}

//设置是否允许落子，改变鼠标样式
void ChessBoard::setEnabledForTurn(bool enabled)
{
    _can_click = enabled;
    //鼠标样式：允许落子时为手型，禁止落子时为箭头
    setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

//重绘棋盘和棋子
void ChessBoard::paintEvent(QPaintEvent *)
{
    QPainter painter(this); //创建画笔绑定到当前控件（棋盘）
    painter.setRenderHint(QPainter::Antialiasing, true);//打开抗锯齿，让直线更平滑
    painter.fillRect(rect(), QColor(225, 188, 123));//给棋盘刷底色，

    //根据控件大小计算正方形棋盘，窗口缩放时保持比例
    int side = qMin(width(), height()) - 40;
    int gap = side / (BOARD_SIZE - 1);
    side = gap * (BOARD_SIZE - 1);
    int left = (width() - side) / 2;
    int top = (height() - side) / 2;

    //给画笔装笔画线条（什么颜色，多粗）
    painter.setPen(QPen(QColor(55, 45, 35), 1));
    for(int i = 0; i < BOARD_SIZE; ++i)
    {
        painter.drawLine(left, top + i * gap, left + side, top + i * gap);
        painter.drawLine(left + i * gap, top, left + i * gap, top + side);
    }

    //绘制棋子时保留少量网格间距，使黑白棋边界清晰
    int radius = qMax(4, gap / 2 - 2);
    for(int row = 0; row < BOARD_SIZE; ++row)
    {
        for(int col = 0; col < BOARD_SIZE; ++col)
        {
            if(_board[row][col] == 0) { continue; }
            QPoint center(left + col * gap, top + row * gap); //找下棋交叉点
            QColor color = _board[row][col] == 1 ? Qt::white : QColor(30, 30, 30); //设置棋子颜色
            painter.setBrush(color); //棋子颜色填充
            painter.setPen(QPen(QColor(45, 45, 45), 1)); //棋子边界颜色和粗细
            painter.drawEllipse(center, radius, radius); //以下棋位置画圆
        }
    }
}

//鼠标按下事件处理，计算点击位置并发射 cellClicked 信号
void ChessBoard::mousePressEvent(QMouseEvent *event)
{
    //如果当前不允许落子，或者不是鼠标左键点击，则直接返回
    if(!_can_click || event->button() != Qt::LeftButton) { return; }

    //使用与 paintEvent 相同的尺寸算法，将鼠标坐标吸附到最近交叉点
    int side = qMin(width(), height()) - 40;
    int gap = side / (BOARD_SIZE - 1);
    side = gap * (BOARD_SIZE - 1);
    int left = (width() - side) / 2;
    int top = (height() - side) / 2;
    int col = qRound(static_cast<double>(event->pos().x() - left) / gap);
    int row = qRound(static_cast<double>(event->pos().y() - top) / gap);
    if(row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) { return; }
    if(_board[row][col] != 0) { return; }
    emit cellClicked(row, col);
}
