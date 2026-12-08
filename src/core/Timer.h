#pragma once
#include <cstdint>

#ifdef _WIN32
#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

inline double NowMs() {
    static const double ticksPerMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / ticksPerMs;
}

inline uint64_t TickMs() { return GetTickCount64(); }

class PreciseTimer {
public:
    PreciseTimer()
        : handle_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {
        if (!handle_) handle_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
    ~PreciseTimer() {
        if (handle_) CloseHandle(handle_);
    }
    PreciseTimer(const PreciseTimer&)            = delete;
    PreciseTimer& operator=(const PreciseTimer&) = delete;

    void SleepMs(double ms) const {
        if (ms <= 0.0) return;
        if (!handle_) {
            Sleep(static_cast<DWORD>(ms));
            return;
        }

        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(ms * 10000.0);
        if (due.QuadPart == 0) due.QuadPart = -1;
        SetWaitableTimer(handle_, &due, 0, nullptr, nullptr, FALSE);
        WaitForSingleObject(handle_, INFINITE);
    }

    void SleepUntil(double deadlineMs) const { SleepMs(deadlineMs - NowMs()); }

private:
    HANDLE handle_ = nullptr;
};

#else
#include <cerrno>
#include <ctime>

inline double NowMs() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<double>(now.tv_sec) * 1000.0 + static_cast<double>(now.tv_nsec) / 1e6;
}

inline uint64_t TickMs() { return static_cast<uint64_t>(NowMs()); }

class PreciseTimer {
public:
    void SleepMs(double ms) const {
        if (ms <= 0.0) return;
        SleepUntil(NowMs() + ms);
    }

    void SleepUntil(double deadlineMs) const {
        if (deadlineMs <= NowMs()) return;
#ifdef __APPLE__
        timespec wait = ToTimespec(deadlineMs - NowMs());
        while (nanosleep(&wait, &wait) == -1 && errno == EINTR) {}
#else
        const timespec deadline = ToTimespec(deadlineMs);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, nullptr) == EINTR) {}
#endif
    }

private:
    static timespec ToTimespec(double ms) {
        if (ms < 0.0) ms = 0.0;
        const auto ns = static_cast<int64_t>(ms * 1e6);
        timespec   ts{};
        ts.tv_sec  = static_cast<time_t>(ns / 1000000000);
        ts.tv_nsec = static_cast<long>(ns % 1000000000);
        return ts;
    }
};
#endif
