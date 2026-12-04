#ifndef TCP_SOCKET_CLIENT_H
#define TCP_SOCKET_CLIENT_H
#include "Const.h"
#include "Handshake.h"
#include "Chan.h"

class SocketClient {
public:
    int rfd;    // daemon -> app
    int wfd;    // app   -> daemon
    bool created, connected;

    char filesDir[512];
    char token[33];

    SocketClient();

    bool Create();
    bool Connect();
    void Close();

    int sendData(void *inData, size_t size);
    bool send(void* inData, size_t size);

    int recvData(void *outData, size_t size);
    size_t receive(void* outData, size_t maxLen);

private:
    int readTimeoutMs;
};

#endif
