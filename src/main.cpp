#include <Windows.h>
#include <graphics.h>
#include <iostream>
#include <cstring>
#include "net.h"
#include "chessboard.h"
#include "gamecontroller.h"

/* EasyX's ExtractIconW needs Shell32.lib; link it explicitly */
#pragma comment(lib, "Shell32.lib")

/*
 * ============================================================
 *  main.cpp - Entry point & main loop
 * ============================================================
 *  Usage:
 *     OnlineGomoku.exe /server        (plays BLACK)
 *     OnlineGomoku.exe /client        (plays WHITE)
 *
 *  Single window (1000 x 720), partitioned into:
 *     [ left  : chessboard 640x640 ]
 *     [ right : status / buttons / chat ]
 *     [ bottom: replay control bar   ]
 *
 *  Interaction:
 *     - left-click on the board to place a piece (your turn only)
 *     - left-click a button to start / undo / draw / resign / replay
 *     - left-click the chat input box to focus it, then type and
 *       press Enter to send
 *     - press ESC to quit
 * ============================================================
 */

int main(int argc, char* argv[]) {
	/* --- parse command line --- */
	usertype role = usertype::unknown;
	const char* ip   = "127.0.0.1";
	int        port  = 2333;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "/server") == 0)      role = usertype::server;
		else if (strcmp(argv[i], "/client") == 0) role = usertype::client;
	}

	if (role == usertype::unknown) {
		std::cout << "========================================" << std::endl;
		std::cout << "  Online Gomoku (Online Five-in-a-Row)  " << std::endl;
		std::cout << "========================================" << std::endl;
		std::cout << "Usage:" << std::endl;
		std::cout << "  OnlineGomoku.exe /server   <- host a game (Black)" << std::endl;
		std::cout << "  OnlineGomoku.exe /client   <- join a game (White)" << std::endl;
		std::cout << "Input role or Press Enter to exit..." << std::endl;
		std::string x;
		std::cin >> x;
		if (x == "/server") { role = usertype::server; }
		else if (x == "/client") { role = usertype::client; }
		else { return 0; }
	}

	std::cout << (role == usertype::server ? "Starting as SERVER (Black)..." : "Starting as CLIENT (White)...")<< std::endl;

	/* --- init EasyX window --- */
	initgraph(CANVAS_WIDTH, CANVAS_HEIGHT);
	BeginBatchDraw();
	setbkcolor(RGB(245, 245, 245));
	cleardevice();
	FlushBatchDraw();

	/* --- init network (non-blocking, runs on a background thread) --- */
	NetworkManager net;
	if (!net.init(ip, port, role)) {
		std::cout << "Failed to initialise network" << std::endl;
	}

	/* --- init game controller --- */
	GameController controller;
	controller.setNetwork(&net);
	controller.setRole(role);

	/* --- main loop --- */
	bool running = true;
	while (running) {
		ExMessage em;
		while (peekmessage(&em, -1, true)) {
			switch (em.message) {
			case WM_LBUTTONUP: {
				int x = em.x, y = em.y;
				if (x >= PANEL_X + 10 && x <= CANVAS_WIDTH - 10 &&
					y >= CHAT_IN_Y && y <= CHAT_IN_Y + CHAT_IN_H) {
					controller.setChatInputActive(true);
					SetForegroundWindow(GetHWnd()); 
					break;
				}
				controller.setChatInputActive(false);
				if (x < BOARD_AREA_W && y < BOARD_AREA_H) {
					controller.onBoardClick(x, y);
				}
				else {
					btnid bid = controller.hitButton(x, y);
					if (bid != btnid::none) controller.onButtonClick(bid);
				}
				break;
			}
			case WM_CHAR: {
				if (!controller.isChatInputActive()) break;
				TCHAR c = em.ch;
				if (c == 13)controller.submitChat();       /* Enter */
				else if (c == 8)controller.backspaceChat();   /* Backspace */
				else if (c == 27)controller.setChatInputActive(false);
				else if (c >= 0x20 && c < 0x7f)controller.appendChatChar((char)c);
				break;
			}
			case WM_KEYDOWN:
				if (em.vkcode == VK_ESCAPE) {
					if (controller.isChatInputActive()) controller.setChatInputActive(false);
					else running = false;
				}
				break;
			default: break;
			}
		}
		controller.update();
		controller.drawAll();
		Sleep(20);
	}
	/* --- shutdown --- */
	net.close();
	EndBatchDraw();
	closegraph();
	return 0;
}
