#pragma once
#include "Engine/Assets/AssetTypes.hpp"
#include "Engine/Math/Vec3.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
namespace Engine::Audio {
enum class Bus { Master, Music, SFX };
using VoiceId = std::uint64_t;
struct SpatialSettings {
    Vec3 position;
    float minDistance = 1, maxDistance = 100, rolloff = 1;
};
// Main-thread control API. Only miniaudio touches the mixing thread. No user callbacks.
// Null mode uses the same mixer with explicit Mix(); real devices mix automatically.
// Mix may run on one dedicated thread; join it before Shutdown/destruction.
// Control changes may leave up to 480 cached frames before reaching the output.
class AudioSystem {
  public:
    explicit AudioSystem(bool nullDevice = false);
    ~AudioSystem();
    AudioSystem(const AudioSystem &) = delete;
    AudioSystem &operator=(const AudioSystem &) = delete;
    // Returns zero for placeholder/voice limit. Music decodes compressed data incrementally.
    VoiceId Play(const Assets::AudioAsset &asset, Bus bus = Bus::SFX, bool loop = false);
    VoiceId PlaySpatial(const Assets::AudioAsset &asset, SpatialSettings settings,
                        Bus bus = Bus::SFX, bool loop = false);
    bool SetSpatial(VoiceId voice, SpatialSettings settings);
    bool GetSpatial(VoiceId voice, SpatialSettings &settings) const;
    void SetListener(Vec3 position, Vec3 forward = {0, 0, -1}, Vec3 up = {0, 1, 0});
    bool Stop(VoiceId voice);
    bool Pause(VoiceId voice, bool paused);
    bool IsPlaying(VoiceId voice) const;
    bool HasVoice(VoiceId voice) const noexcept;
    void SetVolume(Bus bus, float volume);
    float GetVolume(Bus bus) const;
    void SetFocused(bool focused); // policy: pause all buses without advancing playheads
    void CollectFinished();
    std::size_t GetLiveVoiceCount() const noexcept;
    std::vector<float> Mix(std::size_t frames); // null mode only, stereo 48kHz
    void Shutdown() noexcept;

  private:
    VoiceId Start(const Assets::AudioAsset &asset, Bus bus, bool loop,
                  const SpatialSettings *spatial);
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Audio
