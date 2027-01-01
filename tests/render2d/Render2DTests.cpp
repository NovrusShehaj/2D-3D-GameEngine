// Render2DTests.cpp
//
// P08 real-context tests: sprite batching/sorting, camera scaling, bitmap text,
// debug draw, chunked tilemaps, Tiled import, reference image, and 10k sprites.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/Framebuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/ParticleEmitter.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"
#include "Engine/Render2D/TextureAtlas.hpp"
#include "Engine/Render2D/TiledMap.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include "Engine/UI/Canvas.hpp"
#include "Engine/UI/UIRenderer.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
using Engine::Rect;
int g_failures = 0;

bool HasDisplay() {
    const char *display = std::getenv("DISPLAY");
    const char *wayland = std::getenv("WAYLAND_DISPLAY");
    return (display != nullptr && display[0] != '\0') || (wayland != nullptr && wayland[0] != '\0');
}

void Check(bool condition, const char *expression, int line) {
    if (!condition) {
        ++g_failures;
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": " << expression << '\n';
    }
}

#define CHECK_2D(condition) Check((condition), #condition, __LINE__)

#define REQUIRE_FRAME(condition, label)                                                            \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " << (label) << '\n';      \
            return;                                                                                \
        }                                                                                          \
    } while (false)

struct Pixel {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

Pixel PixelAt(const std::vector<unsigned char> &pixels, int width, int x, int y) {
    const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                               static_cast<std::size_t>(x)) *
                              4u;
    return {static_cast<float>(pixels[index]) / 255.0f,
            static_cast<float>(pixels[index + 1]) / 255.0f,
            static_cast<float>(pixels[index + 2]) / 255.0f,
            static_cast<float>(pixels[index + 3]) / 255.0f};
}

bool Near(float actual, float expected, float tolerance = 0.05f) {
    return std::fabs(actual - expected) <= tolerance;
}

void CheckPixel(const std::vector<unsigned char> &pixels, int width, int x, int y, Pixel expected,
                const char *label) {
    const Pixel actual = PixelAt(pixels, width, x, y);
    const bool ok = Near(actual.r, expected.r) && Near(actual.g, expected.g) &&
                    Near(actual.b, expected.b) && Near(actual.a, expected.a);
    if (!ok) {
        ++g_failures;
        std::cerr << "  FAIL pixel " << label << " (" << x << ',' << y << ") expected "
                  << expected.r << ',' << expected.g << ',' << expected.b << ',' << expected.a
                  << " got " << actual.r << ',' << actual.g << ',' << actual.b << ',' << actual.a
                  << '\n';
    }
}

bool WritePpm(const std::string &path, const std::vector<unsigned char> &pixels, int width,
              int height) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        return false;
    }
    output << "P6\n" << width << ' ' << height << "\n255\n";
    for (int row = 0; row < height; ++row) {
        const int y = height - 1 - row;
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) *
                4u;
            output.put(static_cast<char>(pixels[index]));
            output.put(static_cast<char>(pixels[index + 1]));
            output.put(static_cast<char>(pixels[index + 2]));
        }
    }
    return static_cast<bool>(output);
}

std::filesystem::path AssetRoot() {
    return std::filesystem::path(__FILE__).parent_path().parent_path() / "assets";
}

void TestCameraViewport() {
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(320.0f, 180.0f);
    camera.SetWindowSize(1280, 720);
    auto viewport = camera.ComputeViewport();
    CHECK_2D(viewport.width == 1280);
    CHECK_2D(viewport.height == 720);
    CHECK_2D(viewport.x == 0 && viewport.y == 0);
    CHECK_2D(Near(viewport.scale, 4.0f));

    camera.SetWindowSize(1000, 700);
    viewport = camera.ComputeViewport();
    CHECK_2D(viewport.scale == 3.0f);
    CHECK_2D(viewport.width == 960 && viewport.height == 540);
    CHECK_2D(viewport.x == 20 && viewport.y == 80);

    const Engine::Vec2 world = camera.ScreenToWorld({20.0f, 80.0f});
    const Engine::Vec2 screen = camera.WorldToScreen(world);
    CHECK_2D(Near(world.x, 0.0f) && Near(world.y, 0.0f));
    CHECK_2D(Near(screen.x, 20.0f) && Near(screen.y, 80.0f));
}

