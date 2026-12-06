#include <pthread.h>
#include <jni.h>
#include <src/Socket/client.h>
#include "src/Includes/obfuscate.h"
#include <sys/stat.h>
#include <src/Widgets/ImportWidgets.h>
#include <src/Includes/http.h>
#include "src/Unity/Vector3.hpp"
#include "src/Unity/Vector2.hpp"
#include "src/Unity/Unity.h"
#include "src/Unity/ESP.h"
#include "Includes/Logger.h"
#include "Includes/Utils.h"
#include "src/Widgets/Methods.h"
#include <cmath>

#include "Client.h"
#include "BooleanClient.h"

#include <curl/curl.h>
#include "src/Includes/json.h" 
using json = nlohmann::json;

struct MemoryChunk {
    char *memory;
    size_t size;
};

static size_t WriteMemoryCallback(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct MemoryChunk *mem = (struct MemoryChunk *)userp;
    char *ptr = (char *)realloc(mem->memory, mem->size + realsize + 1);
    if (!ptr) return 0;
    mem->memory = ptr;
    memcpy(&(mem->memory[mem->size]), contents, realsize);
    mem->size += realsize;
    mem->memory[mem->size] = 0;
    return realsize;
}

std::string XOR_decryption(std::string value, std::string key) {
    std::string text = "";
    int klen = key.length();
    for (int v = 0; v < value.length(); v++) {
        text += value[v] ^ key[v % klen];
    }
    return text;
}

std::string get_Key_From_Public(std::string publicKey) {
    if (publicKey.length() < 98) return "000000000";
    std::string keyDes = "";
    keyDes += publicKey[58 - 1];
    keyDes += publicKey[62 - 1];
    keyDes += publicKey[10 - 1];
    keyDes += publicKey[47 - 1];
    keyDes += publicKey[20 - 1];
    keyDes += publicKey[33 - 1];
    keyDes += publicKey[87 - 1];
    keyDes += publicKey[98 - 1];
    keyDes += publicKey[14 - 1];
    return keyDes;
}

#define game_package OBFUSCATE("com.dts.freefiremax")
#define LibBypass OBFUSCATE("libanogs.so")

struct {
    bool connectClient = false;
    std::string server_msg = "Waiting..."; 
    std::string expiry_date = "N/A";
} Connection;

// Player counting system
struct PlayerCounts {
    int alivePlayers = 0;
    bool showCounts = false;  // Default OFF
} playerStats;

// SINGLE GLOBAL VARIABLE
bool showFOVCircle = false;

ESP espOverlay;

// Function to draw FOV circle with proper positioning
void DrawFOVCircle(ESP esp, float fov, Color color) {
    if (fov <= 0) return;
    
    auto screenHeight = esp.getHeight();
    auto screenWidth = esp.getWidth();
    
    // Get screen center
    float centerX = screenWidth / 2.0f;
    float centerY = screenHeight / 2.0f;
    
    // Apply FOV offsets for crosshair alignment
    // For Free Fire Max, the crosshair is offset to the left
    // Default values to align with crosshair (adjust as needed)
    centerX += pEspPlayer.fovOffsetX;
    centerY += pEspPlayer.fovOffsetY;
    
    // Calculate radius based on FOV
    float radius = (fov / 360.0f) * 350.0f + 120.0f;
    
    // Draw the FOV circle
    Vector2 centerPos(centerX, centerY);
    esp.DrawCircle(color, 2.5f, centerPos, radius);
    
    // Draw crosshair lines at center
    float crossSize = 25.0f;
    esp.DrawLine(color, 2.0f, 
                 Vector3(centerX - crossSize, centerY, 0), 
                 Vector3(centerX + crossSize, centerY, 0));
    esp.DrawLine(color, 2.0f, 
                 Vector3(centerX, centerY - crossSize, 0), 
                 Vector3(centerX, centerY + crossSize, 0));
    
    // Draw a small dot at the center for precise alignment
    esp.DrawFilledRect(Color(255, 255, 255, 200), Vector3(centerX - 2, centerY - 2, 0), 4, 4);
}

