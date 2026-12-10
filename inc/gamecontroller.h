#ifndef GAMECONTROLLER_H
#define GAMECONTROLLER_H

#include "game.h"
#include "chessboard.h"
#include "net.h"
#include <string>
#include <vector>
#include <chrono>

/*
 * ============================================================
 *  GameController class
 * ============================================================
 *  The brain of the application.  It owns the Chessboard, holds a
 *  pointer to the NetworkManager, and drives the whole game state
 *  machine:
 *
 *      idle --> waiting --> playing --> (black_win | white_win |
 *                                       draw | resigned)
 *                       `----> playing (restart)
 *
 *  Responsibilities:
 *    - protocol handshake (HELLO / HELLO_ACK)
 *    - turn-based move dispatch (MOVE / MOVE_ACK)
 *    - undo / draw / resign / restart negotiation
 *    - chat send / receive + display buffer
 *    - replay (browse history forward / backward)
 *    - per-turn timeout
 *    - render the right panel (status, buttons, chat, replay bar)
 *
 *  Colour rule (from the spec): server plays BLACK, client plays
 *  WHITE.  Black moves first.
 * ============================================================
 */

/* default per-turn timeout in seconds */
constexpr int TURN_TIMEOUT_SEC = 30;

/* identify which control button was hit */
enum class btnid {
	none = 0,
	start,          /* start / restart game           */
	undo,           /* request undo                   */
	draw,           /* request draw                   */
	resign,         /* resign                         */
	restart,        /* request restart                */
	replay_prev,    /* replay: previous move          */
	replay_next,    /* replay: next move              */
	replay_play,    /* replay: auto play              */
	replay_exit     /* replay: exit replay mode       */
};

class GameController {
private:
	chessboard board;
	NetworkManager* network;
	usertype role;
	chesstype my_color;
	chesstype current_turn;
	gamestate state;

	/* chat */
	std::vector<std::string> chat_messages;   /* displayed history */
	std::string chat_input;       /* current input line */
	bool chat_input_active;

	/* replay */
	bool replay_mode;
	int replay_index;     /* show up to history[replay_index-1] */
	bool replay_auto;      /* auto-play flag */

	/* per-turn timer */
	std::chrono::steady_clock::time_point turn_start;//get time stamp

	/* pending-request flags (so the UI can show "waiting for reply") */
	bool pending_undo;
	bool pending_draw;
	bool pending_restart;

	/* --- packet dispatch --- */
	void handlePacket(const netmsg& msg);
	void onHello();
	void onHelloAck();
	void onMove(const uint8_t* payload, uint16_t len);
	void onMoveAck();
	void onTakeback();
	void onTakebackAck(const uint8_t* payload, uint16_t len);
	void onDraw();
	void onDrawAck(const uint8_t* payload, uint16_t len);
	void onResign();
	void onRestart();
	void onRestartAck(const uint8_t* payload, uint16_t len);
	void onChat(const uint8_t* payload, uint16_t len);

	/* --- helpers --- */
	void startTurn();        /* reset timer, set current_turn */
	void switchTurn();       /* flip current_turn + reset timer */
	void endGame(gamestate result);
	void beginGame();        /* clear board, set playing, black to move */
	void addChatMessage(const std::string& msg);
	bool isButtonEnabled(btnid id) const;
	chesstype opponentColor() const;

	/* replay helpers */
	void   replayShow();       /* redraw board up to replay_index */

public:
	GameController();
	~GameController();

	/* wire up the network (owned by main) */
	void setNetwork(NetworkManager* net);
	void setRole(usertype role);

	/* --- per-frame update: process incoming packets + timeout --- */
	void update();

	/* --- local actions triggered by the UI --- */
	/* Player clicked the board at pixel (x,y). Returns true if a move
	 * was actually placed. */
	bool onBoardClick(int x, int y);

	/* Button hit-test: returns btnid::none if the click is not on a
	  button (or the button is disabled). */
	btnid hitButton(int x, int y) const;

	/* Execute a button click. */
	void onButtonClick(btnid id);

	/* Chat input: the UI captures keystrokes and feeds them here. */
	void appendChatChar(char c);   /* append one char to the input line */
	void backspaceChat();          /* delete last char                   */
	void submitChat();             /* send + clear the input line        */
	bool isChatInputActive() const { return chat_input_active; }
	void setChatInputActive(bool v) { chat_input_active = v; }

	/* --- rendering (the whole right panel + replay bar) --- */
	void drawStatus()      const;   /* status panel: role / turn / state */
	void drawButtons()     const;   /* control buttons                   */
	void drawChatArea()    const;   /* chat history + input box          */
	void drawReplayBar()   const;   /* bottom replay controls            */
	void drawAll();                 /* board + all panels                */

	/* --- queries --- */
	gamestate  getState()       const { return state; }
	chesstype  getMyColor()     const { return my_color; }
	chesstype  getCurrentTurn() const { return current_turn; }
	bool isMyTurn()       const;
	bool isReplayMode()   const { return replay_mode; }
	bool isConnected()    const;
	int getTurnElapsed() const;   /* seconds since the turn started */

	/* history snapshot for replay (read-only) */
	const std::vector<step>& gethistory() const;
};

#endif // GAMECONTROLLER_H
