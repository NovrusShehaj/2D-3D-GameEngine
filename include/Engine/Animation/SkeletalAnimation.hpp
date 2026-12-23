#pragma once
#include "Engine/Math/Math3D.hpp"
#include "Engine/Math/Vec2.hpp"
#include <map>
#include <string>
#include <vector>
namespace Engine::Animation {
struct LocalTransform {
    Vec3 translation;
    Quaternion rotation;
    Vec3 scale{1, 1, 1};
    Mat4 matrix;
    bool usesMatrix = false;
    Mat4 Matrix() const { return usesMatrix ? matrix : TRS(translation, rotation, scale); }
};
struct Skin {
    std::string name;
    std::vector<std::size_t> joints;
    std::vector<Mat4> inverseBind;
};
struct Rig {
    std::vector<int> parents;
    std::vector<LocalTransform> rest;
    std::vector<Skin> skins;
};
enum class ChannelPath { Translation, Rotation, Scale };
enum class Interpolation { Step, Linear, CubicSpline };
using KeyValue = std::array<float, 4>;
struct Channel {
    std::size_t node = 0;
    ChannelPath path = ChannelPath::Translation;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    std::vector<KeyValue> values;
};
struct ClipEvent {
    float time = 0;
    std::string name;
};
struct Clip {
    std::string name;
    float duration = 0;
    std::vector<Channel> channels;
    std::vector<ClipEvent> events;
};
struct Pose {
    std::vector<LocalTransform> local;
    std::vector<Mat4> world;
};
Quaternion NormalizeQuaternion(Quaternion q);
Quaternion Slerp(Quaternion a, Quaternion b, float weight);
void ValidateRig(const Rig &rig);
void ValidateClip(const Rig &rig, const Clip &clip);
void UpdateWorld(const Rig &rig, Pose &pose);
Pose RestPose(const Rig &rig);
Pose SampleClip(const Rig &rig, const Clip &clip, float time, bool loop = true);
Pose BlendPoses(const Rig &rig, const Pose &a, const Pose &b, float weight);
std::vector<Mat4> SkinMatrices(const Rig &rig, const Pose &pose, std::size_t skin,
                               std::size_t meshNode);
struct BlendPoint1D {
    float position;
    std::size_t clip;
};
struct BlendPoint2D {
    Vec2 position;
    std::size_t clip;
};
using BlendTriangle = std::array<std::size_t, 3>;
Pose BlendSpace1D(const Rig &rig, const std::vector<Clip> &clips, std::vector<BlendPoint1D> points,
                  float parameter, float normalizedTime);
// Explicit triangulation; outside the hull, projects to the closest triangle edge.
Pose BlendSpace2D(const Rig &rig, const std::vector<Clip> &clips,
                  const std::vector<BlendPoint2D> &points,
                  const std::vector<BlendTriangle> &triangles, Vec2 parameter,
                  float normalizedTime);
// Borrows immutable rig/clips; they must outlive the animator. No user callbacks.
class Animator {
  public:
    Animator(const Rig &rig, const std::vector<Clip> &clips);
    void Play(std::size_t clip, bool loop = true, float crossFadeSeconds = 0);
    void Update(float delta);
    const Pose &GetPose() const { return m_Pose; }
    void SetRootMotion(std::size_t node, bool enabled);
    Vec3 GetRootMotionDelta() const { return m_RootDelta; }
    std::vector<std::string> TakeEvents();
    float GetTime() const { return m_Time; }
    std::size_t GetClip() const { return m_Clip; }

  private:
    const Rig *m_Rig;
    const std::vector<Clip> *m_Clips;
    Pose m_Pose, m_SourceSnapshot;
    std::size_t m_Clip = 0, m_SourceClip = 0, m_Root = 0;
    float m_Time = 0, m_SourceTime = 0, m_Fade = 0, m_Elapsed = 0;
    bool m_Loop = true, m_SourceLoop = true, m_Snapshot = false, m_Playing = false,
         m_RootEnabled = false;
    Vec3 m_RootDelta;
    std::vector<std::string> m_Events;
    Vec3 RootPosition(std::size_t clip, float time, bool loop) const;
};
struct AnimationState {
    std::string name;
    std::size_t clip = 0;
    bool loop = true;
    float speed = 1;
};
struct AnimationTransition {
    enum class Comparison { Greater, Less, Equal };
    std::string from, to, parameter;
    Comparison comparison = Comparison::Greater;
    float threshold = .5f, crossFade = .15f, minNormalizedTime = 0;
};
class SkeletalStateMachine {
  public:
    SkeletalStateMachine(const Rig &rig, const std::vector<Clip> &clips,
                         std::vector<AnimationState> states,
                         std::vector<AnimationTransition> transitions, const std::string &initial);
    void SetParameter(std::string name, float value);
    void Update(float delta);
    const std::string &GetState() const { return m_States[m_Current].name; }
    Animator &GetAnimator() { return m_Animator; }
    const Animator &GetAnimator() const { return m_Animator; }

  private:
    const std::vector<Clip> *m_Clips;
    Animator m_Animator;
    std::vector<AnimationState> m_States;
    std::vector<AnimationTransition> m_Transitions;
    std::map<std::string, float> m_Parameters;
    std::size_t m_Current = 0;
    std::size_t Find(const std::string &name) const;
};
} // namespace Engine::Animation
