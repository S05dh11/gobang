//棋盘控件：负责绘制十五路棋盘、棋子以及换算鼠标落点
#ifndef CHESS_BOARD_H
#define CHESS_BOARD_H

#include <QWidget>

class ChessBoard : public QWidget
{
    Q_OBJECT

public:
    explicit ChessBoard(QWidget *parent = nullptr);

    void clearBoard();
    void putChess(int row, int col, int color);
    void setEnabledForTurn(bool enabled);

signals:
    void cellClicked(int row, int col);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    static const int BOARD_SIZE = 15;
    int _board[BOARD_SIZE][BOARD_SIZE];
    bool _can_click;
};

#endif // CHESS_BOARD_H
