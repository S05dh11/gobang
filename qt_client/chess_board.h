//棋盘控件：负责绘制十五路棋盘、棋子以及换算鼠标落点
#ifndef CHESS_BOARD_H
#define CHESS_BOARD_H

#include <QWidget>

class ChessBoard : public QWidget
{
    Q_OBJECT

public:
    /// explicit 关键字用于防止单参数构造函数被用作隐式类型转换。
    explicit ChessBoard(QWidget *parent = nullptr);

    void clearBoard();                              //清理棋盘
    void putChess(int row, int col, int color);     //下棋（传入下棋位置与颜色）
    void setEnabledForTurn(bool enabled);           //判断是否能进行下棋

signals:
    void cellClicked(int row, int col);             //单元格点击信号，我被点击了，坐标是（row, col）

protected:
    void paintEvent(QPaintEvent *event) override;   //绘制棋盘和棋子
    void mousePressEvent(QMouseEvent *event) override; //处理鼠标按下事件，计算点击位置并发射 cellClicked 信号

private:
    static const int BOARD_SIZE = 15;               //棋盘大小为 15x15
    int _board[BOARD_SIZE][BOARD_SIZE];             
    bool _can_click;                                //是否允许落子
};

#endif // CHESS_BOARD_H
