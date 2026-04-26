// aimbot.cpp - компилировать как DLL (x86)

#include <windows.h>
#include <d3d9.h>
#include <cmath>

struct CVector { float x, y, z; };
struct Vector2 { float x, y; };

// ================ ПЕРЕМЕННЫЕ ================
bool aimbot_enabled = false;     // выключен
bool show_menu = true;           // меню открыто
float aimbot_fov = 150.0f;

// Адреса
#define ADDR_LOCAL_PED      0xB6F5F0
#define ADDR_GET_BONE       0x5E4280
#define ADDR_IS_VISIBLE     0x56A490
#define ADDR_FIRE_HIT       0x73FB10

// ================ ФУНКЦИИ ================
void* GetLocalPed() { return *(void**)ADDR_LOCAL_PED; }

void GetBonePos(void* ped, CVector* out, int bone) {
    ((void(__thiscall*)(void*, CVector*, int))ADDR_GET_BONE)(ped, out, bone);
}

bool IsVisible(CVector target) {
    void* local = GetLocalPed();
    if (!local) return false;
    CVector start;
    GetBonePos(local, &start, 6);
    start.z += 0.3f;
    float dist = sqrt(pow(target.x - start.x, 2) + pow(target.y - start.y, 2) + pow(target.z - start.z, 2));
    if (dist > 150.0f) return false;
    return ((bool(__cdecl*)(CVector*, CVector*, bool, bool, bool, bool, bool, bool, bool))ADDR_IS_VISIBLE)(&start, &target, true, true, false, true, false, false, false);
}

Vector2 ScreenCoords(float x, float y, float z) {
    const float* m = (float*)0xB6FA2C;
    DWORD w = *(DWORD*)0xC17044, h = *(DWORD*)0xC17048;
    float rx = (z * m[8]) + (y * m[4]) + (x * m[0]) + m[12];
    float ry = (z * m[9]) + (y * m[5]) + (x * m[1]) + m[13];
    float rz = (z * m[10]) + (y * m[6]) + (x * m[2]) + m[14];
    if (rz <= 0.01f) return { -1, -1 };
    float inv = 1.0f / rz;
    return { rx * inv * w, ry * inv * h };
}

bool FindTarget(CVector& outPos) {
    void* localPed = GetLocalPed();
    if (!localPed) return false;
    
    DWORD sampDll = (DWORD)GetModuleHandleA("samp.dll");
    if (!sampDll) return false;
    
    DWORD info = *(DWORD*)(sampDll + 0x26E8DC);
    if (!info) return false;
    DWORD pools = *(DWORD*)(info + 0x3DE);
    if (!pools) return false;
    DWORD playerPool = *(DWORD*)(pools + 0x8);
    if (!playerPool) return false;
    int* isConnected = (int*)(playerPool + 0xFB4);
    if (!isConnected) return false;
    DWORD* players = *(DWORD**)(playerPool + 0x4);
    if (!players) return false;
    
    CVector startTrace;
    uint8_t weapon = *(uint8_t*)((DWORD)localPed + 0x718);
    
    if (weapon == 34) {
        float* cam = (float*)0xB6F9CC;
        startTrace = { cam[12], cam[13], cam[14] };
    } else {
        GetBonePos(localPed, &startTrace, 6);
        startTrace.z += 0.3f;
    }
    
    float bestDist = 300.0f;
    bool found = false;
    
    for (int i = 1; i <= 1000; i++) {
        if (!isConnected[i]) continue;
        DWORD remotePlayer = players[i];
        if (!remotePlayer) continue;
        DWORD playerData = *(DWORD*)remotePlayer;
        if (!playerData) continue;
        float hp = *(float*)(playerData + 0x1B0);
        if (hp <= 0.0f) continue;
        void* ped = *(void**)(playerData + 0x30);
        if (!ped) continue;
        
        CVector bonePos;
        GetBonePos(ped, &bonePos, 3);
        float dist = sqrt(pow(bonePos.x - startTrace.x, 2) + pow(bonePos.y - startTrace.y, 2) + pow(bonePos.z - startTrace.z, 2));
        if (dist > bestDist) continue;
        if (!IsVisible(bonePos)) continue;
        
        bestDist = dist;
        outPos = bonePos;
        found = true;
    }
    return found;
}

// ================ ХУК ВЫСТРЕЛА ================
bool(__thiscall* originalFireHit)(void*, void*, CVector*, CVector*, void*, CVector*, CVector*, bool, bool) = (bool(__thiscall*)(void*, void*, CVector*, CVector*, void*, CVector*, CVector*, bool, bool))ADDR_FIRE_HIT;

bool __fastcall HookFireHit(void* pThis, void* edx, void* pFiringEntity, CVector* pOrigin, CVector* pMuzzlePosn, 
                            void* pTargetEntity, CVector* pTarget, CVector* pOriginForDriveBy, bool bUnk, bool bMuzzle) {
    
    if (aimbot_enabled && pFiringEntity == GetLocalPed()) {
        CVector targetPos;
        if (FindTarget(targetPos)) {
            Vector2 screen = ScreenCoords(targetPos.x, targetPos.y, targetPos.z);
            if (screen.x != -1) {
                float cx = GetSystemMetrics(SM_CXSCREEN) / 2.0f;
                float cy = GetSystemMetrics(SM_CYSCREEN) / 2.0f;
                float dist2D = sqrt(pow(cx - screen.x, 2) + pow(cy - screen.y, 2));
                if (dist2D <= aimbot_fov) {
                    return originalFireHit(pThis, pFiringEntity, pOrigin, pMuzzlePosn, pTargetEntity, &targetPos, pOriginForDriveBy, bUnk, bMuzzle);
                }
            }
        }
    }
    return originalFireHit(pThis, pFiringEntity, pOrigin, pMuzzlePosn, pTargetEntity, pTarget, pOriginForDriveBy, bUnk, bMuzzle);
}

