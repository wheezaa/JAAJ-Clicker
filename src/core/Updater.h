#pragma once
#include <string>

namespace updater {
    enum class Phase { Idle, Checking, UpToDate, CheckFailed, Available, Downloading, InstallFailed, Ready };

    struct Status {
        Phase       phase = Phase::Idle;
        std::string version;
        std::string notes;
        float       progress = 0.0f;
    };

    const char* CurrentVersion();

    void   Start();
    void   Stop();
    Status GetStatus();
    void   CheckNow();
    void   Install();

    void SetRestart(bool restart);
    bool RestartRequested();
}
