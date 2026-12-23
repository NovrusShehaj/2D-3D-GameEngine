#include "Engine/Animation/SkeletalAnimation.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
namespace Engine::Animation {
namespace {
void Need(bool c, const char *m) {
    if (!c)
        throw std::invalid_argument(m);
}
float QDot(Quaternion a, Quaternion b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
Quaternion QMul(Quaternion q, float s) { return {q.x * s, q.y * s, q.z * s, q.w * s}; }
Quaternion QAdd(Quaternion a, Quaternion b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
float Time(const Clip &c, float time, bool loop) {
    Need(std::isfinite(time), "nonfinite animation time");
    if (c.duration <= 0)
        return 0;
    if (!loop)
        return std::clamp(time, 0.0f, c.duration);
    const float t = std::fmod(time, c.duration);
    return t < 0 ? t + c.duration : t;
}
KeyValue Sample(const Channel &c, float time) {
    auto upper = std::upper_bound(c.times.begin(), c.times.end(), time);
    const auto i =
        upper == c.times.begin() ? 0 : static_cast<std::size_t>(upper - c.times.begin() - 1);
    const auto j = std::min(i + 1, c.times.size() - 1);
    const bool cubic = c.interpolation == Interpolation::CubicSpline;
    const auto &a = c.values[cubic ? i * 3 + 1 : i];
    const auto &b = c.values[cubic ? j * 3 + 1 : j];
    if (i == j || time <= c.times.front() || c.interpolation == Interpolation::Step)
        return a;
    const float span = c.times[j] - c.times[i],
                t = std::clamp((time - c.times[i]) / span, 0.0f, 1.0f);
    KeyValue out{};
    if (cubic) {
        const auto &outTangent = c.values[i * 3 + 2], &inTangent = c.values[j * 3];
        const float t2 = t * t, t3 = t2 * t;
        for (std::size_t k = 0; k < 4; ++k)
            out[k] = (2 * t3 - 3 * t2 + 1) * a[k] + (t3 - 2 * t2 + t) * span * outTangent[k] +
                     (-2 * t3 + 3 * t2) * b[k] + (t3 - t2) * span * inTangent[k];
    } else if (c.path == ChannelPath::Rotation) {
        auto q = Slerp({a[0], a[1], a[2], a[3]}, {b[0], b[1], b[2], b[3]}, t);
        out = {q.x, q.y, q.z, q.w};
    } else
        for (std::size_t k = 0; k < 4; ++k)
            out[k] = a[k] * (1 - t) + b[k] * t;
    return out;
}
Pose Weighted(const Rig &rig, const std::array<Pose, 3> &poses,
              const std::array<float, 3> &weights) {
    Pose out = poses[0];
    for (std::size_t n = 0; n < out.local.size(); ++n) {
        auto &v = out.local[n];
        if (v.usesMatrix)
            continue;
        v.translation = {};
        v.scale = {};
        Quaternion q{0, 0, 0, 0};
        const auto reference = poses[0].local[n].rotation;
        for (std::size_t k = 0; k < 3; ++k) {
            v.translation += poses[k].local[n].translation * weights[k];
            v.scale += poses[k].local[n].scale * weights[k];
            auto r = poses[k].local[n].rotation;
            if (QDot(r, reference) < 0)
                r = QMul(r, -1);
            q = QAdd(q, QMul(r, weights[k]));
        }
        v.rotation = NormalizeQuaternion(q);
    }
    UpdateWorld(rig, out);
    return out;
}
} // namespace
Quaternion NormalizeQuaternion(Quaternion q) {
    const float l = std::sqrt(QDot(q, q));
    Need(std::isfinite(l) && l > 1e-8f, "invalid animation quaternion");
    return QMul(q, 1 / l);
}
Quaternion Slerp(Quaternion a, Quaternion b, float t) {
    Need(std::isfinite(t) && t >= 0 && t <= 1, "invalid blend weight");
    a = NormalizeQuaternion(a);
    b = NormalizeQuaternion(b);
    float dot = QDot(a, b);
    if (dot < 0) {
        b = QMul(b, -1);
        dot = -dot;
    }
    dot = std::clamp(dot, 0.0f, 1.0f);
    if (dot > .9995f)
        return NormalizeQuaternion(QAdd(QMul(a, 1 - t), QMul(b, t)));
    const float theta = std::acos(dot), denominator = std::sin(theta);
    return NormalizeQuaternion(QAdd(QMul(a, std::sin((1 - t) * theta) / denominator),
                                    QMul(b, std::sin(t * theta) / denominator)));
}
void ValidateRig(const Rig &rig) {
    Need(rig.rest.size() == rig.parents.size() && rig.rest.size() <= 10000, "invalid rig size");
    for (std::size_t i = 0; i < rig.rest.size(); ++i) {
        Need(rig.parents[i] >= -1, "invalid rig parent");
        const auto m = rig.rest[i].Matrix();
        for (float v : m.m)
            Need(std::isfinite(v), "nonfinite rig transform");
        std::size_t visits = 0;
        for (int n = static_cast<int>(i); n >= 0; n = rig.parents[static_cast<std::size_t>(n)]) {
            Need(static_cast<std::size_t>(n) < rig.rest.size() && ++visits <= 256,
                 "cyclic/deep rig");
        }
    }
    for (auto &skin : rig.skins) {
        Need(!skin.joints.empty() && skin.joints.size() <= 128 &&
                 skin.joints.size() == skin.inverseBind.size(),
             "invalid skin size");
        std::set<std::size_t> joints;
        for (std::size_t j = 0; j < skin.joints.size(); ++j) {
            Need(skin.joints[j] < rig.rest.size() && joints.insert(skin.joints[j]).second,
                 "invalid skin joint");
            for (float v : skin.inverseBind[j].m)
                Need(std::isfinite(v), "nonfinite inverse bind");
        }
    }
}
void ValidateClip(const Rig &rig, const Clip &clip) {
    Need(std::isfinite(clip.duration) && clip.duration >= 0, "invalid clip duration");
    std::set<std::pair<std::size_t, ChannelPath>> targets;
    for (const auto &c : clip.channels) {
        Need(static_cast<unsigned>(c.path) <= 2 && static_cast<unsigned>(c.interpolation) <= 2,
             "invalid animation enum");
        Need(c.node < rig.rest.size() && !rig.rest[c.node].usesMatrix && !c.times.empty() &&
                 c.times.size() <= 2000000,
             "invalid animation channel");
        Need(targets.insert({c.node, c.path}).second, "duplicate animation target");
        const auto multiplier = c.interpolation == Interpolation::CubicSpline ? 3u : 1u;
        Need(c.values.size() == c.times.size() * multiplier, "invalid key count");
        float previous = -1;
        for (float t : c.times) {
            Need(std::isfinite(t) && t >= 0 && t > previous && t <= clip.duration,
                 "invalid key times");
            previous = t;
        }
        for (const auto &v : c.values)
            for (float f : v)
                Need(std::isfinite(f), "nonfinite animation key");
        if (c.path == ChannelPath::Rotation)
            for (std::size_t k = 0; k < c.times.size(); ++k) {
                auto &v = c.values[k * multiplier + (multiplier == 3 ? 1 : 0)];
                (void)NormalizeQuaternion({v[0], v[1], v[2], v[3]});
            }
    }
    for (auto &e : clip.events)
        Need(std::isfinite(e.time) && e.time >= 0 && e.time <= clip.duration && !e.name.empty(),
             "invalid animation event");
}
void UpdateWorld(const Rig &rig, Pose &pose) {
    Need(pose.local.size() == rig.rest.size() && rig.parents.size() == rig.rest.size(),
         "pose size mismatch");
    pose.world.resize(pose.local.size());
    std::vector<unsigned char> visited(pose.local.size());
    std::function<void(std::size_t, std::size_t)> visit = [&](std::size_t i, std::size_t depth) {
        Need(depth <= 256 && visited[i] != 1, "pose hierarchy cycle");
        if (visited[i] == 2)
            return;
        visited[i] = 1;
        const int parent = rig.parents[i];
        Need(parent >= -1, "invalid pose parent");
        pose.world[i] = pose.local[i].Matrix();
        if (parent >= 0) {
            Need(static_cast<std::size_t>(parent) < pose.local.size(), "pose parent");
            visit(static_cast<std::size_t>(parent), depth + 1);
            pose.world[i] = pose.world[static_cast<std::size_t>(parent)] * pose.world[i];
        }
        visited[i] = 2;
    };
    for (std::size_t i = 0; i < pose.local.size(); ++i)
        visit(i, 0);
}
Pose RestPose(const Rig &rig) {
    ValidateRig(rig);
    Pose pose;
    pose.local = rig.rest;
    UpdateWorld(rig, pose);
    return pose;
}
Pose SampleClip(const Rig &rig, const Clip &clip, float time, bool loop) {
    ValidateRig(rig);
    ValidateClip(rig, clip);
    Pose pose;
    pose.local = rig.rest;
    time = Time(clip, time, loop);
    for (auto &c : clip.channels) {
        auto v = Sample(c, time);
        auto &local = pose.local[c.node];
        if (c.path == ChannelPath::Translation)
            local.translation = {v[0], v[1], v[2]};
        else if (c.path == ChannelPath::Scale)
            local.scale = {v[0], v[1], v[2]};
        else
            local.rotation = NormalizeQuaternion({v[0], v[1], v[2], v[3]});
    }
    UpdateWorld(rig, pose);
    return pose;
}
Pose BlendPoses(const Rig &rig, const Pose &a, const Pose &b, float weight) {
    ValidateRig(rig);
    Need(std::isfinite(weight) && weight >= 0 && weight <= 1 && a.local.size() == rig.rest.size() &&
             b.local.size() == rig.rest.size(),
         "invalid pose blend");
    Pose out = a;
    for (std::size_t i = 0; i < out.local.size(); ++i) {
        auto &v = out.local[i];
        if (v.usesMatrix) {
            Need(b.local[i].usesMatrix, "matrix/TRS blend");
            continue;
        }
        v.translation = a.local[i].translation * (1 - weight) + b.local[i].translation * weight;
        v.scale = a.local[i].scale * (1 - weight) + b.local[i].scale * weight;
        v.rotation = Slerp(a.local[i].rotation, b.local[i].rotation, weight);
    }
    UpdateWorld(rig, out);
    return out;
}
std::vector<Mat4> SkinMatrices(const Rig &rig, const Pose &pose, std::size_t skinIndex,
                               std::size_t meshNode) {
    ValidateRig(rig);
    Need(skinIndex < rig.skins.size() && meshNode < pose.world.size() &&
             pose.world.size() == rig.rest.size(),
         "skin pose mismatch");
    const auto &skin = rig.skins[skinIndex];
    const auto inverse = Inverse(pose.world[meshNode]);
    std::vector<Mat4> out;
    for (std::size_t i = 0; i < skin.joints.size(); ++i)
        out.push_back(inverse * pose.world.at(skin.joints[i]) * skin.inverseBind[i]);
    return out;
}
Pose BlendSpace1D(const Rig &rig, const std::vector<Clip> &clips, std::vector<BlendPoint1D> points,
                  float parameter, float normalizedTime) {
    Need(!points.empty() && std::isfinite(parameter) && std::isfinite(normalizedTime),
         "invalid 1D blend space");
    std::sort(points.begin(), points.end(), [](auto a, auto b) { return a.position < b.position; });
    for (std::size_t i = 0; i < points.size(); ++i)
        Need(std::isfinite(points[i].position) && points[i].clip < clips.size() &&
                 (i == 0 || points[i].position > points[i - 1].position),
             "invalid blend point");
    auto sample = [&](std::size_t i) {
        const auto &clip = clips[points[i].clip];
        return SampleClip(rig, clip, normalizedTime * clip.duration);
    };
    if (parameter <= points.front().position)
        return sample(0);
    if (parameter >= points.back().position)
        return sample(points.size() - 1);
    for (std::size_t i = 1; i < points.size(); ++i)
        if (parameter <= points[i].position)
            return BlendPoses(rig, sample(i - 1), sample(i),
                              (parameter - points[i - 1].position) /
                                  (points[i].position - points[i - 1].position));
    throw std::logic_error("blend search");
}
Pose BlendSpace2D(const Rig &rig, const std::vector<Clip> &clips,
                  const std::vector<BlendPoint2D> &points,
                  const std::vector<BlendTriangle> &triangles, Vec2 parameter,
                  float normalizedTime) {
    Need(!triangles.empty() && std::isfinite(parameter.x) && std::isfinite(parameter.y) &&
             std::isfinite(normalizedTime),
         "invalid 2D blend space");
    for (auto p : points)
        Need(std::isfinite(p.position.x) && std::isfinite(p.position.y) && p.clip < clips.size(),
             "invalid blend point");
    float best = std::numeric_limits<float>::max();
    BlendTriangle selected{};
    std::array<float, 3> weights{};
    for (auto triangle : triangles) {
        for (auto i : triangle)
            Need(i < points.size(), "blend triangle index");
        const Vec2 a = points[triangle[0]].position, b = points[triangle[1]].position,
                   c = points[triangle[2]].position;
        const float denominator = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
        Need(std::abs(denominator) > 1e-8f, "degenerate blend triangle");
        const float u = ((b.y - c.y) * (parameter.x - c.x) + (c.x - b.x) * (parameter.y - c.y)) /
                        denominator,
                    v = ((c.y - a.y) * (parameter.x - c.x) + (a.x - c.x) * (parameter.y - c.y)) /
                        denominator;
        if (u >= 0 && v >= 0 && u + v <= 1) {
            selected = triangle;
            weights = {u, v, 1 - u - v};
            best = 0;
            break;
        }
        const std::array<Vec2, 3> positions{{a, b, c}};
        for (std::size_t i = 0; i < 3; ++i) {
            const std::size_t j = (i + 1) % 3;
            const auto d = positions[j] - positions[i], p = parameter - positions[i];
            const float length = d.x * d.x + d.y * d.y;
            Need(length > 1e-12f, "duplicate blend point");
            const float t = std::clamp((p.x * d.x + p.y * d.y) / length, 0.0f, 1.0f);
            const auto delta = positions[i] + d * t - parameter;
            const float distance = delta.x * delta.x + delta.y * delta.y;
            if (distance < best) {
                best = distance;
                selected = triangle;
                weights = {0, 0, 0};
                weights[i] = 1 - t;
                weights[j] = t;
            }
        }
    }
    std::array<Pose, 3> poses;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto &clip = clips[points[selected[i]].clip];
        poses[i] = SampleClip(rig, clip, normalizedTime * clip.duration);
    }
    return Weighted(rig, poses, weights);
}
Animator::Animator(const Rig &rig, const std::vector<Clip> &clips)
    : m_Rig(&rig), m_Clips(&clips), m_Pose(RestPose(rig)) {
    for (const auto &c : clips)
        ValidateClip(rig, c);
}
Vec3 Animator::RootPosition(std::size_t clip, float time, bool loop) const {
    const auto &c = m_Clips->at(clip);
    auto value = SampleClip(*m_Rig, c, time, loop).local[m_Root].translation;
    if (loop && c.duration > 0) {
        const float cycles = std::floor(time / c.duration);
        Need(std::isfinite(cycles) && cycles < 9e15f, "root-motion time capacity");
        const auto start = SampleClip(*m_Rig, c, 0, false).local[m_Root].translation,
                   end = SampleClip(*m_Rig, c, c.duration, false).local[m_Root].translation;
        value += (end - start) * cycles;
    }
    return value;
}
void Animator::Play(std::size_t clip, bool loop, float fade) {
    Need(clip < m_Clips->size() && std::isfinite(fade) && fade >= 0, "invalid clip/fade");
    m_SourceClip = m_Clip;
    m_SourceTime = m_Time;
    m_SourceLoop = m_Loop;
    m_Snapshot = m_Playing && m_Fade > 0 && m_Elapsed < m_Fade;
    m_SourceSnapshot = m_Pose;
    m_Fade = m_Playing ? fade : 0;
    m_Elapsed = 0;
    m_Clip = clip;
    m_Time = 0;
    m_Loop = loop;
    m_Playing = true;
    m_Pose = SampleClip(*m_Rig, (*m_Clips)[clip], 0, loop);
    if (m_Fade > 0)
        m_Pose = m_SourceSnapshot;
    m_RootDelta = {};
}
void Animator::SetRootMotion(std::size_t node, bool enabled) {
    Need(node < m_Rig->rest.size() && !m_Rig->rest[node].usesMatrix, "invalid root-motion node");
    m_Root = node;
    m_RootEnabled = enabled;
    m_RootDelta = {};
}
void Animator::Update(float delta) {
    Need(std::isfinite(delta) && delta >= 0 && delta <= 10, "invalid animation delta");
    m_RootDelta = {};
    if (!m_Playing)
        return;
    const float previous = m_Time;
    m_Time += delta;
    const auto &clip = (*m_Clips)[m_Clip];
    struct Occurrence {
        float time;
        std::string name;
    };
    std::vector<Occurrence> events;
    for (const auto &event : clip.events) {
        if (m_Loop && clip.duration > 0) {
            const double firstValue =
                             std::floor((double(previous) - event.time) / clip.duration) + 1,
                         lastValue = std::floor((double(m_Time) - event.time) / clip.duration);
            Need(std::isfinite(firstValue) && std::isfinite(lastValue) && firstValue >= 0 &&
                     lastValue < 9e15 && lastValue - firstValue < 4096,
                 "animation event capacity");
            const auto first = static_cast<long long>(firstValue),
                       last = static_cast<long long>(lastValue);
            for (auto cycle = first; cycle <= last; ++cycle)
                if (cycle >= 0)
                    events.push_back(
                        {static_cast<float>(cycle) * clip.duration + event.time, event.name});
        } else if (event.time > previous && event.time <= m_Time)
            events.push_back({event.time, event.name});
    }
    std::stable_sort(events.begin(), events.end(),
                     [](auto &a, auto &b) { return a.time < b.time; });
    Need(events.size() + m_Events.size() <= 4096, "animation event capacity");
    for (auto &event : events)
        m_Events.push_back(event.name);
    auto target = SampleClip(*m_Rig, clip, m_Time, m_Loop);
    Vec3 rootDelta;
    if (m_RootEnabled)
        rootDelta = RootPosition(m_Clip, m_Time, m_Loop) - RootPosition(m_Clip, previous, m_Loop);
    if (m_Fade > 0 && m_Elapsed < m_Fade) {
        m_Elapsed += delta;
        const auto sourcePrevious = m_SourceTime;
        m_SourceTime += delta;
        const auto source =
            m_Snapshot ? m_SourceSnapshot
                       : SampleClip(*m_Rig, (*m_Clips)[m_SourceClip], m_SourceTime, m_SourceLoop);
        const float weight = std::min(1.0f, m_Elapsed / m_Fade);
        target = BlendPoses(*m_Rig, source, target, weight);
        if (m_RootEnabled) {
            const auto from = m_Snapshot
                                  ? Vec3{}
                                  : RootPosition(m_SourceClip, m_SourceTime, m_SourceLoop) -
                                        RootPosition(m_SourceClip, sourcePrevious, m_SourceLoop);
            rootDelta = from * (1 - weight) + rootDelta * weight;
        }
    }
    if (m_RootEnabled) {
        m_RootDelta = rootDelta;
        target.local[m_Root].translation = m_Rig->rest[m_Root].translation;
        UpdateWorld(*m_Rig, target);
    }
    m_Pose = std::move(target);
}
std::vector<std::string> Animator::TakeEvents() {
    auto out = std::move(m_Events);
    m_Events.clear();
    return out;
}
std::size_t SkeletalStateMachine::Find(const std::string &name) const {
    for (std::size_t i = 0; i < m_States.size(); ++i)
        if (m_States[i].name == name)
            return i;
    throw std::invalid_argument("unknown animation state");
}
SkeletalStateMachine::SkeletalStateMachine(const Rig &rig, const std::vector<Clip> &clips,
                                           std::vector<AnimationState> states,
                                           std::vector<AnimationTransition> transitions,
                                           const std::string &initial)
    : m_Clips(&clips), m_Animator(rig, clips), m_States(std::move(states)),
      m_Transitions(std::move(transitions)) {
    std::set<std::string> names;
    for (const auto &s : m_States)
        Need(!s.name.empty() && names.insert(s.name).second && s.clip < clips.size() &&
                 std::isfinite(s.speed) && s.speed >= 0,
             "invalid animation state");
    m_Current = Find(initial);
    for (const auto &t : m_Transitions) {
        (void)Find(t.from);
        (void)Find(t.to);
        Need(static_cast<unsigned>(t.comparison) <= 2 && std::isfinite(t.threshold) &&
                 std::isfinite(t.crossFade) && t.crossFade >= 0 &&
                 std::isfinite(t.minNormalizedTime) && t.minNormalizedTime >= 0 &&
                 !t.parameter.empty(),
             "invalid animation transition");
    }
    m_Animator.Play(m_States[m_Current].clip, m_States[m_Current].loop);
}
void SkeletalStateMachine::SetParameter(std::string name, float value) {
    Need(!name.empty() && std::isfinite(value), "invalid animation parameter");
    m_Parameters[std::move(name)] = value;
}
void SkeletalStateMachine::Update(float delta) {
    Need(std::isfinite(delta) && delta >= 0, "invalid animation delta");
    for (const auto &t : m_Transitions) {
        if (t.from != m_States[m_Current].name)
            continue;
        const auto p = m_Parameters.find(t.parameter);
        const float value = p == m_Parameters.end() ? 0 : p->second;
        const float duration = (*m_Clips)[m_States[m_Current].clip].duration;
        const float normalized = duration > 0 ? m_Animator.GetTime() / duration : 1;
        const bool match =
            t.comparison == AnimationTransition::Comparison::Greater
                ? value > t.threshold
                : (t.comparison == AnimationTransition::Comparison::Less ? value < t.threshold
                                                                         : value == t.threshold);
        if (match && normalized >= t.minNormalizedTime) {
            m_Current = Find(t.to);
            m_Animator.Play(m_States[m_Current].clip, m_States[m_Current].loop, t.crossFade);
            break;
        }
    }
    m_Animator.Update(delta * m_States[m_Current].speed);
}
} // namespace Engine::Animation
