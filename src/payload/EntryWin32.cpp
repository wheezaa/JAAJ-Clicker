#include <windows.h>

#include "core/Handle.h"
#include "payload/Session.h"

namespace {
    using GetCreatedJavaVMsFn = jint(JNICALL*)(JavaVM**, jsize, jsize*);

    HMODULE g_module = nullptr;

    void RunWithChannel() {
        const UniqueHandle mapping(OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, gamelink::kMappingName));
        if (!mapping) return;
        const UniqueView<gamelink::Channel> channel(static_cast<gamelink::Channel*>(
            MapViewOfFile(mapping.Get(), FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(gamelink::Channel))));
        if (!channel) return;
        payload::RunSession(*channel);
    }

    void RunOnce() {
        const UniqueHandle marker(CreateMutexW(nullptr, FALSE, gamelink::MarkerName(GetCurrentProcessId()).c_str()));
        const bool         alreadyRunning = GetLastError() == ERROR_ALREADY_EXISTS;
        if (marker && !alreadyRunning) RunWithChannel();
    }

    DWORD WINAPI Worker(LPVOID) {
        RunOnce();
        FreeLibraryAndExitThread(g_module, 0);
    }
}

namespace payload {
    JavaVM* FindJavaVM() {
        HMODULE jvm = GetModuleHandleW(L"jvm.dll");
        if (!jvm) return nullptr;
        const auto getVms = reinterpret_cast<GetCreatedJavaVMsFn>(
            reinterpret_cast<void*>(GetProcAddress(jvm, "JNI_GetCreatedJavaVMs")));
        JavaVM* vm    = nullptr;
        jsize   count = 0;
        if (!getVms || getVms(&vm, 1, &count) != JNI_OK || count < 1) return nullptr;
        return vm;
    }

    bool OwnsForeground(const gamelink::Channel&) {
        HWND  foreground = GetForegroundWindow();
        DWORD pid        = 0;
        if (foreground) GetWindowThreadProcessId(foreground, &pid);
        return pid == GetCurrentProcessId();
    }

    uint32_t ProcessId() {
        return GetCurrentProcessId();
    }
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    g_module = instance;
    DisableThreadLibraryCalls(instance);
    const UniqueHandle worker(CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr));
    return worker ? TRUE : FALSE;
}
