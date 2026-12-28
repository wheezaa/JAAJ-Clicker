#include "core/Injector.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "core/Handle.h"
#include "core/Timer.h"
#include "platform/Platform.h"

namespace {
    namespace fs = std::filesystem;
    using Bytes  = resources::Bytes;

    constexpr double kAttachTimeoutMs = 5000.0;
    constexpr double kAttachPollMs    = 50.0;
    constexpr int    kSocketTimeoutS  = 5;
#ifdef __APPLE__
    constexpr char kLibrarySuffix[] = ".dylib";
#else
    constexpr char kLibrarySuffix[] = ".so";
#endif

    gamelink::Channel* g_channel = nullptr;
    std::string        g_channelName;

    fs::path LockPath(uint32_t pid) { return platform::CacheDirectory() / ("link-" + std::to_string(pid) + ".lock"); }

    fs::path PayloadPath(const fs::path& dir, Bytes payload) {
        uint32_t hash = 2166136261u;
        for (unsigned char b : payload) hash = (hash ^ b) * 16777619u;
        char name[40];
        std::snprintf(name, sizeof(name), "JAAJPayload-%08X%s", hash, kLibrarySuffix);
        return dir / name;
    }

    bool FileMatches(const fs::path& path, Bytes payload) {
        std::ifstream file(path, std::ios::binary);
        if (!file) return false;
        const std::vector<unsigned char> content{std::istreambuf_iterator<char>(file),
                                                 std::istreambuf_iterator<char>()};
        return std::ranges::equal(content, payload);
    }

    bool WriteBytes(const fs::path& path, Bytes payload) {
        UniqueFd file(open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0700));
        if (!file) return false;
        size_t written = 0;
        while (written < payload.size()) {
            const ssize_t n = write(file.Get(), payload.data() + written, payload.size() - written);
            if (n <= 0) return false;
            written += static_cast<size_t>(n);
        }
        return true;
    }

    bool EnsurePayload(const fs::path& path, Bytes payload) {
        if (FileMatches(path, payload)) return true;
        const fs::path  temp = path.string() + ".tmp";
        std::error_code error;
        if (!WriteBytes(temp, payload)) {
            fs::remove(temp, error);
            return false;
        }
        fs::rename(temp, path, error);
        return !error && FileMatches(path, payload);
    }

    std::optional<std::string> ProcStatusField(uint32_t pid, const char* field) {
        std::ifstream     status("/proc/" + std::to_string(pid) + "/status");
        const std::string prefix = std::string(field) + ":";
        std::string       line;
        while (std::getline(status, line))
            if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
        return std::nullopt;
    }

    uint32_t NamespacePid(uint32_t pid) {
#ifdef __APPLE__
        return pid;
#else
        const std::optional<std::string> field = ProcStatusField(pid, "NSpid");
        if (!field) return pid;
        std::istringstream values(*field);
        uint32_t           last = pid;
        for (uint32_t value = 0; values >> value;) last = value;
        return last;
#endif
    }

    fs::path AttachDirectory(uint32_t pid) {
#ifdef __APPLE__
        (void)pid;
        char         dir[PATH_MAX] = {};
        const size_t size          = confstr(_CS_DARWIN_USER_TEMP_DIR, dir, sizeof(dir));
        if (size == 0 || size > sizeof(dir)) return "/tmp";
        return dir;
#else
        return "/proc/" + std::to_string(pid) + "/root/tmp";
#endif
    }

    bool CatchesQuitSignal(uint32_t pid) {
#ifdef __APPLE__
        int        mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, static_cast<int>(pid)};
        kinfo_proc info{};
        size_t     size = sizeof(info);
        if (sysctl(mib, 4, &info, &size, nullptr, 0) != 0 || size == 0) return false;
        return (info.kp_proc.p_sigcatch & sigmask(SIGQUIT)) != 0;
#else
        const std::optional<std::string> field = ProcStatusField(pid, "SigCgt");
        if (!field) return false;
        const unsigned long long caught = std::strtoull(field->c_str(), nullptr, 16);
        return ((caught >> (SIGQUIT - 1)) & 1ULL) != 0;
