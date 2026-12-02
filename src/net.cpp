#include "net.h"
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <queue>
#include <mutex>
#include <thread>
#include <iostream>
#pragma comment(lib, "ws2_32.lib")

usertype user = usertype::unknown;
netstate net = netstate::offline;

std::queue<netmsg> msg_queue;
std::mutex queue_mutex;

SOCKET connect_socket = INVALID_SOCKET;

circqueue global_buffer;
// circulate buffer definition
circqueue::circqueue() {
	memset(buffer, 0, buffer_size);
	front = 0;
	rear = 0;
}

int circqueue::getlength() {
	return (rear - front + buffer_size) % buffer_size;
}

int circqueue::getremain() {
	return (buffer_size - getlength() -1);
}

/*
* @return state of the buffer
* @retval 0 full
* @retval 1 empty
* @retval 2 have data
*/
int circqueue::getstate() {
	if (((rear + 1) % buffer_size) == front) return 0;
	else if (front == rear)return 1;
	else return 2;
}

bool circqueue::write(uint8_t data[], int len) {
	if (!getstate())return false;//full
	if (len > getremain())return false;//not enough space
	for (int i = 0;i < len;i++) {
		rear = (rear + 1) % buffer_size;
		buffer[rear] = data[i];
	}
	return true;
}

bool circqueue::read(netmsg& dst) {
	if (getstate() == 1)return false;//buffer is void
	else if (getlength() < sizeof(pkgheader))return false;//there isn't enough data

	//parse the header
		//copy the header data
	pkgheader header;
	int first_headerdata = (front + 1) % buffer_size;
	if ((buffer_size - first_headerdata) >= sizeof(pkgheader)) {
		memcpy(&header, buffer + first_headerdata, sizeof(pkgheader));
	}
	else {
		//truncate
		int hearder_part1 = buffer_size - first_headerdata;
		int hearder_part2 = sizeof(pkgheader) - hearder_part1;	
		memcpy(&header, buffer + first_headerdata, hearder_part1);
		//attention:there is an offset in header,so we need to transform the type of pointer
		memcpy((uint8_t*)&header + hearder_part1, buffer, hearder_part2);
	}
		//check
	header.length = ntohs(header.length);// transform byte seq:net to host(short)
	int total_len = sizeof(pkgheader) + header.length;
	if (header.length > sizeof(dst.payload)) {
		front = rear = 0;//protect the buffer
		return false;//the pkg is too large
	}
	else if (getlength() < total_len)return false;//this isn't a full pkg

	//copy the data
	dst.cmd = header.cmd;
	dst.length = header.length;
	int fisrt_bodydata = (first_headerdata + sizeof(pkgheader))%buffer_size;
	if (dst.length > 0) {
		if (buffer_size - fisrt_bodydata >= dst.length) {
			memcpy(dst.payload, buffer + fisrt_bodydata, dst.length);
		}
		else {
			int body_part1 = buffer_size - fisrt_bodydata;
			int body_part2 = dst.length - body_part1;
			memcpy(dst.payload, buffer + fisrt_bodydata, body_part1);
			memcpy(dst.payload+body_part1, buffer, body_part2);
		}
	}
	//the movemont of front must outside the judgement of dst.length
	//if not,the command without body will not move this pointer
	//catastrophe!!!
	front = (front + total_len) % buffer_size;
	return true;
}


// receive thread function
void receive_thread_fcn() {
	uint8_t temp_buffer[512];
	while (net == netstate::online) {
		int bytes_received = recv(connect_socket, (char*)temp_buffer, sizeof(temp_buffer), 0);
		if (bytes_received > 0) {
			if (global_buffer.write(temp_buffer, bytes_received) == false) {
				std::cout << "data dropped\n";
			};
			netmsg msg;
			while (global_buffer.read(msg)) {
				std::lock_guard<std::mutex> lock(queue_mutex);
				msg_queue.push(msg);
			}
		}
		else if (bytes_received == 0) {
			std::cout << "you're offline" << std::endl;
			net = netstate::offline;
			break;
		}
		else {
			std::cout << "error" << std::endl;
			net = netstate::offline;
			break;
		}
	}
}

bool init_network(const char* ip, int port, usertype role) {
	user = role;
	//create net
	WSADATA wsaData;
	if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {//2.2version
		std::cout << "WSAStartup fail" << std::endl;
		return false;
	}
	//create socket
	connect_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);//IPv4,TCP
	if (connect_socket == INVALID_SOCKET) return false;
	//prepare address
	sockaddr_in addr;
	addr.sin_family = AF_INET;//IPv4
	addr.sin_port = htons(port);
	if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
		std::cout << "Invalid IP address format: " << ip << std::endl;
		return false; // intercept invalid ip
	}	
	if (role == usertype::server) {
		// server：bind,listen,connect
		if (bind(connect_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
			std::cout << "Bind fail" << std::endl;
			return false;
		}
		listen(connect_socket, 1);//wait for one client
		std::cout << "wait for client..." << std::endl;

		//attention:the previous connect socket can't be used,we need to close it
		SOCKET client_socket = accept(connect_socket, nullptr, nullptr);
		if (client_socket == INVALID_SOCKET) return false;

		closesocket(connect_socket);      // close listen socket
		connect_socket = client_socket;   // transform to connect socket
	}
	else {
		// client：connect to server
		if (connect(connect_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
			std::cout << "fail to connect to server" << std::endl;
			return false;
		}
	}

	net = netstate::online;
	std::cout << "connected" << std::endl;

	// start back thread and detach it
	std::thread recv_thread(receive_thread_fcn);
	recv_thread.detach();

	return true;
}

bool send_packet(cmd command, const void* payload, uint16_t payload_len, uint32_t seq) {
	if (net != netstate::online) return false;

	//use unsigned int size_t to receive the total length to prevent overflow
	size_t total_len = sizeof(pkgheader) + payload_len;
	uint8_t* send_buf = new uint8_t[total_len];

	pkgheader header;
	header.version = PROTOCAL_VERSION;
	header.cmd = (uint8_t)command;
	header.length = htons(payload_len); // transform to net seq --->big endian(short 2B)
	header.seq = htonl(seq);            // transform to net seq --->big endian(long 4B)

	memcpy(send_buf, &header, sizeof(pkgheader));
	if (payload_len > 0 && payload != nullptr) {
		memcpy(send_buf + sizeof(pkgheader), payload, payload_len);
	}

	int ret = send(connect_socket, (const char*)send_buf, total_len, 0);
	delete[] send_buf;

	return ret != SOCKET_ERROR;
}

bool get_network_packet(netmsg& out_msg) {
	std::lock_guard<std::mutex> lock(queue_mutex);
	if (msg_queue.empty()) return false;

	out_msg = msg_queue.front();
	msg_queue.pop();
	return true;
}

void close_network() {
	if (net == netstate::online) {
		net = netstate::offline; // inform thread to quit
		shutdown(connect_socket, SD_BOTH);
		closesocket(connect_socket);
		connect_socket = INVALID_SOCKET;
	}
	WSACleanup();
	std::cout << "the net is closed" << std::endl;
}