/* WinSock2.h MUST be included before any header that pulls in
 * Windows.h (otherwise we get winsock v1 redefinition errors). */
#include <WinSock2.h>
#include <WS2tcpip.h>
#include "net.h"
#include <cstring>    // memset, memcpy
#include <iostream>
#pragma comment(lib, "ws2_32.lib")

/* ============================================================
 *  circqueue
 * ============================================================ */
circqueue::circqueue() {
	memset(buffer, 0, buffer_size);
	front = 0;
	rear  = 0;
}

int circqueue::getlength() {
	return (rear - front + buffer_size) % buffer_size;
}

int circqueue::getremain() {
	return (buffer_size - getlength() - 1);
}

/*
 * @return state of the buffer
 * @retval 0 full
 * @retval 1 empty
 * @retval 2 have data
 */
int circqueue::getstate() {
	if (((rear + 1) % buffer_size) == front) return 0;   /* full  */
	else if (front == rear)                       return 1;   /* empty */
	else                                          return 2;   /* data  */
}

bool circqueue::write(uint8_t data[], int len) {
	if (!getstate())           return false;   /* full               */
	if (len > getremain())     return false;   /* not enough space   */
	for (int i = 0; i < len; i++) {
		rear = (rear + 1) % buffer_size;
		buffer[rear] = data[i];
	}
	return true;
}

bool circqueue::read(netmsg& dst) {
	if (getstate() == 1)                  return false;  /* empty        */
	if (getlength() < sizeof(pkgheader))  return false;  /* no full hdr  */

	/* --- parse the header --- */
	pkgheader header;
	int first_headerdata = (front + 1) % buffer_size;
	if ((buffer_size - first_headerdata) >= (int)sizeof(pkgheader)) {
		memcpy(&header, buffer + first_headerdata, sizeof(pkgheader));
	} else {
		/* truncated across the ring boundary */
		int part1 = buffer_size - first_headerdata;
		int part2 = sizeof(pkgheader) - part1;
		memcpy(&header, buffer + first_headerdata, part1);
		memcpy((uint8_t*)&header + part1, buffer, part2);
	}

	/* validate */
	header.length = ntohs(header.length);   /* net -> host byte order */
	int total_len = sizeof(pkgheader) + header.length;
	if (header.length > sizeof(dst.payload)) {
		front = rear = 0;                   /* protect the buffer */
		return false;                       /* packet too large   */
	}
	if (getlength() < total_len) return false;  /* not a full packet yet */

	/* --- copy the payload (may also wrap) --- */
	dst.cmd    = header.cmd;
	dst.length = header.length;
	int first_bodydata = (first_headerdata + sizeof(pkgheader)) % buffer_size;
	if (dst.length > 0) {
		if (buffer_size - first_bodydata >= dst.length) {
			memcpy(dst.payload, buffer + first_bodydata, dst.length);
		} else {
			int body_part1 = buffer_size - first_bodydata;
			int body_part2 = dst.length - body_part1;
			memcpy(dst.payload, buffer + first_bodydata, body_part1);
			memcpy(dst.payload + body_part1, buffer, body_part2);
		}
	}
	/* advance front past this whole packet */
	front = (front + total_len) % buffer_size;
	return true;
}

/* ============================================================
 *  NetworkManager
 * ============================================================ */
NetworkManager::NetworkManager()
	: connect_socket(INVALID_SOCKET)
	, state(netstate::offline)
	, role(usertype::unknown)
	, wsa_started(false)
	, recv_thread_running(false)
{
}

NetworkManager::~NetworkManager() {
	close();
}

/* Start connecting on a background thread. Returns immediately. */
bool NetworkManager::init(const char* ip, int port, usertype role) {
	this->role = role;

	/* init WinSock once */
	WSADATA wsaData;
	if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {//use winsock 2.2,success->0
		std::cout << "WSAStartup fail" << std::endl;
		return false;
	}
	wsa_started = true;
	state = netstate::connecting;

	/* launch the connect thread (detached - one-shot) */
	connect_thread = std::thread(&NetworkManager::connectThreadFunc, this, ip, port, role);
	connect_thread.detach();//run background
	return true;
}