#endif
    }

    bool IsSocket(const fs::path& path) {
        struct stat info{};
        return stat(path.c_str(), &info) == 0 && S_ISSOCK(info.st_mode);
    }

    bool StartAttachListener(uint32_t pid, uint32_t namespacePid, const fs::path& socketPath) {
        if (IsSocket(socketPath)) return true;
        if (!CatchesQuitSignal(pid)) return false;

        const fs::path trigger = AttachDirectory(pid) / (".attach_pid" + std::to_string(namespacePid));
        if (!UniqueFd(open(trigger.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600))) return false;

        bool started = false;
        if (kill(static_cast<pid_t>(pid), SIGQUIT) == 0) {
            const PreciseTimer timer;
            for (double waited = 0.0; waited < kAttachTimeoutMs && !started; waited += kAttachPollMs) {
                timer.SleepMs(kAttachPollMs);
                started = IsSocket(socketPath);
            }
        }
        unlink(trigger.c_str());
        return started;
    }

    bool SendAll(int fd, const std::string& data) {
#ifdef MSG_NOSIGNAL
        constexpr int kFlags = MSG_NOSIGNAL;
#else
        constexpr int kFlags = 0;
#endif
        size_t sent = 0;
        while (sent < data.size()) {
            const ssize_t n = send(fd, data.data() + sent, data.size() - sent, kFlags);
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    std::optional<std::string> LoadAgent(const fs::path& socketPath, const fs::path& library,
                                         const std::string& options) {
        sockaddr_un       address{};
        const std::string socketText = socketPath.string();
        if (socketText.size() >= sizeof(address.sun_path)) return std::nullopt;
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path, socketText.c_str(), socketText.size() + 1);

        const UniqueFd connection(socket(AF_UNIX, SOCK_STREAM, 0));
        if (!connection) return std::nullopt;
        const timeval timeout{kSocketTimeoutS, 0};
        setsockopt(connection.Get(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(connection.Get(), SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#ifdef SO_NOSIGPIPE
        const int noSignal = 1;
        setsockopt(connection.Get(), SOL_SOCKET, SO_NOSIGPIPE, &noSignal, sizeof(noSignal));
#endif
        if (connect(connection.Get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
            return std::nullopt;

        std::string request;
        for (const std::string& part :
             {std::string("1"), std::string("load"), library.string(), std::string("true"), options}) {
            request += part;
            request += '\0';
        }
        if (!SendAll(connection.Get(), request)) return std::nullopt;

        std::string response;
        char        buffer[256];
        for (ssize_t n; (n = recv(connection.Get(), buffer, sizeof(buffer), 0)) > 0;)
            response.append(buffer, static_cast<size_t>(n));
        return response;
    }

    bool LoadSucceeded(const std::string& response) {
        std::istringstream lines(response);
        std::string        status;
        std::string        result;
        if (!std::getline(lines, status) || status != "0" || !std::getline(lines, result)) return false;
        const size_t start = result.find_last_not_of("-0123456789");
        return result.substr(start == std::string::npos ? 0 : start + 1) == "0";
    }
}

namespace injector {
    gamelink::Channel* OpenChannel() {
        g_channelName = gamelink::ChannelName(getuid());
        shm_unlink(g_channelName.c_str());
        const UniqueFd memory(shm_open(g_channelName.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600));
        if (!memory || ftruncate(memory.Get(), static_cast<off_t>(sizeof(gamelink::Channel))) != 0) {
            shm_unlink(g_channelName.c_str());
            return nullptr;
        }
        void* view = mmap(nullptr, sizeof(gamelink::Channel), PROT_READ | PROT_WRITE, MAP_SHARED, memory.Get(), 0);
        if (view == MAP_FAILED) {
            shm_unlink(g_channelName.c_str());
            return nullptr;
        }
        g_channel = static_cast<gamelink::Channel*>(view);
        return g_channel;
    }

    void CloseChannel() {
        if (g_channel) munmap(g_channel, sizeof(gamelink::Channel));
        g_channel = nullptr;
        if (!g_channelName.empty()) shm_unlink(g_channelName.c_str());
    }

    bool IsLoaded(uint32_t pid) {
        const UniqueFd file(open(LockPath(pid).c_str(), O_RDWR | O_CLOEXEC));
        if (!file) return false;
        struct flock probe{};
        probe.l_type   = F_WRLCK;
        probe.l_whence = SEEK_SET;
        return fcntl(file.Get(), F_GETLK, &probe) == 0 && probe.l_type != F_UNLCK;
    }

    Result Inject(uint32_t pid, Bytes payload) {
        const fs::path  dir = platform::CacheDirectory();
        std::error_code error;
        if (dir.empty()) return Result::Failed;
        if (fs::create_directories(dir, error)) fs::permissions(dir, fs::perms::owner_all, error);
        if (error) return Result::Failed;

        const fs::path library = PayloadPath(dir, payload);
        if (!EnsurePayload(library, payload)) return Result::Failed;

        const uint32_t namespacePid = NamespacePid(pid);
        const fs::path socketPath   = AttachDirectory(pid) / (".java_pid" + std::to_string(namespacePid));
        if (!StartAttachListener(pid, namespacePid, socketPath)) return Result::Failed;

        const std::optional<std::string> response = LoadAgent(socketPath, library, LockPath(pid).string());
        return response && LoadSucceeded(*response) ? Result::Loaded : Result::Failed;
    }
}
