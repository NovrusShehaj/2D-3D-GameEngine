#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
            ++failures;                                                                            \
        }                                                                                          \
    } while (false)
float Energy(const std::vector<float> &pcm) {
    float sum = 0;
    for (float x : pcm) {
        CHECK(std::isfinite(x));
        sum += std::abs(x);
    }
    return sum;
}
int main() {
    try {
        Engine::Assets::AssetManager assets(nullptr, "tests/assets/audio");
        using Engine::Assets::AudioAsset;
        using Engine::Audio::Bus;
        for (const char *name : {"tone.wav", "tone.ogg", "tone.mp3"}) {
            auto handle = assets.Load<AudioAsset>(name);
            auto *asset = assets.Get(handle);
            CHECK(asset && !asset->IsPlaceholder());
            Engine::Audio::AudioSystem audio(true);
            auto voice = audio.Play(*asset, Bus::Music, true);
            CHECK(voice);
            CHECK(audio.IsPlaying(voice));
            CHECK(Energy(audio.Mix(9600)) > 1);
            audio.SetVolume(Bus::Master, 0);
            CHECK(Energy(audio.Mix(1024)) < 0.0001f);
            audio.SetVolume(Bus::Master, 1);
            audio.SetVolume(Bus::Music, 0);
            audio.Mix(1024);
            CHECK(Energy(audio.Mix(1024)) < 0.0001f);
            audio.SetVolume(Bus::Music, 1);
            CHECK(Energy(audio.Mix(1024)) > 1);
            audio.SetFocused(false);
            CHECK(!audio.IsPlaying(voice));
            CHECK(Energy(audio.Mix(1024)) < 0.0001f);
            audio.SetFocused(true);
            CHECK(Energy(audio.Mix(1024)) > 1);
            CHECK(audio.Pause(voice, true));
            audio.Mix(1024);
            CHECK(Energy(audio.Mix(1024)) < 0.0001f);
            CHECK(audio.Pause(voice, false));
            CHECK(Energy(audio.Mix(1024)) > 1);
            CHECK(audio.Stop(voice));
            CHECK(!audio.Stop(voice));
            CHECK(audio.Play(*asset));
            audio.Mix(20000);
            audio.CollectFinished();
            CHECK(audio.GetLiveVoiceCount() == 0);
            CHECK(audio.Play(*asset, Bus::SFX, true));
            assets.Unload(handle);
            CHECK(Energy(audio.Mix(4096)) > 1);
            handle = assets.Load<AudioAsset>(name);
            asset = assets.Get(handle);
            // Exercise the actual mixer concurrently with thread-safe library control calls.
            std::atomic<bool> done{false};
            std::thread mixer([&] {
                while (!done.load())
                    audio.Mix(256);
            });
            for (int i = 0; i < 1000; ++i) {
                audio.SetVolume(Bus::SFX, i % 2 ? 0.25f : 1.0f);
                audio.SetFocused(i % 2 == 0);
                if (i % 10 == 0) {
                    auto transient = audio.Play(*asset);
                    CHECK(transient);
                    CHECK(audio.Pause(transient, true));
                    CHECK(audio.Pause(transient, false));
                    CHECK(audio.Stop(transient));
                }
            }
            done.store(true);
            mixer.join();
            audio.Shutdown();
            CHECK(audio.GetLiveVoiceCount() == 0);
            audio.Shutdown();
        }
        auto invalid = assets.Load<AudioAsset>("../escape.wav");
        CHECK(assets.Get(invalid)->IsPlaceholder());
        // Deterministic malformed corpus: empty, random bytes, truncated headers for every codec.
        const auto root = std::filesystem::temp_directory_path() / "engine-audio-corpus";
        std::filesystem::create_directories(root);
        Engine::Assets::AssetManager corpus(nullptr, root);
        for (int n = 0; n < 64; ++n) {
            std::ofstream out(root / "bad.wav", std::ios::binary);
            for (int i = 0; i < n; ++i)
                out.put(static_cast<char>((i * 37 + n) % 256));
            out.close();
            auto h = corpus.Load<AudioAsset>("bad.wav");
            CHECK(corpus.Get(h)->IsPlaceholder());
            corpus.Unload(h);
        }
        for (const char *name : {"tone.wav", "tone.ogg", "tone.mp3"}) {
            std::ifstream in(std::filesystem::path("tests/assets/audio") / name, std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(in)), {});
            for (std::size_t n : {4u, 8u, 16u, 32u}) {
                std::ofstream out(root / "truncated", std::ios::binary);
                out.write(bytes.data(), static_cast<std::streamsize>(n));
                out.close();
                auto h = corpus.Load<AudioAsset>("truncated");
                CHECK(corpus.Get(h)->IsPlaceholder());
                corpus.Unload(h);
            }
        }
        corpus.Shutdown();
        CHECK(corpus.GetLiveAssetCount() == 0);
        std::filesystem::remove_all(root);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "audio failures=" << failures << '\n';
    return failures ? 1 : 0;
}
