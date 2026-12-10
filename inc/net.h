#ifndef NET_H
#define NET_H

/*
 * ============================================================
 *  net.h - Network protocol + NetworkManager class
 * ============================================================
 *  NetworkManager wraps WinSock2 into a class:
 *    - init()         : start a background connect thread
 *                       (server: bind/listen/accept, client: connect)
 *    - sendPacket()   : serialize + send one protocol packet
 *    - getPacket()    : pop one parsed message (thread-safe)
 *    - getState()     : offline / connecting / online
 *    - close()        : signal threads to stop, release socket
 * ============================================================
 */

#include "game.h"
#include <cstdint>
#include <queue>
#include <mutex>
#include <thread>

using std::uint8_t;
using std::uint16_t;
using std::uint32_t;

/* ---------- protocol commands ---------- */
enum class cmd : uint8_t {
	HELLO       = 0x01,
	HELLO_ACK   = 0x02,
	MOVE        = 0x03,
	MOVE_ACK    = 0x04,
	TAKEBACK    = 0x05,
	TAKEBACK_ACK= 0x06,
	DRAW        = 0x07,
	DRAW_ACK    = 0x08,
	RESIGN      = 0x09,
	RESIGN_ACK  = 0x0A,
	RESTART     = 0x0B,
	RESTART_ACK = 0x0C,
	WIN         = 0x0D,
	CHAT        = 0x0E,
};

/* ---------- protocol header ---------- */
#pragma pack(push, 1)
struct pkgheader {
	uint8_t  version;
	uint8_t  cmd;
	uint16_t length;
	uint32_t seq;
};
#pragma pack(pop)

/* ---------- parsed message (internal) ---------- */
struct netmsg {
	uint8_t  cmd;
	uint16_t length;
	uint8_t  payload[256];
};

/* ---------- payload structs ---------- */
struct movepkg  { uint8_t x; uint8_t y; };  /* x=col, y=row */
struct hellopkg { uint8_t color; };          /* chesstype value */

constexpr uint8_t PROTOCAL_VERSION = 1;


class circqueue {
private:
	static constexpr int buffer_size = 4096;
	uint8_t buffer[buffer_size];
	int front;
	int rear;
public:
	circqueue();
	bool write(uint8_t data[], int len);
	bool read(netmsg& dst);
	int  getstate(); 
	int  getlength();
	int  getremain();
};


class NetworkManager {
private:
	SOCKET connect_socket;
	netstate state;
	usertype role;
	bool wsa_started;

	circqueue rx_buffer;
	std::queue<netmsg> msg_queue;
	std::mutex queue_mutex;

	std::thread connect_thread;   /* runs bind/listen/accept or connect */
	std::thread recv_thread;      /* runs recv loop */
	bool recv_thread_running;

	/* background worker functions */
	void connectThreadFunc(const char* ip, int port, usertype role);
	void receiveThreadFunc();

	/* push parsed messages into the queue (thread-safe) */
	void pushMessage(const netmsg& msg);
public:
	NetworkManager();
	~NetworkManager();

	/* Start connecting. Returns immediately; the actual connect /
	 * accept runs on a background thread. Use getState() to poll. */
	bool init(const char* ip, int port, usertype role);

/**
 * @brief send one packet
 * @param command type of the pkg
 * @param payload data
 * @param payload_len length of data
 * @param seq sequence (default 0)
*/
	bool sendpacket(cmd command, const void* payload,uint16_t payload_len, uint32_t seq = 0);

	/* Pop one parsed message. Returns false if the queue is empty. */
	bool getpacket(netmsg& out_msg);

	netstate  getstate() const { return state; }
	usertype  getrole()  const { return role; }
	bool      isOnline() const { return state == netstate::online; }

	/* Signal the background threads to stop and release the socket. */
	void close();
};

#endif // NET_H