// Function to display player count - BIG GREEN NUMBER
void DrawPlayerCounts(ESP esp) {
    // Only show if toggle is ON
    if (!Actived.activar) return;
    if (!playerStats.showCounts) return;
    
    auto screenWidth = esp.getWidth();
    auto screenHeight = esp.getHeight();
    
    auto response = getData(screenWidth, screenHeight);
    if (!response.Success) return;
    
    // Count alive players
    playerStats.alivePlayers = 0;
    for (int i = 0; i < response.PlayerCount; i++) {
        auto player = response.Players[i];
        if (!player.IsCaido) {
            playerStats.alivePlayers++;
        }
    }
    
    // Display position - TOP CENTER
    float centerX = screenWidth / 2.0f;
    float startY = 50.0f;
    float fontSize = 64.0f;
    
    char buffer[16];
    
    // Check if alive players are 0 or less
    if (playerStats.alivePlayers <= 0) {
        sprintf(buffer, "SAFE");
    } else {
        sprintf(buffer, "%d", playerStats.alivePlayers);
    }
    
    // Black shadow for readability
    esp.DrawText(Color(0, 0, 0, 220), buffer, Vector2(centerX - 3, startY - 3), fontSize);
    esp.DrawText(Color(0, 0, 0, 220), buffer, Vector2(centerX + 3, startY + 3), fontSize);
    esp.DrawText(Color(0, 0, 0, 220), buffer, Vector2(centerX - 3, startY + 3), fontSize);
    esp.DrawText(Color(0, 0, 0, 220), buffer, Vector2(centerX + 3, startY - 3), fontSize);
    
    // Big green number or SAFE text
    esp.DrawText(Color(0, 255, 0, 255), buffer, Vector2(centerX, startY), fontSize);
}

