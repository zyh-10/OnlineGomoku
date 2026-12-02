#ifndef NET_H
#define NET_H

#include<cstdint>
using std::uint8_t;
using std::uint16_t;
using std::uint32_t;

enum class cmd :uint8_t {
	HELLO = 0x01,
	HELLO_ACK = 0x02,
	MOVE = 0x03,
	MOVE_ACK = 0x04,
	TAKEBACK = 0x05,
	TAKEBACK_ACK = 0x06,
	DRAW = 0x07,
	DRAW_ACK = 0x08,
	RESIGN = 0x09,
	RESIGN_ACK = 0x0A,
	RESTART = 0x0B,
	RESTART_ACK = 0x0C,
	WIN = 0x0D,
	CHAT = 0x0E,
};

#pragma pack(push, 1)
struct pkgheader {
	uint8_t version;
	uint8_t cmd;
	uint16_t length;
	uint32_t seq;
};
#pragma pack(pop)

struct netmsg {
	uint8_t cmd;
	uint16_t length;
	uint8_t payload[256];
};

struct movepkg {uint8_t x;uint8_t y;};
struct hellopkg {uint8_t color;};

constexpr uint8_t PROTOCAL_VERSION = 1;


enum class netstate { offline = 0, connecting, online };
enum class usertype { unknown = 0, server, client };



class circqueue {
private:
	static constexpr int buffer_size = 1024;
	uint8_t buffer[buffer_size];
	int front;
	int rear;
public:
	circqueue();
	bool write(uint8_t data[], int len);
	bool read(netmsg& dst);
	int getstate();
	int getlength();
	int getremain();

};

extern usertype user;
extern netstate net;

/*
* @return state of initialization
* @retval false--->fail
* @retval true--->success
*/
bool init_network(const char* ip, int port, usertype role);
bool send_packet(cmd command, const void* payload, uint16_t payload_len, uint32_t seq = 0);
bool get_network_packet(netmsg& out_msg);
void close_network();

#endif

