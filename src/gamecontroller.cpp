#include "gamecontroller.h"
#include <graphics.h>
#include <cstring>
#include <iostream>


/* ---------- helpers ---------- */

/* widen an ASCII string to wstring for EasyX Unicode text output */
static std::wstring widen(const std::string& s) {
	return std::wstring(s.begin(), s.end());
}

/**
 * @brief draw a button: filled rect + border + centered label
 * @brief enabled=false -> draws a greyed-out button
*/
static void draw_button(int x, int y, int w, int h,const wchar_t* label, bool enabled,bool highlight = false) {
	COLORREF fill, text_c, border;
	if (!enabled) {//gray
		fill   = RGB(200, 200, 200);
		text_c = RGB(120, 120, 120);
		border = RGB(160, 160, 160);
	} else if (highlight) {
		fill   = RGB(100, 149, 237);   /* cornflower blue */
		text_c = WHITE;
		border = RGB(70, 110, 180);
	} else {
		fill   = RGB(70, 130, 180);
		text_c = WHITE;
		border = RGB(40, 80, 130);
	}
	setfillcolor(fill);
	setlinecolor(border);
	solidrectangle(x, y, x + w, y + h);
	rectangle(x, y, x + w, y + h);

	/* centered text */
	settextcolor(text_c);
	setbkmode(TRANSPARENT);//transparent background
	settextstyle(16, 0, L"Consolas");
	int tw = textwidth(label);
	int th = textheight(label);
	outtextxy(x + (w - tw) / 2, y + (h - th) / 2, label);
}

/* point-in-rect check */
static bool in_rect(int px, int py, int x, int y, int w, int h) {
	return px >= x && px <= x + w && py >= y && py <= y + h;
}

/* ============================================================
 *  Constructor / destructor
 * ============================================================ */
GameController::GameController()
	: network(nullptr)
	, role(usertype::unknown)
	, my_color(chesstype::empty)
	, current_turn(chesstype::empty)
	, state(gamestate::idle)
	, chat_input_active(false)
	, replay_mode(false)
	, replay_index(0)
	, replay_auto(false)
	, pending_undo(false)
	, pending_draw(false)
	, pending_restart(false)
{
	turn_start = std::chrono::steady_clock::now();
}

GameController::~GameController() {
}

void GameController::setNetwork(NetworkManager* net) {
	network = net;
}

void GameController::setRole(usertype role) {
	this->role = role;
	/* server -> black
	client -> white */
	my_color = (role == usertype::server) ? chesstype::black : chesstype::white;
}

/* ============================================================
 *  Queries
 * ============================================================ */
bool GameController::isMyTurn() const {
	return state == gamestate::playing && current_turn == my_color && !replay_mode;
}

bool GameController::isConnected() const {
	return network && network->isOnline();
}

chesstype GameController::opponentColor() const {
	return (my_color == chesstype::black) ? chesstype::white : chesstype::black;
}

int GameController::getTurnElapsed() const {
	auto now = std::chrono::steady_clock::now();
	return (int)std::chrono::duration_cast<std::chrono::seconds>(now - turn_start).count();
}

const std::vector<step>& GameController::gethistory() const {
	return board.gethistory();
}

/* ============================================================
 *  Per-frame update: drain the network packet queue
 * ============================================================ */
void GameController::update() {
	if (!network) return;

	/* process all pending packets */
	netmsg msg;
	while (network->getpacket(msg)) {
		handlePacket(msg);
	}

	/* timeout check: if it's my turn and I've taken too long, I lose */
	if (state == gamestate::playing && isMyTurn() && !replay_mode) {
		if (getTurnElapsed() >= TURN_TIMEOUT_SEC) {
			addChatMessage("[system] timeout! you lose.");
			endGame(opponentColor() == chesstype::black ? gamestate::black_win : gamestate::white_win);
		}
	}

	/* replay auto-play: advance one step every 500ms */
	if (replay_mode && replay_auto) {
		static auto last_tick = std::chrono::steady_clock::now();
		auto now = std::chrono::steady_clock::now();
		if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_tick).count() >= 500) {
			last_tick = now;
			if (replay_index < (int)board.gethistory().size()) {
				replay_index++;
				replayShow();
			} else {
				replay_auto = false;   /* reached the end */
			}
		}
	}
}

