#include <dirent.h>
#include "Server.h"
#include "Hardening.h"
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
    if (addr == 0 || target_pid <= 0) return false;
    unsigned char magic[4];
    magic[0] = Read<uint8_t>(addr);
    magic[1] = Read<uint8_t>(addr + 1);
    magic[2] = Read<uint8_t>(addr + 2);
    magic[3] = Read<uint8_t>(addr + 3);
    return (magic[0] == 0x7F && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F');
}

// Raw libil2cpp.so mapping candidates, exposed for the on-screen diagnostic.
static uintptr_t g_elf1 = 0, g_elf2 = 0, g_elf3 = 0;
static char g_libPath[192] = {0};
static int  g_libClass = 0;   /* ELF EI_CLASS: 1 = 32-bit, 2 = 64-bit */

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
                if (elf1 == 0) {
                    elf1 = start;
                    /* Record the mapping path (contains /lib/arm/ or
                     * /lib/arm64/) and the ELF class, so a 32-bit game running
                     * on a 64-bit read path is visible in the log. */
                    const char* p = strchr(line, '/');
                    if (p) {
                        size_t n = strcspn(p, "\r\n");
                        if (n >= sizeof(g_libPath)) n = sizeof(g_libPath) - 1;
                        memcpy(g_libPath, p, n);
                        g_libPath[n] = '\0';
                    }
                    g_libClass = (int)Read<uint8_t>(start + 4);
                }
                else if (elf2 == 0) elf2 = start;
                else if (elf3 == 0) elf3 = start;
            }
        }
    }
    fclose(maps);

    g_elf1 = elf1;
    g_elf2 = elf2;
    g_elf3 = elf3;

    uintptr_t testOffsets[] = {elf1, elf2, elf3};
    for (int i = 0; i < 3; i++) {
        if (testOffsets[i] == 0) continue;
        
        uintptr_t gameFacade = Read<uintptr_t>(testOffsets[i] + FFMax.GameFacade_c);
        if (gameFacade > 0x100000000) {
            return testOffsets[i];
        }
    }

    // elf1 is the load base (the only mapping that begins with the ELF
    // header). Fall back to it before anything else so a stale facade offset
    // does not look like "library not found".
    if (elf1) return elf1;
    if (elf2) return elf2;
    return elf3;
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

// The facade and CurrentGame offsets are the two links that differ between
// game builds. Instead of trusting one value, probe the known candidates and
// lock the pair that yields a live match (MatchRun == 1). This is a runtime
// check, not a guess: a candidate only wins when the whole chain resolves.
static uintptr_t g_facadeOff = 0;
static uintptr_t g_cgOff = 0;
static bool g_chainLocked = false;

static bool TryResolveChain(uintptr_t base, uintptr_t facOff, uintptr_t cgOff) {
    uintptr_t facade = Read<uintptr_t>(base + facOff);
    if (facade < 0x100000000) return false;
    uintptr_t p2 = Read<uintptr_t>(facade + FFMax.StaticClass);
    if (p2 < 0x100000000) return false;
    uintptr_t bg = Read<uintptr_t>(p2 + cgOff);
    if (bg < 0x100000000) return false;
    uintptr_t mm = Read<uintptr_t>(bg + FFMax.m_Match);
    if (mm < 0x100000000) return false;
    if (Read<int>(mm + FFMax.MatchRun) != 1) return false;
    return true;
}

static void LockWorkingChain(uintptr_t base) {
    if (g_chainLocked) return;
    static const uintptr_t facs[] = { FFMax.GameFacade_c, 0xAD6DC18 };
    static const uintptr_t cgs[]  = { FFMax.CurrentGame, 0x8 };
    for (size_t fi = 0; fi < sizeof(facs) / sizeof(facs[0]); ++fi) {
        for (size_t ci = 0; ci < sizeof(cgs) / sizeof(cgs[0]); ++ci) {
            if (TryResolveChain(base, facs[fi], cgs[ci])) {
                g_facadeOff = facs[fi];
                g_cgOff = cgs[ci];
                g_chainLocked = true;
                return;
            }
        }
    }
}