void TestSpriteBatch(Engine::Render::RenderDevice &device) {
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(64, 64), "sprite framebuffer");
    const unsigned char texels[] = {
        255, 0, 0,   255, 0,   255, 0,   255, // bottom row red/green
        0,   0, 255, 255, 255, 255, 255, 255  // top row blue/white
    };
    Engine::Render::Texture2D texture;
    Engine::Render::TextureDesc desc;
    desc.width = 2;
    desc.height = 2;
    desc.pixels = texels;
    desc.filter = Engine::Render::TextureFilter::Nearest;
    CHECK_2D(texture.Create(desc));

    Engine::Render2D::TextureAtlas atlas;
    atlas.Add("full", texture, Rect(0, 0, 2, 2));
    const Engine::Render2D::AtlasRegion *region = atlas.Find("full");
    CHECK_2D(region != nullptr && region->texture == &texture);
    CHECK_2D(atlas.GetRegionCount() == 1);

    Engine::Render2D::SpriteBatch batch;
    CHECK_2D(batch.Create(device, 16));
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 64.0f);
    camera.SetWindowSize(64, 64);
    batch.Begin(camera);
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(0, 0, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(32, 0, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(0, 32, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(32, 32, 32, 32));
    batch.End();
    CHECK_2D(batch.GetLastDrawCallCount() == 1);
    CHECK_2D(batch.GetLastSpriteCount() == 4);

    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    batch.Begin(camera);
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(0, 0, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(32, 0, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(0, 32, 32, 32));
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(32, 32, 32, 32));
    batch.End();
    framebuffer.Unbind();
    std::vector<unsigned char> pixels;
    CHECK_2D(framebuffer.ReadPixels(pixels));
    if (pixels.size() == 64u * 64u * 4u) {
        CheckPixel(pixels, 64, 8, 8, {1.0f, 0.0f, 0.0f, 1.0f}, "batch bottom-left");
        CheckPixel(pixels, 64, 24, 8, {0.0f, 1.0f, 0.0f, 1.0f}, "batch bottom-right");
        CheckPixel(pixels, 64, 8, 24, {0.0f, 0.0f, 1.0f, 1.0f}, "batch top-left");
        CheckPixel(pixels, 64, 24, 24, {1.0f, 1.0f, 1.0f, 1.0f}, "batch top-right");
    }

    // Flip and tint are per-sprite state.
    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    batch.Begin(camera);
    batch.Draw(texture, Rect(0, 0, 2, 2), Rect(0, 0, 64, 64),
               Engine::Render::Color(0.5f, 0.5f, 0.5f, 1.0f), 0.0f, Engine::Vec2{}, false, true);
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(framebuffer.ReadPixels(pixels));
    if (pixels.size() == 64u * 64u * 4u) {
        CheckPixel(pixels, 64, 8, 48, {0.5f, 0.0f, 0.0f, 1.0f}, "flipped/tinted top-left");
        CheckPixel(pixels, 64, 56, 48, {0.0f, 0.5f, 0.0f, 1.0f}, "flipped/tinted top-right");
        CheckPixel(pixels, 64, 8, 8, {0.0f, 0.0f, 0.5f, 1.0f}, "flipped/tinted bottom-left");
        CheckPixel(pixels, 64, 56, 8, {0.5f, 0.5f, 0.5f, 1.0f}, "flipped/tinted bottom-right");
    }
}

void TestSpriteSorting(Engine::Render::RenderDevice &device) {
    using Engine::Render::Color;
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(64, 64), "sorting framebuffer");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 16), "sorting batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 64.0f);
    camera.SetWindowSize(64, 64);
    const unsigned char red[] = {255, 0, 0, 128};
    const unsigned char blue[] = {0, 0, 255, 128};
    const Rect source(0, 0, 1, 1);
    const Rect overlap(0, 0, 64, 64);
    const Color white(1.0f, 1.0f, 1.0f, 1.0f);

    for (bool reverse : {false, true}) {
        Engine::Render::Texture2D textures[2];
        auto &foreground = textures[reverse ? 1 : 0];
        auto &background = textures[reverse ? 0 : 1];
        Engine::Render::TextureDesc desc;
        desc.width = 1;
        desc.height = 1;
        desc.pixels = red;
        REQUIRE_FRAME(foreground.Create(desc), "foreground sorting texture");
        desc.pixels = blue;
        REQUIRE_FRAME(background.Create(desc), "background sorting texture");

        // The same two colors must compose identically in either texture layout.
        // Check explicit order, submission order for ties, and layer precedence.
        for (int mode = 0; mode < 3; ++mode) {
            framebuffer.Bind();
            device.Clear(Color(0.0f, 0.0f, 0.0f, 1.0f));
            batch.Begin(camera);
            if (mode == 1) {
                batch.Draw(background, source, overlap);
                batch.Draw(foreground, source, overlap);
            } else {
                batch.Draw(foreground, source, overlap, white, 0.0f, {}, false, false,
                           mode == 2 ? 1 : 0, 1);
                batch.Draw(background, source, overlap, white, 0.0f, {}, false, false, 0,
                           mode == 2 ? 10 : 0);
            }
            batch.End();
            framebuffer.Unbind();
            std::vector<unsigned char> pixels;
            REQUIRE_FRAME(framebuffer.ReadPixels(pixels), "sorting pixel readback");
            REQUIRE_FRAME(pixels.size() == 64u * 64u * 4u, "sorting pixel count");
            const Pixel pixel = PixelAt(pixels, 64, 32, 32);
            CHECK_2D(Near(pixel.r, 0.5f) && Near(pixel.g, 0.0f) && Near(pixel.b, 0.25f));
        }

        batch.Begin(camera);
        batch.Draw(foreground, source, overlap);
        batch.Draw(background, source, overlap);
        batch.Draw(background, source, overlap);
        batch.Draw(foreground, source, overlap);
        batch.End();
        CHECK_2D(batch.GetLastDrawCallCount() == 3);
        CHECK_2D(batch.GetLastSpriteCount() == 4);
    }
}

