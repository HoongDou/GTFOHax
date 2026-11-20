#pragma once
#include "pch-il2cpp.h"
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include "kiero.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <queue>
#include <functional>
#include <string>
#include <memory>
#include <thread>
#include "InputUtil.h"
#include <mutex>


typedef HRESULT(__stdcall* Present) (IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
typedef BOOL(WINAPI* hSetCursorPos) (int X, int Y);

namespace G {
    extern bool running;
    extern HMODULE hModule;
    extern HANDLE runThread;
    extern Present oPresent;
    extern ID3D11Device* pDevice;
    extern ID3D11DeviceContext* pContext;
    extern ID3D11RenderTargetView* mainRenderTargetView;
    extern WNDPROC oWndProc;
    extern HWND windowHwnd;
    extern hSetCursorPos oSetCursorPos;

    extern std::string configPath;

    extern std::mutex worldItemsMtx;
    extern std::mutex worldArtifMtx;
    extern std::mutex worldCarryMtx;
    extern std::mutex worldKeyMtx;
    extern std::mutex worldGenericMtx;
    extern std::mutex worldResourcePackMtx;
    extern std::mutex worldTerminalsMtx;
    extern std::mutex worldHSUMtx;
    extern std::mutex worldBulkheadMtx;
    extern std::mutex worldGeneratorMtx;
    extern std::mutex imguiMtx;
    extern std::mutex enemyAimMtx;
    extern std::mutex matrixMtx;

    extern bool initialized;
    extern bool showMenu;
    extern bool gameQuit;
    extern KeyBind menuKey;
    extern KeyBind unloadKey;

    extern bool watermark;
    extern int watermarkCorner;

    // World ESP label stacking. Closer than worldNearRadius is drawn on the object immediately.
    // Farther labels are laid out at their own screen position first and only pushed down when their
    // text rectangle would overlap one already placed (worldLabelGap = extra spacing in pixels).
    // Entries are ordered by type (nearest member first), then by distance, so same kinds group up.
    extern bool worldStackEnabled;
    extern float worldNearRadius;
    extern int worldLabelGap;
    // Labels whose screen X differ by at most this many pixels are snapped to one column. Without it
    // the layout jitters every frame and the push chain flickers.
    extern int worldLabelAlignPx;
    // 0 = left, 1 = center, 2 = right. Applies inside a column: every label in a column shares one
    // left (or right) edge, so a stack reads as a block instead of a ragged one.
    extern int worldLabelAlign;

    // Objective assistant: for every warden objective item we already track, its node distance from
    // the player and whether it is solved. Off by default.
    extern bool navAssistantEnabled;
    // 0 = recompute every frame. Raise it on a weak machine: GetDistanceBetweenToNodes runs a graph
    // search per objective.
    extern int navUpdateIntervalMs;
    extern std::mutex navMtx;

    // ESP Diagnostic
    extern bool espDiagnostic;

    extern app::Camera* mainCamera;
    extern app::Matrix4x4 w2CamMatrix;
    extern app::Matrix4x4 projMatrix;
    extern app::Matrix4x4 viewMatrix;
    struct NavOriginSample {
        app::Vector3 position{};
        app::PlayerAgent* owner{};
        app::Camera* camera{};
        unsigned long long sequence{};
    };
    extern NavOriginSample updateNavOrigin, renderNavOrigin;
    extern app::Matrix4x4 renderViewMatrix;
    extern app::PlayerAgent* localPlayer;
    extern int32_t screenHeight;
    extern int32_t screenWidth;

    extern ImFont* defaultFont;
    extern ImFont* espFont;
    extern bool chineseFontAvailable;

    extern std::queue<std::function<void(void)>> callbacks;
}