void DrawESP(ESP esp) {
    auto screenHeight = esp.getHeight();
    auto screenWidth = esp.getWidth();
    
    if (!isConnected()) {
        // DIAGNOSTIC: daemon never connected (FIFO/handshake failed).
        esp.DrawText(Color(255, 60, 60, 255), "DBG: daemon not connected",
                      Vector2(20, 120), 26.0f);
        return;
    }

    // --- DRAW PLAYER COUNT ---
    DrawPlayerCounts(esp);

    // --- FOV CIRCLE ---
    if (Actived.activar && pPlayer.aimbot && showFOVCircle && pPlayer.AimFov > 0) {
        DrawFOVCircle(esp, pPlayer.AimFov, pEspPlayer.espColor);
    }

    auto response = getData(screenWidth, screenHeight);

    // DIAGNOSTIC: pointer-chain dump. Stage = deepest link reached
    // (-1 master off, 0 facade null, 1..11 chain). Probe[0..11] hold the raw
    // values so a wrong offset is identifiable from one screenshot:
    //   P0 lib  P1..P3 elf1/2/3  P4 facade  P5 P2
    //   P6 Read(P2+0x0)  P7 Read(P2+0x8)  P8 BaseGame
    //   P9 m_Match  P10 localPlayer  P11 dictionary
    // Remove this block once the offsets are confirmed on-device.
    if (!Actived.activar) {
        esp.DrawText(Color(255, 170, 0, 255), "DBG: 'Enable Functions' is OFF",
                      Vector2(20, 120), 24.0f);
    } else if (response.PlayerCount <= 0) {
        char l0[128], l1[128], l2[128], l3[128];
        snprintf(l0, sizeof(l0), "DBG st=%d lib=%lx", response.Stage,
                 (unsigned long)response.Probe[0]);
        snprintf(l1, sizeof(l1), "elf %lx %lx %lx",
                 (unsigned long)response.Probe[1], (unsigned long)response.Probe[2],
                 (unsigned long)response.Probe[3]);
        snprintf(l2, sizeof(l2), "fac=%lx P2=%lx 0=%lx 8=%lx",
                 (unsigned long)response.Probe[4], (unsigned long)response.Probe[5],
                 (unsigned long)response.Probe[6], (unsigned long)response.Probe[7]);
        snprintf(l3, sizeof(l3), "B=%lx M=%lx L=%lx D=%lx",
                 (unsigned long)response.Probe[8], (unsigned long)response.Probe[9],
                 (unsigned long)response.Probe[10], (unsigned long)response.Probe[11]);
        Color dc(255, 60, 60, 255);
        esp.DrawText(dc, l0, Vector2(20, 120), 22.0f);
        esp.DrawText(dc, l1, Vector2(20, 146), 22.0f);
        esp.DrawText(dc, l2, Vector2(20, 172), 22.0f);
        esp.DrawText(dc, l3, Vector2(20, 198), 22.0f);
    }

    if (!response.Success || response.PlayerCount <= 0) return;

    float globalThickness = 2.0f;

    for (int i = 0; i < response.PlayerCount; i++) {
        auto player = response.Players[i];
        
        if (player.Head == Vector3::Zero() || player.Toe == Vector3::Zero()) continue;
        if (!Actived.activar) continue;

        float distance = player.Distancia;
        if (distance < 0.1f || distance > 150.0f) continue;

        float finalX = player.Head.X + pEspPlayer.offsetX - pEspPlayer.offsetY; 
        float headY = player.Head.Y;
        float toeY = player.Toe.Y;

        float headToFeetHeight = std::abs(toeY - headY);
        float boxHeight = headToFeetHeight * 1.15f; 
        float width = boxHeight * 0.48f;
        
        float boxY = headY - (boxHeight * 0.12f);
        float boxX = finalX - (width / 2.0f);

        Color currentBoxColor = player.IsCaido ? Color(255, 200, 0, 255) : pEspPlayer.espColor;
        Color strokeColor = Color(0, 0, 0, 255);
        
        if (pEspPlayer.espLinha) {
            Vector3 lineStart, lineEnd;
            if (pEspPlayer.lineType == LINE_TOP)
                lineStart = Vector3(screenWidth / 2, 0, 0);
            else if (pEspPlayer.lineType == LINE_CENTER)
                lineStart = Vector3(screenWidth / 2, screenHeight / 2, 0);
            else
                lineStart = Vector3(screenWidth / 2, screenHeight, 0);

            float boxCenterX = boxX + (width * 0.5f);
            lineEnd = (pEspPlayer.lineType == LINE_BOTTOM)
                ? Vector3(boxCenterX, boxY + boxHeight, 0)
                : Vector3(boxCenterX, boxY, 0);

            esp.DrawLine(currentBoxColor, globalThickness, lineStart, lineEnd);
        }

        if (pEspPlayer.espCaixa) {
            Rect playerRect(boxX, boxY, width, boxHeight);
            if (pEspPlayer.boxType == BOX_FILLED || pEspPlayer.boxType == BOX_ROUNDED) {
                Color fill = currentBoxColor; 
                fill.a = 70;
                esp.DrawFilledRect(fill, Vector3(boxX, boxY, 0), width, boxHeight);
            }
            if (pEspPlayer.boxType == BOX_CORNER) 
                esp.DrawBox4Line(boxX, boxY, width, boxHeight, currentBoxColor, globalThickness);
            else 
                esp.DrawBox(currentBoxColor, globalThickness, playerRect);
        }

        if (pEspPlayer.espHealth && player.Health > 0) {
            float hBarW = (distance > 80.0f) ? 3.0f : 4.5f; 
            float hBarX = boxX - (hBarW + 5);
            float healthPercentage = (player.Health > 100) ? 100.0f : (float)player.Health;
            
            esp.DrawFilledRect(Color(50, 50, 50, 150), Vector3(hBarX, boxY, 0), hBarW, boxHeight);
            esp.DrawVerticalHealthBar(Vector2(hBarX, boxY), boxHeight, 100.0f, healthPercentage, hBarW, false);
        }

        if (pEspPlayer.espName || pEspPlayer.espDistance) {
            char displayInfo[64];
            
            if (player.IsCaido) {
                if (pEspPlayer.espName && pEspPlayer.espDistance) {
                    sprintf(displayInfo, "%s [%dm] [K]", player.PlayerName, (int)distance);
                } else if (pEspPlayer.espName) {
                    sprintf(displayInfo, "%s [K]", player.PlayerName);
                } else {
                    sprintf(displayInfo, "[%dm] [K]", (int)distance);
                }
            } else {
                if (pEspPlayer.espName && pEspPlayer.espDistance) {
                    sprintf(displayInfo, "%s [%dm]", player.PlayerName, (int)distance);
                } else if (pEspPlayer.espName) {
                    sprintf(displayInfo, "%s", player.PlayerName);
                } else {
                    sprintf(displayInfo, "[%dm]", (int)distance);
                }
            }

            float fSize = 12.0f;
            float textY = boxY - fSize - 4;
            
            if (finalX > 5 && finalX < (screenWidth - 5)) {
                esp.DrawText(strokeColor, displayInfo, Vector2(finalX - 1, textY - 1), fSize); 
                esp.DrawText(currentBoxColor, displayInfo, Vector2(finalX, textY), fSize);
            }
        }
    }
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bluesync_service_Floater_Functions(JNIEnv *env, jclass clazz) {
    Widget widget = Widget(env);

    widget.Category(OBFUSCATE("Memory Menu"));
    widget.Switch(OBFUSCATE("Enable Functions"), 1);
    widget.Switch(OBFUSCATE("Aim External"), 6);    
    widget.Switch(OBFUSCATE("Aimbot"), 2);
    widget.SeekBar(OBFUSCATE("Aim Fov"), 0, 360, OBFUSCATE(""), 9);
    widget.SeekBar(OBFUSCATE("Aimbot Type"), 0, 1, OBFUSCATE("Head/Body"), 28);
    widget.Switch(OBFUSCATE("Silent Aim"), 29);
    widget.SeekBar(OBFUSCATE("Silent Mode"), 0, 2, OBFUSCATE("Body/Smart/Head"), 36);
    
    widget.Category(OBFUSCATE("Brutal Menu"));
    widget.Switch(OBFUSCATE("Fast Reload"), 33);
   // widget.Switch(OBFUSCATE("Rapid Fire"), 40);
    widget.Switch(OBFUSCATE("Spin Bot"), 41);
    widget.SeekBar(OBFUSCATE("Spin Speed"), 1, 100, OBFUSCATE(""), 42);
 //   widget.Switch(OBFUSCATE("Aim Magnet"), 35);
      
    widget.Category(OBFUSCATE("Esp Menu"));
    widget.Switch(OBFUSCATE("Draw Line"), 11);
    widget.Switch(OBFUSCATE("Draw Box"), 12);
    widget.Switch(OBFUSCATE("Draw Distance"), 13);
    widget.Switch(OBFUSCATE("Draw Health"), 19);
    widget.Switch(OBFUSCATE("Show FOV Circle"), 27);
    widget.Switch(OBFUSCATE("Show Player Count"), 37);
    
    widget.Category(OBFUSCATE("Esp Config"));
    widget.SeekBar(OBFUSCATE("Esp Glitch Fix"), 0, 60, OBFUSCATE(""), 23);
    widget.SeekBar(OBFUSCATE("ESP Color"), 0, 9, OBFUSCATE("Color"), 16);
    widget.SeekBar(OBFUSCATE("Box Type"), 0, 3, OBFUSCATE("BoxType"), 17);
    widget.SeekBar(OBFUSCATE("Line Type"), 0, 2, OBFUSCATE("LineType"), 18);
    
    widget.Category(OBFUSCATE("FOV Position"));
    widget.SeekBar(OBFUSCATE("FOV X Offset"), -200, 200, OBFUSCATE("X"), 38);
    widget.SeekBar(OBFUSCATE("FOV Y Offset"), -200, 200, OBFUSCATE("Y"), 39);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bluesync_service_Floater_ChangesID(JNIEnv *env, jclass clazz, jint id, jint value) {
    switch (id) {
        case 1: Actived.activar = !Actived.activar; SendBool(3, Actived.activar); break;
        case 2: pPlayer.aimbot = !pPlayer.aimbot; SendBool(5, pPlayer.aimbot); break;
        case 3: pPlayer.fovawm = !pPlayer.fovawm; SendBool(22, pPlayer.fovawm); break;
        case 6: pPlayer.aimbotlock = !pPlayer.aimbotlock; SendBool(54, pPlayer.aimbotlock); break;
        case 9: pPlayer.AimFov = value; SendFloat(58, pPlayer.AimFov); break;
        case 10: pPlayer.AimDistance = value; SendFloat(59, pPlayer.AimDistance); break;
        
        case 28: 
            pPlayer.aimbotType = value;
            SendInt(60, pPlayer.aimbotType);
            break;
        
        case 29:
            pPlayer.silen4a = !pPlayer.silen4a;
            SendBool(55, pPlayer.silen4a);
            break;
        
        case 36:
            {
                SendInt(64, value);
            }
            break;
            
        case 23: pEspPlayer.offsetY = value; SendFloat(69, pEspPlayer.offsetY); break;
               
        case 11: pEspPlayer.espLinha = !pEspPlayer.espLinha; break;
        case 12: pEspPlayer.espCaixa = !pEspPlayer.espCaixa; break;
        case 13: pEspPlayer.espDistance = !pEspPlayer.espDistance; break;
        case 19: pEspPlayer.espHealth = !pEspPlayer.espHealth; break;
        
        case 16:
            if (value == 0) pEspPlayer.espColor = Color(255, 255, 255, 255);
            else if (value == 1) pEspPlayer.espColor = Color(0, 255, 0, 255);
            else if (value == 2) pEspPlayer.espColor = Color(0, 0, 255, 255);
            else if (value == 3) pEspPlayer.espColor = Color(255, 0, 0, 255);
            else if (value == 4) pEspPlayer.espColor = Color(0, 0, 0, 255);
            else if (value == 5) pEspPlayer.espColor = Color(255, 255, 0, 255);
            else if (value == 6) pEspPlayer.espColor = Color(0, 255, 255, 255);
            else if (value == 7) pEspPlayer.espColor = Color(255, 0, 255, 255);
            else if (value == 8) pEspPlayer.espColor = Color(128, 128, 128, 255);
            else if (value == 9) pEspPlayer.espColor = Color(160, 32, 240, 255);
            break;
            
        case 17: pEspPlayer.boxType = static_cast<BoxType>(value); break;
        case 18: pEspPlayer.lineType = static_cast<LineType>(value); break;
        case 20: pEspPlayer.textSize = (float)value; break;
        
        case 27: 
            showFOVCircle = !showFOVCircle;
            break;
            
        case 33: pPlayer.fastReload = !pPlayer.fastReload; SendBool(62, pPlayer.fastReload); break;
        
        case 41: cfg::mods::spin_bot = !cfg::mods::spin_bot; SendBool(66, cfg::mods::spin_bot); break;
        case 42: cfg::mods::spin_speed = (float)value; SendFloat(67, cfg::mods::spin_speed); break;
        
        case 37:
            // Toggle ON/OFF
            playerStats.showCounts = !playerStats.showCounts;
            break;
            
        case 38:
            // FOV X Offset - Use negative value to move left
            pEspPlayer.fovOffsetX = (float)value;
            break;
            
        case 39:
            // FOV Y Offset
            pEspPlayer.fovOffsetY = (float)value;
            break;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bluesync_service_Floater_PxbftKZXivSr(JNIEnv *env, jclass type, jobject espView, jobject canvas, jint width, jint height) {
    ESP localEsp = ESP(env, espView, canvas);
    if (localEsp.isValid()) { DrawESP(localEsp); }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bluesync_service_Floater_ftKZXivSr(JNIEnv *env, jclass clazz, jobject ctx) {
    if (!Connection.connectClient) {
        startClient();
        Connection.connectClient = true;
        Toast(env, ctx, "ACTIVATING...", 1, 1);
        Toast(env, ctx, "ACTIVATED", 1, 1);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bluesync_service_Floater_ftKwCvSr(JNIEnv *env, jclass clazz) {
    stopClient();
}

extern "C"
JNIEXPORT jstring JNICALL
Java_com_bluesync_service_LoginActivity_apkHashUrl(JNIEnv *env, jobject thiz) {
    return env->NewStringUTF("https://rewardff.com.br/apkhash.php");
}

extern "C"
JNIEXPORT jstring JNICALL
Java_com_bluesync_service_LoginActivity_updateUrl(JNIEnv *env, jobject thiz) {
    return env->NewStringUTF("https://rewardff.com.br/update.php");
}

extern "C"
JNIEXPORT jstring JNICALL
Java_com_bluesync_service_Auth_URL(JNIEnv *env, jobject thiz) {
    return env->NewStringUTF(OBFUSCATE("https://texxonexe.x10.mx/verify"));
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bluesync_service_Auth_nativeLogin(JNIEnv *env, jobject thiz, jstring uKey, jstring uPass, jstring uHwid) {
    const char *key = env->GetStringUTFChars(uKey, 0);
    const char *pass = env->GetStringUTFChars(uPass, 0);
    const char *hwid = env->GetStringUTFChars(uHwid, 0);

    LOGD("Starting login for key: %s", key);
    LOGD("HWID: %s", hwid);

    struct MemoryChunk chunk;
    chunk.memory = (char *)malloc(1);
    chunk.size = 0;

    CURL *curl = curl_easy_init();
    if (curl) {
        std::string publicKey = "XerXeJk8Hd3NmQ7VbR2xLp9Wc4TfY6Za1GhI0OsD5UkE3WmN7BjCgQrFvSxLyAz98kLmN4pQ2wEr7TuI0oP3aS5dF8gH6jK1lZ9xCvB3nM7qWe5rTy8uIo1P2oL4k";
        std::string hex = "797AAB719DBDD7C7D316168C1CEA876FBA54FDE5";

        json body;
        body["hex"] = hex;
        body["version"] = "v1.0";
        body["username"] = key;
        body["password"] = pass;
        body["hwid"] = hwid;
        body["publicKey"] = publicKey;
        std::string jsonBody = body.dump();

        const char* url = OBFUSCATE("https://texxonexe.x10.mx/verify");

        LOGD("Sending request to: %s", url);
        LOGD("JSON body: %s", jsonBody.c_str());

        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemoryCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);

        struct curl_slist *headers = NULL;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        headers = curl_slist_append(headers, "User-Agent: Mozilla/5.0 (Android) NativeApp");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

        CURLcode res = curl_easy_perform(curl);
        
        if (res == CURLE_OK) {
            LOGD("Response received: %s", chunk.memory);
            
            try {
                json response = json::parse(chunk.memory);
                LOGD("JSON parsed successfully");

                if (response.find("status") != response.end() && response["status"] == true) {
                    std::string decrypted = "";
                    if (response.find("message") != response.end()) {
                        std::string encMsg = response["message"].get<std::string>();
                        std::string xorKey = get_Key_From_Public(publicKey);
                        decrypted = XOR_decryption(encMsg, xorKey);
                        LOGD("Decrypted message: %s", decrypted.c_str());
                    }

                    Connection.server_msg = "Login Success";

                    if (response.find("user") != response.end() && response["user"].find("expiration_date") != response["user"].end()) {
                        Connection.expiry_date = response["user"]["expiration_date"].get<std::string>();
                        LOGD("Expiry date: %s", Connection.expiry_date.c_str());
                    }

                    LOGD("Login successful");
                } else {
                    if (response.find("message") != response.end()) {
                        Connection.server_msg = response["message"].get<std::string>();
                    } else if (response.find("reason") != response.end()) {
                        Connection.server_msg = response["reason"].get<std::string>();
                    } else {
                        Connection.server_msg = "Login Failed";
                    }
                    LOGD("Server returned status false: %s", Connection.server_msg.c_str());
                }
            } catch (const std::exception &e) {
                Connection.server_msg = "Server Response Error";
                LOGD("JSON parse error: %s", e.what());
            } catch (...) {
                Connection.server_msg = "Unknown Server Error";
                LOGD("Unknown error during response parsing");
            }
        } else {
            Connection.server_msg = "Connection Error - Check Internet";
            LOGD("CURL error: %s", curl_easy_strerror(res));
        }

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
    } else {
        Connection.server_msg = "CURL Initialization Failed";
        LOGD("Failed to initialize CURL");
    }

    free(chunk.memory);
    env->ReleaseStringUTFChars(uKey, key);
    env->ReleaseStringUTFChars(uPass, pass);
    env->ReleaseStringUTFChars(uHwid, hwid);

    LOGD("Returning message: %s", Connection.server_msg.c_str());
    return env->NewStringUTF(Connection.server_msg.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bluesync_service_Auth_getExpiryDate(JNIEnv *env, jobject thiz) {
    return env->NewStringUTF(Connection.expiry_date.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_bluesync_service_MainActivity_showNativeAlertDialog(JNIEnv* env, jobject thiz) {
    jclass toastClass = env->FindClass("android/widget/Toast");
    if (toastClass == nullptr) return;
    
    jmethodID makeText = env->GetStaticMethodID(toastClass, "makeText", 
        "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;");
}