// ================ МЕНЮ ================
HWND g_hWnd = NULL;

void DrawMenu() {
    if (!show_menu) return;
    HDC hdc = GetDC(g_hWnd);
    if (!hdc) return;
    
    RECT rect = { 150, 150, 450, 320 };
    HBRUSH bg = CreateSolidBrush(RGB(25, 25, 35));
    FillRect(hdc, &rect, bg);
    DeleteObject(bg);
    
    HPEN border = CreatePen(PS_SOLID, 2, RGB(0, 150, 200));
    SelectObject(hdc, border);
    Rectangle(hdc, rect.left, rect.top, rect.right, rect.bottom);
    DeleteObject(border);
    
    SetBkMode(hdc, TRANSPARENT);
    HFONT bigFont = CreateFont(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, "Arial");
    HFONT normFont = CreateFont(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, "Arial");
    
    SelectObject(hdc, bigFont);
    SetTextColor(hdc, RGB(0, 200, 200));
    TextOutA(hdc, 220, 165, "AIMBOT", 6);
    
    SelectObject(hdc, normFont);
    
    if (aimbot_enabled) {
        SetTextColor(hdc, RGB(0, 255, 0));
        TextOutA(hdc, 180, 210, "[ ENABLED ]", 11);
    } else {
        SetTextColor(hdc, RGB(255, 0, 0));
        TextOutA(hdc, 180, 210, "[ DISABLED ]", 12);
    }
    
    SetTextColor(hdc, RGB(200, 200, 200));
    TextOutA(hdc, 180, 250, "Press [ENTER] to toggle", 22);
    TextOutA(hdc, 180, 280, "Press [INSERT] to close", 22);
    
    DeleteObject(bigFont);
    DeleteObject(normFont);
    ReleaseDC(g_hWnd, hdc);
}

void DrawFOV() {
    if (!aimbot_enabled) return;
    HDC hdc = GetDC(g_hWnd);
    if (!hdc) return;
    
    int cx = GetSystemMetrics(SM_CXSCREEN) / 2;
    int cy = GetSystemMetrics(SM_CYSCREEN) / 2;
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 0, 0));
    SelectObject(hdc, pen);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Ellipse(hdc, cx - (int)aimbot_fov, cy - (int)aimbot_fov, cx + (int)aimbot_fov, cy + (int)aimbot_fov);
    DeleteObject(pen);
    ReleaseDC(g_hWnd, hdc);
}

// ================ ОБРАБОТКА КЛАВИШ ================
void HandleKeys() {
    if (GetAsyncKeyState(VK_INSERT) & 1) {
        show_menu = !show_menu;
    }
    if (show_menu && (GetAsyncKeyState(VK_RETURN) & 1)) {
        aimbot_enabled = !aimbot_enabled;
    }
}

// ================ ХУК D3D ================
typedef long(__stdcall* EndScene_t)(LPDIRECT3DDEVICE9);
EndScene_t oEndScene = NULL;

long __stdcall HookEndScene(LPDIRECT3DDEVICE9 pDevice) {
    if (g_hWnd) {
        HandleKeys();
        DrawMenu();
        DrawFOV();
    }
    return oEndScene(pDevice);
}

void* GetEndScene() {
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = DefWindowProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = "Dummy";
    RegisterClass(&wc);
    HWND hWnd = CreateWindow("Dummy", NULL, WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
    D3DPRESENT_PARAMETERS pp = { 0 };
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hWnd;
    IDirect3DDevice9* device = NULL;
    d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &device);
    void* result = (*(void***)device)[42];
    device->Release();
    d3d->Release();
    DestroyWindow(hWnd);
    UnregisterClass("Dummy", wc.hInstance);
    return result;
}

// ================ MAIN ================
DWORD WINAPI MainThread(LPVOID) {
    while (!GetModuleHandleA("samp.dll")) Sleep(100);
    g_hWnd = FindWindowA("Grand Theft Auto San Andreas", NULL);
    if (!g_hWnd) return 0;
    
    void* endScene = GetEndScene();
    if (endScene) {
        DWORD old;
        VirtualProtect(endScene, 5, PAGE_EXECUTE_READWRITE, &old);
        oEndScene = (EndScene_t)endScene;
        BYTE jmp[] = { 0xE9, 0,0,0,0 };
        *(DWORD*)(jmp + 1) = (DWORD)HookEndScene - (DWORD)endScene - 5;
        memcpy(endScene, jmp, 5);
        VirtualProtect(endScene, 5, old, &old);
    }
    
    DWORD old2;
    VirtualProtect((void*)ADDR_FIRE_HIT, 5, PAGE_EXECUTE_READWRITE, &old2);
    BYTE jmp2[] = { 0xE9, 0,0,0,0 };
    *(DWORD*)(jmp2 + 1) = (DWORD)HookFireHit - ADDR_FIRE_HIT - 5;
    memcpy((void*)ADDR_FIRE_HIT, jmp2, 5);
    VirtualProtect((void*)ADDR_FIRE_HIT, 5, old2, &old2);
    
    while (!(GetAsyncKeyState(VK_END) & 1)) Sleep(50);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
        CreateThread(NULL, 0, MainThread, NULL, 0, NULL);
    }
    return TRUE;
}'