void CreateDataList(Response& SendResponse) {
    // Stage reports how far the pointer chain got, so a broken offset is
    // visible on screen instead of needing a logcat.
    //  -1: ESP master switch off
    //   0: facade pointer is null (bad lib base / game not loaded)
    //   1..11: deepest chain level that resolved
    SendResponse.Stage = -1;
    if (Actived.activar) {
        SendResponse.Stage = 0;
        float bestTargetScore = 1e9f; 
        bool hasValidTarget = false;
        Vector3 bestTargetPos = Vector3::Zero();

        SendResponse.PlayerCount = 0;
        SendResponse.Probe[0] = libAddress;
        SendResponse.Probe[1] = g_elf1;
        SendResponse.Probe[2] = g_elf2;
        SendResponse.Probe[3] = g_elf3;

        // Choose the facade/CurrentGame pair that actually resolves. In a
        // live match this locks the correct pair for the installed build;
        // outside a match it keeps the table defaults.
        LockWorkingChain(libAddress);

        uintptr_t gameFacadeOffset = g_chainLocked ? g_facadeOff : FFMax.GameFacade_c;
        auto GameFacade_c = Read<uintptr_t>(libAddress + gameFacadeOffset);
        SendResponse.Probe[4] = GameFacade_c;

        if (GameFacade_c) {
            SendResponse.Stage = 1;
            auto P2 = Read<uintptr_t>(GameFacade_c + FFMax.StaticClass);
            if(P2) {
                SendResponse.Stage = 2;
                SendResponse.Probe[5] = P2;
                SendResponse.Probe[6] = Read<uintptr_t>(P2 + 0x0);
                SendResponse.Probe[7] = Read<uintptr_t>(P2 + 0x8);
                auto BaseGame = Read<uintptr_t>(P2 + (g_chainLocked ? g_cgOff : FFMax.CurrentGame));
                SendResponse.Probe[8] = BaseGame;
                if (BaseGame) {
                    SendResponse.Stage = 3;
                    auto m_Match = Read<uintptr_t>(BaseGame + FFMax.m_Match);
                    if (m_Match) {
                        SendResponse.Stage = 4;
                        SendResponse.Probe[9] = m_Match;
                        auto TimeSerive = Read<uintptr_t>(BaseGame + FFMax.TimeService);
                        if (TimeSerive) {
                            SendResponse.Stage = 5;
                            if (cfg::mods::force_delta) {
                                Write<float>(TimeSerive + FFMax.FixedDelta, 0.03299999982f);
                            }
                            auto MatchIsRunning = Read<int>(m_Match + FFMax.MatchRun);

                            if(MatchIsRunning == 1) {
                                SendResponse.Stage = 6;
                                auto localPlayer = Read<uintptr_t>(m_Match + FFMax.localPlayer);

                                if (localPlayer != 0) {
                                    SendResponse.Stage = 7;
                                    SendResponse.Probe[10] = localPlayer;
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
                                        SendResponse.Stage = 8;
                                        auto Camera = Read<uintptr_t>(FollowCamera + FFMax.Camera);
                                        if (Camera != 0) {
                                            SendResponse.Stage = 9;
                                            auto IntPtrCam = Read<uintptr_t>(Camera + FFMax.intPtrCam);
                                            if (IntPtrCam != 0) {
                                                SendResponse.Stage = 10;
                                                uintptr_t matrixOffset = string2Offset(WRAPPER_MARCO("0x100"));
                                                auto matrix = Read<D3DMatrix>(IntPtrCam + matrixOffset);
                                                auto dictionary = Read<MonoDictionary *>(BaseGame + FFMax.dictionary);

                                                if (dictionary) {
                                                    SendResponse.Stage = 11;
                                                    SendResponse.Probe[11] = (uintptr_t)dictionary;
                                                    int numValues = dictionary->getNumValues();
                                                    auto valuesPtr = dictionary->getValues();
                                                    auto LocalPosition = GetNodePosition(GetPlayerHeadTF(localPlayer));
                                                    uintptr_t framePreviousTarget = g_FeatureTarget;

                                                    // Prefetch the whole entry array in one
                                                    // process_vm_readv instead of one syscall per
                                                    // entry (0x18 bytes each, enemy ptr at +0x10).
                                                    // A short or failed read falls back to per-entry
                                                    // reads, so the result is identical.
                                                    const size_t kEntryStride = 0x18;
                                                    static std::vector<uint8_t> entryBuf;
                                                    bool entryBufOk = false;
                                                    if (numValues > 0 && numValues <= 8192) {
                                                        entryBuf.resize((size_t) numValues * kEntryStride);
                                                        entryBufOk = ReadBytes(valuesPtr, entryBuf.data(), entryBuf.size());
                                                    }

                                                    for (int x = 0; x < numValues; x++) {
                                                        uintptr_t enemyList;
                                                        if (entryBufOk) {
                                                            memcpy(&enemyList,
                                                                   entryBuf.data() + (size_t) x * kEntryStride + 0x10,
                                                                   sizeof(enemyList));
                                                        } else {
                                                            uintptr_t entryAddr = valuesPtr + (x * 0x18);
                                                            enemyList = Read<uintptr_t>(entryAddr + 0x10);
                                                        }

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

// The target package name is decoded at runtime, so it never appears as a
// plaintext string in the daemon binary and a static scan cannot tell which
// game this build targets.
static void DecodeTargetPackage(char *out, size_t outLen) {
    static const unsigned char enc[] = {
        0x39, 0x35, 0x37, 0x74, 0x3E, 0x2E, 0x29, 0x74, 0x3C, 0x28,
        0x3F, 0x3F, 0x3C, 0x33, 0x28, 0x3F, 0x37, 0x3B, 0x22
    };
    // volatile keeps the optimiser from constant-folding the XOR and writing
    // the plaintext name back into .rodata.
    volatile unsigned char key = 0x5A;
    size_t n = sizeof(enc);
    if (n >= outLen) n = outLen - 1;
    for (size_t i = 0; i < n; ++i) out[i] = (char)(enc[i] ^ key);
    out[n] = '\0';
}

static pid_t FindTargetProcess() {
    // Free Fire MAX only. Nothing else is attached to.
    char pkg[64];
    DecodeTargetPackage(pkg, sizeof(pkg));
    pid_t pid = FindPid(pkg);
    return pid > 0 ? pid : 0;
}

static pid_t WaitForTargetProcess(int attempts, useconds_t delayUs) {
    for (int i = 0; i < attempts; ++i) {
        pid_t pid = FindTargetProcess();
        if (pid > 0) return pid;
        if (i == 0 || i % 20 == 0)
            rxp::Log("target: still waiting (%d/%d)", i, attempts);
        usleep(delayUs);
    }
    return 0;
}

int main(int argc, char*argv[]){
    const char *cfgdir = (argc > 1) ? argv[1] : nullptr;

    /* Config is needed before the optional memfd re-exec. Init() is cheap and
     * idempotent; it is called again after HardenProcess() forks. */
    rxp::Init(cfgdir);
    rxp::Log("main: start pid=%d cfg=%s", (int)getpid(),
             (cfgdir && *cfgdir) ? cfgdir : "(none)");
    /* memfd is on by default now: the daemon normally has no executable file
     * on disk at all, so /proc/<pid>/exe and a filesystem sweep both come up
     * empty. The fallback path below keeps a device that refuses the exec
     * working instead of dying. */
    if (rxp::CfgInt("memfd", 1) && !getenv("RXP_MEMFD_DONE")) {
        setenv("RXP_MEMFD_DONE", "1", 1);
        rxp::Log("main: memfd re-exec requested");
        rxp::ReexecFromMemfd(argc, argv);
        /* exec failed (e.g. SELinux denies exec-from-memfd): keep running. */
        rxp::Log("main: memfd re-exec failed, continuing from disk");
    }

    HardenProcess(argc > 0 ? argv[0] : nullptr);
    rxp::Init(cfgdir);
    rxp::Log("main: daemonized pid=%d", (int)getpid());
    rxp::AntiFridaWatchdogStart();
    rxp::ApplyConfiguredFirewall();
    UnlinkSelf();

    if (InitServer() != 0) {
        rxp::Log("exit 2: InitServer failed");
        return 2;
    }
    if (!server.Accept()) {
        rxp::Log("exit 3: client handshake failed");
        return 3;
    }
    rxp::Log("client: handshake ok");

    // The game may still be loading when the menu starts the daemon.
    rxp::Log("target: waiting for game process");
    target_pid = WaitForTargetProcess(60, 500000);
    if (target_pid <= 0) {
        rxp::Log("exit 4: target not found in 30s");
        return 4;
    }
    rxp::Log("target: pid=%d", (int)target_pid);

    libAddress = FindCorrectLibBase();
    if (libAddress == 0) {
        rxp::Log("exit 5: libil2cpp base not found");
        return 5;
    }
    rxp::Log("target: libbase=0x%llx elf=0x%llx,0x%llx,0x%llx",
             (unsigned long long)libAddress, (unsigned long long)g_elf1,
             (unsigned long long)g_elf2, (unsigned long long)g_elf3);
    rxp::Log("target: libpath=%s elfclass=%d (%s)",
             g_libPath[0] ? g_libPath : "?", g_libClass,
             g_libClass == 2 ? "64-bit" : g_libClass == 1 ? "32-bit" : "unknown");
    if (g_libClass == 1)
        rxp::Log("target: WARNING 32-bit game - this build reads 64-bit pointers "
                 "and uses a 64-bit offset set, so the chain cannot resolve");

    /* AOB patches from <cfgdir>/patches.txt, with the game frozen only for the
     * duration of the write. No-op when the config is absent. */
    rxp::OnTarget(target_pid, "libil2cpp.so");
    rxp::Log("patches: OnTarget done");

    static bool aimSilentStarted = false;
    if (!aimSilentStarted) { 
        std::thread(SilentAimThread).detach(); 
        aimSilentStarted = true; 
    }

    /* Game restarts pick up a new pid; re-resolve, re-patch, keep the ESP
     * pointed at the live process instead of a dead one. */
    std::thread([]{
        for (;;) {
            sleep(2);
            pid_t p = FindTargetProcess();
            if (p > 0 && p != target_pid) {
                target_pid = p;
                libAddress = FindCorrectLibBase();
                rxp::Log("target: restarted pid=%d libbase=0x%llx class=%d path=%s",
                         (int)p, (unsigned long long)libAddress, g_libClass,
                         g_libPath[0] ? g_libPath : "?");
                rxp::OnTarget(p, "libil2cpp.so");
            }
        }
    }).detach();

    Request request{};
    int lastStage = -2;
    int lastPlayers = -1;
    while (server.receive(&request, sizeof(request)) > 0) {
        Response SendResponse{};

        /* Every non-ESP request is a user action: log it, so a toggle that
         * never reaches the daemon is distinguishable from a broken offset.
         * ESP runs per frame and is logged on stage transitions below. */
        if (request.Mode != Mode::EspMode)
            rxp::Log("req: mode=%d on=%d value=%d f=%g",
                     (int)request.Mode, (int)request.m_IsOn,
                     (int)request.value, (double)request.fvalue);

        if (request.Mode == Mode::InitMode || request.Mode == Mode::HackMode) {
            SendResponse.Success = true;
        } else if (request.Mode == Mode::EspMode) {
            g_screenWidth = request.ScreenWidth;
            g_screenHeight = request.ScreenHeight;
            CreateDataList(SendResponse);
            SendResponse.Success = true;

            /* Offset diagnostics: only log transitions, so a broken chain is
             * visible in the floating log without flooding it. */
            if (SendResponse.Stage != lastStage ||
                SendResponse.PlayerCount != lastPlayers) {
                lastStage = SendResponse.Stage;
                lastPlayers = SendResponse.PlayerCount;
                rxp::Log("esp: stage=%d players=%d lib=0x%llx p=%llx,%llx,%llx,%llx,%llx,%llx,%llx,%llx,%llx,%llx,%llx,%llx",
                         SendResponse.Stage, SendResponse.PlayerCount,
                         (unsigned long long)libAddress,
                         (unsigned long long)SendResponse.Probe[0],
                         (unsigned long long)SendResponse.Probe[1],
                         (unsigned long long)SendResponse.Probe[2],
                         (unsigned long long)SendResponse.Probe[3],
                         (unsigned long long)SendResponse.Probe[4],
                         (unsigned long long)SendResponse.Probe[5],
                         (unsigned long long)SendResponse.Probe[6],
                         (unsigned long long)SendResponse.Probe[7],
                         (unsigned long long)SendResponse.Probe[8],
                         (unsigned long long)SendResponse.Probe[9],
                         (unsigned long long)SendResponse.Probe[10],
                         (unsigned long long)SendResponse.Probe[11]);
            }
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
        } else if(request.Mode == 69) {
            /* ESP glitch fix (offsetY). The correction is applied on the app
             * side in Client.cpp; the daemon only acknowledges it. Without
             * this branch every touch of the slider logged "unhandled". */
            SendResponse.Success = true;
        } else {
            rxp::Log("req: unhandled mode=%d", (int)request.Mode);
        }
        server.send((void*)& SendResponse, sizeof(SendResponse));
    }

    track.store(false);
    fastReloadThreadKeepRunning = false;

    if (fastReloadThread.joinable()) fastReloadThread.join();
    return 0;
}