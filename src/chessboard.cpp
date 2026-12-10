#include "chessboard.h"
#include <graphics.h>
#include <cstring>   // memset

chessboard::chessboard() {
	clear();
}

chessboard::~chessboard() {
	/* nothing to release - EasyX window is owned by main() */
}

void chessboard::clear(void) {
	memset(board, 0, sizeof(board));
	move_history.clear();
}


/**
 * @brief convert a pixel coordinate to the nearest cell
 * @param[out] row (cell index) col (cell index) 
 * @param[out] cx (center pixel) cy (center pixel)
 * @param[in] x (pixel location) y (pixel location)
 * @return  state of that grid
 * @return false--->the pixel is outside the board area or too far from any grid point.  
 * @details Does NOT check whether the cell is occupied,(that check is done by placechess).                        
 */
bool chessboard::pixel2cell(int x, int y, int& row, int& col,
                             int& cx, int& cy) {

	/* nearest cell index */
	col = (x - ORIGIN + CELL_SIZE / 2) / CELL_SIZE;
	row = (y - ORIGIN + CELL_SIZE / 2) / CELL_SIZE;

	cx = ORIGIN + col * CELL_SIZE;
	cy = ORIGIN + row * CELL_SIZE;

	/* too far from the cell center -> click in the margin */
	if (abs(x - cx) > CELL_SIZE / 2 || abs(y - cy) > CELL_SIZE / 2) {
		row = col = cx = cy = 0;
		return false;
	}

	/* out of range */
	if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) {
		row = col = cx = cy = 0;
		return false;
	}
	return true;
}

bool chessboard::pixel2cell(int x, int y, int& row, int& col) {
	int cx, cy;
	return pixel2cell(x, y, row, col, cx, cy);
}

/* ---------- drawing ---------- */
/* 
 * @brief Draw the board grid lines and star points 
*/
void chessboard::draw_chessboard(void) {
	/* clear the board area background */
	setfillcolor(RGB(247, 207, 122));   /* wood color */
	solidrectangle(0, 0, BOARD_AREA_W - 1, BOARD_AREA_H - 1);

	/* grid lines */
	setlinecolor(BLACK);
	setlinestyle(PS_SOLID, 1);//solid line
	for (int i = 0; i < BOARD_SIZE; i++) {
		/* horizontal line */
		line(ORIGIN, ORIGIN + i * CELL_SIZE,ORIGIN + (BOARD_SIZE - 1) * CELL_SIZE, ORIGIN + i * CELL_SIZE);
		/* vertical line */
		line(ORIGIN + i * CELL_SIZE, ORIGIN,ORIGIN + i * CELL_SIZE, ORIGIN + (BOARD_SIZE - 1) * CELL_SIZE);
	}

	/* star points */
	setfillcolor(BLACK);
	int stars[][2] = {
		{ 3, 3 }, { 3, 11 }, { 7, 7 }, { 11, 3 }, { 11, 11 }
	};
	for (auto& s : stars) {
		int x = ORIGIN + s[0] * CELL_SIZE;
		int y = ORIGIN + s[1] * CELL_SIZE;
		fillcircle(x, y, STAR_R);
	}
}

/* 
 * @brief Draw a single piece at the given cell
 * @details without checking 
 */
void chessboard::drawpiece(int row, int col, chesstype type) {
	if (type == chesstype::empty) return;
	if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) return;

	int cx = ORIGIN + col * CELL_SIZE;
	int cy = ORIGIN + row * CELL_SIZE;

	setfillcolor(chess_color(type));
	/* a thin outline makes white pieces visible on the wood board */
	setlinecolor(BLACK);
	fillcircle(cx, cy, CHESS_R);
}

