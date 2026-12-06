SocketClient client;

#define maxplayerCount 200

int startClient();
bool isConnected();
void stopClient();
bool initServer();
bool stopServer();

enum Mode {
    InitMode = 1,
    HackMode = 2,
    StopMode = 98,
    EspMode = 99,
};

struct Request {
    int Mode;
    bool m_IsOn;
    int value;
    int ScreenWidth;
    int ScreenHeight;
    float fvalue;   // float payload for sliders (FOV, distance, speed)
};

struct PlayerData {
    Vector3 Head;
    Vector3 Toe;
    bool IsCaido;
    float Distancia;
    int Health;
    bool Name;
    char PlayerName[64];
};

struct Response {
    bool Success;
    int PlayerCount;
    // Diagnostic payload. Stage is the deepest pointer-chain level the daemon
    // reached; Probe holds the raw values at each link so a broken offset is
    // visible on screen without a logcat. Remove both once offsets are locked.
    int Stage;
    uintptr_t Probe[12];
    PlayerData Players[maxplayerCount];
};

int startClient(){
    client = SocketClient();
    if (!client.Create()) {
        return -1;
    }
    if (!client.Connect()) {
        return -1;
    }
    if (!initServer()) {
        return -1;
    }
    return 0;
}

bool isConnected(){
    return client.connected;
}

void stopClient() {
    if(client.created && isConnected()){
        stopServer();
        client.Close();
    }
}

bool initServer() {
    Request request{Mode::InitMode, true, 0};
    int code = client.send((void*) &request, sizeof(request));
    if(code > 0) {
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if(length > 0) {
            return response.Success;
        }
    }
    return false;
}

bool stopServer() {
    Request request{Mode::StopMode};
    int code = client.send((void*) &request, sizeof(request));
    if(code > 0) {
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if(length > 0) {
            return response.Success;
        }
    }
    return false;
}

void SendBool(int32_t number, bool ftr) {
    Request request{number, ftr};
    int code = client.send((void*) &request, sizeof(request));
    if (code > 0) {
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if (length > 0) {
            ;
        }
    }
}

void SendFloat(int32_t number, float very) {
    Request request{number, true, static_cast<int>(very), 0, 0, very};
    float code = client.send((void*) &request, sizeof(request));
    if (code > 0) {
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if (length > 0) {
            return;
        }
    }
}

// ADDED: SendInt function for aimbot type
void SendInt(int32_t number, int value) {
    Request request{number, true, value};
    int code = client.send((void*) &request, sizeof(request));
    if (code > 0) {
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if (length > 0) {
            return;
        }
    }
}

Response getData(int screenWidth, int screenHeight){
    Request request{Mode::EspMode, true, 0, screenWidth, screenHeight};
    int code = client.send((void*) &request, sizeof(request));
    if(code > 0){
        Response response{};
        size_t length = client.receive(&response, sizeof(response));
        if(length > 0){
            return response;
        }
    }
    Response response{false, 0};
    return response;
}