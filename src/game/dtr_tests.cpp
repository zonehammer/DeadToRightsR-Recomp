// DTRX_FRAMES=1 (tests): every 5 seconds the frame rate, the average, 99th percentile and longest frame.
#include "dtr/game.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <vector>

namespace dtr::tests
{
    void LogFrames()
    {
        static const bool s_on = std::getenv("DTRX_FRAMES") != nullptr;
        if (!s_on)
            return;
        using Clock = std::chrono::steady_clock;
        static std::vector<double> s_ms;
        static auto s_last = Clock::now(), s_start = s_last;
        const auto now = Clock::now();
        s_ms.push_back(std::chrono::duration<double, std::milli>(now - s_last).count());
        s_last = now;
        const double span = std::chrono::duration<double>(now - s_start).count();
        if (span < 5)
            return;
        std::sort(s_ms.begin(), s_ms.end());
        double sum = 0;
        for (double m : s_ms)
            sum += m;
        Log("frames: %.1f FPS, average %.2f ms, p99 %.2f ms, longest %.2f ms", s_ms.size() / span, sum / s_ms.size(),
            s_ms[size_t(double(s_ms.size() - 1) * 0.99)], s_ms.back());
        s_ms.clear();
        s_start = now;
    }
}