/* ============================================================
 *  Packet dispatch
 * ============================================================ */
void GameController::handlePacket(const netmsg& msg) {
	cmd command = (cmd)msg.cmd;
	switch (command) {
	case cmd::HELLO:        onHello(); break;
	case cmd::HELLO_ACK:    onHelloAck(); break;
	case cmd::MOVE:         onMove(msg.payload, msg.length); break;
	case cmd::MOVE_ACK:     onMoveAck(); break;
	case cmd::TAKEBACK:     onTakeback(); break;
	case cmd::TAKEBACK_ACK: onTakebackAck(msg.payload, msg.length); break;
	case cmd::DRAW:         onDraw(); break;
	case cmd::DRAW_ACK:     onDrawAck(msg.payload, msg.length); break;
	case cmd::RESIGN:       onResign(); break;
	case cmd::RESIGN_ACK:   break;//peer acknowledged our resign + nothing to do 
	case cmd::RESTART:      onRestart(); break;
	case cmd::RESTART_ACK:  onRestartAck(msg.payload, msg.length); break;
	case cmd::WIN: {/* opponent claims they won -> opponent wins */
		endGame(opponentColor() == chesstype::black ? gamestate::black_win : gamestate::white_win);
		addChatMessage("[system] opponent wins.");
		break;
	}
	case cmd::CHAT: onChat(msg.payload, msg.length); break;
	default: break;
	}
}

/* ============================================================
 *  Protocol handlers
 * ============================================================ 
*/

/** 
 * @brief HELLO received:start+reply ACK
*/
void GameController::onHello() {
	if (state == gamestate::playing) return;   /* already playing */
	if (network) network->sendpacket(cmd::HELLO_ACK, nullptr, 0);
	beginGame();
	addChatMessage("[system] game started.");
}

/**
 * @brief HELLO_ACK received: agree to start
*/
void GameController::onHelloAck() {
	if (state == gamestate::playing) return;
	beginGame();
	addChatMessage("[system] game started.");
}

/**
 * @brief MOVE received : placed a piece locally+reply ACK+check win->switch turn to me
*/
void GameController::onMove(const uint8_t* payload, uint16_t len) {
	if (state != gamestate::playing) return;
	if (len < sizeof(movepkg)) return;

	movepkg mp;
	memcpy(&mp, payload, sizeof(mp));
	int row = mp.y;
	int col = mp.x;

	chesstype opp = opponentColor();
	if (!board.placechess(row, col, opp)) return;

	if (network) network->sendpacket(cmd::MOVE_ACK, nullptr, 0);

	if (board.checkwin(row, col, opp)) {/* opponent won */
		endGame(opp == chesstype::black ? gamestate::black_win : gamestate::white_win);
		addChatMessage("[system] opponent wins.");
	} else {
		switchTurn();   /* now my turn */
	}
}

/**
 * @brief MOVE_ACK received: my move was acknowledged. Switch turn to peer
*/
void GameController::onMoveAck() {
	if (state != gamestate::playing) return;
	switchTurn();
}

/**
 * @brief TAKEBACK received:asks to undo
 * @brief Auto-agree + undo last move + reply ACK + set turn to the colour whose move was undone
*/
void GameController::onTakeback() {
	if (state != gamestate::playing) return;

	step last = board.undo_lastmove();
	uint8_t agree = 1;
	if (network) network->sendpacket(cmd::TAKEBACK_ACK, &agree, 1);

	if (last.type != chesstype::empty) {
		board.redraw();//the undone move's owner gets to move again
		current_turn = last.type;
		turn_start = std::chrono::steady_clock::now();
		pending_undo = false;
		addChatMessage("[system] undo accepted (peer request).");
	}
}

/**
 * @brief TAKEBACK_ACK received: peer agreed to my undo request
*/
void GameController::onTakebackAck(const uint8_t* payload, uint16_t len) {
	if (len < 1) return;
	uint8_t agree = payload[0];
	if (!agree) {
		pending_undo = false;
		addChatMessage("[system] undo rejected by peer.");
		return;
	}
	if (state != gamestate::playing) return;

	step last = board.undo_lastmove();
	if (last.type != chesstype::empty) {
		board.redraw();
		current_turn = last.type;
		turn_start = std::chrono::steady_clock::now();
		pending_undo = false;
		addChatMessage("[system] undo accepted.");
	}
}

