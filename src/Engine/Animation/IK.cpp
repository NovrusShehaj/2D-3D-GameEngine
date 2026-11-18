#include "Engine/Animation/IK.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Engine::Animation {
namespace {
Vec3 Position(const Mat4 &m) { return {m.m[12], m.m[13], m.m[14]}; }
float SafeAcos(float x) { return std::acos(std::clamp(x, -1.0f, 1.0f)); }
Vec3 SafeNormalize(Vec3 v, Vec3 fallback) {
    const float l = Length(v);
    return std::isfinite(l) && l > 1e-6f ? v / l : fallback;
}
void Check(const Rig &rig, const Pose &pose, std::size_t joint) {
    if (joint >= rig.parents.size() || pose.local.size() != rig.parents.size())
        throw std::invalid_argument("invalid IK joint");
    if (pose.local[joint].usesMatrix)
        throw std::invalid_argument("IK joints must use TRS transforms");
}
} // namespace
Quaternion MatrixRotation(const Mat4 &m) {
    Vec3 x{m.m[0], m.m[1], m.m[2]}, y{m.m[4], m.m[5], m.m[6]}, z{m.m[8], m.m[9], m.m[10]};
    x = SafeNormalize(x, {1, 0, 0});
    y = SafeNormalize(y, {0, 1, 0});
    z = SafeNormalize(z, {0, 0, 1});
    const float trace = x.x + y.y + z.z;
    Quaternion q;
    if (trace > 0) {
        const float s = std::sqrt(trace + 1) * 2;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        q = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        q = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
    }
    return NormalizeQuaternion(q);
}
void RotateJoint(const Rig &rig, Pose &pose, std::size_t joint, Quaternion delta) {
    Check(rig, pose, joint);
    if (pose.world.size() != rig.parents.size())
        UpdateWorld(rig, pose);
    const auto global = MatrixRotation(pose.world[joint]);
    auto &local = pose.local[joint].rotation;
    local = NormalizeQuaternion(local * (Conjugate(global) * NormalizeQuaternion(delta) * global));
}
TwoBoneResult SolveTwoBone(const Rig &rig, Pose &pose, const TwoBoneChain &c, Vec3 t, Vec3 pole,
                           float weight) {
    Check(rig, pose, c.root);
    Check(rig, pose, c.mid);
    Check(rig, pose, c.end);
    if (rig.parents[c.mid] != static_cast<int>(c.root) ||
        rig.parents[c.end] != static_cast<int>(c.mid) || !IsFinite(t) || !IsFinite(pole) ||
        !std::isfinite(weight) || weight < 0 || weight > 1)
        throw std::invalid_argument("invalid two-bone IK request");
    UpdateWorld(rig, pose);
    const auto rootBefore = pose.local[c.root].rotation, midBefore = pose.local[c.mid].rotation;
    const Vec3 a = Position(pose.world[c.root]), b = Position(pose.world[c.mid]),
               e = Position(pose.world[c.end]);
    const float lab = Length(b - a), lcb = Length(e - b);
    if (lab < 1e-5f || lcb < 1e-5f)
        throw std::invalid_argument("degenerate IK chain");
    TwoBoneResult result;
    const float distance = Length(t - a);
    result.reachable = distance <= lab + lcb + 1e-4f && distance >= std::abs(lab - lcb) - 1e-4f;
    const float lat = std::clamp(distance, std::abs(lab - lcb) + 1e-4f, lab + lcb - 1e-4f);
    // 1. Bend: set the hip-knee-ankle triangle to the reachable length.
    Vec3 axis = Cross(e - a, pole - a);
    if (Length(axis) < 1e-6f)
        axis = Cross(e - a, b - a);
    if (Length(axis) < 1e-6f)
        axis = Cross(e - a, Vec3{0, 0, 1});
    axis = SafeNormalize(axis, {1, 0, 0});
    const float acab0 =
        SafeAcos(Dot(SafeNormalize(e - a, {0, -1, 0}), SafeNormalize(b - a, {0, -1, 0})));
    const float babc0 =
        SafeAcos(Dot(SafeNormalize(a - b, {0, 1, 0}), SafeNormalize(e - b, {0, -1, 0})));
    const float acab1 = SafeAcos((lcb * lcb - lab * lab - lat * lat) / (-2 * lab * lat));
    const float babc1 = SafeAcos((lat * lat - lab * lab - lcb * lcb) / (-2 * lab * lcb));
    RotateJoint(rig, pose, c.mid, AxisAngle(axis, babc1 - babc0));
    UpdateWorld(rig, pose);
    RotateJoint(rig, pose, c.root, AxisAngle(axis, acab1 - acab0));
    UpdateWorld(rig, pose);
    // 2. Aim the root so the end effector lies on the target direction.
    const Vec3 bent = Position(pose.world[c.end]);
    if (Length(bent - a) > 1e-6f && distance > 1e-6f) {
        RotateJoint(rig, pose, c.root, FromTo(bent - a, t - a));
        UpdateWorld(rig, pose);
    }
    // 3. Twist about the hip-target axis so the knee faces the pole.
    if (distance > 1e-5f) {
        const Vec3 n = (t - a) / distance;
        const Vec3 knee = Position(pose.world[c.mid]) - a;
        const Vec3 kp = knee - n * Dot(knee, n), pp = (pole - a) - n * Dot(pole - a, n);
        if (Length(kp) > 1e-5f && Length(pp) > 1e-5f) {
            const Vec3 u = kp / Length(kp), v = pp / Length(pp);
            const float angle = std::atan2(Dot(Cross(u, v), n), Dot(u, v));
            RotateJoint(rig, pose, c.root, AxisAngle(n, angle));
            UpdateWorld(rig, pose);
        }
    }
    if (weight < 1) {
        pose.local[c.root].rotation = Slerp(rootBefore, pose.local[c.root].rotation, weight);
        pose.local[c.mid].rotation = Slerp(midBefore, pose.local[c.mid].rotation, weight);
        UpdateWorld(rig, pose);
    }
    result.error = Length(Position(pose.world[c.end]) - t);
    return result;
}
FootPlacement::FootPlacement(std::vector<FootLeg> legs, FootPlacementSettings settings)
    : m_Legs(std::move(legs)), m_Settings(settings) {
    const float values[] = {settings.rayAbove,     settings.rayBelow,  settings.maxPelvisDrop,
                            settings.maxFootRaise, settings.smoothing, settings.maxFootTilt};
    for (float v : values)
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("invalid foot placement settings");
    if (m_Legs.empty() || m_Legs.size() > 8)
        throw std::invalid_argument("foot placement needs 1..8 legs");
    for (const auto &l : m_Legs)
        if (!std::isfinite(l.ankleHeight) || l.ankleHeight < 0)
            throw std::invalid_argument("invalid foot leg");
    Reset();
}
void FootPlacement::Reset() {
    m_Pelvis = 0;
    m_Feet.assign(m_Legs.size(), 0);
    m_Normals.assign(m_Legs.size(), {0, 1, 0});
    m_Primed = false;
}
FootPlacementReport FootPlacement::Apply(const Rig &rig, Pose &pose, const Mat4 &model,
                                         const GroundQuery &ground, float delta) {
    if (!ground || !std::isfinite(delta) || delta < 0)
        throw std::invalid_argument("invalid foot placement update");
    for (float v : model.m)
        if (!std::isfinite(v))
            throw std::invalid_argument("invalid foot placement transform");
    Check(rig, pose, m_Settings.pelvis);
    UpdateWorld(rig, pose);
    const auto rotation = MatrixRotation(model);
    const float scale = Length(Vec3{model.m[4], model.m[5], model.m[6]});
    if (!std::isfinite(scale) || scale < 1e-4f)
        throw std::invalid_argument("invalid foot placement scale");
    FootPlacementReport report;
    std::vector<Vec3> ankles, normals;
    float lowest = 0;
    for (const auto &leg : m_Legs) {
        Check(rig, pose, leg.chain.end);
        const auto ankle = Position(pose.world[leg.chain.end]);
        ankles.push_back(ankle);
        const auto world = TransformPoint(model, ankle);
        const float floorY = TransformPoint(model, {ankle.x, 0, ankle.z}).y;
        const auto probe = ground(world + Vec3{0, m_Settings.rayAbove, 0},
                                  world - Vec3{0, m_Settings.rayBelow, 0});
        float offset = 0;
        Vec3 normal{0, 1, 0};
        if (probe.hit && IsFinite(probe.position) && IsFinite(probe.normal) &&
            probe.normal.y > .2f) {
            offset = std::clamp(probe.position.y - floorY, -m_Settings.maxPelvisDrop,
                                m_Settings.maxFootRaise);
            normal = Rotate(Conjugate(rotation), SafeNormalize(probe.normal, {0, 1, 0}));
        }
        report.grounded.push_back(probe.hit);
        report.footOffsets.push_back(offset);
        normals.push_back(normal);
        lowest = std::min(lowest, offset);
    }
    const float alpha =
        !m_Primed || delta == 0 ? 1.0f : 1 - std::exp(-m_Settings.smoothing * delta);
    m_Primed = true;
    m_Pelvis += (std::max(lowest, -m_Settings.maxPelvisDrop) - m_Pelvis) * alpha;
    for (std::size_t i = 0; i < m_Legs.size(); ++i) {
        m_Feet[i] += (report.footOffsets[i] - m_Feet[i]) * alpha;
        m_Normals[i] = SafeNormalize(m_Normals[i] + (normals[i] - m_Normals[i]) * alpha, {0, 1, 0});
        report.footOffsets[i] = m_Feet[i];
    }
    report.pelvisOffset = m_Pelvis;
    // Lower the pelvis (model space offset expressed in the parent's frame).
    const int parent = rig.parents[m_Settings.pelvis];
    const auto parentRotation =
        parent >= 0 ? MatrixRotation(pose.world[static_cast<std::size_t>(parent)]) : Quaternion{};
    pose.local[m_Settings.pelvis].translation +=
        Rotate(Conjugate(parentRotation), Vec3{0, m_Pelvis / scale, 0});
    UpdateWorld(rig, pose);
    for (std::size_t i = 0; i < m_Legs.size(); ++i) {
        const auto &chain = m_Legs[i].chain;
        const Vec3 target = ankles[i] + Vec3{0, m_Feet[i] / scale, 0};
        const Vec3 hip = Position(pose.world[chain.root]), knee = Position(pose.world[chain.mid]),
                   ankle = Position(pose.world[chain.end]);
        const Vec3 bend = SafeNormalize(knee - (hip + ankle) * .5f, {0, 0, 1});
        SolveTwoBone(rig, pose, chain, target, knee + bend * .5f, 1);
        const float tilt = SafeAcos(m_Normals[i].y);
        if (tilt > 1e-4f) {
            const Vec3 axis = Cross(Vec3{0, 1, 0}, m_Normals[i]);
            if (Length(axis) > 1e-6f) {
                RotateJoint(rig, pose, chain.end,
                            AxisAngle(axis, std::min(tilt, m_Settings.maxFootTilt)));
                UpdateWorld(rig, pose);
            }
        }
        report.errors.push_back(Length(Position(pose.world[chain.end]) - target));
    }
    return report;
}
} // namespace Engine::Animation
