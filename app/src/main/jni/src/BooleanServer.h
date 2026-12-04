// BooleanServer.h
struct {
    bool aimbot = false;
    bool fovawm = false;
    bool selectTarget = false;
    float AimFov = 60;
    float AimDistance = 30;
    bool NoRecoil = false;
    bool aimbotlock = false;
    bool undercam = false;
    bool silen4a = false;      // Silent aim (matches variable name)
    int aimbotType = 0;
    bool fastReload = false;
} pPlayer;

struct {
    bool activar = false;
} Actived;

namespace cfg {
    namespace mods {
        bool spin_bot = false;
        float spin_speed = 25.0f;
    }
}