void TestSpriteBlendInheritance(Engine::Render::RenderDevice &device) {
    using Engine::Render::BlendMode;
    using Engine::Render::Color;
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(64, 64), "blend framebuffer");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 16), "blend batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 64.0f);
    camera.SetWindowSize(64, 64);
    const unsigned char white[] = {255, 255, 255, 255};
    Engine::Render::Texture2D texture;
    Engine::Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.pixels = white;
    REQUIRE_FRAME(texture.Create(desc), "blend texture");
    const Rect source(0, 0, 1, 1);
    const Color halfRed(1.0f, 0.0f, 0.0f, 0.5f);

    // The short overload and SpriteDraw both inherit None. Explicit None
    // joins the same batch, but explicit Alpha is a distinct override.
    Engine::Render2D::SpriteDraw inherited;
    inherited.texture = &texture;
    inherited.source = source;
    inherited.destination = Rect(16, 0, 16, 64);
    inherited.tint = halfRed;
    framebuffer.Bind();
    device.Clear(Color(0, 0, 0, 1));
    batch.Begin(camera, BlendMode::None);
    batch.Draw(texture, source, Rect(0, 0, 16, 64), halfRed);
    batch.Draw(inherited);
    batch.Draw(texture, source, Rect(32, 0, 16, 64), halfRed, 0, {}, false, false, 0, 0,
               BlendMode::None);
    batch.Draw(texture, source, Rect(48, 0, 16, 64), halfRed, 0, {}, false, false, 0, 0,
               BlendMode::Alpha);
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(batch.GetLastSpriteCount() == 4);
    CHECK_2D(batch.GetLastDrawCallCount() == 2);
    std::vector<unsigned char> pixels;
    REQUIRE_FRAME(framebuffer.ReadPixels(pixels), "blend readback");
    REQUIRE_FRAME(pixels.size() == 64u * 64u * 4u, "blend pixel count");
    CheckPixel(pixels, 64, 8, 32, {1.0f, 0.0f, 0.0f, 0.5f}, "overload inherits None");
    CheckPixel(pixels, 64, 24, 32, {1.0f, 0.0f, 0.0f, 0.5f}, "struct inherits None");
    CheckPixel(pixels, 64, 40, 32, {1.0f, 0.0f, 0.0f, 0.5f}, "explicit None");
    CheckPixel(pixels, 64, 56, 32, {0.5f, 0.0f, 0.0f, 0.75f}, "explicit Alpha override");

    // Reuse the same inherited command with a new Begin mode; it must not
    // have been mutated at submission. Explicit additive and inherited
    // additive are adjacent and batch. The intervening explicit Alpha
    // must keep its painter position even though all four sprites share
    // texture/layer/order.
    const Rect overlap(0, 0, 64, 64);
    inherited.destination = overlap;
    inherited.tint = Color(0, 1, 0, 0.5f);
    framebuffer.Bind();
    device.Clear(Color(0, 0, 0, 1));
    batch.Begin(camera, BlendMode::Additive);
    batch.Draw(texture, source, overlap, halfRed);
    batch.Draw(texture, source, overlap, halfRed, 0, {}, false, false, 0, 0, BlendMode::Additive);
    batch.Draw(texture, source, overlap, Color(0, 0, 1, 0.5f), 0, {}, false, false, 0, 0,
               BlendMode::Alpha);
    batch.Draw(inherited);
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(batch.GetLastSpriteCount() == 4);
    CHECK_2D(batch.GetLastDrawCallCount() == 3);
    REQUIRE_FRAME(framebuffer.ReadPixels(pixels), "mixed blend readback");
    REQUIRE_FRAME(pixels.size() == 64u * 64u * 4u, "mixed blend pixel count");
    const Pixel mixed = PixelAt(pixels, 64, 32, 32);
    CHECK_2D(Near(mixed.r, 0.5f) && Near(mixed.g, 0.5f) && Near(mixed.b, 0.5f));

    // Explicit overrides through SpriteDraw are supported too, and a
    // later default Begin still means Alpha.
    framebuffer.Bind();
    device.Clear(Color(0, 0, 0, 1));
    batch.Begin(camera);
    inherited.destination = Rect(0, 0, 32, 64);
    inherited.tint = halfRed;
    batch.Draw(inherited);
    inherited.destination = Rect(32, 0, 32, 64);
    inherited.blend = BlendMode::None;
    batch.Draw(inherited);
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(batch.GetLastDrawCallCount() == 2);
    REQUIRE_FRAME(framebuffer.ReadPixels(pixels), "subsequent batch readback");
    REQUIRE_FRAME(pixels.size() == 64u * 64u * 4u, "subsequent batch pixel count");
    CheckPixel(pixels, 64, 16, 32, {0.5f, 0.0f, 0.0f, 0.75f}, "later Begin defaults Alpha");
    CheckPixel(pixels, 64, 48, 32, {1.0f, 0.0f, 0.0f, 0.5f}, "struct explicit None");
}

