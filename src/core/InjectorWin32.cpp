#include "core/Injector.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

#include "core/Handle.h"
#include "platform/Platform.h"

namespace {
    constexpr DWORD kLoadTimeoutMs = 5000;

    using Bytes = resources::Bytes;

    UniqueHandle                  g_mapping;
    UniqueView<gamelink::Channel> g_channel;
    std::wstring                  g_payloadPath;

    std::wstring PayloadPath(Bytes payload) {
        uint32_t hash = 2166136261u;
        for (const unsigned char b : payload) hash = (hash ^ b) * 16777619u;

        const std::filesystem::path cache = platform::CacheDirectory();
        if (cache.empty()) return {};
        const std::wstring dir = cache.wstring() + L"\\";
        CreateDirectoryW(dir.c_str(), nullptr);

        wchar_t name[32];
        std::swprintf(name, std::size(name), L"JAAJPayload-%08X.dll", hash);
        return dir + name;
    }

    UniqueHandle OpenDenyingWrites(const std::wstring& path) {
        return UniqueHandle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
    }

    bool Matches(HANDLE file, Bytes payload) {
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart != static_cast<LONGLONG>(payload.size())) return false;
        std::vector<unsigned char> content(payload.size());
        DWORD                      read = 0;
        return ReadFile(file, content.data(), static_cast<DWORD>(content.size()), &read, nullptr) &&
               read == content.size() && std::ranges::equal(content, payload);
    }

    bool WritePayload(const std::wstring& path, Bytes payload) {
        UniqueHandle file(
            CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file) return false;
        DWORD      written = 0;
        const bool ok = WriteFile(file.Get(), payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr) &&
                        written == payload.size();
        file.Reset();
        if (!ok) DeleteFileW(path.c_str());
        return ok;
    }

    UniqueHandle LockPayload(const std::wstring& path, Bytes payload) {
        if (UniqueHandle lock = OpenDenyingWrites(path); lock && Matches(lock.Get(), payload)) return lock;
        if (!WritePayload(path, payload)) return {};
        UniqueHandle lock = OpenDenyingWrites(path);
        if (!lock || !Matches(lock.Get(), payload)) return {};
        return lock;
    }

    injector::Result LoadInto(DWORD pid, const std::wstring& dll) {
        const UniqueHandle process(OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_LIMITED_INFORMATION |
                                                   PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE,
                                               FALSE, pid));
        if (!process)
            return GetLastError() == ERROR_ACCESS_DENIED ? injector::Result::AccessDenied : injector::Result::Failed;

        BOOL wow64 = FALSE;
        if (!IsWow64Process(process.Get(), &wow64)) return injector::Result::Failed;
        if (wow64) return injector::Result::Java32Bit;

        const auto loadLibrary =
            reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        const SIZE_T bytes  = (dll.size() + 1) * sizeof(wchar_t);
        void*        remote = nullptr;
        bool         ok     = false;

        if (loadLibrary)
            remote = VirtualAllocEx(process.Get(), nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        ok = remote && WriteProcessMemory(process.Get(), remote, dll.c_str(), bytes, nullptr);

        bool finished = !ok;
        if (ok) {
            const UniqueHandle thread(CreateRemoteThread(process.Get(), nullptr, 0, loadLibrary, remote, 0, nullptr));
            DWORD              module = 0;
            finished                  = !thread || WaitForSingleObject(thread.Get(), kLoadTimeoutMs) == WAIT_OBJECT_0;
            ok                        = thread && finished && GetExitCodeThread(thread.Get(), &module) && module != 0;
        }

        if (remote && finished) VirtualFreeEx(process.Get(), remote, 0, MEM_RELEASE);
        return ok ? injector::Result::Loaded : injector::Result::Failed;
    }
}

namespace injector {
    gamelink::Channel* OpenChannel() {
        g_mapping = UniqueHandle(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                                    sizeof(gamelink::Channel), gamelink::kMappingName));
        if (!g_mapping) return nullptr;
        g_channel.reset(static_cast<gamelink::Channel*>(
            MapViewOfFile(g_mapping.Get(), FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(gamelink::Channel))));
        if (!g_channel) g_mapping.Reset();
        return g_channel.get();
    }

    void CloseChannel() {
        g_channel.reset();
        g_mapping.Reset();
    }

    bool IsLoaded(uint32_t pid) {
        const UniqueHandle marker(OpenMutexW(SYNCHRONIZE, FALSE, gamelink::MarkerName(pid).c_str()));
        return static_cast<bool>(marker);
    }

    Result Inject(uint32_t pid, Bytes payload) {
        if (g_payloadPath.empty()) g_payloadPath = PayloadPath(payload);
        const UniqueHandle lock = g_payloadPath.empty() ? UniqueHandle{} : LockPayload(g_payloadPath, payload);
        return lock ? LoadInto(pid, g_payloadPath) : Result::Failed;
    }
}
