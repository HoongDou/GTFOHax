#include "globals.h"

namespace G {
    bool running = true;
    HMODULE hModule;
    HANDLE runThread;
    Present oPresent = NULL;
    ID3D11Device* pDevice = NULL;
    ID3D11DeviceContext* pContext = NULL;
    ID3D11RenderTargetView* mainRenderTargetView = NULL;
    WNDPROC oWndProc = NULL;
    HWND windowHwnd = NULL;
    hSetCursorPos oSetCursorPos = NULL;

    std::string configPath = "GTFOHax.json";

    std::mutex worldItemsMtx;
    std::mutex worldArtifMtx;
    std::mutex worldCarryMtx;
    std::mutex worldKeyMtx;
    std::mutex worldGenericMtx;
    std::mutex worldResourcePackMtx;
    std::mutex worldTerminalsMtx;
    std::mutex worldHSUMtx;
    std::mutex worldBulkheadMtx;
    std::mutex worldGeneratorMtx;
    std::mutex imguiMtx;
    std::mutex enemyAimMtx;
    std::mutex matrixMtx;

    bool initialized = false;
    bool showMenu = true;
    bool gameQuit = false;
    KeyBind menuKey(KeyBind::INSERT);
    KeyBind unloadKey(KeyBind::DEL);

    bool watermark = false;
    int watermarkCorner = 0;

    bool worldStackEnabled = true;
    float worldNearRadius = 10.0f;
    int worldLabelGap = 2;
    int worldLabelAlignPx = 24;
    int worldLabelAlign = 0;

    bool navAssistantEnabled = false;
    int navUpdateIntervalMs = 0;
    std::mutex navMtx;

    // ESP Diagnostic
    bool espDiagnostic = false;

    app::Camera* mainCamera = NULL;
    app::Matrix4x4 w2CamMatrix;
    app::Matrix4x4 projMatrix;
    app::Matrix4x4 viewMatrix;
    app::Matrix4x4 renderViewMatrix;
    app::PlayerAgent* localPlayer;
    int32_t screenHeight;
    int32_t screenWidth;

    ImFont* defaultFont;
    ImFont* espFont;
    bool chineseFontAvailable = false;

    std::queue<std::function<void()>> callbacks;
}