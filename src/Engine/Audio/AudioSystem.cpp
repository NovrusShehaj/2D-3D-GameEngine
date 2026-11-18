#include "Engine/Audio/AudioSystem.hpp"
#include "Miniaudio.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>
namespace Engine::Audio {
namespace {
constexpr float kRate = 48000;
// Audio-thread nodes read parameters through relaxed atomics only; the main
// thread writes them. Buffers are allocated before the node is attached.
// miniaudio passes &handle.base; Handle is standard-layout, so the cast back is valid.
template <class Owner> struct NodeHandle {
    ma_node_base base;
    Owner *owner;
};
struct ReverbNode {
    NodeHandle<ReverbNode> handle{{}, this};
    std::atomic<float> room{.5f}, damping{.5f}, wet{0}, dry{1}, width{1};
    struct Comb {
        std::vector<float> buffer;
        std::size_t index = 0;
        float store = 0;
    };
    struct AllPass {
        std::vector<float> buffer;
        std::size_t index = 0;
    };
    std::array<std::array<Comb, 8>, 2> combs;
    std::array<std::array<AllPass, 4>, 2> allpasses;
    float currentWet = 0, currentDry = 1;
    ReverbNode() {
        static constexpr int comb[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static constexpr int all[4] = {556, 441, 341, 225};
        for (std::size_t c = 0; c < 2; ++c) {
            const int spread = c == 0 ? 0 : 23;
            for (std::size_t i = 0; i < 8; ++i)
                combs[c][i].buffer.assign(
                    static_cast<std::size_t>(float(comb[i] + spread) * kRate / 44100), 0.0f);
            for (std::size_t i = 0; i < 4; ++i)
                allpasses[c][i].buffer.assign(
                    static_cast<std::size_t>(float(all[i] + spread) * kRate / 44100), 0.0f);
        }
    }
    static void Process(ma_node *node, const float **in, ma_uint32 *inCount, float **out,
                        ma_uint32 *outCount) {
        auto &r = *reinterpret_cast<NodeHandle<ReverbNode> *>(node)->owner;
        const ma_uint32 frames = std::min(*inCount, *outCount);
        const float feedback = r.room.load(std::memory_order_relaxed) * .28f + .7f;
        const float damp = r.damping.load(std::memory_order_relaxed) * .4f;
        const float targetWet = r.wet.load(std::memory_order_relaxed) * 3,
                    targetDry = r.dry.load(std::memory_order_relaxed);
        const float width = r.width.load(std::memory_order_relaxed);
        const float wet1 = (width / 2 + .5f), wet2 = (1 - width) / 2;
        const float step = frames ? 1.0f / float(frames) : 0;
        const float wetStart = r.currentWet, dryStart = r.currentDry;
        for (ma_uint32 f = 0; f < frames; ++f) {
            const float t = float(f + 1) * step;
            const float wet = wetStart + (targetWet - wetStart) * t,
                        dry = dryStart + (targetDry - dryStart) * t;
            const float inL = in[0][f * 2], inR = in[0][f * 2 + 1];
            const float input = (inL + inR) * .015f;
            float outs[2] = {0, 0};
            for (std::size_t c = 0; c < 2; ++c) {
                float acc = 0;
                for (auto &comb : r.combs[c]) {
                    float &sample = comb.buffer[comb.index];
                    const float y = sample;
                    comb.store = y * (1 - damp) + comb.store * damp;
                    sample = input + comb.store * feedback;
                    comb.index = (comb.index + 1) % comb.buffer.size();
                    acc += y;
                }
                for (auto &ap : r.allpasses[c]) {
                    float &sample = ap.buffer[ap.index];
                    const float y = sample - acc;
                    sample = acc + sample * .5f;
                    ap.index = (ap.index + 1) % ap.buffer.size();
                    acc = y;
                }
                outs[c] = acc;
            }
            out[0][f * 2] = inL * dry + (outs[0] * wet1 + outs[1] * wet2) * wet;
            out[0][f * 2 + 1] = inR * dry + (outs[1] * wet1 + outs[0] * wet2) * wet;
        }
        r.currentWet = targetWet;
        r.currentDry = targetDry;
        *inCount = frames;
        *outCount = frames;
    }
};
struct OcclusionNode {
    NodeHandle<OcclusionNode> handle{{}, this};
    std::atomic<float> alpha{1}, gain{1};
    float state[2]{0, 0}, currentGain = 1;
    static void Process(ma_node *node, const float **in, ma_uint32 *inCount, float **out,
                        ma_uint32 *outCount) {
        auto &o = *reinterpret_cast<NodeHandle<OcclusionNode> *>(node)->owner;
        const ma_uint32 frames = std::min(*inCount, *outCount);
        const float a = o.alpha.load(std::memory_order_relaxed),
                    target = o.gain.load(std::memory_order_relaxed);
        const float start = o.currentGain, step = frames ? 1.0f / float(frames) : 0;
        for (ma_uint32 f = 0; f < frames; ++f) {
            const float g = start + (target - start) * float(f + 1) * step;
            for (std::size_t c = 0; c < 2; ++c) {
                o.state[c] += a * (in[0][f * 2 + c] - o.state[c]);
                out[0][f * 2 + c] = o.state[c] * g;
            }
        }
        o.currentGain = target;
        *inCount = frames;
        *outCount = frames;
    }
};
ma_node_vtable reverbTable{ReverbNode::Process, nullptr, 1, 1, 0};
ma_node_vtable occlusionTable{OcclusionNode::Process, nullptr, 1, 1, 0};
template <class Node> bool InitNode(ma_engine &engine, ma_node_vtable &table, Node &node) {
    static const ma_uint32 channels[1] = {2};
    auto config = ma_node_config_init();
    config.vtable = &table;
    config.pInputChannels = channels;
    config.pOutputChannels = channels;
    return ma_node_init(ma_engine_get_node_graph(&engine), &config, nullptr, &node.handle.base) ==
           MA_SUCCESS;
}
void Validate(const ReverbSettings &r) {
    for (float v : {r.roomSize, r.damping, r.wet, r.dry, r.width})
        if (!std::isfinite(v) || v < 0 || v > 1)
            throw std::invalid_argument("reverb settings must be in [0, 1]");
}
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
        bool decoded = false, initialized = false, paused = false, spatial = false,
             filtered = false;
        SpatialSettings spatialSettings;
        std::unique_ptr<OcclusionNode> occlusion;
        float occlusionValue = 0;
        ~Voice() {
            if (initialized)
                ma_sound_uninit(&sound);
            if (filtered)
                ma_node_uninit(&occlusion->handle.base, nullptr);
            if (decoded)
                ma_decoder_uninit(&decoder);
        }
    };
    std::unique_ptr<ReverbNode> reverb;
    bool reverbInitialized = false;
    std::vector<ReverbZone> zones;
    ReverbSettings outside, active;
    Vec3 listener;
    void UpdateReverb() {
        float best = 0;
        const ReverbZone *zone = nullptr;
        for (const auto &z : zones) {
            const Vec3 d{z.halfExtents.x - std::abs(listener.x - z.center.x),
                         z.halfExtents.y - std::abs(listener.y - z.center.y),
                         z.halfExtents.z - std::abs(listener.z - z.center.z)};
            const float inside = std::min({d.x, d.y, d.z});
            const float w = inside <= 0 ? 0 : (z.fade > 0 ? std::min(1.0f, inside / z.fade) : 1);
            if (w > best) {
                best = w;
                zone = &z;
            }
        }
        const auto mix = [best](float a, float b) { return a + (b - a) * best; };
        active = outside;
        if (zone)
            active = {mix(outside.roomSize, zone->reverb.roomSize),
                      mix(outside.damping, zone->reverb.damping),
                      mix(outside.wet, zone->reverb.wet), mix(outside.dry, zone->reverb.dry),
                      mix(outside.width, zone->reverb.width)};
        if (reverb) {
            reverb->room.store(active.roomSize, std::memory_order_relaxed);
            reverb->damping.store(active.damping, std::memory_order_relaxed);
            reverb->wet.store(active.wet, std::memory_order_relaxed);
            reverb->dry.store(active.dry, std::memory_order_relaxed);
            reverb->width.store(active.width, std::memory_order_relaxed);
        }
    }
    ma_engine engine{};
    ma_sound_group music{}, sfx{}, master{};
    bool initialized = false, nullDevice = false, focused = true;
    unsigned groups = 0;
    std::array<float, 3> volumes{{1, 1, 1}};
    VoiceId next = 1;
    std::map<VoiceId, std::unique_ptr<Voice>> voices;
    ~Impl() {
        voices.clear();
        if (reverbInitialized)
            ma_node_uninit(&reverb->handle.base, nullptr);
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
    // SFX -> reverb -> master. Neutral (dry 1, wet 0) until zones are set.
    p.reverb = std::make_unique<ReverbNode>();
    if (!InitNode(p.engine, reverbTable, *p.reverb))
        throw std::runtime_error("reverb node failed");
    p.reverbInitialized = true;
    if (ma_node_attach_output_bus(&p.reverb->handle.base, 0, &p.master, 0) != MA_SUCCESS ||
        ma_node_attach_output_bus(&p.sfx, 0, &p.reverb->handle.base, 0) != MA_SUCCESS)
        throw std::runtime_error("reverb routing failed");
    p.UpdateReverb();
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
        // sound -> occlusion filter -> bus, wired before the voice starts.
        voice->occlusion = std::make_unique<OcclusionNode>();
        if (!InitNode(p.engine, occlusionTable, *voice->occlusion))
            return 0;
        voice->filtered = true;
        auto *filter = &voice->occlusion->handle.base;
        if (ma_node_attach_output_bus(filter, 0, group, 0) != MA_SUCCESS ||
            ma_node_attach_output_bus(&voice->sound, 0, filter, 0) != MA_SUCCESS)
            return 0;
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
    m_Impl->listener = position;
    m_Impl->UpdateReverb();
}
void AudioSystem::SetReverbZones(std::vector<ReverbZone> zones, ReverbSettings outside) {
    if (!m_Impl)
        throw std::logic_error("audio shut down");
    Validate(outside);
    if (zones.size() > 256)
        throw std::invalid_argument("too many reverb zones");
    for (const auto &z : zones) {
        Validate(z.reverb);
        if (!IsFinite(z.center) || !IsFinite(z.halfExtents) || z.halfExtents.x <= 0 ||
            z.halfExtents.y <= 0 || z.halfExtents.z <= 0 || !std::isfinite(z.fade) || z.fade < 0)
            throw std::invalid_argument("invalid reverb zone");
    }
    m_Impl->zones = std::move(zones);
    m_Impl->outside = outside;
    m_Impl->UpdateReverb();
}
ReverbSettings AudioSystem::GetReverb() const { return m_Impl ? m_Impl->active : ReverbSettings{}; }
bool AudioSystem::SetOcclusion(VoiceId id, float occlusion) {
    if (!std::isfinite(occlusion) || occlusion < 0 || occlusion > 1)
        throw std::invalid_argument("occlusion must be in [0, 1]");
    if (!m_Impl)
        return false;
    auto it = m_Impl->voices.find(id);
    if (it == m_Impl->voices.end() || !it->second->filtered)
        return false;
    auto &v = *it->second;
    // One-pole smoothing coefficient: 1 (unfiltered) at 0, a 700 Hz low-pass at 1.
    const float fully = 1 - std::exp(-2 * 3.14159265f * 700 / kRate);
    v.occlusion->alpha.store(std::pow(fully, occlusion), std::memory_order_relaxed);
    v.occlusion->gain.store(std::pow(10.0f, -8 * occlusion / 20), std::memory_order_relaxed);
    v.occlusionValue = occlusion;
    return true;
}
float AudioSystem::GetOcclusion(VoiceId id) const {
    if (!m_Impl)
        return 0;
    auto it = m_Impl->voices.find(id);
    return it == m_Impl->voices.end() ? 0 : it->second->occlusionValue;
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
