#ifndef CHESSBOARD_H
#define CHESSBOARD_H

#include "game.h"
#include <graphics.h>
#include <vector>

/* color helper: get the fill color for a chess piece */
inline COLORREF chess_color(chesstype t) {
	switch (t) {
	case chesstype::black: return BLACK;
	case chesstype::white: return WHITE;
	default:               return RGB(200, 200, 200); /* empty - never drawn */
	}
}

class chessboard {
private:
	chesstype board[BOARD_SIZE][BOARD_SIZE];
	std::vector<step> move_history;
public:
	chessboard();
	~chessboard();

	/* --- board lifecycle --- */
	void clear();           /* reset all cells to empty, clear history   */

	/* --- drawing --- */
	void draw_chessboard();  /* draw board lines + star points (no pieces) */
	void drawpiece(int row, int col, chesstype type);  /* draw one piece   */
	void draw_allpieces();   /* redraw every piece from move_history        */
	void draw_lastmark();    /* draw a small mark on the last placed piece  */
	void redraw();          /* clear + grid + all pieces + last mark       */

	/* --- piece placement --- */
	/* placeChess: validate, draw, store. returns false if illegal. */
	bool placechess(int row, int col, chesstype type);
	/* placeChessByPixel: convert pixel then call placeChess.       */
	bool placechess_pixel(int x, int y, chesstype type);

	/* --- win detection --- */
	bool checkwin(int row, int col, chesstype type) const;

	/* --- undo --- */
/**
 * @brief remove the last move from the board and history.
 * @return the removed step
 * @note The caller(GameController) is responsible for the redraw and for sending the network TAKEBACK packet
*/
	step undo_lastmove();

	/* --- queries --- */
	chesstype               getcell(int row, int col) const;
	const std::vector<step>& gethistory() const;
	bool isempty(int row, int col) const;
	int get_movecount() const;
	const step* get_lastmove() const;

	/* --- coordinate conversion (static) --- */
	static bool pixel2cell(int x, int y, int& row, int& col,
	                        int& cx, int& cy);
	static bool pixel2cell(int x, int y, int& row, int& col);

};

#endif // CHESSBOARD_H