/**
 * @brief DRAW received: peer asks for a draw. Auto-agree. 
*/
void GameController::onDraw() {
	if (state != gamestate::playing) return;
	uint8_t agree = 1;
	if (network) network->sendpacket(cmd::DRAW_ACK, &agree, 1);
	endGame(gamestate::draw);
	addChatMessage("[system] draw agreed (peer request).");
}

void GameController::onDrawAck(const uint8_t* payload, uint16_t len) {
	if (len < 1) return;
	uint8_t agree = payload[0];
	pending_draw = false;
	if (agree) {
		endGame(gamestate::draw);
		addChatMessage("[system] draw agreed.");
	} else {
		addChatMessage("[system] draw rejected by peer.");
	}
}

/**
 * @brief RESIGN received: peer resigned, I win 
*/
void GameController::onResign() {
	endGame(my_color == chesstype::black ? gamestate::black_win : gamestate::white_win);
	addChatMessage("[system] peer resigned, you win!");
}

/**
 * @brief RESTART received: simply wants a new game(Auto-agree)
*/
void GameController::onRestart() {
	uint8_t agree = 1;
	if (network) network->sendpacket(cmd::RESTART_ACK, &agree, 1);
	beginGame();
	addChatMessage("[system] game restarted (peer request).");
}

void GameController::onRestartAck(const uint8_t* payload, uint16_t len) {
	if (len < 1) return;
	uint8_t agree = payload[0];
	pending_restart = false;
	if (agree) {
		beginGame();
		addChatMessage("[system] game restarted.");
	} else {
		addChatMessage("[system] restart rejected by peer.");
	}
}

/**
 * @brief CHAT received: display the text
*/
void GameController::onChat(const uint8_t* payload, uint16_t len) {
	std::string text((const char*)payload, len);
	addChatMessage("[peer] " + text);
}

/* ============================================================
 *  Local actions
 * ============================================================ */

/* Player clicked the board at pixel (x,y) */
bool GameController::onBoardClick(int x, int y) {
	/* 1.check */
	if (!isMyTurn()) return false;
	/* 2.try to place */
	int row, col;
	if (!chessboard::pixel2cell(x, y, row, col)) return false;
	if (!board.placechess(row, col, my_color)) return false;

	/* 3.send the move to peer */
	movepkg mp;
	mp.x = (uint8_t)col;
	mp.y = (uint8_t)row;
	if (network) network->sendpacket(cmd::MOVE, &mp, sizeof(mp));

	/* 4.check win locally */
	if (board.checkwin(row, col, my_color)) {
		/* notify simply */
		if (network) network->sendpacket(cmd::WIN, nullptr, 0);
		endGame(my_color == chesstype::black ? gamestate::black_win : gamestate::white_win);
		addChatMessage("[system] you win!");
	}
	/* NOTE: do NOT switchTurn here. Wait for MOVE_ACK */
	return true;
}

/* Button hit-test */
btnid GameController::hitButton(int x, int y) const {
	/* control buttons (right panel) */
	struct { btnid id; int index; } btns[] = {
		{ btnid::start,   0 },
		{ btnid::undo,    1 },
		{ btnid::draw,    2 },
		{ btnid::resign,  3 },
	};
	for (auto& b : btns) {
		int by = BTN_START_Y + b.index * (BTN_H + BTN_GAP);
		if (in_rect(x, y, BTN_X, by, BTN_W, BTN_H)) {
			if (isButtonEnabled(b.id)) return b.id;
			return btnid::none;
		}
	}

	/* replay buttons (bottom bar) */
	int ry = REPLAY_Y + 10;
	int rh = 40;
	int rw = 110;
	int gap = 10;
	struct { btnid id; int x; } rbtns[] = {
		{ btnid::replay_prev, 20 },
		{ btnid::replay_play, 20 + rw + gap },
		{ btnid::replay_next, 20 + 2 * (rw + gap) },
		{ btnid::replay_exit, 20 + 3 * (rw + gap) },
	};
	for (auto& b : rbtns) {
		if (in_rect(x, y, b.x, ry, rw, rh)) {
			return b.id;   /* replay buttons always clickable */
		}
	}
	return btnid::none;
}

