#include "client.h"
#include <sys/stat.h>

// A frame must arrive reasonably fast; a frozen daemon must not freeze the
// overlay thread forever.
static const int kReadTimeoutMs  = 5000;
static const int kWriteTimeoutMs = 3000;

SocketClient::SocketClient(){
    rfd = -1;
    wfd = -1;
    created = false;
    connected = false;
    readTimeoutMs = kReadTimeoutMs;
    memset(filesDir, 0, sizeof(filesDir));
    memset(token, 0, sizeof(token));
}

bool SocketClient::Create() {
    // A write to a FIFO whose daemon just died raises SIGPIPE, which would
    // kill the app process. Convert it to EPIPE and let send() fail instead.
    signal(SIGPIPE, SIG_IGN);

    // 1. Private dir + one random capability token per run.
    if (!pmAppFilesDir(filesDir, sizeof(filesDir))) {
        return false;
    }
    if (!pmRandomToken(token)) {
        return false;
    }

    char inPath[512], outPath[512];
    if (!pmChannelPaths(filesDir, inPath, outPath, sizeof(inPath))) {
        return false;
    }

    // 2. Fresh FIFO pair. A previous crashed run may have left a file whose
    //    inode nobody holds any more, so always recreate instead of reusing.
    Close();
    unlink(inPath);
    unlink(outPath);
    pmRemoveToken(filesDir);

    if (mkfifo(inPath, 0600) != 0) return false;
    if (mkfifo(outPath, 0600) != 0) {
        unlink(inPath);
        return false;
    }
    chmod(inPath, 0600);
    chmod(outPath, 0600);

    // 3. The reading end never blocks, even before the daemon connects.
    rfd = pmOpenReadEnd(outPath);
    if (rfd < 0) {
        Close();
        return false;
    }

    // 4. The daemon waits for this file before it opens the channel.
    if (!pmWriteToken(filesDir, token)) {
        Close();
        return false;
    }

    created = true;
    return true;
}

bool SocketClient::Connect() {
    char inPath[512], outPath[512];
    if (!pmChannelPaths(filesDir, inPath, outPath, sizeof(inPath))) {
        return false;
    }

    // The daemon needs a moment to start and open its end. Retry for ~15s.
    wfd = pmOpenWriteEnd(inPath, 15000);
    if (wfd < 0) {
        Close();
        return false;
    }

    // Capability handshake: only the process that wrote the token file can
    // open this channel with the right value.
    if (!this->send(token, 32)) {
        Close();
        return false;
    }

    connected = true;
    return true;
}

int SocketClient::sendData(void *inData, size_t size) {
    return pmWriteFull(wfd, inData, size, kWriteTimeoutMs);
}

bool SocketClient::send(void *inData, size_t size) {
    if (wfd < 0) return false;

    uint32_t length = htonl(static_cast<uint32_t>(size));
    if (sendData(&length, sizeof(uint32_t)) != (int) sizeof(uint32_t)) {
        return false;
    }
    return sendData(inData, size) == (int) size;
}

int SocketClient::recvData(void *outData, size_t size) {
    int r = pmReadFull(rfd, outData, size, readTimeoutMs);
    if (r == 0) {
        // Daemon went away: the FIFO writer closed, which is an explicit EOF.
        Close();
        return 0;
    }
    if (r < 0) {
        // Timeout or hard error. Treat both as a broken session.
        Close();
        return 0;
    }
    return r;
}

size_t SocketClient::receive(void *outData, size_t maxLen) {
    uint32_t length = 0;

    if (recvData(&length, sizeof(length)) != (int) sizeof(length)) {
        return 0;
    }

    length = ntohl(length);

    // Never trust the peer's length. A hostile local process could otherwise
    // make us write past the caller's Response buffer.
    if (length == 0 || length > maxLen || length > MAX_FRAME_SIZE) {
        Close();
        return 0;
    }

    if (recvData(outData, length) != (int) length) {
        return 0;
    }
    return length;
}

void SocketClient::Close() {
    connected = false;
    if (rfd >= 0) {
        close(rfd);
        rfd = -1;
    }
    if (wfd >= 0) {
        close(wfd);
        wfd = -1;
    }
}
