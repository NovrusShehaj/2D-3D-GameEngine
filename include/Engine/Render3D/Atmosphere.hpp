#pragma once
#include "Renderer3D.hpp"
#include <vector>
// P24 time of day and weather. EvaluateSky computes sun/moon light, ambient and
// sky colours from an astronomical sun position; SkyRadiance produces the cube
// radiance accepted by Renderer3D::SetEnvironment. WeatherSystem blends between
// weather states deterministically; ApplyAtmosphere maps both onto lighting and
// render settings (fog, wetness, rain). Pure CPU, owner-thread.
namespace Engine::Render3D {
struct Weather {
    float cloudCover = 0, rain = 0, fog = 0, wind = 0; // 0..1
};
struct SkyState {
    float hours = 12, sunElevation = 0, sunAzimuth = 0; // radians
    Vec3 sunDirection{0, -1, 0};                        // direction light travels
    DirectionalLight light;                             // sun by day, moon at night
    float ambientIntensity = .3f;
    Vec3 zenith, horizon, ground;
    float daylight = 1; // 0 night .. 1 day
};
SkyState EvaluateSky(float hours, const Weather &weather = {}, float dayOfYear = 172,
                     float latitudeDegrees = 45);
std::vector<Vec3> SkyRadiance(const SkyState &sky, int faceSize = 16);
class WeatherSystem {
  public:
    explicit WeatherSystem(Weather initial = {});
    // Starts a linear transition from the current state.
    void SetTarget(const Weather &target, float seconds);
    void Update(float delta);
    const Weather &Get() const noexcept { return m_Current; }
    // Surface wetness rises while it rains and dries afterwards (0..1).
    float GetWetness() const noexcept { return m_Wetness; }
    bool IsTransitioning() const noexcept { return m_Remaining > 0; }

  private:
    Weather m_Current, m_From, m_To;
    float m_Remaining = 0, m_Duration = 0, m_Wetness = 0;
};
void ApplyAtmosphere(const SkyState &sky, const Weather &weather, float wetness, Lighting &lighting,
                     RenderSettings &settings);
} // namespace Engine::Render3D