/* Is a control button currently enabled? */
bool GameController::isButtonEnabled(btnid id) const {
	switch (id) {
	case btnid::start:/* start is available when idle or after a game ends */
		return state == gamestate::idle ||
		       state == gamestate::black_win ||
		       state == gamestate::white_win ||
		       state == gamestate::draw ||
		       state == gamestate::resigned;
	case btnid::undo:
		return state == gamestate::playing && board.get_movecount() > 0 &&
			!pending_undo;
	case btnid::draw:
		return state == gamestate::playing && !pending_draw;
	case btnid::resign:
		return state == gamestate::playing;
	default:
		return true;   /* replay buttons */
	}
}

/* Execute a button click */
void GameController::onButtonClick(btnid id) {
	switch (id) {
	case btnid::start:
		if (!isButtonEnabled(id)) return;
		if (network) network->sendpacket(cmd::HELLO, nullptr, 0);
		state = gamestate::waiting;
		addChatMessage("[system] waiting for peer to start...");
		break;

	case btnid::undo:
		if (!isButtonEnabled(id)) return;
		if (network) network->sendpacket(cmd::TAKEBACK, nullptr, 0);
		pending_undo = true;
		addChatMessage("[system] undo requested, waiting for peer...");
		break;

	case btnid::draw:
		if (!isButtonEnabled(id)) return;
		if (network) network->sendpacket(cmd::DRAW, nullptr, 0);
		pending_draw = true;
		addChatMessage("[system] draw requested, waiting for peer...");
		break;

	case btnid::resign:
		if (!isButtonEnabled(id)) return;
		if (network) network->sendpacket(cmd::RESIGN, nullptr, 0);
		endGame(opponentColor() == chesstype::black
		        ? gamestate::black_win : gamestate::white_win);
		addChatMessage("[system] you resigned.");
		break;

	case btnid::replay_prev:
		if (!replay_mode) { replay_mode = true; replay_index = (int)board.gethistory().size(); }
		if (replay_index > 0) replay_index--;
		replayShow();
		break;

	case btnid::replay_next:
		if (!replay_mode) { replay_mode = true; replay_index = 0; }
		if (replay_index < (int)board.gethistory().size()) replay_index++;
		replayShow();
		break;

	case btnid::replay_play:
		if (!replay_mode) { replay_mode = true; replay_index = 0; }
		replay_auto = !replay_auto;
		replayShow();
		break;

	case btnid::replay_exit:
		replay_mode = false;
		replay_auto = false;
		board.redraw();
		break;

	default: break;
	}
}

/* ============================================================
 *  Chat input
 * ============================================================ */
void GameController::appendChatChar(char c) {
	/* only accept printable ASCII (keep it simple) */
	if (c >= 0x20 && c < 0x7f) {
		chat_input.push_back(c);
	}
}

void GameController::backspaceChat() {
	if (!chat_input.empty()) chat_input.pop_back();
}

void GameController::submitChat() {
	if (chat_input.empty()) return;
	std::string text = chat_input;
	/* cap to fit in the 256-byte payload */
	if (text.size() > 255) text.resize(255);
	if (network) {
		network->sendpacket(cmd::CHAT, text.data(), (uint16_t)text.size());
	}
	addChatMessage("[me] " + text);
	chat_input.clear();
}

/* ============================================================
 *  Game-flow helpers
 * ============================================================ */
void GameController::beginGame() {
	board.clear();
	board.draw_chessboard();
	FlushBatchDraw();
	state = gamestate::playing;
	current_turn = chesstype::black;   /* black (server) moves first */
	turn_start = std::chrono::steady_clock::now();
	pending_undo = pending_draw = pending_restart = false;
	replay_mode = false;
	replay_auto = false;
}

void GameController::startTurn() {
	turn_start = std::chrono::steady_clock::now();
}

