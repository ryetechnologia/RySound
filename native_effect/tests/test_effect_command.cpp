#include "rysound/aosp_cpp_linkage.h"
#include <hardware/audio_effect.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <limits>

extern "C" audio_effect_library_t AELI;

namespace {
void set_param_packet(uint8_t* bytes, uint32_t id, float value) {
    auto* packet = reinterpret_cast<effect_param_t*>(bytes);
    packet->status = 0;
    packet->psize = sizeof(id);
    packet->vsize = sizeof(value);
    std::memcpy(packet->data, &id, sizeof(id));
    std::memcpy(packet->data + sizeof(uint32_t), &value, sizeof(value));
}

float get_param(effect_handle_t handle, uint32_t id) {
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + sizeof(uint32_t)> request{};
    auto* packet = reinterpret_cast<effect_param_t*>(request.data());
    packet->psize = sizeof(id);
    packet->vsize = sizeof(float);
    std::memcpy(packet->data, &id, sizeof(id));
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + sizeof(uint32_t) + sizeof(float)> reply{};
    uint32_t reply_size = reply.size();
    assert((*handle)->command(handle, EFFECT_CMD_GET_PARAM, request.size(),
                              request.data(), &reply_size, reply.data()) == 0);
    assert(reply_size == reply.size());
    const auto* response = reinterpret_cast<const effect_param_t*>(reply.data());
    assert(response->status == 0);
    float value = 0.0f;
    std::memcpy(&value, response->data + sizeof(uint32_t), sizeof(value));
    return value;
}

int32_t command_status(effect_handle_t handle, uint32_t command,
                       uint32_t size = 0, void* data = nullptr) {
    int32_t status = 0x7fffffff;
    uint32_t reply_size = sizeof(status);
    assert((*handle)->command(handle, command, size, data, &reply_size, &status) == 0);
    assert(reply_size == sizeof(status));
    return status;
}
}