/**
 * @brief Draw a small square mark on the last placed piece to remind
*/
void chessboard::draw_lastmark(void) {
	const step* last = get_lastmove();
	if (!last) return;

	int cx = ORIGIN + last->col * CELL_SIZE;
	int cy = ORIGIN + last->row * CELL_SIZE;

	/* mark color: opposite of piece for contrast */
	COLORREF mc = (last->type == chesstype::black) ? WHITE : RED;
	setfillcolor(mc);
	solidrectangle(cx - 3, cy - 3, cx + 3, cy + 3);
}

/**
 * @brief Redraw all pieces from move_history (used after undo / replay)
*/
void chessboard::draw_allpieces(void) {
	for (auto& s : move_history) {
		drawpiece(s.row, s.col, s.type);
	}
}

/**
 * @brief Full redraw: grid + all pieces + last-move mark
*/
void chessboard::redraw(void) {
	draw_chessboard();
	draw_allpieces();
	draw_lastmark();
	FlushBatchDraw();
}


/**
 * @brief validate place draw record
 * @return false--->cell is out of range or occupied
 */
bool chessboard::placechess(int row, int col, chesstype type) {
	if (type == chesstype::empty) return false;
	if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) return false;
	if (board[row][col] != chesstype::empty) return false;

	board[row][col] = type;
	step s{ row, col, type };
	move_history.push_back(s);

	/* redraw the last mark area
	cover the previous + draw new piece + new mark. */
	const step* prev = (move_history.size() >= 2) ? &move_history[move_history.size() - 2] : nullptr;
	if (prev) {
		drawpiece(prev->row, prev->col, prev->type);// erase old mark by re-drawing that piece 
	}
	drawpiece(row, col, type);
	draw_lastmark();
	FlushBatchDraw();
	return true;
}

bool chessboard::placechess_pixel(int x, int y, chesstype type) {
	int row, col;
	if (!pixel2cell(x, y, row, col)) return false;
	return placechess(row, col, type);
}


/** 
 * @brief check 4 directions (horizontal, vertical, two diagonals).
 * @brief count consecutive same-color pieces passing through (row, col).
 * @brief call AFTER the piece is already on the board.               
*/
bool chessboard::checkwin(int row, int col, chesstype type) const {
	if (type == chesstype::empty) return false;
	if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) return false;
	if (board[row][col] != type) return false;

	/* 4 directions: (dx, dy) - right, down, diag-down-right, diag-down-left */
	const int dx[] = { 1, 0, 1,  1 };
	const int dy[] = { 0, 1, 1, -1 };

	for (int i = 0; i < 4; i++) {
		int count = 1;  /* the piece just placed */

		/* positive direction */
		for (int j = 1; j <= 4; j++) {
			int r = row + dy[i] * j;
			int c = col + dx[i] * j;
			if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE &&
			    board[r][c] == type) {
				count++;
			} else {
				break;
			}
		}
		/* negative direction */
		for (int j = 1; j <= 4; j++) {
			int r = row - dy[i] * j;
			int c = col - dx[i] * j;
			if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE &&
			    board[r][c] == type) {
				count++;
			} else {
				break;
			}
		}

		if (count >= 5) return true;
	}
	return false;
}


/**
 * @brief remove the last move from the board and history.
 * @return the removed step
 * @note The caller(GameController) is responsible for the redraw and for sending the network TAKEBACK packet 
*/
step chessboard::undo_lastmove(void) {
	step empty_step{ 0, 0, chesstype::empty };
	if (move_history.empty()) return empty_step;

	step last = move_history.back();
	board[last.row][last.col] = chesstype::empty;
	move_history.pop_back();
	return last;
}

/* ---------- queries ---------- */
chesstype chessboard::getcell(int row, int col) const {
	if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE)
		return chesstype::empty;
	return board[row][col];
}

const std::vector<step>& chessboard::gethistory(void) const {
	return move_history;
}

bool chessboard::isempty(int row, int col) const {
	return getcell(row, col) == chesstype::empty;
}

int chessboard::get_movecount(void) const {
	return (int)move_history.size();
}

const step* chessboard::get_lastmove(void) const {
	if (move_history.empty()) return nullptr;
	return &move_history.back();
}
