#include "game.h"
#include <graphics.h>
#include <vector>

/* ⚠️attention:
row--->y,the first parameter of board
col--->x,the second parameter of board
*/

bool is_myturn = false;

static chesstype board[BOARD_SIZE][BOARD_SIZE] = {};//initialize with full empty
static std::vector<step> move_history;

void init_chesboard(void) {
	initgraph(CANVAS_WIDTH, CANVAS_HEIGHT);
	BeginBatchDraw();
	setbkcolor(RGB(247, 207, 122));
	cleardevice();
	FlushBatchDraw();
}

void draw_chessboard(void) {
	setcolor(BLACK);
	for (int i = 0;i < BOARD_SIZE;i++) {
		line(ORIGIN, ORIGIN + i * CELL_SIZE, ORIGIN + (BOARD_SIZE - 1) * CELL_SIZE, ORIGIN + i * CELL_SIZE);// horizontal lines
		line(ORIGIN + i * CELL_SIZE, ORIGIN, ORIGIN + i * CELL_SIZE, ORIGIN + (BOARD_SIZE - 1) * CELL_SIZE);// vertical lines
	}

	setfillcolor(BLACK);
	int stars[][2] = {
		{ 3, 3 },{ 3, 11 },{ 7, 7 },{ 11, 3 },{ 11, 11 }
	};
	for (auto& s : stars) {
		int x = ORIGIN + s[0] * CELL_SIZE;
		int y = ORIGIN + s[1] * CELL_SIZE;
		fillcircle(x, y, 4);  // radius: 4 pixels
	}
	FlushBatchDraw();
}

void close_chessboard(void) {
	EndBatchDraw();
	closegraph();
}

static bool pixel2origin(int x, int y, int& col, int& row,int& cx,int& cy) {

	col = (x - ORIGIN + CELL_SIZE / 2) / CELL_SIZE;
	row = (y - ORIGIN + CELL_SIZE / 2) / CELL_SIZE;

	cx = ORIGIN + col * CELL_SIZE;
	cy = ORIGIN + row * CELL_SIZE;
	if (abs(x - cx) > CELL_SIZE / 2 || abs(y - cy) > CELL_SIZE / 2){
		row = 0;col = 0;cx = 0;cy = 0;
		return false;
	}

	if (row<0 || row>BOARD_SIZE || col<0 || col>BOARD_SIZE || board[row][col] != chesstype::empty) {
		row = 0;col = 0;cx = 0;cy = 0;
		return false;
	}
		return true;

}

void draw_chess(int x, int y, chesstype color) {
	int col =0;int row = 0;int cx = 0;int cy = 0;

	step step1;

	if (pixel2origin(x, y, col, row,cx,cy)) {
		step1.col = col;step1.row = row;step1.type = color;
		switch (color) {
		case chesstype::black:
		{
			setfillcolor(BLACK);	
			break;
		}
		case chesstype::white:
		{
			setfillcolor(WHITE);
			break;
		}
		default:return;
		}
		fillcircle(cx, cy, CHESS_R);
		board[row][col] = color;
		move_history.push_back(step1);
	}
	return;
}

//without flushing device and changing board,move_hirtory  
static void draw_chessin(int row, int col, chesstype type) {

	int cx = ORIGIN + col * CELL_SIZE;
	int cy = ORIGIN + row * CELL_SIZE;

	switch (type) {
	case chesstype::black:
	{
		setfillcolor(BLACK);
		break;
	}
	case chesstype::white:
	{
		setfillcolor(WHITE);
		break;
	}
	default:return;
	}
	fillcircle(cx, cy, CHESS_R);
	return;
}

bool check_win(int x, int y, chesstype type) {
	int dx[] = { 1,0,1,1 };
	int dy[] = { 0,1,1,-1 };

	int row;int col;int cx;int cy;
	if (pixel2origin(x, y, row, col, cx, cy)) {
		for (int i = 0;i < 4;i++) {
			int count = 1;
			for (int j = 1;j <= 4;j++) {
				int r = row + dx[i] * j;
				int c = col + dy[i] * j;
				if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[row][col] == type)count++;
			}
			for (int j = 0;j < 4;j++) {
				int r = row - dx[i] * j;
				int c = col + dy[i] * j;
				if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE && board[row][col] == type)count++;
			}
			if (count >= 5)return true;
		}
		return false;
	}
	else {
		return false;
	}
	return false;
}

void undo_move(void) {
	if (move_history.back().type == chesstype::empty)return;
	step laststep = move_history.back();
	board[laststep.row][laststep.col] = chesstype::empty;
	move_history.pop_back();

	cleardevice();
	draw_chessboard();
	for (auto& s : move_history) {
		draw_chessin(ORIGIN + s.col * CELL_SIZE, ORIGIN + s.row * CELL_SIZE, s.type);
	}
	FlushBatchDraw();

}