int main() {
    effect_descriptor_t descriptor{};
    const effect_uuid_t implementation = {
        0x9e4d6b20, 0x7c31, 0x4a91, 0xa4d8,
        {0x52, 0x59, 0x53, 0x4e, 0x44, 0x01}
    };
    assert(AELI.get_descriptor(&implementation, &descriptor) == 0);
    assert((descriptor.flags & EFFECT_FLAG_TYPE_MASK) == EFFECT_FLAG_TYPE_INSERT);
    assert((descriptor.flags & EFFECT_FLAG_INSERT_MASK) == EFFECT_FLAG_INSERT_ANY);
    assert((descriptor.flags & EFFECT_FLAG_INPUT_MASK) == EFFECT_FLAG_INPUT_DIRECT);
    assert((descriptor.flags & EFFECT_FLAG_OUTPUT_MASK) == EFFECT_FLAG_OUTPUT_DIRECT);

    effect_handle_t handle = nullptr;
    assert(AELI.version == EFFECT_LIBRARY_API_VERSION);
#if defined(EFFECT_LIBRARY_API_VERSION_3_1)
    // Keep the 3.0 factory contract; do not advertise device-session support.
    assert(AELI.create_effect_3_1 == nullptr);
#endif
    assert(AELI.create_effect(&implementation, 0, 0, &handle) == 0);
    assert(handle != nullptr);
    assert(command_status(handle, EFFECT_CMD_INIT) == 0);

    // Deferred updates must remain invisible until one successful COMMIT.
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + 2 * sizeof(uint32_t)> gain_packet{};
    set_param_packet(gain_packet.data(), 1, 6.0f);
    assert((*handle)->command(handle, EFFECT_CMD_SET_PARAM_DEFERRED,
                              gain_packet.size(), gain_packet.data(), nullptr, nullptr) == 0);
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + 2 * sizeof(uint32_t)> limiter_packet{};
    set_param_packet(limiter_packet.data(), 2, 0.90f);
    assert((*handle)->command(handle, EFFECT_CMD_SET_PARAM_DEFERRED,
                              limiter_packet.size(), limiter_packet.data(), nullptr, nullptr) == 0);
    assert(std::fabs(get_param(handle, 1) - 0.0f) < 0.001f);
    assert(std::fabs(get_param(handle, 2) - 0.98f) < 0.00002f);
    assert(command_status(handle, EFFECT_CMD_SET_PARAM_COMMIT) == 0);
    assert(std::fabs(get_param(handle, 1) - 6.0f) < 0.001f);
    assert(std::fabs(get_param(handle, 2) - 0.90f) < 0.00002f);
    assert(command_status(handle, EFFECT_CMD_SET_PARAM_COMMIT) == -EINVAL);

    // Legacy AudioEffect clients use COMMIT with a zero-sized null reply.
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + 2 * sizeof(uint32_t)> legacy_gain_packet{};
    set_param_packet(legacy_gain_packet.data(), 1, 4.0f);
    assert((*handle)->command(handle, EFFECT_CMD_SET_PARAM_DEFERRED,
                              legacy_gain_packet.size(), legacy_gain_packet.data(),
                              nullptr, nullptr) == 0);
    uint32_t empty_reply_size = 0;
    assert((*handle)->command(handle, EFFECT_CMD_SET_PARAM_COMMIT, 0, nullptr,
                              &empty_reply_size, nullptr) == 0);
    assert(std::fabs(get_param(handle, 1) - 4.0f) < 0.001f);

    // Proprietary commands must reject out-of-range and non-finite values.
    float invalid_gain = 100.0f;
    assert(command_status(handle, EFFECT_CMD_FIRST_PROPRIETARY + 1,
                          sizeof(invalid_gain), &invalid_gain) == -EINVAL);
    float invalid_ceiling = std::numeric_limits<float>::quiet_NaN();
    assert(command_status(handle, EFFECT_CMD_FIRST_PROPRIETARY + 2,
                          sizeof(invalid_ceiling), &invalid_ceiling) == -EINVAL);
    float proprietary_gain = 3.5f;
    assert(command_status(handle, EFFECT_CMD_FIRST_PROPRIETARY + 1,
                          sizeof(proprietary_gain), &proprietary_gain) == 0);
    assert(std::fabs(get_param(handle, 1) - 3.5f) < 0.001f);

    // A malformed standard packet must fail without changing the active value.
    alignas(effect_param_t) std::array<uint8_t, sizeof(effect_param_t) + sizeof(uint32_t)> malformed{};
    auto* malformed_param = reinterpret_cast<effect_param_t*>(malformed.data());
    malformed_param->psize = sizeof(uint32_t);
    malformed_param->vsize = sizeof(float);
    const uint32_t gain_id = 1;
    std::memcpy(malformed_param->data, &gain_id, sizeof(gain_id));
    int32_t status = 0;
    uint32_t reply_size = sizeof(status);
    assert((*handle)->command(handle, EFFECT_CMD_SET_PARAM, malformed.size(),
                              malformed.data(), &reply_size, &status) == 0);
    assert(status == -EINVAL);
    assert(std::fabs(get_param(handle, 1) - 3.5f) < 0.001f);

    // Validate the direct-buffer callback contract against real platform types.
    effect_config_t config{};
    config.inputCfg.mask = EFFECT_CONFIG_SMP_RATE | EFFECT_CONFIG_CHANNELS |
                           EFFECT_CONFIG_FORMAT | EFFECT_CONFIG_ACC_MODE;
    config.outputCfg.mask = config.inputCfg.mask;
    config.inputCfg.samplingRate = 48000;
    config.outputCfg.samplingRate = 48000;
    config.inputCfg.channels = AUDIO_CHANNEL_IN_STEREO;
    config.outputCfg.channels = AUDIO_CHANNEL_OUT_STEREO;
    config.inputCfg.format = AUDIO_FORMAT_PCM_FLOAT;
    config.outputCfg.format = AUDIO_FORMAT_PCM_FLOAT;
    config.inputCfg.accessMode = EFFECT_BUFFER_ACCESS_READ;
    config.outputCfg.accessMode = EFFECT_BUFFER_ACCESS_WRITE;
    assert(command_status(handle, EFFECT_CMD_SET_CONFIG, sizeof(config), &config) == 0);
    assert(command_status(handle, EFFECT_CMD_ENABLE) == 0);
    assert(command_status(handle, EFFECT_CMD_SET_CONFIG, sizeof(config), &config) == -EBUSY);
    float input_samples[4] = {0.1f, -0.1f, 0.2f, -0.2f};
    float output_samples[4] = {};
    audio_buffer_t input{};
    audio_buffer_t output{};
    input.frameCount = 2;
    input.raw = input_samples;
    output.frameCount = 2;
    output.raw = output_samples;
    assert((*handle)->process(handle, &input, &output) == 0);
    assert(output_samples[0] > input_samples[0]);
    assert(output_samples[3] < input_samples[3]);
    assert(command_status(handle, EFFECT_CMD_DISABLE) == 0);
    assert((*handle)->process(handle, &input, &output) == -ENODATA);

    // Exercise the fixed per-instance scratch path for PCM16 as well.
    config.inputCfg.format = AUDIO_FORMAT_PCM_16_BIT;
    config.outputCfg.format = AUDIO_FORMAT_PCM_16_BIT;
    assert(command_status(handle, EFFECT_CMD_SET_CONFIG, sizeof(config), &config) == 0);
    assert(command_status(handle, EFFECT_CMD_ENABLE) == 0);
    int16_t pcm_input[4] = {1638, -1638, 3276, -3276};
    int16_t pcm_output[4] = {};
    input.raw = pcm_input;
    output.raw = pcm_output;
    assert((*handle)->process(handle, &input, &output) == 0);
    assert(pcm_output[0] > pcm_input[0]);
    assert(pcm_output[3] < pcm_input[3]);
    assert(command_status(handle, EFFECT_CMD_DISABLE) == 0);

    assert(AELI.release_effect(handle) == 0);
    return 0;
}
