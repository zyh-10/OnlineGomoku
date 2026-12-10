#ifndef GAME_H
#define GAME_H

/*
 * ============================================================
 *  game.h - Common definitions for OnlineGomoku
 * ============================================================
 *  Contains shared constants, enumerations and structs that are
 *  used across Chessboard / NetworkManager / GameController.
 *
 *  Layout (single window, partitioned):
 *
 *      +-------------------------------+-----------------------+
 *      |                               |   Status Panel        |
 *      |                               |   (turn / state)      |
 *      |       Chessboard Area         +-----------------------+
 *      |       (640 x 640)             |   Control Buttons     |
 *      |                               |   start / undo /      |
 *      |                               |   draw / resign /     |
 *      |                               |   restart             |
 *      |                               +-----------------------+
 *      |                               |   Chat Display        |
 *      |                               +-----------------------+
 *      |                               |   Chat Input Box      |
 *      +-------------------------------+-----------------------+
 *      |   Replay Control Bar (full width, 1000 x 70)          |
 *      +-------------------------------------------------------+
 *
 *  Attention:
 *     row ---> y (the first index of board)
 *     col ---> x (the second index of board)
 *     board[row][col]
 * ============================================================
 */

/* NOTE: graphics.h is NOT included here so that net.cpp can include
 * WinSock2.h before Windows.h (graphics.h pulls in Windows.h).
 * Drawing-related types (COLORREF / RGB) live in chessboard.h.     */

/* --- chessboard configuration --- */
constexpr int BOARD_SIZE    = 15;   // 15x15 chessboard
constexpr int CELL_SIZE     = 40;   // pixel size of each cell
constexpr int ORIGIN        = 40;   // pixel coordinate of the origin (top-left grid point)
constexpr int CHESS_R       = CELL_SIZE / 2 - 5;  // radius of a chess piece
constexpr int STAR_R        = 4;    // radius of star points

/* --- window / layout configuration (single window, partitioned) --- */
constexpr int CANVAS_WIDTH  = 1000; // total window width
constexpr int CANVAS_HEIGHT = 720;  // total window height

/* chessboard drawing area (left part) */
constexpr int BOARD_AREA_W  = 640;
constexpr int BOARD_AREA_H  = 640;

/* right panel area */
constexpr int PANEL_X       = BOARD_AREA_W;            // panel starts at x = 640
constexpr int PANEL_W       = CANVAS_WIDTH - PANEL_X;  // panel width = 360

/* sub-regions inside the right panel (y coordinates) */
constexpr int STATUS_Y      = 20;     // status text
constexpr int STATUS_H      = 70;
constexpr int CTRL_Y        = 100;    // control buttons
constexpr int CTRL_H        = 180;
constexpr int CHAT_DISP_Y   = 290;    // chat display area
constexpr int CHAT_DISP_H   = 260;    
constexpr int CHAT_IN_Y     = 590;    // chat input box
constexpr int CHAT_IN_H     = 30;

/* replay control bar at the bottom (full width) */
constexpr int REPLAY_Y      = 650;
constexpr int REPLAY_H      = 60;

/* button geometry inside the control region */
constexpr int BTN_X         = PANEL_X + 20;   // button left x
constexpr int BTN_W         = PANEL_W - 40;   // button width
constexpr int BTN_H         = 30;             // button height
constexpr int BTN_GAP       = 8;              // vertical gap between buttons
constexpr int BTN_START_Y   = CTRL_Y + 10;    // first button y

/* ---------- game enumerations ---------- */
enum class chesstype  { empty = 0, black, white };
enum class gamestate  { idle = 0, waiting, playing, black_win, white_win, draw, resigned };
enum class netstate   { offline = 0, connecting, online };
enum class usertype   { unknown = 0, server, client };

/* ---------- common structs ---------- */
struct step {
	int        row;
	int        col;
	chesstype  type;
};

#endif // GAME_H