void TestTextAndDebug(Engine::Render::RenderDevice &device) {
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(64, 64), "text framebuffer");
    Engine::Render2D::TextRenderer text;
    REQUIRE_FRAME(text.Create(), "text renderer");
    Engine::Render2D::DebugDraw debug;
    REQUIRE_FRAME(debug.Create(), "debug draw");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 256), "text batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 64.0f);
    camera.SetWindowSize(64, 64);

    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    batch.Begin(camera);
    text.Draw(batch, "HELLO", {2.0f, 2.0f}, Engine::Render::Color(1, 1, 1, 1), 1.0f, 1);
    debug.Line(batch, {2.0f, 30.0f}, {60.0f, 30.0f}, Engine::Render::Color(1, 0, 0, 1), 1.0f, 2);
    debug.Rectangle(batch, Rect(4.0f, 42.0f, 20.0f, 10.0f), Engine::Render::Color(0, 1, 0, 1), 1.0f,
                    false, 2);
    batch.End();
    framebuffer.Unbind();

    std::vector<unsigned char> pixels;
    CHECK_2D(framebuffer.ReadPixels(pixels));
    std::size_t nonBlack = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        if (pixels[i] != 0 || pixels[i + 1] != 0 || pixels[i + 2] != 0) {
            ++nonBlack;
        }
    }
    CHECK_2D(nonBlack > 20);
    CHECK_2D(batch.GetLastDrawCallCount() > 0);
}

