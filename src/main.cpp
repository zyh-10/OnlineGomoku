#include <Windows.h>
#include <graphics.h>
#include <conio.h>
#include "net.h"
#include "game.h"

int main(int argc, char* argv[]) {
	init_chesboard();
	draw_chessboard();

	if (argc > 1 ) {
		if (strcmp(argv[1], "/client") == 0) {
			outtextxy(10, 10, L"Client mode");//use unicode string
			FlushBatchDraw();
			if(init_network("127.0.0.1", 2333, usertype::client) == false)
				throw "fail to init network";
		}
		else if (strcmp(argv[1], "/server") == 0){
			outtextxy(10, 10, L"Server mode");
			FlushBatchDraw();
			if (init_network("127.0.0.1", 2333, usertype::server) == false)
				throw "fail to init network";
		}
	}
	/*game main loop*/
	while (1) {
		/*establish net connecting*/

		while(!(net == netstate::offline)){
			/*start game*/
			if (MouseHit()) {
				MOUSEMSG mousemsg = GetMouseMsg();
				if (mousemsg.uMsg == WM_LBUTTONUP) {
					draw_chess(mousemsg.x, mousemsg.y, chesstype::black);
					FlushBatchDraw();
				}
			}
			Sleep(10);
		}
		
	}	
	close_network();
	close_chessboard();

	return 0;
}
