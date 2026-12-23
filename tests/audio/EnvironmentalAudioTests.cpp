// P24 environmental audio through the null-device mixer: reverb zones (tail
// energy, listener blending), occlusion filtering (gain and stronger high-
// frequency loss), physics ray occlusion, validation and voice cleanup.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AcousticOcclusion.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace Engine;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
void WriteWav(const std::filesystem::path &path, const std::vector<float> &samples) {
    std::ofstream out(path, std::ios::binary);
    const auto put32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
    const auto put16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char *>(&v), 2); };
    const auto bytes = static_cast<std::uint32_t>(samples.size() * 2);
    out.write("RIFF", 4);
    put32(36 + bytes);
    out.write("WAVEfmt ", 8);
    put32(16);
    put16(1);
    put16(1);
    put32(48000);
    put32(96000);
    put16(2);
    put16(16);
    out.write("data", 4);
    put32(bytes);
    for (float s : samples)
        put16(static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(s * 32000))));
}
double Rms(const std::vector<float> &pcm, std::size_t from = 0, std::size_t to = ~std::size_t(0)) {
    to = std::min(to, pcm.size());
    double sum = 0;
    for (std::size_t i = from; i < to; ++i) {
        CHECK(std::isfinite(pcm[i]));
        sum += double(pcm[i]) * pcm[i];
    }
    return to > from ? std::sqrt(sum / double(to - from)) : 0;
}
void Reverb(const Assets::AudioAsset &click) {
    Audio::AudioSystem audio(true);
    audio.SetListener({});
    CHECK(audio.Play(click) != 0);
    const auto dry = audio.Mix(48000);
    const double dryTail = Rms(dry, 2 * 9600, 2 * 48000);
    Audio::ReverbZone hall;
    hall.center = {0, 0, 0};
    hall.halfExtents = {10, 5, 10};
    hall.reverb = {.85f, .3f, .6f, 1, 1};
    hall.fade = 2;
    audio.SetReverbZones({hall});
    CHECK(std::abs(audio.GetReverb().wet - .6f) < 1e-6f);
    CHECK(audio.Play(click) != 0);
    const auto wet = audio.Mix(48000);
    const double wetTail = Rms(wet, 2 * 9600, 2 * 48000);
    std::cout << "reverb tail RMS dry=" << dryTail << " wet=" << wetTail << '\n';
    CHECK(dryTail < 1e-6 && wetTail > 1e-4);
    audio.SetListener({0, 0, 9}); // 1 m inside a 2 m fade
    CHECK(std::abs(audio.GetReverb().wet - .3f) < 1e-4f);
    audio.SetListener({0, 0, 40});
    CHECK(audio.GetReverb().wet == 0 && audio.GetReverb().dry == 1);
    bool threw = false;
    try {
        audio.SetReverbZones({}, {2, 0, 0, 1, 1});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
std::pair<double, double> OccludedRatio(const Assets::AudioAsset &tone) {
    Audio::AudioSystem audio(true);
    audio.SetListener({}, {0, 0, -1});
    const auto id = audio.PlaySpatial(tone, {{0, 0, -2}, 1, 100, 1}, Audio::Bus::SFX, true);
    CHECK(id != 0);
    audio.Mix(4800);
    const double clear = Rms(audio.Mix(9600));
    CHECK(audio.SetOcclusion(id, 1) && audio.GetOcclusion(id) == 1);
    audio.Mix(4800);
    const double blocked = Rms(audio.Mix(9600));
    CHECK(audio.SetOcclusion(id, 0));
    audio.Mix(4800);
    const double restored = Rms(audio.Mix(9600));
    return {blocked / clear, restored / clear};
}
void Occlusion(const Assets::AudioAsset &low, const Assets::AudioAsset &high,
               const Assets::AudioAsset &click) {
    const auto [lowRatio, lowRestored] = OccludedRatio(low);
    const auto [highRatio, highRestored] = OccludedRatio(high);
    std::cout << "occlusion RMS ratio 300 Hz=" << lowRatio << " 6 kHz=" << highRatio
              << " restored=" << lowRestored << ',' << highRestored << '\n';
    CHECK(lowRatio < .5 && lowRatio > .3); // -8 dB gain, little filtering
    CHECK(highRatio < lowRatio * .5);      // high frequencies lose much more
    CHECK(std::abs(lowRestored - 1) < .02 && std::abs(highRestored - 1) < .02);
    Audio::AudioSystem audio(true);
    const auto flat = audio.Play(click);
    CHECK(flat != 0 && !audio.SetOcclusion(flat, .5f)); // non-spatial voices are unfiltered
    CHECK(!audio.SetOcclusion(9999, .5f));
    bool threw = false;
    try {
        audio.SetOcclusion(flat, 1.5f);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    // Many filtered voices start/stop cleanly.
    for (int i = 0; i < 200; ++i) {
        const auto v = audio.PlaySpatial(high, {{float(i % 7), 0, -3}, 1, 50, 1});
        CHECK(v != 0 && audio.SetOcclusion(v, float(i % 5) / 4));
        audio.Mix(64);
        CHECK(audio.Stop(v));
    }
    CHECK(audio.GetLiveVoiceCount() <= 1);
    const auto lingering = audio.PlaySpatial(high, {{0, 0, -3}, 1, 50, 1}, Audio::Bus::SFX, true);
    CHECK(lingering != 0);
    audio.Shutdown(); // destroys a live filtered voice
}
void RayOcclusion() {
    Physics3D::World world;
    Physics3D::BodyDesc wall;
    wall.shape.halfExtents = {3, 3, .2f};
    wall.pose.position = {0, 0, -5};
    const auto id = world.AddBody(wall);
    const float full = Audio::RaycastOcclusion(world, {0, 0, 0}, {0, 0, -10});
    const float none = Audio::RaycastOcclusion(world, {10, 0, 0}, {10, 0, -10});
    const float edge = Audio::RaycastOcclusion(world, {3.1f, 0, 0}, {3.1f, 0, -10});
    const float own = Audio::RaycastOcclusion(world, {0, 0, 0}, {0, 0, -10}, ~0u, 0, id);
    std::cout << "ray occlusion wall=" << full << " open=" << none << " edge=" << edge << '\n';
    CHECK(full == 1 && none == 0 && edge > 0 && edge < 1 && own == 0);
    CHECK(Audio::RaycastOcclusion(world, {1, 1, 1}, {1, 1, 1.01f}) == 0);
}
} // namespace
int main() {
    try {
        const auto root =
            std::filesystem::temp_directory_path() /
            ("engine-envaudio-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        std::vector<float> click(48000, 0), low(48000), high(48000);
        for (std::size_t i = 0; i < 48; ++i)
            click[i] = 1 - float(i) / 48;
        for (std::size_t i = 0; i < low.size(); ++i) {
            low[i] = .5f * std::sin(2 * 3.14159265f * 300 * float(i) / 48000);
            high[i] = .5f * std::sin(2 * 3.14159265f * 6000 * float(i) / 48000);
        }
        WriteWav(root / "click.wav", click);
        WriteWav(root / "low.wav", low);
        WriteWav(root / "high.wav", high);
        {
            Assets::AssetManager assets(nullptr, root.string());
            const auto c = assets.Load<Assets::AudioAsset>("click.wav"),
                       l = assets.Load<Assets::AudioAsset>("low.wav"),
                       h = assets.Load<Assets::AudioAsset>("high.wav");
            Reverb(*assets.Get(c));
            Occlusion(*assets.Get(l), *assets.Get(h), *assets.Get(c));
            RayOcclusion();
        }
        std::filesystem::remove_all(root);
    } catch (const std::exception &e) {
        std::cerr << "environmental audio exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "environmental audio failures=" << failures << '\n';
    return failures ? 1 : 0;
}
