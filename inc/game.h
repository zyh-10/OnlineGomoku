#ifndef GAME_H
#define GAME_H

/*configuration of chessboard*/
constexpr int CANVAS_WIDTH = 640;  // window width
constexpr int CANVAS_HEIGHT = 640; // window height
constexpr int BOARD_SIZE = 15;   // 15×15 chessboard
constexpr int CELL_SIZE = 40;   // pixel size of each cell
constexpr int ORIGIN = 40;	  // pixel coordinate of the origin point
constexpr int CHESS_R = CELL_SIZE / 2 - 5; // radius of chess pieces	

/*configuration of game*/
enum class chesstype { empty = 0, black, white };
enum class gamestate { playing = 0, black_win, white_win };
struct step {
	int row;
	int col;
	chesstype type;
};

extern bool is_myturn;

void init_chesboard(void);
void draw_chessboard(void);
void close_chessboard(void);
void draw_chess(int x, int y, chesstype color);
bool check_win(int x, int y, chesstype type);
void undo_move(void);

#endif

