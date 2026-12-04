#include <dirent.h>
#include "Server.h"
#include "Includes/Encrypt/oxorany_include.h"
#include <android/log.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <atomic>
#include <thread>
#include <stdarg.h>
#include <fstream>
#include <cstring>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <signal.h>
#include <mutex>
#include <chrono>
#include <cmath>
#include <map>

std::mutex log_mutex;
FILE* g_logFile = nullptr;
// Off by default. The old build opened /data/local/tmp/freefire_hack.log,
// which is world readable and a stable signature on its own.
bool g_debugEnabled = false;

void WriteLog(const char* format, ...) {
    if (!g_debugEnabled || !g_logFile) return;
    
    std::lock_guard<std::mutex> lock(log_mutex);
    
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    char timestamp[64];
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", timeinfo);
    
    fprintf(g_logFile, "[%s] ", timestamp);
    
    va_list args;
    va_start(args, format);
    vfprintf(g_logFile, format, args);
    va_end(args);
    
    fprintf(g_logFile, "\n");
    fflush(g_logFile);
}

uintptr_t last_failed_ptr = 0;

bool is_elf_header(uintptr_t addr) {
    if (addr == 0 || mem_fd <= 0) return false;
    unsigned char magic[4];
    magic[0] = Read<uint8_t>(addr);
    magic[1] = Read<uint8_t>(addr + 1);
    magic[2] = Read<uint8_t>(addr + 2);
    magic[3] = Read<uint8_t>(addr + 3);
    return (magic[0] == 0x7F && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F');
}

uintptr_t FindCorrectLibBase() {
    char mapsPath[64];
    snprintf(mapsPath, sizeof(mapsPath), "/proc/%d/maps", target_pid);
    
    FILE* maps = fopen(mapsPath, "r");
    if (!maps) return 0;
    
    char line[512];
    uintptr_t elf1 = 0, elf2 = 0, elf3 = 0;
    
    while (fgets(line, sizeof(line), maps)) {
        if (strstr(line, "libil2cpp.so")) {
            uintptr_t start = 0;
            sscanf(line, "%lx", &start);
            if (is_elf_header(start)) {
                if (elf1 == 0) elf1 = start;
                else if (elf2 == 0) elf2 = start;
                else if (elf3 == 0) elf3 = start;
            }
        }
    }
    fclose(maps);
    
    uintptr_t testOffsets[] = {elf1, elf2, elf3};
    for (int i = 0; i < 3; i++) {
        if (testOffsets[i] == 0) continue;
        
        uintptr_t gameFacade = Read<uintptr_t>(testOffsets[i] + FFMax.GameFacade_c);
        if (gameFacade > 0x100000000) {
            return testOffsets[i];
        }
    }
    
    return elf2;
}

uintptr_t GetMatrix(uintptr_t transform) {
    if (!transform) return 0;
    uintptr_t t1 = Read<uintptr_t>(transform + FFMax.Transform);
    if (!t1) return 0;
    uintptr_t t2 = Read<uintptr_t>(t1 + FFMax.Transform2);
    if (!t2) return 0;
    return Read<uintptr_t>(t2 + FFMax.MatrixPtr);
}

static volatile bool fastReloadThreadKeepRunning = false;
static uintptr_t g_FeatureTarget = 0;

std::thread fastReloadThread;

namespace cfg {
    namespace aim {
        bool silent = false;
        int target_bone = 2; 

        // Humanizer: a real player does not lock on in one frame. These two
        // values decide how "legit" the aim looks.
        float reaction_delay = 0.12f;   // seconds before the aim starts moving
        float max_turn_speed = 360.0f;  // degrees per second the view may rotate
    }

    namespace mods {
        // The old build wrote TimeService +0x2C on every ESP frame. A constant
        // write from a root process is a behavioural tell, so it is off unless
        // a feature explicitly needs it.
        bool force_delta = false;
    }
}

void ContinuousFastReload(uintptr_t localPlayer) {
    while (fastReloadThreadKeepRunning) {
        if (localPlayer != 0) {
            uintptr_t attributes = Read<uintptr_t>(localPlayer + FFMax.Attributes);
            if (attributes != 0) Write<bool>(attributes + FFMax.NoReload, pPlayer.fastReload);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

bool get_IsKnocked(uintptr_t instance) {
    if (instance == 0) return false;
    auto deadState = Read<uintptr_t>(instance + FFMax.ShadowState);
    if (deadState == 0) return false;
    int knockState = Read<int>(deadState + FFMax.XPose);
    return (knockState == 8);
}

void UpdateSpinBot(uintptr_t localPlayer) {
    if (!cfg::mods::spin_bot || !localPlayer) return;
    static float currentAngle = 0.0f;

    currentAngle += (cfg::mods::spin_speed * 0.5f);
    if (currentAngle >= 360.0f) currentAngle -= 360.0f;

    float rad = currentAngle * (M_PI / 180.0f);

    Quaternion spinRot;
    spinRot.X = 0.0f;
    spinRot.Y = sinf(rad / 2.0f);
    spinRot.Z = 0.0f;
    spinRot.W = cosf(rad / 2.0f);

    float invLen = 1.0f / sqrtf(spinRot.X * spinRot.X + spinRot.Y * spinRot.Y + spinRot.Z * spinRot.Z + spinRot.W * spinRot.W);
    spinRot.Y *= invLen;
    spinRot.W *= invLen;

    // Body rotation is written through the root bone transform. 0x670 was the
    // old build's field for it and is not part of the FFMax table.
    uintptr_t feetTF = Read<uintptr_t>(localPlayer + FFMax.RootBone);
    if (feetTF) {
        auto trVal = Read<uintptr_t>(feetTF + FFMax.Transform);
        if (trVal) {
            auto p3 = Read<uintptr_t>(trVal + FFMax.Transform2);
            auto transformPtr = Read<uintptr_t>(p3 + FFMax.MatrixPtr);
            if (transformPtr) {
                Write<Quaternion>(transformPtr + FFMax.Rotation, spinRot);
            }
        }
    }
}

std::atomic<bool> track{true};
std::atomic<bool> g_HasData{false};
std::atomic<uintptr_t> g_LocalPlayer{0};
std::atomic<uintptr_t> g_CurrentTargetObj{0};

void SilentAimThread() {
    while (track.load()) {
        if (!g_HasData.load() || !g_LocalPlayer.load() || !g_CurrentTargetObj.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        
        uintptr_t enemy = g_CurrentTargetObj.load();
        uintptr_t localP = g_LocalPlayer.load();
        uint64_t aimingInfo = Read<uint64_t>(localP + FFMax.AimInfo);
        
        if (aimingInfo) {
            uintptr_t targetNode = 0;
            float yOffset = 0.0f;

            if (cfg::aim::target_bone == 0) { 
                targetNode = Read<uintptr_t>(enemy + FFMax.HeadBone);
                yOffset = 0.02f;
            } 
            else if (cfg::aim::target_bone == 1) { 
                targetNode = Read<uintptr_t>(enemy + FFMax.HipBone);
                yOffset = 0.4f;
            } 
            else if (cfg::aim::target_bone == 2) { 
                static int legitCounter = 0;
                legitCounter++;
                if (legitCounter > 10) legitCounter = 1;
                
                if (legitCounter <= 6) {
                    targetNode = Read<uintptr_t>(enemy + FFMax.HeadBone);
                    yOffset = 0.02f;
                } else {
                    targetNode = Read<uintptr_t>(enemy + FFMax.HipBone);
                    yOffset = 0.4f;
                }
            }
            
            if (targetNode) {
                Vector3 targetPos = GetNodePosition(targetNode);
                if (targetPos.X != 0 || targetPos.Y != 0 || targetPos.Z != 0) {
                    targetPos.Y += yOffset;
                    Vector3 startPos = Read<Vector3>(aimingInfo + FFMax.StartPos);
                    Vector3 dir;
                    dir.X = targetPos.X - startPos.X; 
                    dir.Y = targetPos.Y - startPos.Y;
                    dir.Z = targetPos.Z - startPos.Z;

                    // One write per tick. The old code wrote the same vector five
                    // times in a tight loop, which burned CPU and produced a
                    // completely unnatural write pattern.
                    Write<Vector3>(aimingInfo + FFMax.RayDir, dir);
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

void CreateDataList(Response& SendResponse) {
    if (Actived.activar) {
        float bestTargetScore = 1e9f; 
        bool hasValidTarget = false;
        Vector3 bestTargetPos = Vector3::Zero();

        SendResponse.PlayerCount = 0;
        uintptr_t gameFacadeOffset = FFMax.GameFacade_c;
        auto GameFacade_c = Read<uintptr_t>(libAddress + gameFacadeOffset);

        if (GameFacade_c) {
            auto P2 = Read<uintptr_t>(GameFacade_c + FFMax.StaticClass);
            if(P2) {
                auto BaseGame = Read<uintptr_t>(P2 + FFMax.CurrentGame);
                if (BaseGame) {
                    auto m_Match = Read<uintptr_t>(BaseGame + FFMax.m_Match);
                    if (m_Match) {
                        auto TimeSerive = Read<uintptr_t>(BaseGame + FFMax.TimeService);
                        if (TimeSerive) {
                            if (cfg::mods::force_delta) {
                                Write<float>(TimeSerive + FFMax.FixedDelta, 0.03299999982f);
                            }
                            auto MatchIsRunning = Read<int>(m_Match + FFMax.MatchRun);

                            if(MatchIsRunning == 1) {
                                auto localPlayer = Read<uintptr_t>(m_Match + FFMax.localPlayer);

                                if (localPlayer != 0) {
                                    // Inline Thread Lifecycle Handlers

                                    if (pPlayer.fastReload) {
                                        if (!fastReloadThreadKeepRunning) {
                                            fastReloadThreadKeepRunning = true;
                                            if (fastReloadThread.joinable()) fastReloadThread.join();
                                            fastReloadThread = std::thread(ContinuousFastReload, localPlayer);
                                        }
                                    } else if (fastReloadThreadKeepRunning) {
                                        fastReloadThreadKeepRunning = false;
                                        if (fastReloadThread.joinable()) fastReloadThread.join();
                                    }


                                    UpdateSpinBot(localPlayer);

                                    auto FollowCamera = Read<uintptr_t>(localPlayer + FFMax.FollowCamera);
                                    if (FollowCamera != 0) {
                                        auto Camera = Read<uintptr_t>(FollowCamera + FFMax.Camera);
                                        if (Camera != 0) {
                                            auto IntPtrCam = Read<uintptr_t>(Camera + FFMax.intPtrCam);
                                            if (IntPtrCam != 0) {
                                                uintptr_t matrixOffset = string2Offset(WRAPPER_MARCO("0x100"));
                                                auto matrix = Read<D3DMatrix>(IntPtrCam + matrixOffset);
                                                auto dictionary = Read<MonoDictionary *>(BaseGame + FFMax.dictionary);

                                                if (dictionary) {
                                                    int numValues = dictionary->getNumValues();
                                                    auto valuesPtr = dictionary->getValues();
                                                    auto LocalPosition = GetNodePosition(GetPlayerHeadTF(localPlayer));
                                                    uintptr_t framePreviousTarget = g_FeatureTarget;

                                                    for (int x = 0; x < numValues; x++) {
                                                        uintptr_t entryAddr = valuesPtr + (x * 0x18);
                                                        auto enemyList = Read<uintptr_t>(entryAddr + 0x10);

                                                        if (enemyList == 0 || enemyList < 0x100000000 || enemyList == localPlayer) continue;

                                                        auto AvatarManager = Read<uintptr_t>(enemyList + FFMax.avatarManager);
                                                        if (AvatarManager == 0) continue;

                                                        auto UmaAvatarSimple = Read<uintptr_t>(AvatarManager + FFMax.umaAvatarSimple);
                                                        if (UmaAvatarSimple == 0) continue;

                                                        if (Read<bool>(UmaAvatarSimple + FFMax.isVisible) != 1) continue;

                                                        auto UmaData = Read<uintptr_t>(UmaAvatarSimple + FFMax.umaData);
                                                        if (UmaData == 0) continue;

                                               
                                                        if (Read<bool>(UmaData + FFMax.isTeam) != 0) continue;
                                                        if (Read<bool>(enemyList + FFMax.isDead) != 0) continue;

                                                        bool isKnocked = get_IsKnocked(enemyList);
                                                        auto EnemyPosition = GetNodePosition(GetPlayerHeadTF(enemyList));
                                                        auto EnemyPositionPe = GetNodePosition(GetPlayerPeTF(enemyList));

                                                        if (EnemyPosition == Vector3::Zero()) continue;

                                                        // Health reading from game memory (from ALPHA_EXE)
                                                        int Health = 0;
                                                        auto GetCurHP = Read<uintptr_t>(enemyList + FFMax.PlayerData);
                                                        if (GetCurHP != 0) {
                                                            auto GetCur = Read<uintptr_t>(GetCurHP + 0x10);
                                                            if (GetCur != 0) {
                                                                auto HP = Read<uintptr_t>(GetCur + 0x20);
                                                                if (HP != 0) Health = (int)Read<short>(HP + FFMax.Health);
                                                            }
                                                        }


                                                        if (pPlayer.aimbotlock) {
                                                            auto HedColider = Read<uintptr_t>(enemyList + FFMax.ColliderHead);
                                                            if (HedColider) Write(enemyList + FFMax.ColliderBody, HedColider);
                                                        }

                                                        float distanceToEnemy = Vector3::Distance(LocalPosition, EnemyPosition);
                                                        auto LocationHeadBox = WorldToScreenPoint(matrix, EnemyPosition);
                                                        auto LocationToeBox = WorldToScreenPoint(matrix, EnemyPositionPe);

                                                        if (LocationHeadBox.X < 0 || LocationToeBox.X < 0) continue;

                                                  
                                                        float screenDist = sqrt(pow(LocationHeadBox.X - g_screenWidth / 2, 2) + pow(LocationHeadBox.Y - g_screenHeight / 2, 2));

                                                        // =========================================================
                                                        // MATHEMATICALLY OPTIMIZED HYBRID SELECTION ALGORITHM
                                                        // =========================================================
                                                        if (screenDist < pPlayer.AimFov && distanceToEnemy <= pPlayer.AimDistance && !isKnocked) {
                                                            // Calculate a comprehensive target priority score (Lower is better)
                                                            // 1 meter in 3D world = 0.15 pixels allocation modifier
                                                            float currentScore = screenDist + (distanceToEnemy * 0.15f);

                                                     
                                                            if (enemyList == framePreviousTarget) {
                                                                currentScore *= 0.75f; 
                                                            }

                                                            if (currentScore < bestTargetScore) {
                                                                bestTargetScore = currentScore;
                                                                bestTargetPos = EnemyPosition;
                                                                g_FeatureTarget = enemyList;
                                                                hasValidTarget = true;
                                                            }
                                                        }

                                                        auto *data = &SendResponse.Players[SendResponse.PlayerCount];
                                                        data->Head = LocationHeadBox;
                                                        data->Toe = LocationToeBox;
                                                        data->IsCaido = isKnocked;
                                                        data->Distancia = distanceToEnemy;
                                                        data->Health = Health;

                                                        if (++SendResponse.PlayerCount == maxplayerCount) break;
                                                    }

                                                    // Aimbot runs once per frame on the selected target only.
                                                    // Running it inside the per-player loop reset the reaction
                                                    // timer for every enemy and let several targets fight over
                                                    // the view rotation.
                                                    if (pPlayer.aimbot && hasValidTarget && g_FeatureTarget != 0) {
                                                        int firing = Read<int>(localPlayer + FFMax.isFiring);
                                                        if (firing > 0) {
                                                            Vector3 aimCamPos = GetPosition(GetPlayerMainCamera(localPlayer));
                                                            if (aimCamPos == Vector3::Zero()) {
                                                                // 0x388 is not in the FFMax table. If the camera
                                                                // transform does not resolve, aim from the head bone
                                                                // instead of from the world origin.
                                                                aimCamPos = GetNodePosition(GetPlayerHeadTF(localPlayer));
                                                            }
                                                            float aimHeight = (pPlayer.aimbotType == 0) ? 0.0f : -0.18f;
                                                            Quaternion desiredRot = GetRotationToLocation(bestTargetPos, aimHeight, aimCamPos);

                                                            // Humanizer: reaction delay + capped angular speed.
                                                            // Without this the view jumps onto the target in a
                                                            // single frame, which is the easiest signature to replay.
                                                            static uintptr_t humanTarget = 0;
                                                            static std::chrono::steady_clock::time_point humanSince =
                                                                    std::chrono::steady_clock::now();
                                                            static std::chrono::steady_clock::time_point humanLast =
                                                                    std::chrono::steady_clock::now();

                                                            auto humanNow = std::chrono::steady_clock::now();
                                                            float dt = std::chrono::duration<float>(humanNow - humanLast).count();
                                                            humanLast = humanNow;
                                                            if (dt <= 0.0f || dt > 0.1f) dt = 0.016f;

                                                            if (humanTarget != g_FeatureTarget) {
                                                                humanTarget = g_FeatureTarget;
                                                                humanSince = humanNow;
                                                            }

                                                            float heldFor = std::chrono::duration<float>(humanNow - humanSince).count();
                                                            if (heldFor >= cfg::aim::reaction_delay) {
                                                                Quaternion currentRot = Read<Quaternion>(localPlayer + FFMax.AimRotation);
                                                                float angle = Quaternion::Angle(currentRot, desiredRot); // radians
                                                                float maxStep = cfg::aim::max_turn_speed * 0.017453292f * dt;
                                                                if (angle <= maxStep || angle <= 0.0001f) {
                                                                    Write<Quaternion>(localPlayer + FFMax.AimRotation, desiredRot);
                                                                } else {
                                                                    float t = maxStep / angle;
                                                                    if (t < 0.02f) t = 0.02f;
                                                                    Write<Quaternion>(localPlayer + FFMax.AimRotation,
                                                                                      Quaternion::Slerp(currentRot, desiredRot, t));
                                                                }
                                                            }
                                                        }
                                                    }

                                     

                                                    if (g_FeatureTarget && cfg::aim::silent) {
                                                        g_LocalPlayer.store(localPlayer);
                                                        g_CurrentTargetObj.store(g_FeatureTarget);
                                                        g_HasData.store(true);
                                                    } else {
                                                        g_LocalPlayer.store(localPlayer);
                                                        g_CurrentTargetObj.store(0);
                                                        g_HasData.store(false);
                                                    }

                                                    if (!hasValidTarget) {
                                                        g_FeatureTarget = 0;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

__attribute__ ((visibility ("hidden")))
// Once the daemon is executing, the file on disk is no longer needed. The
// inode stays alive for the running process, so unlinking it removes the last
// on-disk artefact and /proc/<pid>/exe points at a deleted inode.
static void UnlinkSelf() {
    char exe[512];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return;
    exe[n] = '\0';
    unlink(exe);
}

static void HardenProcess(char *argv0) {
    // Break the launch chain. The parent exits immediately, so this process is
    // reparented to init and no longer appears under the su/app process tree.
    // fork() can only fail under resource exhaustion; in that case keep going
    // as a single process instead of dying.
    pid_t launcher = fork();
    if (launcher > 0) {
        _exit(0);
    }

    // No ptrace attach, no /proc/self/mem reads, no core dumps.
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    // Thread name and argv[0] both stop showing the asset name.
    prctl(PR_SET_NAME, "[kworker/u16:3]", 0, 0, 0);

    // Leave the launching shell's session, so the daemon is not part of the
    // process group a root-level scan would correlate with the su invocation.
    setsid();

    // Drop the inherited stdio pipes. They point at the su/app side and are of
    // no use here; /dev/null keeps accidental writes from raising EPIPE.
    int nullFd = open("/dev/null", O_RDWR);
    if (nullFd >= 0) {
        dup2(nullFd, STDIN_FILENO);
        dup2(nullFd, STDOUT_FILENO);
        dup2(nullFd, STDERR_FILENO);
        if (nullFd > STDERR_FILENO) close(nullFd);
    }

    umask(077);
    signal(SIGPIPE, SIG_IGN);

    // Close every descriptor inherited from su. /proc/<pid>/fd is root-only,
    // but a process that owns nothing it did not open itself is tidier.
    int maxFd = (int) sysconf(_SC_OPEN_MAX);
    if (maxFd < 0 || maxFd > 4096) maxFd = 4096;
    for (int fd = 3; fd < maxFd; ++fd) {
        close(fd);
    }

    // Overwrite argv[0] in place and zero the tail. The previous version
    // skipped short values such as "./sysmon", which left the real name in
    // /proc/<pid>/cmdline on kernels without hidepid.
    if (argv0) {
        static const char fake[] = "[kworker/u16:3]";
        size_t len = strlen(argv0);
        if (len > 0) {
            size_t n = len < sizeof(fake) - 1 ? len : sizeof(fake) - 1;
            memcpy(argv0, fake, n);
            memset(argv0 + n, 0, len - n);
        }
    }
}

static pid_t FindTargetProcess() {
    // Free Fire MAX only. Nothing else is attached to.
    static const char *packages[] = {
        "com.dts.freefiremax"
    };
    for (size_t i = 0; i < sizeof(packages) / sizeof(packages[0]); ++i) {
        pid_t pid = FindPid(packages[i]);
        if (pid > 0) return pid;
    }
    return 0;
}

static pid_t WaitForTargetProcess(int attempts, useconds_t delayUs) {
    for (int i = 0; i < attempts; ++i) {
        pid_t pid = FindTargetProcess();
        if (pid > 0) return pid;
        usleep(delayUs);
    }
    return 0;
}

int main(int argc, char*argv[]){
    HardenProcess(argc > 0 ? argv[0] : nullptr);
    UnlinkSelf();

    if (InitServer() != 0) {
        return 2;
    }
    if (!server.Accept()) {
        return 3;
    }

    // The game may still be loading when the menu starts the daemon.
    target_pid = WaitForTargetProcess(60, 500000);
    if (target_pid <= 0) {
        return 4;
    }

    mem_fd = my_open_mem(target_pid);
    if (mem_fd <= 0) {
        return 5;
    }

    libAddress = FindCorrectLibBase();

    static bool aimSilentStarted = false;
    if (!aimSilentStarted) { 
        std::thread(SilentAimThread).detach(); 
        aimSilentStarted = true; 
    }

    Request request{};
    while (server.receive(&request, sizeof(request)) > 0) {
        Response SendResponse{};
        
        if (request.Mode == Mode::InitMode || request.Mode == Mode::HackMode) {
            SendResponse.Success = true;
        } else if (request.Mode == Mode::EspMode) {
            g_screenWidth = request.ScreenWidth;
            g_screenHeight = request.ScreenHeight;
            CreateDataList(SendResponse);
            SendResponse.Success = true;
        } else if (request.Mode == 3) {
            Actived.activar = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 5){
            pPlayer.aimbot = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 22){
            pPlayer.fovawm = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 54){
            pPlayer.aimbotlock = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 55) {
            cfg::aim::silent = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 58){
            pPlayer.AimFov = request.fvalue > 0.0f ? request.fvalue : (float)request.value;
            SendResponse.Success = true;
        } else if(request.Mode == 59){
            pPlayer.AimDistance = request.fvalue > 0.0f ? request.fvalue : (float)request.value;
            SendResponse.Success = true;
        } else if(request.Mode == 60){
            pPlayer.aimbotType = request.value;
            SendResponse.Success = true;
        } else if(request.Mode == 62){
            pPlayer.fastReload = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 64) {
            cfg::aim::target_bone = request.value;
            SendResponse.Success = true;
        } else if(request.Mode == 66) {
            cfg::mods::spin_bot = request.m_IsOn;
            SendResponse.Success = true;
        } else if(request.Mode == 67) {
            cfg::mods::spin_speed = request.fvalue > 0.0f ? request.fvalue : (float)request.value;
            SendResponse.Success = true;
        }
        server.send((void*)& SendResponse, sizeof(SendResponse));
    }

    track.store(false);
    fastReloadThreadKeepRunning = false;

    if (fastReloadThread.joinable()) fastReloadThread.join();
    return 0;
}