void TestTilemapAndTiled(Engine::Render::RenderDevice &device) {
    Engine::Assets::AssetManager assets(&device, AssetRoot());
    Engine::Render2D::TiledMap map;
    std::string error;
    REQUIRE_FRAME(Engine::Render2D::TiledLoader::Load(assets, "sample-map.json", map, error),
                  "Tiled load");
    CHECK_2D(map.width == 4 && map.height == 3);
    CHECK_2D(map.layers.size() == 2);
    CHECK_2D(map.layers[0].IsTileLayer() && map.layers[0].data.size() == 12);
    CHECK_2D(map.layers[1].IsObjectLayer() && map.layers[1].objects.size() == 2);
    CHECK_2D(map.layers[1].objects[0].name == "spawn");
    CHECK_2D(map.layers[1].objects[1].type == "goal");

    Engine::Render2D::Tilemap tilemap;
    REQUIRE_FRAME(map.BuildTilemap(0, tilemap), "Tiled tilemap build");
    auto textureHandle = assets.Load<Engine::Assets::TextureAsset>(map.tilesetImage);
    auto *textureAsset = assets.Get(textureHandle);
    REQUIRE_FRAME(textureAsset != nullptr && !textureAsset->IsPlaceholder(), "tileset load");

    Engine::Render2D::TilemapRenderer renderer;
    REQUIRE_FRAME(renderer.Build(device, tilemap, textureAsset->GetTexture(), 16),
                  "tilemap renderer build");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 48.0f);
    camera.SetWindowSize(128, 96);

    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(128, 96), "map framebuffer");
    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    renderer.Draw(device, camera);
    framebuffer.Unbind();
    std::vector<unsigned char> pixels;
    CHECK_2D(framebuffer.ReadPixels(pixels));
    CHECK_2D(renderer.GetLastDrawCallCount() > 0);

    if (const char *output = std::getenv("ENGINE_RENDER2D_REFERENCE_OUT")) {
        CHECK_2D(WritePpm(output, pixels, 128, 96));
    }

    auto referenceHandle = assets.Load<Engine::Assets::TextureAsset>("sample-map-reference.png");
    auto *referenceAsset = assets.Get(referenceHandle);
    REQUIRE_FRAME(
        referenceAsset != nullptr && !referenceAsset->IsPlaceholder(),
        "missing sample-map-reference.png; set ENGINE_RENDER2D_REFERENCE_OUT to regenerate");
    Engine::Render2D::SpriteBatch referenceBatch;
    REQUIRE_FRAME(referenceBatch.Create(device, 4), "reference batch");
    Engine::Render2D::Camera2D referenceCamera;
    referenceCamera.SetVirtualResolution(128.0f, 96.0f);
    referenceCamera.SetWindowSize(128, 96);
    Engine::Render::Framebuffer referenceFramebuffer;
    REQUIRE_FRAME(referenceFramebuffer.Create(128, 96), "reference framebuffer");
    referenceFramebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    referenceBatch.Begin(referenceCamera);
    referenceBatch.Draw(referenceAsset->GetTexture(), Rect(0, 0, 128, 96), Rect(0, 0, 128, 96));
    referenceBatch.End();
    referenceFramebuffer.Unbind();
    std::vector<unsigned char> reference;
    CHECK_2D(referenceFramebuffer.ReadPixels(reference));
    if (pixels.size() == reference.size() && !pixels.empty()) {
        int mismatches = 0;
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            for (int channel = 0; channel < 4; ++channel) {
                if (std::abs(static_cast<int>(pixels[i + static_cast<std::size_t>(channel)]) -
                             static_cast<int>(reference[i + static_cast<std::size_t>(channel)])) >
                    2) {
                    ++mismatches;
                    break;
                }
            }
        }
        CHECK_2D(mismatches == 0);
    } else {
        ++g_failures;
        std::cerr << "  FAIL reference/pixel size mismatch\n";
    }
    CHECK_2D(assets.Release(referenceHandle));
    CHECK_2D(assets.Release(textureHandle));
    CHECK_2D(assets.GetLiveAssetCount() == 0);
}

