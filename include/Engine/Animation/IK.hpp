#pragma once
#include "SkeletalAnimation.hpp"
#include <functional>
#include <vector>
// P23 inverse kinematics on sampled poses (model space = Pose::world space).
// Joints must use TRS local transforms with uniform or unit scale.
namespace Engine::Animation {
struct TwoBoneChain {
    std::size_t root = 0, mid = 0, end = 0; // e.g. hip, knee, ankle node indices
};
struct TwoBoneResult {
    bool reachable = false; // target within the chain's reach
    float error = 0;        // final end-effector distance to the target
};
// Rotates root and mid so end reaches `target`, bending towards `pole` (both
// model space). `weight` blends between the input and solved rotations.
// Recomputes pose.world.
TwoBoneResult SolveTwoBone(const Rig &rig, Pose &pose, const TwoBoneChain &chain, Vec3 target,
                           Vec3 pole, float weight = 1);
// Applies a model-space rotation delta to one joint's current orientation.
void RotateJoint(const Rig &rig, Pose &pose, std::size_t joint, Quaternion modelDelta);
Quaternion MatrixRotation(const Mat4 &m);
struct FootLeg {
    TwoBoneChain chain;
    float ankleHeight = .08f; // ankle joint height above the sole in the rest pose
};
struct GroundProbe {
    bool hit = false;
    Vec3 position, normal{0, 1, 0};
};
// World-space segment query (e.g. Physics3D::World::RayCast), from above to below.
using GroundQuery = std::function<GroundProbe(Vec3 from, Vec3 to)>;
struct FootPlacementSettings {
    std::size_t pelvis = 0; // node translated to lower the body
    float rayAbove = .6f, rayBelow = .9f, maxPelvisDrop = .45f, maxFootRaise = .5f;
    float smoothing = 14;    // 1/s exponential convergence; 0 delta snaps
    float maxFootTilt = .6f; // radians of foot alignment to the ground normal
};
struct FootPlacementReport {
    float pelvisOffset = 0;
    std::vector<float> footOffsets, errors;
    std::vector<bool> grounded;
};
// Owner-thread helper keeping smoothed offsets between frames. Assumes the
// model's up axis is world +Y (characters yaw about Y).
class FootPlacement {
  public:
    FootPlacement(std::vector<FootLeg> legs, FootPlacementSettings settings = {});
    FootPlacementReport Apply(const Rig &rig, Pose &pose, const Mat4 &modelToWorld,
                              const GroundQuery &ground, float delta);
    void Reset();

  private:
    std::vector<FootLeg> m_Legs;
    FootPlacementSettings m_Settings;
    float m_Pelvis = 0;
    std::vector<float> m_Feet;
    std::vector<Vec3> m_Normals;
    bool m_Primed = false;
};
} // namespace Engine::Animation
