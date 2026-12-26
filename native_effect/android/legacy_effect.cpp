// SPDX-License-Identifier: Apache-2.0
// Legacy Android AudioEffect adapter. Built only inside a matching AOSP/ROM tree.
#include <hardware/audio_effect.h>
#include <system/audio.h>

#include "rysound/engine.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>
#include <atomic>
#include <mutex>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr uint32_t kMaxFrames = 8192;
constexpr uint32_t kMaxChannels = 8;
constexpr uint32_t kSharedStateMagic = 0x31595352; // RYS1
constexpr const char* kSharedStatePath = "/data/misc/audio/rysound_state.bin";

std::atomic<const uint32_t*> gSharedState{nullptr};
std::atomic<uint32_t> gLastSequence{0};
std::mutex gSharedStateMutex;

void ensure_shared_state() {
    if (gSharedState.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(gSharedStateMutex);
    if (gSharedState.load(std::memory_order_relaxed)) return;
    const int fd = open(kSharedStatePath, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    struct stat st{};
    if (fstat(fd, &st) != 0 || st.st_size < 20) {
        close(fd);
        return;
    }
    void* mapping = mmap(nullptr, 20, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (mapping == MAP_FAILED) return;
    gSharedState.store(static_cast<const uint32_t*>(mapping),
                       std::memory_order_release);
}

void sync_shared_state() {
    const uint32_t* state = gSharedState.load(std::memory_order_acquire);
    if (!state) return;
    const uint32_t seq1 = __atomic_load_n(state, __ATOMIC_ACQUIRE);
    if (!seq1 || (seq1 & 1u)) return;
    const uint32_t magic = __atomic_load_n(state + 1, __ATOMIC_RELAXED);
    const uint32_t gainBits = __atomic_load_n(state + 2, __ATOMIC_RELAXED);
    const uint32_t ceilingBits = __atomic_load_n(state + 3, __ATOMIC_RELAXED);
    const uint32_t enabled = __atomic_load_n(state + 4, __ATOMIC_RELAXED);
    const uint32_t seq2 = __atomic_load_n(state, __ATOMIC_ACQUIRE);
    if (seq1 != seq2 || (seq2 & 1u) || magic != kSharedStateMagic || !enabled)
        return;
    if (gLastSequence.load(std::memory_order_relaxed) == seq2) return;
    float gainDb = 0.0f;
    float ceiling = 0.98f;
    std::memcpy(&gainDb, &gainBits, sizeof(gainDb));
    std::memcpy(&ceiling, &ceilingBits, sizeof(ceiling));
    if (!std::isfinite(gainDb) || gainDb < -24.0f || gainDb > 12.0f ||
        !std::isfinite(ceiling) || ceiling <= 0.05f || ceiling > 1.0f)
        return;
    if (rysound_set_gain(gainDb) == 0 && rysound_set_limiter(ceiling) == 0)
        gLastSequence.store(seq2, std::memory_order_release);
}

// RySound implementation UUID: 9e4d6b20-7c31-4a91-a4d8-5259534e4401
constexpr effect_uuid_t kUuid = {
    0x9e4d6b20, 0x7c31, 0x4a91, 0xa4d8,
    {0x52, 0x59, 0x53, 0x4e, 0x44, 0x01}
};

const effect_descriptor_t make_descriptor() {
    effect_descriptor_t d{};
    d.type = kUuid;
    d.uuid = kUuid;
    d.apiVersion = EFFECT_CONTROL_API_VERSION;
    d.flags = EFFECT_FLAG_TYPE_INSERT | EFFECT_FLAG_INSERT_LAST |
              EFFECT_FLAG_INPUT_DIRECT | EFFECT_FLAG_OUTPUT_DIRECT;
    d.cpuLoad = 5;
    d.memoryUsage = 256;
    std::strncpy(d.name, "RySound Universal", sizeof(d.name) - 1);
    std::strncpy(d.implementor, "ryetechnologia", sizeof(d.implementor) - 1);
    return d;
}
const effect_descriptor_t kDescriptor = make_descriptor();

struct RysoundParam {
    uint32_t id;
    float value;
};
constexpr uint32_t kSetGainCommand = EFFECT_CMD_FIRST_PROPRIETARY + 1;
constexpr uint32_t kSetLimiterCommand = EFFECT_CMD_FIRST_PROPRIETARY + 2;

struct EffectModule {
    const effect_interface_s* itfe = nullptr;
    effect_config_t config{};
    bool configured = false;
    bool enabled = false;
    uint32_t channels = 0;
    uint32_t format = 0;
    std::vector<float> scratch;
};

EffectModule* module(effect_handle_t self) {
    return self ? reinterpret_cast<EffectModule*>(self) : nullptr;
}

int32_t reply_status(uint32_t* replySize, void* replyData, int32_t status) {
    if (!replySize || *replySize < sizeof(status) || !replyData) return -EINVAL;
    std::memcpy(replyData, &status, sizeof(status));
    *replySize = sizeof(status);
    return 0;
}

int32_t effect_process(effect_handle_t self, audio_buffer_t* in, audio_buffer_t* out) {
    auto* m = module(self);
    if (!m || !m->configured || !in || !out || !in->raw || !out->raw)
        return -EINVAL;
    const size_t frames = std::min(in->frameCount, out->frameCount);
    if (!frames || frames > kMaxFrames || !m->channels || m->channels > kMaxChannels)
        return -EINVAL;
    const size_t samples = frames * m->channels;
    sync_shared_state();
    if (!m->enabled) {
        const size_t sampleBytes = (m->format == AUDIO_FORMAT_PCM_FLOAT) ? sizeof(float) :
                                   (m->format == AUDIO_FORMAT_PCM_16_BIT) ? sizeof(int16_t) : 0;
        if (!sampleBytes) return -ENOSYS;
        if (in->raw != out->raw) std::memmove(out->raw, in->raw, samples * sampleBytes);
        return 0;
    }

    if (m->format == AUDIO_FORMAT_PCM_FLOAT) {
        if (in->raw != out->raw)
            std::memmove(out->raw, in->raw, samples * sizeof(float));
        return rysound_process(static_cast<float*>(out->raw),
                               static_cast<uint32_t>(frames), m->channels);
    }

    if (m->format == AUDIO_FORMAT_PCM_16_BIT) {
        if (samples > m->scratch.capacity()) return -EINVAL;
        m->scratch.resize(samples); // capacity is reserved during SET_CONFIG
        const auto* src = static_cast<const int16_t*>(in->raw);
        auto* dst = static_cast<int16_t*>(out->raw);
        for (size_t i = 0; i < samples; ++i)
            m->scratch[i] = static_cast<float>(src[i]) / 32768.0f;
        const int32_t status = rysound_process(m->scratch.data(),
                                               static_cast<uint32_t>(frames), m->channels);
        if (status != 0) return status;
        for (size_t i = 0; i < samples; ++i) {
            const float v = std::clamp(m->scratch[i], -1.0f, 0.9999695f);
            dst[i] = static_cast<int16_t>(v * 32768.0f);
        }
        return 0;
    }
    return -ENOSYS;
}

int32_t effect_command(effect_handle_t self, uint32_t cmd, uint32_t cmdSize,
                       void* cmdData, uint32_t* replySize, void* replyData) {
    auto* m = module(self);
    if (!m) return -EINVAL;
    int32_t status = 0;
    switch (cmd) {
        case EFFECT_CMD_INIT:
            rysound_reset();
            m->enabled = false;
            m->configured = false;
            status = 0;
            return reply_status(replySize, replyData, status);
        case EFFECT_CMD_SET_CONFIG: {
            if (!cmdData || cmdSize != sizeof(effect_config_t))
                return -EINVAL;
            const auto* cfg = static_cast<const effect_config_t*>(cmdData);
            const uint32_t channels = static_cast<uint32_t>(
                __builtin_popcount(cfg->inputCfg.channels));
            const uint32_t outChannels = static_cast<uint32_t>(
                __builtin_popcount(cfg->outputCfg.channels));
            const uint32_t inFormat = cfg->inputCfg.format;
            const uint32_t outFormat = cfg->outputCfg.format;
            if (!channels || channels > kMaxChannels || channels != outChannels ||
                inFormat != outFormat ||
                (inFormat != AUDIO_FORMAT_PCM_FLOAT && inFormat != AUDIO_FORMAT_PCM_16_BIT) ||
                cfg->inputCfg.samplingRate != cfg->outputCfg.samplingRate) {
                status = -EINVAL;
            } else {
                try {
                    m->scratch.clear();
                    m->scratch.reserve(static_cast<size_t>(kMaxFrames) * channels);
                    m->config = *cfg;
                    m->channels = channels;
                    m->format = inFormat;
                    m->configured = true;
                    status = 0;
                } catch (const std::bad_alloc&) {
                    status = -ENOMEM;
                }
            }
            return reply_status(replySize, replyData, status);
        }
        case EFFECT_CMD_ENABLE:
            if (!m->configured) status = -ENOSYS;
            else m->enabled = true;
            return reply_status(replySize, replyData, status);
        case EFFECT_CMD_DISABLE:
            m->enabled = false;
            return reply_status(replySize, replyData, 0);
        case EFFECT_CMD_RESET:
            rysound_reset();
            return 0;
        case kSetGainCommand:
        case kSetLimiterCommand: {
            if (!cmdData || cmdSize != sizeof(RysoundParam))
                return -EINVAL;
            const auto* param = static_cast<const RysoundParam*>(cmdData);
            status = (cmd == kSetGainCommand)
                ? rysound_set_gain(param->value)
                : rysound_set_limiter(param->value);
            return reply_status(replySize, replyData, status);
        }
        default:
            return -ENOSYS;
    }
}

int32_t effect_get_descriptor(effect_handle_t self, effect_descriptor_t* desc) {
    if (!module(self) || !desc) return -EINVAL;
    *desc = kDescriptor;
    return 0;
}

const effect_interface_s kInterface = {
    effect_process,
    effect_command,
    effect_get_descriptor,
    nullptr
};

int32_t create_effect(const effect_uuid_t* uuid, int32_t, int32_t,
                      effect_handle_t* handle) {
    if (!uuid || !handle) return -EINVAL;
    if (std::memcmp(uuid, &kUuid, sizeof(kUuid)) != 0) return -ENOENT;
    ensure_shared_state();
    auto* m = new (std::nothrow) EffectModule();
    if (!m) return -ENOMEM;
    m->itfe = &kInterface;
    *handle = reinterpret_cast<effect_handle_t>(&m->itfe);
    return 0;
}

int32_t release_effect(effect_handle_t handle) {
    auto* m = module(handle);
    if (!m) return -EINVAL;
    delete m;
    return 0;
}

int32_t get_descriptor(const effect_uuid_t* uuid, effect_descriptor_t* desc) {
    if (!uuid || !desc) return -EINVAL;
    if (std::memcmp(uuid, &kUuid, sizeof(kUuid)) != 0) return -ENOENT;
    *desc = kDescriptor;
    return 0;
}
} // namespace

extern "C" {
__attribute__((visibility("default")))
audio_effect_library_t AELI = {
    AUDIO_EFFECT_LIBRARY_TAG,
    EFFECT_LIBRARY_API_VERSION,
    "RySound Universal Effect Library",
    "ryetechnologia",
    create_effect,
    release_effect,
    get_descriptor
};
}