void TestSpriteBudget5000(Engine::Render::RenderDevice &device) {
    using Engine::Render::BlendMode;
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(320, 180), "budget framebuffer");
    Engine::Render::Texture2D pages[2];
    const unsigned char white[] = {255, 255, 255, 255};
    Engine::Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.pixels = white;
    REQUIRE_FRAME(pages[0].Create(desc) && pages[1].Create(desc), "two atlas pages");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 4096), "budget batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(320.0f, 180.0f);
    camera.SetWindowSize(320, 180);

    // Rendering portion of the S1 stress budget only: 5,000 visible sprites
    // organized in ten painter layers, two contiguous page groups per layer.
    // Alternate inherited and explicit identical modes within each group.
    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0, 0, 0, 1));
    batch.Begin(camera, BlendMode::Additive);
    const Rect source(0, 0, 1, 1);
    const Engine::Render::Color tint(1, 1, 1, 0.5f);
    for (int i = 0; i < 5000; ++i) {
        const int layer = i / 500;
        const int page = (i / 250) % 2;
        const float x = static_cast<float>((i * 37) % 320);
        const float y = static_cast<float>((i * 61) % 180);
        if (i % 2 == 0) {
            batch.Draw(pages[page], source, Rect(x, y, 1, 1), tint, 0, {}, false, false, layer);
        } else {
            batch.Draw(pages[page], source, Rect(x, y, 1, 1), tint, 0, {}, false, false, layer, 0,
                       BlendMode::Additive);
        }
    }
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(batch.GetLastSpriteCount() == 5000);
    CHECK_2D(batch.GetLastDrawCallCount() == 20);
    CHECK_2D(batch.GetLastDrawCallCount() <= 80);
    std::cout << "sprite_budget_5000_draw_calls=" << batch.GetLastDrawCallCount() << '\n';
}

void TestStress10000(Engine::Render::RenderDevice &device) {
    Engine::Render::Texture2D texture;
    const unsigned char white[] = {255, 255, 255, 255};
    Engine::Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.pixels = white;
    REQUIRE_FRAME(texture.Create(desc), "stress texture");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 12000), "stress batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(320.0f, 180.0f);
    camera.SetWindowSize(320, 180);
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(320, 180), "stress framebuffer");
    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    const auto start = std::chrono::steady_clock::now();
    batch.Begin(camera);
    for (int i = 0; i < 10000; ++i) {
        const float x = static_cast<float>((i * 37) % 320);
        const float y = static_cast<float>((i * 61) % 180);
        batch.Draw(texture, Rect(0, 0, 1, 1), Rect(x, y, 1, 1));
    }
    batch.End();
    const auto elapsed =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    framebuffer.Unbind();
    CHECK_2D(batch.GetLastSpriteCount() == 10000);
    CHECK_2D(batch.GetLastDrawCallCount() == 1);
    std::cout << "stress_10000_ms=" << elapsed << " draw_calls=" << batch.GetLastDrawCallCount()
              << '\n';
}
} // namespace