/**
 * @brief background connect function 
 * @brief server ---> bind/listen/accept
 * @brief client ---> connect
 * @brief success ---> state=online + starts the receive thread
*/
void NetworkManager::connectThreadFunc(const char* ip, int port, usertype role) {
	/* create socket */
	connect_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);//TCP/IP,IPv4
	if (connect_socket == INVALID_SOCKET) {
		std::cout << "socket() fail" << std::endl;
		state = netstate::offline;
		return;
	}

	/* prepare address */
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port   = htons(port);
	if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
		std::cout << "Invalid IP address format: " << ip << std::endl;
		closesocket(connect_socket);
		connect_socket = INVALID_SOCKET;
		state = netstate::offline;
		return;
	}

	if (role == usertype::server) {
		/* server: bind + listen + accept */
		if (bind(connect_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
			std::cout << "Bind fail" << std::endl;
			closesocket(connect_socket);
			connect_socket = INVALID_SOCKET;
			state = netstate::offline;
			return;
		}
		listen(connect_socket, 1);//allow 1 client to connect
		std::cout << "Server: waiting for client..." << std::endl;

		SOCKET client_socket = accept(connect_socket, nullptr, nullptr);
		if (client_socket == INVALID_SOCKET) {
			/* accept was interrupted (close() called) */
			closesocket(connect_socket);
			connect_socket = INVALID_SOCKET;
			if (state == netstate::connecting) state = netstate::offline;
			return;
		}
		closesocket(connect_socket);      /* close the listen socket */
		connect_socket = client_socket;   /* switch to the client socket */
	} else {
		/* client: connect */
		if (connect(connect_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
			std::cout << "fail to connect to server" << std::endl;
			closesocket(connect_socket);
			connect_socket = INVALID_SOCKET;
			state = netstate::offline;
			return;
		}
	}

	state = netstate::online;
	std::cout << "connected" << std::endl;

	/* start the receive thread */
	recv_thread = std::thread(&NetworkManager::receiveThreadFunc, this);
	recv_thread.detach();
	recv_thread_running = true;
}

/** 
 * @brief background recv loop 
 * @brief writes raw bytes into rx_buffer+parses -> complete packets and pushes them into msg_queue. 
*/
void NetworkManager::receiveThreadFunc() {
	uint8_t temp_buffer[512];
	while (state == netstate::online) {
		int bytes = recv(connect_socket, (char*)temp_buffer, sizeof(temp_buffer), 0);
		if (bytes > 0) {
			if (!rx_buffer.write(temp_buffer, bytes)) {
				std::cout << "rx buffer full, data dropped" << std::endl;
			}
			netmsg msg;
			while (rx_buffer.read(msg)) {
				pushMessage(msg);
			}
		} else if (bytes == 0) {
			/* peer closed the connection gracefully */
			std::cout << "disconnected" << std::endl;
			state = netstate::offline;
			break;
		} else {
			/* SOCKET_ERROR */
			int err = WSAGetLastError();
			if (err != WSAESHUTDOWN && err != WSAENOTSOCK && err != WSAEINTR) {
				std::cout << "recv error: " << err << std::endl;
			}
			state = netstate::offline;
			break;
		}
	}
	recv_thread_running = false;
}

void NetworkManager::pushMessage(const netmsg& msg) {
	std::lock_guard<std::mutex> lock(queue_mutex);
	//automatically use queue_mutex.lock()
	//when go out of the domain -> automatically use queue_mutex.unlock()
	//if others use the queue -> wait until usable
	//if manually use lock and unlock,the error happening in push will skip the unlock stage -> permanent lock
	msg_queue.push(msg);
}

/**
 * @brief send one packet
 * @param command:type of the pkg
 * @param payload:data
 * @param payload_len:length of data
 * @param seq:sequence (default 0)
*/
bool NetworkManager::sendpacket(cmd command, const void* payload,
                                uint16_t payload_len, uint32_t seq) {
	if (state != netstate::online) return false;

	size_t total_len = sizeof(pkgheader) + payload_len;
	uint8_t* send_buf = new uint8_t[total_len];

	pkgheader header;
	header.version = PROTOCAL_VERSION;
	header.cmd     = (uint8_t)command;
	header.length  = htons(payload_len);
	header.seq     = htonl(seq);

	memcpy(send_buf, &header, sizeof(pkgheader));
	if (payload_len > 0 && payload != nullptr) {
		memcpy(send_buf + sizeof(pkgheader), payload, payload_len);
	}

	int ret = send(connect_socket, (const char*)send_buf, (int)total_len, 0);
	delete[] send_buf;
	return ret != SOCKET_ERROR;
}

/** 
 * @brief pop one message from the queue 
*/
bool NetworkManager::getpacket(netmsg& out_msg) {
	std::lock_guard<std::mutex> lock(queue_mutex);
	if (msg_queue.empty()) return false;
	out_msg = msg_queue.front();
	msg_queue.pop();
	return true;
}

/**
 * @brief stop background threads and release the socket
*/
void NetworkManager::close() {
	if (state != netstate::offline) {
		state = netstate::offline;   /* tell threads to stop */
	}
	if (connect_socket != INVALID_SOCKET) {
		shutdown(connect_socket, SD_BOTH);
		closesocket(connect_socket);
		connect_socket = INVALID_SOCKET;
	}
	if (wsa_started) {
		WSACleanup();
		wsa_started = false;
	}
	std::cout << "network closed" << std::endl;
}