void GameController::switchTurn() {
	current_turn = (current_turn == chesstype::black) ? chesstype::white : chesstype::black;
	startTurn();
}

void GameController::endGame(gamestate result) {
	state = result;
	pending_undo = pending_draw = pending_restart = false;
}

void GameController::addChatMessage(const std::string& msg) {
	chat_messages.push_back(msg);
	/* keep the buffer bounded */
	if (chat_messages.size() > 100) {
		chat_messages.erase(chat_messages.begin());
	}
}

/* ============================================================
 *  Replay
 * ============================================================ */
void GameController::replayShow() {
	board.draw_chessboard();
	const auto& hist = board.gethistory();
	int n = replay_index;
	if (n > (int)hist.size()) n = (int)hist.size();
	for (int i = 0; i < n; i++) {
		board.drawpiece(hist[i].row, hist[i].col, hist[i].type);
	}
	FlushBatchDraw();
}

/* ============================================================
 *  Rendering
 * ============================================================ */

/* Full redraw: board + right panel + replay bar */
void GameController::drawAll() {
	/* --- board area (left) --- */
	if (replay_mode) {
		board.draw_chessboard();
		const auto& hist = board.gethistory();
		int n = replay_index;
		if (n > (int)hist.size()) n = (int)hist.size();
		for (int i = 0; i < n; i++) {
			board.drawpiece(hist[i].row, hist[i].col, hist[i].type);
		}
	} else {
		board.draw_chessboard();
		board.draw_allpieces();
		board.draw_lastmark();
	}

	/* --- right panel background --- */
	setfillcolor(RGB(245, 245, 245));
	solidrectangle(PANEL_X, 0, CANVAS_WIDTH - 1, REPLAY_Y - 1);

	/* --- replay bar background (full width bottom) --- */
	setfillcolor(RGB(230, 230, 230));
	solidrectangle(0, REPLAY_Y, CANVAS_WIDTH - 1, CANVAS_HEIGHT - 1);

	drawStatus();
	drawButtons();
	drawChatArea();
	drawReplayBar();
	FlushBatchDraw();
}

void GameController::drawStatus() const {
	setbkmode(TRANSPARENT);
	settextcolor(BLACK);
	settextstyle(16, 0, L"Consolas");

	int x = PANEL_X + 15;
	int y = STATUS_Y + 5;

	/* role */
	const wchar_t* role_s = (role == usertype::server) ? L"Server" : L"Client";
	outtextxy(x, y, (std::wstring(L"Role: ") + role_s).c_str());

	/* my colour */
	const wchar_t* color_s = (my_color == chesstype::black) ? L"Black" : L"White";
	outtextxy(x, y + 18, (std::wstring(L"Color: ") + color_s).c_str());

	/* network state */
	const wchar_t* net_s = L"Offline";
	if (network) {
		switch (network->getstate()) {
		case netstate::offline:    net_s = L"Offline"; break;
		case netstate::connecting: net_s = L"Connecting..."; break;
		case netstate::online:     net_s = L"Online"; break;
		}
	}
	outtextxy(x, y + 36, (std::wstring(L"Net: ") + net_s).c_str());

	/* game state */
	std::wstring state_s;
	switch (state) {
	case gamestate::idle:       state_s = L"State: Idle"; break;
	case gamestate::waiting:    state_s = L"State: Waiting..."; break;
	case gamestate::playing:    state_s = L"State: Playing"; break;
	case gamestate::black_win:  state_s = L"State: Black wins!"; break;
	case gamestate::white_win:  state_s = L"State: White wins!"; break;
	case gamestate::draw:       state_s = L"State: Draw"; break;
	case gamestate::resigned:   state_s = L"State: Resigned"; break;
	}
	outtextxy(x, y + 54, state_s.c_str());
}

void GameController::drawButtons() const {
	struct { btnid id; const wchar_t* label; } btns[] = {
		{ btnid::start,  L"Start Game" },
		{ btnid::undo,   L"Undo"       },
		{ btnid::draw,   L"Draw"       },
		{ btnid::resign, L"Resign"     },
	};
	for (int i = 0; i < 4; i++) {
		int by = BTN_START_Y + i * (BTN_H + BTN_GAP);
		bool en = isButtonEnabled(btns[i].id);
		bool hl = false;
		/* highlight the start button when idle */
		if (btns[i].id == btnid::start && en) hl = true;
		draw_button(BTN_X, by, BTN_W, BTN_H, btns[i].label, en, hl);
	}
}