// P12: retained UI widgets and particles drawn through the sprite batch.
void TestUiAndParticles(Engine::Render::RenderDevice &device) {
    Engine::Render::Framebuffer framebuffer;
    REQUIRE_FRAME(framebuffer.Create(64, 64), "ui framebuffer");
    Engine::Render2D::TextRenderer text;
    REQUIRE_FRAME(text.Create(), "ui text renderer");
    Engine::UI::UIRenderer ui;
    REQUIRE_FRAME(ui.Create(), "ui renderer");
    Engine::Render2D::SpriteBatch batch;
    REQUIRE_FRAME(batch.Create(device, 512), "ui batch");
    Engine::Render2D::Camera2D camera;
    camera.SetVirtualResolution(64.0f, 64.0f);
    camera.SetWindowSize(64, 64);

    Engine::UI::Canvas canvas;
    canvas.AddPanel(Rect(0, 0, 64, 64));
    const auto first = canvas.AddButton(Rect(8, 8, 48, 16), "A");
    const auto second = canvas.AddButton(Rect(8, 32, 48, 16), "B");
    canvas.AddProgressBar(Rect(8, 54, 48, 6), 0.5f);
    CHECK_2D(canvas.SetFocus(second));
    CHECK_2D(canvas.IsFocusable(first));
    const Engine::UI::Style style;

    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    batch.Begin(camera);
    ui.Draw(batch, text, canvas, style);
    batch.End();
    framebuffer.Unbind();
    std::vector<unsigned char> pixels;
    CHECK_2D(framebuffer.ReadPixels(pixels));
    // ReadPixels is bottom-up: world y maps to row 63 - y.
    CheckPixel(pixels, 64, 11, 63 - 12, {style.button.r, style.button.g, style.button.b, 1.0f},
               "unfocused button");
    CheckPixel(pixels, 64, 11, 63 - 36,
               {style.buttonFocused.r, style.buttonFocused.g, style.buttonFocused.b, 1.0f},
               "focused button");
    CheckPixel(pixels, 64, 12, 63 - 57,
               {style.progressFill.r, style.progressFill.g, style.progressFill.b, 1.0f},
               "progress fill");
    CheckPixel(pixels, 64, 50, 63 - 57,
               {style.progressBack.r, style.progressBack.g, style.progressBack.b, 1.0f},
               "progress background");

    const unsigned char white[] = {255, 255, 255, 255};
    Engine::Render::Texture2D texel;
    Engine::Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.pixels = white;
    CHECK_2D(texel.Create(desc));
    Engine::Render2D::ParticleSettings settings;
    settings.capacity = 8;
    settings.velocityMin = {0.0f, 0.0f};
    settings.velocityMax = {0.0f, 0.0f};
    settings.gravity = {0.0f, 0.0f};
    settings.sizeStart = 8.0f;
    settings.sizeEnd = 8.0f;
    settings.lifetimeMin = 10.0f;
    settings.lifetimeMax = 10.0f;
    settings.colorStart = Engine::Render::Color(1.0f, 0.0f, 0.0f, 1.0f);
    settings.colorEnd = settings.colorStart;
    Engine::Render2D::ParticleEmitter particles(settings, 7);
    particles.SetPosition({32.0f, 32.0f});
    particles.Burst(3);
    particles.Update(0.5f);
    framebuffer.Bind();
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    batch.Begin(camera);
    particles.Draw(batch, texel);
    batch.End();
    framebuffer.Unbind();
    CHECK_2D(framebuffer.ReadPixels(pixels));
    CheckPixel(pixels, 64, 32, 31, {1.0f, 0.0f, 0.0f, 1.0f}, "particle centre");
    CheckPixel(pixels, 64, 2, 2, {0.0f, 0.0f, 0.0f, 1.0f}, "outside particles");
    CHECK_2D(batch.GetLastSpriteCount() == 3);
    CHECK_2D(batch.GetLastDrawCallCount() == 1);
}

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }
    Engine::Window window;
    Engine::WindowConfig config;
    config.title = "Engine 2D render tests";
    config.width = 128;
    config.height = 96;
    config.vsync = false;
    if (!window.Create(config)) {
        std::cerr << "FAIL: could not create the 2D test window\n";
        return 1;
    }
    {
        Engine::Render::RenderDevice device(window);
        if (!device.IsValid()) {
            std::cerr << "FAIL: RenderDevice is invalid\n";
            window.Destroy();
            return 1;
        }
        std::cout << "renderer=" << device.GetRendererInfo() << '\n';
        TestCameraViewport();
        TestSpriteBatch(device);
        TestSpriteSorting(device);
        TestSpriteBlendInheritance(device);
        TestTextAndDebug(device);
        TestTilemapAndTiled(device);
        TestSpriteBudget5000(device);
        TestStress10000(device);
        TestUiAndParticles(device);
    }
    if (Engine::Render::RenderDevice::GetLiveResourceCount() != 0) {
        ++g_failures;
        std::cerr << "FAIL: live GL resources after 2D teardown: "
                  << Engine::Render::RenderDevice::GetLiveResourceCount() << '\n';
    }
    window.Destroy();
    if (g_failures == 0) {
        std::cout << "render2d_tests=pass\n";
    }
    return g_failures == 0 ? 0 : 1;
}
