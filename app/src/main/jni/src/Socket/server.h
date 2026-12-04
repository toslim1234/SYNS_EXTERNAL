#ifndef TCP_SOCKET_SERVER_H
#define TCP_SOCKET_SERVER_H


#include "Const.h"
#include "Handshake.h"
#include "Chan.h"

class SocketServer {
public:
    int rfd;        // app   -> daemon
    int wfd;        // daemon -> app
    bool isCreated;
    bool connected;

    char dir[512];
    char token[33];

    SocketServer();

    bool Create();
    bool Accept();
    bool Bind();
    bool Listen();
    bool Close();

    int sendData(void *inData, size_t size);
    bool send(void* inData, size_t size);

    int recvData(void *outData, size_t size);
    size_t receive(void* outData, size_t maxLen);

private:
    int readTimeoutMs;
};


#endif
