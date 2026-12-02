#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

struct ModConfig {
    int targetYear = 2026;
    bool autoLock = true;
    int activationKey = VK_F7; // 0x76
    uintptr_t yearAddress = 0x00000000;
};

static ModConfig g_Config;
static bool g_IsLocked = false;
static std::filesystem::path g_ModDir;
static std::filesystem::path g_IniPath;

static void LogMessage(const std::string& msg) {
    std::ofstream log(g_ModDir / L"BirthYearExt.log", std::ios::app);
    if (log.is_open()) {
        log << msg << "\n";
    }
}

static void LoadConfig() {
    wchar_t buffer[128] = { 0 };

    g_Config.targetYear = GetPrivateProfileIntW(L"Settings", L"TargetYear", 2026, g_IniPath.c_str());
    g_Config.autoLock = GetPrivateProfileIntW(L"Settings", L"AutoLock", 1, g_IniPath.c_str()) != 0;

    GetPrivateProfileStringW(L"Settings", L"ActivationKey", L"0x76", buffer, 128, g_IniPath.c_str());
    g_Config.activationKey = static_cast<int>(wcstoul(buffer, nullptr, 0));

    GetPrivateProfileStringW(L"Settings", L"YearAddress", L"0x00000000", buffer, 128, g_IniPath.c_str());
    g_Config.yearAddress = static_cast<uintptr_t>(wcstoul(buffer, nullptr, 0));

    g_IsLocked = g_Config.autoLock;
}

static bool WriteYearToMemory(int year) {
    if (g_Config.yearAddress == 0) {
        return false;
    }

    int* pYear = reinterpret_cast<int*>(g_Config.yearAddress);
    DWORD oldProtect = 0;

    // Ensure the target memory page is writable before modifying
    if (VirtualProtect(pYear, sizeof(int), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        if (*pYear != year) {
            *pYear = year;
        }
        VirtualProtect(pYear, sizeof(int), oldProtect, &oldProtect);
        return true;
    }
    return false;
}

static DWORD WINAPI ModThread(LPVOID param) {
    HMODULE hMod = static_cast<HMODULE>(param);

    wchar_t modPath[MAX_PATH] = { 0 };
    GetModuleFileNameW(hMod, modPath, MAX_PATH);
    g_ModDir = std::filesystem::path(modPath).parent_path();
    g_IniPath = g_ModDir / L"BirthYearExt.ini";

    LoadConfig();
    LogMessage("BirthYearExt loaded. TargetYear=" + std::to_string(g_Config.targetYear) +
               ", AutoLock=" + std::to_string(g_Config.autoLock ? 1 : 0));

    if (g_Config.yearAddress == 0) {
        LogMessage("WARNING: YearAddress is 0x00000000 in BirthYearExt.ini. Set a valid memory address.");
    }

    bool keyWasDown = false;

    while (true) {
        // Check F7 (or configured ActivationKey) press
        bool keyIsDown = (GetAsyncKeyState(g_Config.activationKey) & 0x8000) != 0;
        if (keyIsDown && !keyWasDown) {
            // Reload INI in case the user edited TargetYear while the game was open
            LoadConfig();
            g_IsLocked = !g_IsLocked;

            if (g_IsLocked) {
                if (WriteYearToMemory(g_Config.targetYear)) {
                    Beep(880, 120); // High beep = Activated & Locked
                    LogMessage("Activated and locked TargetYear: " + std::to_string(g_Config.targetYear));
                } else {
                    Beep(300, 200); // Low beep = Failed (check YearAddress)
                    LogMessage("Failed to write TargetYear. Check YearAddress.");
                }
            } else {
                Beep(520, 120); // Mid beep = Unlocked
                LogMessage("Year lock toggled OFF.");
            }
        }
        keyWasDown = keyIsDown;

        // Continuously enforce TargetYear if AutoLock is active or F7 toggled it on
        if (g_IsLocked && g_Config.yearAddress != 0) {
            WriteYearToMemory(g_Config.targetYear);
        }

        Sleep(150);
    }

    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        HANDLE hThread = CreateThread(nullptr, 0, ModThread, hModule, 0, nullptr);
        if (hThread) {
            CloseHandle(hThread);
        }
    }
    return TRUE;
}
