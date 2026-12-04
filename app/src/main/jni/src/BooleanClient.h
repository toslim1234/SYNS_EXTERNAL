// Define enum types first
enum BoxType {
    BOX_STROKE = 0,
    BOX_FILLED = 1,
    BOX_CORNER = 2,
    BOX_ROUNDED = 3
};

enum LineType {
    LINE_TOP = 0,
    LINE_CENTER = 1,
    LINE_BOTTOM = 2
};

struct {
    bool aimbot = false;
    bool fovawm = false;
    bool selectTarget = false;
    float AimFov = 60;
    float AimDistance = 30;
    bool NoRecoil = false;
    bool NoRec = false;
    bool aimbotlock = false;
    bool undercam = false;
    bool silen4a = false;      // Silent aim (matches variable name)
    int aimbotType = 0;
    bool fastReload = false;
} pPlayer;

struct {
    bool Bypass = false;
    bool activar = false;
} Actived;

struct {
    bool espLinha = false;
    bool espCaixa = false;
    bool espHealth = false;
    bool espDistance = false;
    bool espName = false;
    bool espSkeleton = false;
    bool espIden360 = false;
    float textSize = 15.0f;    
    Color espColor = Color::White();
    float offsetX = 0.0f;
    float offsetY = 0.0f; // @ur_nikuu
    float fovOffsetX = -100.0f;  // FOV X position offset (adjust for left alignment)
    float fovOffsetY = 0.0f;  // FOV Y position offset
    BoxType boxType = BOX_STROKE;
    LineType lineType = LINE_TOP;
} pEspPlayer;

namespace cfg {
    namespace mods {
        bool spin_bot = false;
        float spin_speed = 25.0f;
    }
}