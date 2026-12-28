#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "platform/Platform.h"
#include "platform/Tones.h"

namespace {
    SDL_AudioStream* g_stream = nullptr;

    bool OpenStream() {
        if (g_stream) return true;
        if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, platform::kToneRate};
        g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        return g_stream && SDL_ResumeAudioStreamDevice(g_stream);
    }

    void SDLCALL PlayOnMainThread(void* tone) {
        if (!OpenStream()) return;
        const std::vector<int16_t> samples =
            platform::ToneSamples(static_cast<platform::Tone>(reinterpret_cast<uintptr_t>(tone)));
        SDL_ClearAudioStream(g_stream);
        SDL_PutAudioStreamData(g_stream, samples.data(), static_cast<int>(samples.size() * sizeof(int16_t)));
        SDL_FlushAudioStream(g_stream);
    }
}

namespace platform {
    void PlayTone(Tone tone) {
        SDL_RunOnMainThread(PlayOnMainThread, reinterpret_cast<void*>(static_cast<uintptr_t>(tone)), false);
    }
}
