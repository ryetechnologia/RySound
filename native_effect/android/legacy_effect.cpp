// SPDX-License-Identifier: Apache-2.0
// Legacy Android AudioEffect adapter. Build only in a matching AOSP/ROM tree.
#include "rysound/aosp_cpp_linkage.h"
#include <hardware/audio_effect.h>

#include "rysound/engine.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <new>

namespace {
static_assert(std::atomic<bool>::is_always_lock_free,
              "AudioEffect callback requires lock-free bool atomics");
static_assert(std::atomic<uint32_t>::is_always_lock_free,
              "AudioEffect callback requires lock-free 32-bit atomics");

constexpr uint32_t kMaxFrames = 8192;
constexpr uint32_t kMaxChannels = 8;
// RySound implementation UUID: 9e4d6b20-7c31-4a91-a4d8-5259534e4401
// Vendor-defined effect type and implementation UUID are deliberately distinct.
// The implementation UUID is the one registered in audio_effects.xml.
constexpr effect_uuid_t kTypeUuid = {
    0x6b8c2f10, 0x2a44, 0x4e73, 0x9b21,
    {0x52, 0x59, 0x53, 0x54, 0x59, 0x01}
};
constexpr effect_uuid_t kUuid = {
    0x9e4d6b20, 0x7c31, 0x4a91, 0xa4d8,
    {0x52, 0x59, 0x53, 0x4e, 0x44, 0x01}
};

const effect_descriptor_t make_descriptor() {
    effect_descriptor_t descriptor{};
    descriptor.type = kTypeUuid;
    descriptor.uuid = kUuid;
    descriptor.apiVersion = EFFECT_CONTROL_API_VERSION;
    descriptor.flags = EFFECT_FLAG_TYPE_INSERT | EFFECT_FLAG_INSERT_ANY |
                       EFFECT_FLAG_INPUT_DIRECT | EFFECT_FLAG_OUTPUT_DIRECT;
    descriptor.cpuLoad = 5;
    descriptor.memoryUsage = 256;
    std::strncpy(descriptor.name, "RySound Universal", sizeof(descriptor.name) - 1);
    std::strncpy(descriptor.implementor, "ryetechnologia",
                 sizeof(descriptor.implementor) - 1);
    return descriptor;
}
const effect_descriptor_t kDescriptor = make_descriptor();

struct EffectModule {
    effect_interface_s* itfe = nullptr; // Must remain first: handle ABI.
    effect_config_t config{};
    rysound_state_t dsp{};
    // Deferred parameter staging is command-thread-only; process() never reads it.
    float pending_gain_db = 0.0f;
    float pending_limiter = 0.98f;
    bool pending_gain = false;
    bool pending_limiter_valid = false;
    // Command/control thread publishes scalar state atomically; process() never
    // races ordinary bool/integer reads against ENABLE/DISABLE/SET_CONFIG.
    std::atomic<bool> configured{false};
    std::atomic<bool> enabled{false};
    // Non-blocking exclusive gate prevents concurrent callbacks from racing on
    // the per-instance PCM16 scratch buffer or racing SET_CONFIG with process().
    std::atomic_flag processing = ATOMIC_FLAG_INIT;
    std::atomic_flag config_access = ATOMIC_FLAG_INIT;
    std::atomic<uint32_t> audio_config_bits{0};
    // Fixed-capacity storage avoids reallocating while an audio callback may
    // still be in flight after a control-thread DISABLE/SET_CONFIG sequence.
    // 8192 frames x 8 channels x sizeof(float) = 256 KiB per effect instance.
    std::array<float, static_cast<size_t>(kMaxFrames) * kMaxChannels> scratch{};
};

EffectModule* module(effect_handle_t self) {
    return self ? reinterpret_cast<EffectModule*>(self) : nullptr;
}

int32_t reply_status(uint32_t* replySize, void* replyData, int32_t status) {
    if (!replySize || !replyData || *replySize < sizeof(status)) return -EINVAL;
    std::memcpy(replyData, &status, sizeof(status));
    *replySize = sizeof(status);
    return 0;
}

// SET_PARAM_DEFERRED is defined with a zero-byte reply. Report malformed or
// unsupported deferred requests through the command return value instead of
// trying to write the normal SET_PARAM status reply into a zero-byte buffer.
int32_t parameter_command_status(uint32_t command, uint32_t* replySize,
                                 void* replyData, int32_t status) {
    if (command == EFFECT_CMD_SET_PARAM_DEFERRED) return status;
    return reply_status(replySize, replyData, status);
}

int32_t effect_process(effect_handle_t self, audio_buffer_t* input,
                       audio_buffer_t* output) {
    auto* instance = module(self);
    if (!instance || !input || !output || !input->raw || !output->raw)
        return -EINVAL;
    // The legacy API asks a disabled effect to signal completion so the
    // framework can stop scheduling its process callback.
    if (!instance->enabled.load(std::memory_order_acquire)) return -ENODATA;
    if (instance->processing.test_and_set(std::memory_order_acquire)) return -EBUSY;
    struct ProcessGuard {
        std::atomic_flag& flag;
        ~ProcessGuard() { flag.clear(std::memory_order_release); }
    } guard{instance->processing};
    // Recheck after acquiring the non-blocking gate: DISABLE/INIT may have
    // happened after the first enabled load.
    if (!instance->enabled.load(std::memory_order_acquire)) return -ENODATA;
    if (!instance->configured.load(std::memory_order_acquire)) return -EINVAL;

    // One packed atomic read keeps channel count and format from different
    // SET_CONFIG generations from being mixed in a callback.
    const uint32_t audio_config = instance->audio_config_bits.load(std::memory_order_acquire);
    const uint32_t channels = audio_config & 0xffu;
    const uint32_t format = audio_config >> 8;
    // AudioEffect input/output buffers must describe the same frame span.
    // Processing only min(in,out) silently left a tail of output uninitialized.
    const size_t frames = input->frameCount;
    if (!frames || frames != output->frameCount || frames > kMaxFrames ||
        !channels || channels > kMaxChannels) return -EINVAL;

    const size_t samples = frames * channels;

    if (format == AUDIO_FORMAT_PCM_FLOAT) {
        if (input->raw != output->raw)
            std::memmove(output->raw, input->raw, samples * sizeof(float));
        return rysound_state_process(&instance->dsp,
                                     static_cast<float*>(output->raw),
                                     static_cast<uint32_t>(frames),
                                     channels);
    }

    if (format == AUDIO_FORMAT_PCM_16_BIT) {
        if (samples > instance->scratch.size()) return -EINVAL;
        // The vector is fully sized during SET_CONFIG; no allocation or resize
        // is permitted on the real-time audio callback.
        const auto* source = static_cast<const int16_t*>(input->raw);
        auto* destination = static_cast<int16_t*>(output->raw);
        for (size_t i = 0; i < samples; ++i)
            instance->scratch[i] = static_cast<float>(source[i]) / 32768.0f;

        const int32_t status = rysound_state_process(
            &instance->dsp, instance->scratch.data(),
            static_cast<uint32_t>(frames), channels);
        if (status != 0) return status;

        for (size_t i = 0; i < samples; ++i) {
            const float value = std::clamp(instance->scratch[i], -1.0f, 0.9999695f);
            destination[i] = static_cast<int16_t>(value * 32768.0f);
        }
        return 0;
    }
    return -ENOSYS;
}

int32_t effect_command(effect_handle_t self, uint32_t command,
                       uint32_t command_size, void* command_data,
                       uint32_t* reply_size, void* reply_data) {
    auto* instance = module(self);
    if (!instance) return -EINVAL;

    switch (command) {
        case EFFECT_CMD_INIT:
            if (command_size != 0 || !reply_size || !reply_data ||
                *reply_size < sizeof(int32_t)) return -EINVAL;
            if (instance->config_access.test_and_set(std::memory_order_acquire))
                return reply_status(reply_size, reply_data, -EBUSY);
            if (instance->processing.test_and_set(std::memory_order_acquire)) {
                instance->config_access.clear(std::memory_order_release);
                return reply_status(reply_size, reply_data, -EBUSY);
            }
            instance->enabled.store(false, std::memory_order_release);
            instance->configured.store(false, std::memory_order_release);
            instance->audio_config_bits.store(0, std::memory_order_release);
            rysound_state_reset(&instance->dsp);
            instance->pending_gain = false;
            instance->pending_limiter_valid = false;
            instance->processing.clear(std::memory_order_release);
            instance->config_access.clear(std::memory_order_release);
            return reply_status(reply_size, reply_data, 0);

        case EFFECT_CMD_SET_CONFIG: {
            if (!command_data || command_size != sizeof(effect_config_t) ||
                !reply_size || !reply_data || *reply_size < sizeof(int32_t))
                return -EINVAL;
            if (instance->enabled.load(std::memory_order_acquire)) return reply_status(reply_size, reply_data, -EBUSY);

            const auto* config = static_cast<const effect_config_t*>(command_data);
            constexpr uint16_t required_config_fields =
                EFFECT_CONFIG_SMP_RATE | EFFECT_CONFIG_CHANNELS | EFFECT_CONFIG_FORMAT;
            // The config mask declares which fields are valid. Do not inspect
            // unset fields or accidentally accept an incomplete configuration.
            if ((config->inputCfg.mask & required_config_fields) != required_config_fields ||
                (config->outputCfg.mask & required_config_fields) != required_config_fields) {
                return reply_status(reply_size, reply_data, -EINVAL);
            }
            // This implementation overwrites output and only reads input. It
            // does not implement accumulate-mode output semantics.
            if (((config->inputCfg.mask & EFFECT_CONFIG_ACC_MODE) &&
                 config->inputCfg.accessMode != EFFECT_BUFFER_ACCESS_READ) ||
                ((config->outputCfg.mask & EFFECT_CONFIG_ACC_MODE) &&
                 config->outputCfg.accessMode != EFFECT_BUFFER_ACCESS_WRITE)) {
                return reply_status(reply_size, reply_data, -EINVAL);
            }

            // Input masks carry AUDIO_CHANNEL_BIT_IN; raw popcount incorrectly
            // counted that marker as an extra channel on Android.
            const uint32_t input_channels =
                audio_channel_count_from_in_mask(static_cast<audio_channel_mask_t>(config->inputCfg.channels));
            const uint32_t output_channels =
                audio_channel_count_from_out_mask(static_cast<audio_channel_mask_t>(config->outputCfg.channels));
            const uint32_t input_format = config->inputCfg.format;
            const uint32_t output_format = config->outputCfg.format;

            if (!input_channels || input_channels > kMaxChannels ||
                input_channels != output_channels || input_format != output_format ||
                (input_format != AUDIO_FORMAT_PCM_FLOAT &&
                 input_format != AUDIO_FORMAT_PCM_16_BIT) ||
                !config->inputCfg.samplingRate ||
                config->inputCfg.samplingRate != config->outputCfg.samplingRate) {
                return reply_status(reply_size, reply_data, -EINVAL);
            }

            if (instance->config_access.test_and_set(std::memory_order_acquire))
                return reply_status(reply_size, reply_data, -EBUSY);
            if (instance->processing.test_and_set(std::memory_order_acquire)) {
                instance->config_access.clear(std::memory_order_release);
                return reply_status(reply_size, reply_data, -EBUSY);
            }
            instance->config = *config;
            instance->audio_config_bits.store((input_format << 8) | input_channels,
                                              std::memory_order_release);
            instance->configured.store(true, std::memory_order_release);
            instance->processing.clear(std::memory_order_release);
            instance->config_access.clear(std::memory_order_release);
            return reply_status(reply_size, reply_data, 0);
        }

        case EFFECT_CMD_GET_CONFIG: {
            if (command_size != 0) return -EINVAL;
            if (!instance->configured.load(std::memory_order_acquire))
                return -ENOSYS;
            if (!reply_size || !reply_data || *reply_size < sizeof(effect_config_t))
                return -EINVAL;
            if (instance->config_access.test_and_set(std::memory_order_acquire))
                return -EBUSY;
            if (!instance->configured.load(std::memory_order_acquire)) {
                instance->config_access.clear(std::memory_order_release);
                return -ENOSYS;
            }
            std::memcpy(reply_data, &instance->config, sizeof(effect_config_t));
            *reply_size = sizeof(effect_config_t);
            instance->config_access.clear(std::memory_order_release);
            return 0;
        }

        case EFFECT_CMD_ENABLE:
            if (command_size != 0 || !reply_size || !reply_data ||
                *reply_size < sizeof(int32_t)) return -EINVAL;
            if (!instance->configured.load(std::memory_order_acquire))
                return reply_status(reply_size, reply_data, -ENOSYS);
            instance->enabled.store(true, std::memory_order_release);
            return reply_status(reply_size, reply_data, 0);

        case EFFECT_CMD_DISABLE:
            if (command_size != 0 || !reply_size || !reply_data ||
                *reply_size < sizeof(int32_t)) return -EINVAL;
            instance->enabled.store(false, std::memory_order_release);
            return reply_status(reply_size, reply_data, 0);

        case EFFECT_CMD_RESET:
            if (command_size != 0) return -EINVAL;
            rysound_state_reset(&instance->dsp);
            instance->pending_gain = false;
            instance->pending_limiter_valid = false;
            return 0;

        case EFFECT_CMD_SET_PARAM:
        case EFFECT_CMD_SET_PARAM_DEFERRED: {
            // Standard effect_param_t packet. The value starts at a 32-bit
            // boundary even when the parameter payload is not word-sized.
            if (!command_data || command_size < sizeof(effect_param_t) ||
                command_size > 65536u)
                return parameter_command_status(command, reply_size, reply_data, -EINVAL);

            const auto* param = static_cast<const effect_param_t*>(command_data);
            if (param->psize != sizeof(uint32_t) || param->vsize != sizeof(float))
                return parameter_command_status(command, reply_size, reply_data, -EINVAL);

            const size_t padded_param_size =
                ((static_cast<size_t>(param->psize) + sizeof(uint32_t) - 1) /
                 sizeof(uint32_t)) * sizeof(uint32_t);
            const size_t required_size = sizeof(effect_param_t) +
                                         padded_param_size + param->vsize;
            if (required_size != command_size)
                return parameter_command_status(command, reply_size, reply_data, -EINVAL);

            uint32_t parameter_id = 0;
            float value = 0.0f;
            std::memcpy(&parameter_id, param->data, sizeof(parameter_id));
            std::memcpy(&value, param->data + padded_param_size, sizeof(value));

            if (parameter_id == 1) {
                if (!std::isfinite(value) || value < -24.0f || value > 12.0f)
                    return parameter_command_status(command, reply_size, reply_data, -EINVAL);
                if (command == EFFECT_CMD_SET_PARAM_DEFERRED) {
                    instance->pending_gain_db = value;
                    instance->pending_gain = true;
                    return 0;
                }
                if (!reply_size || !reply_data || *reply_size < sizeof(int32_t)) return -EINVAL;
                const int32_t result = rysound_state_set_gain(&instance->dsp, value);
                const int32_t status = result == 0 ? 0 : -EINVAL;
                return parameter_command_status(command, reply_size, reply_data, status);
            }
            if (parameter_id == 2) {
                if (!std::isfinite(value) || value <= 0.05f || value > 1.0f)
                    return parameter_command_status(command, reply_size, reply_data, -EINVAL);
                if (command == EFFECT_CMD_SET_PARAM_DEFERRED) {
                    instance->pending_limiter = value;
                    instance->pending_limiter_valid = true;
                    return 0;
                }
                if (!reply_size || !reply_data || *reply_size < sizeof(int32_t)) return -EINVAL;
                const int32_t result = rysound_state_set_limiter(&instance->dsp, value);
                const int32_t status = result == 0 ? 0 : -EINVAL;
                return parameter_command_status(command, reply_size, reply_data, status);
            }
            return parameter_command_status(command, reply_size, reply_data, -EINVAL);
        }

        case EFFECT_CMD_SET_PARAM_COMMIT: {
            if (command_size != 0) return -EINVAL;
            // Older AudioEffect clients issue COMMIT with replySize=0 and a
            // null reply buffer; newer command paths may request the documented
            // int32 status payload. Accept both forms without partial mutation.
            const bool no_reply = reply_data == nullptr &&
                (reply_size == nullptr || *reply_size == 0);
            if (!no_reply && (!reply_size || !reply_data ||
                              *reply_size < sizeof(int32_t))) return -EINVAL;
            const auto finish_status = [&](int32_t status) {
                return no_reply ? status : reply_status(reply_size, reply_data, status);
            };
            if (!instance->pending_gain && !instance->pending_limiter_valid)
                return finish_status(-EINVAL);

            float current_gain = 0.0f;
            float current_limiter = 0.98f;
            int32_t status = rysound_state_get_params(
                &instance->dsp, &current_gain, &current_limiter);
            if (status == 0) {
                const float next_gain = instance->pending_gain
                    ? instance->pending_gain_db : current_gain;
                const float next_limiter = instance->pending_limiter_valid
                    ? instance->pending_limiter : current_limiter;
                // One lock-free 32-bit publication makes the pair visible to
                // the audio callback as one coherent snapshot (including ARMv7).
                status = rysound_state_set_params(&instance->dsp, next_gain, next_limiter);
            }
            if (status == 0) {
                instance->pending_gain = false;
                instance->pending_limiter_valid = false;
            }
            return finish_status(status);
        }

        case EFFECT_CMD_GET_PARAM: {
            if (!command_data || command_size < sizeof(effect_param_t))
                return -EINVAL;
            const auto* request = static_cast<const effect_param_t*>(command_data);
            if (request->psize != sizeof(uint32_t) || request->vsize != sizeof(float) ||
                command_size != sizeof(effect_param_t) + sizeof(uint32_t))
                return -EINVAL;

            uint32_t parameter_id = 0;
            std::memcpy(&parameter_id, request->data, sizeof(parameter_id));
            float gain_db = 0.0f;
            float limiter = 0.98f;
            if (rysound_state_get_params(&instance->dsp, &gain_db, &limiter) != 0)
                return -EINVAL;
            float value = 0.0f;
            if (parameter_id == 1) {
                value = gain_db;
            } else if (parameter_id == 2) {
                value = limiter;
            } else {
                return -EINVAL;
            }

            const uint32_t needed = static_cast<uint32_t>(
                sizeof(effect_param_t) + sizeof(uint32_t) + sizeof(float));
            if (!reply_size || !reply_data || *reply_size < needed) return -EINVAL;
            auto* response = static_cast<effect_param_t*>(reply_data);
            response->status = 0;
            response->psize = sizeof(uint32_t);
            response->vsize = sizeof(float);
            std::memcpy(response->data, &parameter_id, sizeof(parameter_id));
            std::memcpy(response->data + sizeof(uint32_t), &value, sizeof(value));
            *reply_size = needed;
            return 0;
        }

        case EFFECT_CMD_FIRST_PROPRIETARY + 1:
        case EFFECT_CMD_FIRST_PROPRIETARY + 2: {
            if (!command_data || command_size != sizeof(float) || !reply_size ||
                !reply_data || *reply_size < sizeof(int32_t)) return -EINVAL;
            float value = 0.0f;
            std::memcpy(&value, command_data, sizeof(value));
            const bool gain_parameter = command == EFFECT_CMD_FIRST_PROPRIETARY + 1;
            if (!std::isfinite(value) ||
                (gain_parameter && (value < -24.0f || value > 12.0f)) ||
                (!gain_parameter && (value <= 0.05f || value > 1.0f)))
                return reply_status(reply_size, reply_data, -EINVAL);
            const int32_t result = gain_parameter
                ? rysound_state_set_gain(&instance->dsp, value)
                : rysound_state_set_limiter(&instance->dsp, value);
            return reply_status(reply_size, reply_data, result == 0 ? 0 : -EINVAL);
        }

        default:
            return -ENOSYS;
    }
}

int32_t effect_get_descriptor(effect_handle_t self, effect_descriptor_t* descriptor) {
    if (!module(self) || !descriptor) return -EINVAL;
    *descriptor = kDescriptor;
    return 0;
}

effect_interface_s kInterface = {
    effect_process,
    effect_command,
    effect_get_descriptor,
    nullptr
};

int32_t create_effect(const effect_uuid_t* uuid, int32_t, int32_t,
                      effect_handle_t* handle) {
    if (!handle) return -EINVAL;
    *handle = nullptr;
    if (!uuid) return -EINVAL;
    if (std::memcmp(uuid, &kUuid, sizeof(kUuid)) != 0) return -ENOENT;

    auto* instance = new (std::nothrow) EffectModule();
    if (!instance) return -ENOMEM;
    rysound_state_init(&instance->dsp);
    instance->itfe = &kInterface;
    *handle = reinterpret_cast<effect_handle_t>(&instance->itfe);
    return 0;
}

int32_t release_effect(effect_handle_t handle) {
    auto* instance = module(handle);
    if (!instance) return -EINVAL;
    instance->enabled.store(false, std::memory_order_release);
    if (instance->processing.test_and_set(std::memory_order_acquire)) return -EBUSY;
    delete instance;
    return 0;
}

int32_t get_descriptor(const effect_uuid_t* uuid, effect_descriptor_t* descriptor) {
    if (!uuid || !descriptor) return -EINVAL;
    if (std::memcmp(uuid, &kUuid, sizeof(kUuid)) != 0) return -ENOENT;
    *descriptor = kDescriptor;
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
#if defined(EFFECT_LIBRARY_API_VERSION_3_1)
    , nullptr // API 3.1 entry point is not advertised; retain the 3.0 factory ABI.
#endif
};
}
