#include "Engine/Audio/AudioSystem.hpp"
#include "Miniaudio.hpp"
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>
namespace Engine::Audio {
namespace {
void ConfigureSpatial(ma_sound &sound, const SpatialSettings &settings) {
    ma_sound_set_spatialization_enabled(&sound, MA_TRUE);
    ma_sound_set_position(&sound, settings.position.x, settings.position.y, settings.position.z);
    ma_sound_set_attenuation_model(&sound, ma_attenuation_model_inverse);
    ma_sound_set_min_distance(&sound, settings.minDistance);
    ma_sound_set_max_distance(&sound, settings.maxDistance);
    ma_sound_set_rolloff(&sound, settings.rolloff);
}
std::size_t Index(Bus bus) {
    const auto i = static_cast<std::size_t>(bus);
    if (i > 2)
        throw std::invalid_argument("invalid audio bus");
    return i;
}
} // namespace
struct AudioSystem::Impl {
    struct Voice {
        std::shared_ptr<const std::vector<unsigned char>> data;
        ma_decoder decoder{};
        ma_sound sound{};
        bool decoded = false, initialized = false, paused = false, spatial = false;
        SpatialSettings spatialSettings;
        ~Voice() {
            if (initialized)
                ma_sound_uninit(&sound);
            if (decoded)
                ma_decoder_uninit(&decoder);
        }
    };
    ma_engine engine{};
    ma_sound_group music{}, sfx{}, master{};
    bool initialized = false, nullDevice = false, focused = true;
    unsigned groups = 0;
    std::array<float, 3> volumes{{1, 1, 1}};
    VoiceId next = 1;
    std::map<VoiceId, std::unique_ptr<Voice>> voices;
    ~Impl() {
        voices.clear();
        if (groups >= 3)
            ma_sound_group_uninit(&sfx);
        if (groups >= 2)
            ma_sound_group_uninit(&music);
        if (groups >= 1)
            ma_sound_group_uninit(&master);
        if (initialized)
            ma_engine_uninit(&engine);
    }
};
AudioSystem::AudioSystem(bool nullDevice) : m_Impl(std::make_unique<Impl>()) {
    auto &p = *m_Impl;
    p.nullDevice = nullDevice;
    auto config = ma_engine_config_init();
    config.noDevice = nullDevice ? MA_TRUE : MA_FALSE;
    config.channels = 2;
    config.sampleRate = 48000;
    if (ma_engine_init(&config, &p.engine) != MA_SUCCESS)
        throw std::runtime_error("audio engine initialization failed");
    p.initialized = true;
    if (ma_sound_group_init(&p.engine, 0, nullptr, &p.master) != MA_SUCCESS)
        throw std::runtime_error("master bus failed");
    ++p.groups;
    if (ma_sound_group_init(&p.engine, 0, &p.master, &p.music) != MA_SUCCESS)
        throw std::runtime_error("music bus failed");
    ++p.groups;
    if (ma_sound_group_init(&p.engine, 0, &p.master, &p.sfx) != MA_SUCCESS)
        throw std::runtime_error("SFX bus failed");
    ++p.groups;
}
AudioSystem::~AudioSystem() = default;
VoiceId AudioSystem::Play(const Assets::AudioAsset &asset, Bus bus, bool loop) {
    return Start(asset, bus, loop, nullptr);
}
VoiceId AudioSystem::Start(const Assets::AudioAsset &asset, Bus bus, bool loop,
                           const SpatialSettings *spatial) {
    Index(bus);
    if (!m_Impl || asset.IsPlaceholder() || !asset.GetEncodedData())
        return 0;
    auto &p = *m_Impl;
    CollectFinished();
    if (p.voices.size() >= 256)
        return 0;
    auto voice = std::make_unique<Impl::Voice>();
    voice->data = asset.GetEncodedData();
    auto config = ma_decoder_config_init(ma_format_f32, 2, 48000);
    if (ma_decoder_init_memory(voice->data->data(), voice->data->size(), &config,
                               &voice->decoder) != MA_SUCCESS)
        return 0;
    voice->decoded = true;
    auto *group = bus == Bus::Music ? &p.music : (bus == Bus::SFX ? &p.sfx : &p.master);
    if (ma_sound_init_from_data_source(&p.engine, &voice->decoder, MA_SOUND_FLAG_NO_SPATIALIZATION,
                                       group, &voice->sound) != MA_SUCCESS)
        return 0;
    voice->initialized = true;
    ma_sound_set_looping(&voice->sound, loop ? MA_TRUE : MA_FALSE);
    if (spatial) {
        voice->spatial = true;
        voice->spatialSettings = *spatial;
        ConfigureSpatial(voice->sound, *spatial);
    }
    if (ma_sound_start(&voice->sound) != MA_SUCCESS)
        return 0;
    const auto id = p.next++;
    p.voices.emplace(id, std::move(voice));
    return id;
}
VoiceId AudioSystem::PlaySpatial(const Assets::AudioAsset &asset, SpatialSettings settings, Bus bus,
                                 bool loop) {
    if (!IsFinite(settings.position) || !std::isfinite(settings.minDistance) ||
        !std::isfinite(settings.maxDistance) || !std::isfinite(settings.rolloff) ||
        settings.minDistance <= 0 || settings.maxDistance < settings.minDistance ||
        settings.rolloff < 0)
        throw std::invalid_argument("invalid spatial settings");
    return Start(asset, bus, loop, &settings);
}
bool AudioSystem::SetSpatial(VoiceId id, SpatialSettings settings) {
    if (!IsFinite(settings.position) || !std::isfinite(settings.minDistance) ||
        !std::isfinite(settings.maxDistance) || !std::isfinite(settings.rolloff) ||
        settings.minDistance <= 0 || settings.maxDistance < settings.minDistance ||
        settings.rolloff < 0)
        throw std::invalid_argument("invalid spatial settings");
    if (!m_Impl)
        return false;
    auto it = m_Impl->voices.find(id);
    if (it == m_Impl->voices.end())
        return false;
    auto &v = *it->second;
    v.spatial = true;
    v.spatialSettings = settings;
    ConfigureSpatial(v.sound, settings);
    return true;
}
bool AudioSystem::GetSpatial(VoiceId id, SpatialSettings &settings) const {
    if (!m_Impl)
        return false;
    auto it = m_Impl->voices.find(id);
    if (it == m_Impl->voices.end() || !it->second->spatial)
        return false;
    settings = it->second->spatialSettings;
    return true;
}
void AudioSystem::SetListener(Vec3 position, Vec3 forward, Vec3 up) {
    if (!m_Impl)
        throw std::logic_error("audio shut down");
    if (!IsFinite(position))
        throw std::invalid_argument("invalid listener position");
    forward = Normalize(forward);
    up = Normalize(up);
    if (std::abs(Dot(forward, up)) > .999f)
        throw std::invalid_argument("parallel listener axes");
    ma_engine_listener_set_position(&m_Impl->engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&m_Impl->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_Impl->engine, 0, up.x, up.y, up.z);
}
bool AudioSystem::Stop(VoiceId id) { return m_Impl && m_Impl->voices.erase(id) > 0; }
bool AudioSystem::Pause(VoiceId id, bool paused) {
    if (!m_Impl)
        return false;
    auto it = m_Impl->voices.find(id);
    if (it == m_Impl->voices.end())
        return false;
    auto &v = *it->second;
    v.paused = paused;
    return (paused ? ma_sound_stop(&v.sound) : ma_sound_start(&v.sound)) == MA_SUCCESS;
}
bool AudioSystem::HasVoice(VoiceId voice) const noexcept {
    return m_Impl && m_Impl->voices.count(voice) != 0;
}
bool AudioSystem::IsPlaying(VoiceId id) const {
    if (!m_Impl || !m_Impl->focused)
        return false;
    auto it = m_Impl->voices.find(id);
    return it != m_Impl->voices.end() && ma_sound_is_playing(&it->second->sound);
}
void AudioSystem::SetVolume(Bus bus, float volume) {
    const auto i = Index(bus);
    if (!std::isfinite(volume) || volume < 0 || volume > 1)
        throw std::invalid_argument("volume must be in [0,1]");
    if (!m_Impl)
        throw std::logic_error("audio shut down");
    auto &p = *m_Impl;
    p.volumes[i] = volume;
    ma_sound_group_set_volume(i == 0 ? &p.master : (i == 1 ? &p.music : &p.sfx), volume);
}
float AudioSystem::GetVolume(Bus bus) const {
    const auto i = Index(bus);
    return m_Impl ? m_Impl->volumes[i] : 0;
}
void AudioSystem::SetFocused(bool focused) {
    if (!m_Impl || m_Impl->focused == focused)
        return;
    m_Impl->focused = focused;
    if (focused)
        ma_sound_group_start(&m_Impl->master);
    else
        ma_sound_group_stop(&m_Impl->master);
}
void AudioSystem::CollectFinished() {
    if (!m_Impl)
        return;
    auto &voices = m_Impl->voices;
    for (auto it = voices.begin(); it != voices.end();) {
        if (!it->second->paused && ma_sound_at_end(&it->second->sound))
            it = voices.erase(it);
        else
            ++it;
    }
}
std::size_t AudioSystem::GetLiveVoiceCount() const noexcept {
    return m_Impl ? m_Impl->voices.size() : 0;
}
std::vector<float> AudioSystem::Mix(std::size_t frames) {
    if (!m_Impl || !m_Impl->nullDevice)
        throw std::logic_error("Mix requires a live null device");
    if (frames > 480000)
        throw std::length_error("mix frame limit");
    std::vector<float> output(frames * 2);
    if (ma_engine_read_pcm_frames(&m_Impl->engine, output.data(), frames, nullptr) != MA_SUCCESS)
        throw std::runtime_error("audio mix failed");
    return output;
}
void AudioSystem::Shutdown() noexcept { m_Impl.reset(); }
} // namespace Engine::Audio
