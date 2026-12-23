#include "Engine/Render3D/Atmosphere.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Engine::Render3D {
namespace {
constexpr float kPi = 3.14159265f;
float Smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
Vec3 Mix(Vec3 a, Vec3 b, float t) { return a * (1 - t) + b * t; }
void CheckWeather(const Weather &w) {
    for (float v : {w.cloudCover, w.rain, w.fog, w.wind})
        if (!std::isfinite(v) || v < 0 || v > 1)
            throw std::invalid_argument("weather values must be in [0, 1]");
}
// Same face orientation as the GL cube map convention (and the IBL shader).
Vec3 FaceDirection(int face, float u, float v) {
    const float x = u * 2 - 1, y = v * 2 - 1;
    switch (face) {
    case 0:
        return Normalize({1, -y, -x});
    case 1:
        return Normalize({-1, -y, x});
    case 2:
        return Normalize({x, 1, y});
    case 3:
        return Normalize({x, -1, -y});
    case 4:
        return Normalize({x, -y, 1});
    default:
        return Normalize({-x, -y, -1});
    }
}
} // namespace
SkyState EvaluateSky(float hours, const Weather &weather, float dayOfYear, float latitude) {
    CheckWeather(weather);
    if (!std::isfinite(hours) || !std::isfinite(dayOfYear) || !std::isfinite(latitude) ||
        latitude < -90 || latitude > 90)
        throw std::invalid_argument("invalid time of day");
    hours = std::fmod(std::fmod(hours, 24.0f) + 24.0f, 24.0f);
    SkyState s;
    s.hours = hours;
    const float decl = 23.44f * kPi / 180 * std::sin(2 * kPi * (284 + dayOfYear) / 365);
    const float h = (hours - 12) * 15 * kPi / 180, lat = latitude * kPi / 180;
    // Sun in local East/North/Up; the world uses east = +X, north = -Z, up = +Y.
    const float east = -std::cos(decl) * std::sin(h);
    const float north =
        std::sin(decl) * std::cos(lat) - std::cos(decl) * std::cos(h) * std::sin(lat);
    const float up = std::sin(decl) * std::sin(lat) + std::cos(decl) * std::cos(h) * std::cos(lat);
    const Vec3 toSun = Normalize({east, up, -north});
    s.sunElevation = std::asin(std::clamp(toSun.y, -1.0f, 1.0f));
    s.sunAzimuth = std::atan2(east, north);
    s.daylight = Smooth(-.1f, .15f, toSun.y);
    const float cloud = weather.cloudCover, overcast = std::max(cloud, weather.rain);
    const Vec3 warm{1.0f, .45f, .2f}, white{1.0f, .97f, .92f};
    const float sunIntensity = 3.2f * s.daylight * (1 - .75f * overcast);
    const float moonIntensity = .2f * (1 - s.daylight) * (1 - .6f * overcast);
    if (sunIntensity >= moonIntensity) {
        s.light.direction = -toSun;
        s.light.color = Mix(warm, white, Smooth(0, .5f, toSun.y));
        s.light.intensity = sunIntensity;
    } else {
        const Vec3 toMoon = Normalize({-east, std::max(.35f, -toSun.y), north});
        s.light.direction = -toMoon;
        s.light.color = {.55f, .65f, 1.0f};
        s.light.intensity = moonIntensity;
    }
    s.sunDirection = s.light.direction;
    s.ambientIntensity = .04f + .31f * s.daylight + .08f * overcast * s.daylight;
    const float low = 1 - Smooth(0, .35f, toSun.y);
    const Vec3 dayZenith{.22f, .42f, .85f}, dayHorizon{.62f, .74f, .92f}, sunset{.95f, .55f, .32f},
        nightZenith{.008f, .012f, .03f}, nightHorizon{.03f, .04f, .07f};
    const Vec3 grey = Vec3{.52f, .54f, .58f} * s.daylight + Vec3{.02f, .02f, .03f};
    s.zenith = Mix(Mix(nightZenith, dayZenith, s.daylight), grey * .8f, overcast * .8f);
    s.horizon = Mix(Mix(nightHorizon, Mix(dayHorizon, sunset, low * s.daylight), s.daylight), grey,
                    overcast * .8f);
    s.ground = Vec3{.12f, .1f, .08f} * (.08f + .92f * s.daylight);
    return s;
}
std::vector<Vec3> SkyRadiance(const SkyState &sky, int faceSize) {
    if (faceSize < 2 || faceSize > 256)
        throw std::invalid_argument("invalid sky face size");
    const auto n = static_cast<std::size_t>(faceSize);
    std::vector<Vec3> out(6 * n * n);
    const Vec3 toSun = -Normalize(sky.sunDirection);
    const bool sun = sky.daylight > 0 && sky.sunElevation > -.1f;
    // The disk covers at least ~1.5 texels so low-resolution IBL keeps its energy.
    const float radius = std::max(.02f, .75f * 1.5707963f / float(faceSize));
    const float diskCos = std::cos(radius), diskRadiance = 30 * (.02f / radius) * (.02f / radius);
    for (int face = 0; face < 6; ++face)
        for (std::size_t y = 0; y < n; ++y)
            for (std::size_t x = 0; x < n; ++x) {
                const auto d =
                    FaceDirection(face, (float(x) + .5f) / float(n), (float(y) + .5f) / float(n));
                Vec3 c = d.y >= 0 ? Mix(sky.horizon, sky.zenith, std::sqrt(d.y))
                                  : Mix(sky.horizon, sky.ground, std::min(1.0f, -d.y * 4));
                if (sun) {
                    const float cosine = Dot(d, toSun);
                    const float glow = std::pow(std::max(0.0f, cosine), 48.0f);
                    c += sky.light.color * (glow * .6f * sky.daylight);
                    if (cosine > diskCos)
                        c += sky.light.color * (diskRadiance * sky.daylight);
                }
                out[static_cast<std::size_t>(face) * n * n + y * n + x] = c;
            }
    return out;
}
WeatherSystem::WeatherSystem(Weather initial) {
    CheckWeather(initial);
    m_Current = m_From = m_To = initial;
}
void WeatherSystem::SetTarget(const Weather &target, float seconds) {
    CheckWeather(target);
    if (!std::isfinite(seconds) || seconds < 0)
        throw std::invalid_argument("invalid weather transition");
    m_From = m_Current;
    m_To = target;
    m_Duration = m_Remaining = seconds;
    if (seconds == 0)
        m_Current = target;
}
void WeatherSystem::Update(float delta) {
    if (!std::isfinite(delta) || delta < 0)
        throw std::invalid_argument("invalid weather delta");
    if (m_Remaining > 0) {
        m_Remaining = std::max(0.0f, m_Remaining - delta);
        const float t = m_Duration > 0 ? 1 - m_Remaining / m_Duration : 1;
        const auto lerp = [t](float a, float b) { return a + (b - a) * t; };
        m_Current = {lerp(m_From.cloudCover, m_To.cloudCover), lerp(m_From.rain, m_To.rain),
                     lerp(m_From.fog, m_To.fog), lerp(m_From.wind, m_To.wind)};
    }
    if (m_Current.rain > .05f)
        m_Wetness = std::min(1.0f, m_Wetness + delta * .12f * m_Current.rain);
    else
        m_Wetness = std::max(0.0f, m_Wetness - delta * .02f);
}
void ApplyAtmosphere(const SkyState &sky, const Weather &weather, float wetness, Lighting &lighting,
                     RenderSettings &settings) {
    CheckWeather(weather);
    if (!std::isfinite(wetness) || wetness < 0 || wetness > 1)
        throw std::invalid_argument("invalid wetness");
    lighting.sun = sky.light;
    lighting.ambientIntensity = sky.ambientIntensity;
    settings.fogDensity = .003f + .035f * weather.fog + .008f * weather.rain;
    settings.fogColor = Mix(sky.horizon, Vec3{.5f, .52f, .56f} * (.1f + .9f * sky.daylight),
                            std::max(weather.fog, weather.cloudCover) * .6f);
    settings.fogSunScattering = .6f + .8f * (1 - weather.cloudCover);
    settings.wetness = wetness;
    settings.rain = weather.rain;
    settings.exposure = 1 + 1.3f * (1 - sky.daylight);
}
} // namespace Engine::Render3D
