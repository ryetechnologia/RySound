#include "rysound/engine.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <atomic>
#include <thread>
int main() {
    assert(rysound_abi_version() == 0x00020000u);
    rysound_reset();

    float x[] = {0.5f, -0.5f, 2.0f, -2.0f};
    assert(rysound_set_gain(0.0f) == 0);
    assert(rysound_set_limiter(0.8f) == 0);
    assert(rysound_process(x, 2, 2) == 0);
    assert(std::fabs(x[0] - 0.5f) < 0.0001f);
    assert(x[2] > 0.79f && x[2] <= 0.8f);
    assert(x[3] < -0.79f && x[3] >= -0.8f);

    // Every effect instance owns independent settings.
    rysound_state_t first{}, second{};
    rysound_state_init(&first);
    rysound_state_init(&second);
    assert(rysound_state_set_gain(&first, 6.0f) == 0);
    assert(rysound_state_set_limiter(&first, 0.75f) == 0);
    float first_sample[] = {0.5f};
    float second_sample[] = {0.5f};
    assert(rysound_state_process(&first, first_sample, 1, 1) == 0);
    assert(rysound_state_process(&second, second_sample, 1, 1) == 0);
    assert(first_sample[0] > second_sample[0]);
    rysound_state_reset(&first);
    float reset_sample[] = {0.5f};
    assert(rysound_state_process(&first, reset_sample, 1, 1) == 0);
    assert(std::fabs(reset_sample[0] - 0.5f) < 0.0001f);

    assert(rysound_set_gain(-24.0f) == 0);
    assert(rysound_set_gain(12.0f) == 0);
    assert(rysound_set_gain(12.01f) == -1);
    assert(rysound_set_gain(-24.01f) == -1);
    assert(rysound_set_gain(std::numeric_limits<float>::quiet_NaN()) == -1);
    assert(rysound_set_limiter(0.05f) == -1);
    assert(rysound_set_limiter(1.01f) == -1);
    assert(rysound_set_limiter(std::numeric_limits<float>::infinity()) == -1);

    float bad[] = {
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        0.25f
    };
    assert(rysound_set_gain(0.0f) == 0);
    assert(rysound_set_limiter(0.98f) == 0);
    assert(rysound_process(bad, 2, 2) == 0);
    assert(bad[0] == 0.0f && bad[1] == 0.0f && bad[2] == 0.0f);
    assert(std::fabs(bad[3] - 0.25f) < 0.0001f);

    float sweep[] = {0.70f, 0.90f, 1.0f, 1.5f, 4.0f, -4.0f};
    assert(rysound_process(sweep, 3, 2) == 0);
    for (float sample : sweep) assert(std::fabs(sample) <= 0.98f);
    assert(sweep[0] == 0.70f);
    assert(sweep[1] > 0.89f && sweep[1] < 0.90f);
    assert(sweep[2] > sweep[1] && sweep[2] < 0.98f);
    assert(sweep[4] > 0.90f && sweep[4] < 0.98f);
    assert(sweep[5] < -0.90f && sweep[5] > -0.98f);

    assert(rysound_process(nullptr, 1, 2) == -1);
    assert(rysound_process(x, 0, 2) == -1);
    assert(rysound_process(x, 1, 0) == -1);
    assert(rysound_process(x, 1, 9) == -1);

    // Paired settings publish through one lock-free 32-bit snapshot.
    // Readers must never observe a combination not submitted as one transaction.
    rysound_state_t concurrent{};
    rysound_state_init(&concurrent);
    std::atomic<bool> concurrent_failed{false};
    std::thread control([&] {
        for (int i = 0; i < 20000; ++i) {
            const float gain = (i & 1) ? 6.0f : -6.0f;
            const float ceiling = (i & 1) ? 0.90f : 0.98f;
            if (rysound_state_set_params(&concurrent, gain, ceiling) != 0) {
                concurrent_failed.store(true, std::memory_order_relaxed);
                break;
            }
        }
    });
    std::thread observer([&] {
        for (int i = 0; i < 20000; ++i) {
            float gain = 0.0f;
            float ceiling = 0.0f;
            if (rysound_state_get_params(&concurrent, &gain, &ceiling) != 0) {
                concurrent_failed.store(true, std::memory_order_relaxed);
                break;
            }
            const bool initial = std::fabs(gain) < 0.001f && std::fabs(ceiling - 0.98f) < 0.00002f;
            const bool positive = std::fabs(gain - 6.0f) < 0.001f && std::fabs(ceiling - 0.90f) < 0.00002f;
            const bool negative = std::fabs(gain + 6.0f) < 0.001f && std::fabs(ceiling - 0.98f) < 0.00002f;
            if (!initial && !positive && !negative) {
                concurrent_failed.store(true, std::memory_order_relaxed);
                break;
            }
        }
    });
    std::thread audio([&] {
        float block[128];
        for (int i = 0; i < 20000; ++i) {
            for (float& sample : block) sample = 0.25f;
            if (rysound_state_process(&concurrent, block, 64, 2) != 0) {
                concurrent_failed.store(true, std::memory_order_relaxed);
                break;
            }
            for (float sample : block) {
                if (!std::isfinite(sample) || std::fabs(sample) > 1.0f) {
                    concurrent_failed.store(true, std::memory_order_relaxed);
                    break;
                }
            }
            if (concurrent_failed.load(std::memory_order_relaxed)) break;
        }
    });
    control.join();
    observer.join();
    audio.join();
    assert(!concurrent_failed.load(std::memory_order_relaxed));

    float committed_gain = 0.0f;
    float committed_ceiling = 0.0f;
    assert(rysound_state_get_params(&concurrent, &committed_gain, &committed_ceiling) == 0);
    assert(rysound_state_set_params(&concurrent, 13.0f, 0.9f) == -1);
    float unchanged_gain = 0.0f;
    float unchanged_ceiling = 0.0f;
    assert(rysound_state_get_params(&concurrent, &unchanged_gain, &unchanged_ceiling) == 0);
    assert(std::fabs(unchanged_gain - committed_gain) < 0.001f);
    assert(std::fabs(unchanged_ceiling - committed_ceiling) < 0.00002f);
    rysound_reset();
}
