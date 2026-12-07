#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <string>
#include <system_error>
#include <thread>

#include "core/Handle.h"
#include "payload/Session.h"

namespace {
    std::atomic<JavaVM*> g_vm{nullptr};
    std::atomic<bool>    g_running{false};

    UniqueFd LockMarker(const std::string& path) {
        UniqueFd file(open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600));
        if (!file) return {};
        struct flock lock{};
        lock.l_type   = F_WRLCK;
        lock.l_whence = SEEK_SET;
        if (fcntl(file.Get(), F_SETLK, &lock) != 0) return {};
        return file;
    }

    void RunWithChannel() {
        const std::string name = gamelink::ChannelName(getuid());
        const UniqueFd    memory(shm_open(name.c_str(), O_RDWR, 0));
        if (!memory) return;
        void* view = mmap(nullptr, sizeof(gamelink::Channel), PROT_READ | PROT_WRITE, MAP_SHARED, memory.Get(), 0);
        if (view == MAP_FAILED) return;
        payload::RunSession(*static_cast<gamelink::Channel*>(view));
        munmap(view, sizeof(gamelink::Channel));
    }

    void Worker(std::string markerPath) {
        if (const UniqueFd marker = LockMarker(markerPath)) {
            RunWithChannel();
            unlink(markerPath.c_str());
        }
        g_running = false;
    }
}

namespace payload {
    JavaVM* FindJavaVM() {
        return g_vm;
    }

    bool OwnsForeground(const gamelink::Channel& channel) {
        return channel.foregroundPid == ProcessId();
    }

    uint32_t ProcessId() {
        return static_cast<uint32_t>(getpid());
    }
}

extern "C" JNIEXPORT jint JNICALL Agent_OnAttach(JavaVM* vm, char* options, void*) {
    g_vm = vm;
    if (g_running.exchange(true)) return JNI_OK;
    try {
        std::thread(Worker, std::string(options ? options : "")).detach();
    } catch (const std::system_error&) {
        g_running = false;
        return JNI_ERR;
    }
    return JNI_OK;
}
