#include "Engine/Platform/Time.h"

#include <algorithm>
#include <chrono>

namespace Engine {
    namespace {
        using Clock = std::chrono::steady_clock;

        Clock::time_point s_lastTime = Clock::now();
        float s_unscaledDeltaTime = 0.0f;
        float s_timeScale = 1.0f;
        double s_totalTime = 0.0;
        std::uint64_t s_frameCount = 0;
    } // namespace

    void Time::Reset() {
        s_lastTime = Clock::now();
        s_unscaledDeltaTime = 0.0f;
        s_totalTime = 0.0;
        s_frameCount = 0;
    }

    void Time::Tick() {
        const Clock::time_point now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - s_lastTime).count();
        s_lastTime = now;
        s_unscaledDeltaTime = std::clamp(elapsed, 0.0f, kMaxDeltaTime);
        s_totalTime += s_unscaledDeltaTime;
        ++s_frameCount;
    }

    float Time::GetDeltaTime() { return s_unscaledDeltaTime * s_timeScale; }

    float Time::GetUnscaledDeltaTime() { return s_unscaledDeltaTime; }

    double Time::GetTotalTime() { return s_totalTime; }

    std::uint64_t Time::GetFrameCount() { return s_frameCount; }

    float Time::GetTimeScale() { return s_timeScale; }

    void Time::SetTimeScale(float timeScale) { s_timeScale = std::max(timeScale, 0.0f); }
} // namespace Engine
