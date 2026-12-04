#include "server.h"
#include <sys/stat.h>
#include <sys/file.h>

static const int kReadTimeoutMs  = -1;      // idle is fine, EOF is the exit signal
static const int kWriteTimeoutMs = 5000;
static const int kHandshakeMs    = 30000;

SocketServer::SocketServer(){
    rfd = -1;
    wfd = -1;
    isCreated = false;
    connected = false;
    readTimeoutMs = kReadTimeoutMs;
    memset(dir, 0, sizeof(dir));
    memset(token, 0, sizeof(token));
}

// Waits for the client to publish its capability token, then opens the FIFO
// pair. InitServer() calls Create/Bind/Listen in that order; with a FIFO
// channel only the first one does real work, the other two are no-ops kept so
// the daemon startup sequence stays unchanged.
bool SocketServer::Create() {
    if (!pmSelfDir(dir, sizeof(dir))) {
        return false;
    }

    // The app writes the token when it starts; wait for it. 300 * 100ms.
    bool haveToken = false;
    for (int attempt = 0; attempt < 300; ++attempt) {
        if (pmReadToken(dir, token) == 0) {
            haveToken = true;
            break;
        }
        usleep(100000);
    }
    if (!haveToken) {
        return false;
    }

    char inPath[512], outPath[512];
    if (!pmChannelPaths(dir, inPath, outPath, sizeof(inPath))) {
        return false;
    }

    rfd = pmOpenReadEnd(inPath);
    if (rfd < 0) {
        return false;
    }

    // One daemon per channel generation. A second instance on the same FIFO
    // inode exits here instead of competing for requests.
    if (flock(rfd, LOCK_EX | LOCK_NB) != 0) {
        Close();
        return false;
    }

    wfd = pmOpenWriteEnd(outPath, kHandshakeMs);
    if (wfd < 0) {
        Close();
        return false;
    }

    isCreated = true;
    return true;
}

bool SocketServer::Bind() {
    // Channel is already open; there is nothing to bind.
    return isCreated;
}

bool SocketServer::Listen() {
    return isCreated;
}

bool SocketServer::Accept() {
    // Capability handshake: the client must echo the token it published.
    char buf[64];
    readTimeoutMs = kHandshakeMs;
    size_t n = receive(buf, sizeof(buf));
    readTimeoutMs = kReadTimeoutMs;

    if (n != 32 || memcmp(buf, token, 32) != 0) {
        Close();
        return false;
    }

    // Token has served its purpose; do not leave it on disk.
    pmRemoveToken(dir);
    connected = true;
    return true;
}

int SocketServer::sendData(void *inData, size_t size) {
    int r = pmWriteFull(wfd, inData, size, kWriteTimeoutMs);
    if (r < 0) {
        Close();
        return 0;
    }
    return r;
}

bool SocketServer::send(void* inData, size_t size) {
    if (wfd < 0) return false;

    uint32_t length = htonl(static_cast<uint32_t>(size));
    if (sendData(&length, sizeof(uint32_t)) != (int) sizeof(uint32_t)) {
        return false;
    }
    return sendData(inData, size) == (int) size;
}

int SocketServer::recvData(void *outData, size_t size) {
    int r = pmReadFull(rfd, outData, size, readTimeoutMs);

    // 0 means the client closed its end: the app is gone, so exit cleanly
    // instead of lingering as a root process with no owner.
    if (r == 0) {
        Close();
        return 0;
    }
    if (r < 0) {
        Close();
        return 0;
    }
    return r;
}

size_t SocketServer::receive(void* outData, size_t maxLen) {
    uint32_t length = 0;

    if (recvData(&length, sizeof(length)) != (int) sizeof(length)) {
        return 0;
    }

    length = ntohl(length);

    if (length == 0 || length > maxLen || length > MAX_FRAME_SIZE) {
        Close();
        return 0;
    }

    if (recvData(outData, length) != (int) length) {
        return 0;
    }
    return length;
}

bool SocketServer::Close() {
    connected = false;
    if (wfd >= 0) {
        close(wfd);
        wfd = -1;
    }
    if (rfd >= 0) {
        close(rfd);
        rfd = -1;
    }
    return true;
}