void GameController::drawChatArea() const {
	setbkmode(TRANSPARENT);
	settextcolor(BLACK);
	settextstyle(14, 0, L"Consolas");

	/* chat display border */
	setlinecolor(RGB(180, 180, 180));
	setfillcolor(WHITE);
	solidrectangle(PANEL_X + 10, CHAT_DISP_Y,
	               CANVAS_WIDTH - 10, CHAT_DISP_Y + CHAT_DISP_H);
	rectangle(PANEL_X + 10, CHAT_DISP_Y,
	          CANVAS_WIDTH - 10, CHAT_DISP_Y + CHAT_DISP_H);

	/* title */
	outtextxy(PANEL_X + 15, CHAT_DISP_Y - 18, L"Chat");

	/* messages: show the last few that fit */
	int line_h = 18;
	int max_lines = (CHAT_DISP_H - 10) / line_h;
	int start_idx = (int)chat_messages.size() - max_lines;
	if (start_idx < 0) start_idx = 0;
	int ty = CHAT_DISP_Y + 5;
	for (int i = start_idx; i < (int)chat_messages.size(); i++) {
		outtextxy(PANEL_X + 15, ty, widen(chat_messages[i]).c_str());
		ty += line_h;
	}

	/* input box */
	setfillcolor(chat_input_active ? RGB(255, 255, 220) : WHITE);
	setlinecolor(chat_input_active ? RGB(70, 130, 180) : RGB(180, 180, 180));
	solidrectangle(PANEL_X + 10, CHAT_IN_Y,CANVAS_WIDTH - 10, CHAT_IN_Y + CHAT_IN_H);
	rectangle(PANEL_X + 10, CHAT_IN_Y,CANVAS_WIDTH - 10, CHAT_IN_Y + CHAT_IN_H);

	/* input label + text */
	outtextxy(PANEL_X + 15, CHAT_IN_Y - 18, L"Input (click to focus, Enter to send):");
	std::wstring disp = widen(chat_input);
	if (chat_input_active) disp += L"_";   /* cursor */
	outtextxy(PANEL_X + 15, CHAT_IN_Y + 10, disp.c_str());
}

/* Replay control bar (bottom, full width) */
void GameController::drawReplayBar() const {

	int ry = REPLAY_Y + 10;
	int rh = 40;
	int rw = 110;
	int gap = 10;

	/* buttons */
	draw_button(20,ry, rw, rh, L"<< Prev",  true, false);
	draw_button(20 + rw + gap,ry, rw, rh,replay_auto ? L"Pause" : L"Play", true, replay_auto);
	draw_button(20 + 2 * (rw + gap), ry, rw, rh, L"Next >>",  true, false);
	draw_button(20 + 3 * (rw + gap), ry, rw, rh, L"Exit",     true, replay_mode);

	/* replay info text on the right side */
	setbkmode(TRANSPARENT);
	settextcolor(BLACK);
	settextstyle(16, 0, L"Consolas");

	int info_x = 20 + 4 * (rw + gap) + 10;
	if (replay_mode) {
		int total = (int)board.gethistory().size();
		std::wstring info = L"Replay: " + std::to_wstring(replay_index) + L" / " + std::to_wstring(total);
		outtextxy(info_x, ry + 12, info.c_str());
	} else {
		/* normal state: show turn timer */
		if (state == gamestate::playing) {
			int left = TURN_TIMEOUT_SEC - getTurnElapsed();
			if (left < 0) left = 0;
			std::wstring timer = L"Turn timer: " + std::to_wstring(left) + L" s";
			outtextxy(info_x, ry + 12, timer.c_str());
			/* whose turn */
			const wchar_t* turn_s = (current_turn == chesstype::black) ? L"Black's turn" : L"White's turn";
			outtextxy(info_x + 160, ry + 12, turn_s);
		}
	}
}
