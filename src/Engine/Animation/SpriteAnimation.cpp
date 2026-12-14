// SpriteAnimation.cpp
// P12: clip playback and the animation state machine.
#include "Engine/Animation/SpriteAnimation.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

namespace Engine::Animation {

bool AnimationClip::IsValid() const noexcept {
    if (frames.empty()) {
        return false;
    }
    for (const AnimationFrame &frame : frames) {
        if (!std::isfinite(frame.duration) || frame.duration <= 0.0f) {
            return false;
        }
    }
    return true;
}

float AnimationClip::GetDuration() const noexcept {
    float total = 0.0f;
    for (const AnimationFrame &frame : frames) {
        total += frame.duration;
    }
    return total;
}

// ---------------------------------------------------------------------------
// SpriteAnimator
// ---------------------------------------------------------------------------

void SpriteAnimator::Play(const AnimationClip *clip, bool restart) noexcept {
    if (clip == nullptr || !clip->IsValid()) {
        Stop();
        return;
    }
    if (clip == m_Clip && !restart) {
        return;
    }
    m_Clip = clip;
    m_Frame = 0;
    m_FrameTime = 0.0f;
    m_Loops = 0;
    m_Finished = false;
}

void SpriteAnimator::Stop() noexcept {
    m_Clip = nullptr;
    m_Frame = 0;
    m_FrameTime = 0.0f;
    m_Loops = 0;
    m_Finished = false;
}

void SpriteAnimator::SetSpeed(float speed) noexcept {
    m_Speed = std::isfinite(speed) && speed > 0.0f ? speed : 0.0f;
}

void SpriteAnimator::AddLoops(double loops) noexcept {
    constexpr std::uint32_t kMax = std::numeric_limits<std::uint32_t>::max();
    if (!(loops > 0.0)) {
        return;
    }
    const double room = static_cast<double>(kMax - m_Loops);
    m_Loops = loops >= room ? kMax : m_Loops + static_cast<std::uint32_t>(loops);
}

void SpriteAnimator::Update(float deltaTime) noexcept {
    if (m_Clip == nullptr || m_Finished || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    const std::vector<AnimationFrame> &frames = m_Clip->frames;
    // Double precision: a finite float dt times a finite float speed is always
    // a finite double, so no step below can overflow or convert out of range.
    double time = static_cast<double>(m_FrameTime) +
                  static_cast<double>(deltaTime) * static_cast<double>(m_Speed);
    if (m_Clip->loop) {
        // ENG-P1-005: skip whole loops from the phase within the clip. The old
        // shortcut reset to frame 0 but kept the time relative to the current
        // frame, so a large step landed on the wrong frame.
        double duration = 0.0;
        double before = 0.0;
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (i < m_Frame) {
                before += static_cast<double>(frames[i].duration);
            }
            duration += static_cast<double>(frames[i].duration);
        }
        const double phase = before + time;
        if (phase >= duration) {
            double rest = std::fmod(phase, duration);
            if (!(rest >= 0.0 && rest < duration)) {
                rest = 0.0;
            }
            AddLoops(std::floor(phase / duration));
            m_Frame = 0;
            time = rest;
        }
    }
    // At most one pass over the clip remains: a looping clip's phase is now
    // inside the loop, and a one-shot clip finishes at its last frame.
    while (time >= static_cast<double>(frames[m_Frame].duration)) {
        time -= static_cast<double>(frames[m_Frame].duration);
        if (m_Frame + 1 < frames.size()) {
            ++m_Frame;
        } else if (m_Clip->loop) {
            m_Frame = 0;
            AddLoops(1.0);
        } else {
            time = 0.0;
            m_Finished = true;
            AddLoops(1.0);
            break;
        }
    }
    m_FrameTime = static_cast<float>(time);
}

const AnimationFrame *SpriteAnimator::GetFrame() const noexcept {
    if (m_Clip == nullptr || m_Frame >= m_Clip->frames.size()) {
        return nullptr;
    }
    return &m_Clip->frames[m_Frame];
}

// ---------------------------------------------------------------------------
// AnimationStateMachine
// ---------------------------------------------------------------------------

AnimationStateMachine::StateId AnimationStateMachine::AddState(std::string name,
                                                               AnimationClip clip) {
    if (name.empty() || Find(name) != kNoState) {
        throw std::invalid_argument("animation state names must be unique and non-empty");
    }
    if (!clip.IsValid()) {
        throw std::invalid_argument("animation state '" + name + "' has an invalid clip");
    }
    // std::deque keeps existing clips in place, so the animator's clip pointer
    // stays valid when states are added after Start().
    m_States.push_back({std::move(name), std::move(clip)});
    return static_cast<StateId>(m_States.size() - 1);
}

void AnimationStateMachine::AddTransition(StateId from, StateId to,
                                          std::vector<Condition> conditions, bool requireFinished) {
    if ((from != kAnyState && from >= m_States.size()) || to >= m_States.size()) {
        throw std::invalid_argument("animation transition names an unknown state");
    }
    m_Transitions.push_back({from, to, std::move(conditions), requireFinished});
}

AnimationStateMachine::StateId AnimationStateMachine::Find(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < m_States.size(); ++i) {
        if (m_States[i].name == name) {
            return static_cast<StateId>(i);
        }
    }
    return kNoState;
}

AnimationStateMachine::Parameter *
AnimationStateMachine::FindParameter(std::string_view name) noexcept {
    for (Parameter &parameter : m_Parameters) {
        if (parameter.name == name) {
            return &parameter;
        }
    }
    return nullptr;
}

const AnimationStateMachine::Parameter *
AnimationStateMachine::FindParameter(std::string_view name) const noexcept {
    for (const Parameter &parameter : m_Parameters) {
        if (parameter.name == name) {
            return &parameter;
        }
    }
    return nullptr;
}

void AnimationStateMachine::SetFloat(std::string_view name, float value) {
    if (Parameter *parameter = FindParameter(name)) {
        parameter->value = std::isfinite(value) ? value : 0.0f;
        return;
    }
    m_Parameters.push_back({std::string(name), std::isfinite(value) ? value : 0.0f, false});
}

void AnimationStateMachine::SetTrigger(std::string_view name) {
    if (Parameter *parameter = FindParameter(name)) {
        parameter->trigger = true;
        return;
    }
    m_Parameters.push_back({std::string(name), 0.0f, true});
}

float AnimationStateMachine::GetFloat(std::string_view name) const noexcept {
    const Parameter *parameter = FindParameter(name);
    return parameter != nullptr ? parameter->value : 0.0f;
}

const std::string &AnimationStateMachine::GetCurrentStateName() const noexcept {
    static const std::string none;
    return m_Current < m_States.size() ? m_States[m_Current].name : none;
}

AnimationStateMachine::AnimationStateMachine(const AnimationStateMachine &other)
    : m_States(other.m_States), m_Transitions(other.m_Transitions),
      m_Parameters(other.m_Parameters), m_Animator(other.m_Animator), m_Current(other.m_Current),
      m_TransitionCount(other.m_TransitionCount) {
    RebindAnimator();
}

AnimationStateMachine &AnimationStateMachine::operator=(const AnimationStateMachine &other) {
    if (this != &other) {
        AnimationStateMachine copy(other); // strong guarantee: build, then swap in
        *this = std::move(copy);
    }
    return *this;
}

AnimationStateMachine::AnimationStateMachine(AnimationStateMachine &&other)
    : m_States(std::move(other.m_States)), m_Transitions(std::move(other.m_Transitions)),
      m_Parameters(std::move(other.m_Parameters)), m_Animator(other.m_Animator),
      m_Current(other.m_Current), m_TransitionCount(other.m_TransitionCount) {
    RebindAnimator();
    other.ResetToEmpty();
}

AnimationStateMachine &AnimationStateMachine::operator=(AnimationStateMachine &&other) noexcept {
    if (this != &other) {
        m_States = std::move(other.m_States);
        m_Transitions = std::move(other.m_Transitions);
        m_Parameters = std::move(other.m_Parameters);
        m_Animator = other.m_Animator;
        m_Current = other.m_Current;
        m_TransitionCount = other.m_TransitionCount;
        RebindAnimator();
        other.ResetToEmpty();
    }
    return *this;
}

void AnimationStateMachine::RebindAnimator() noexcept {
    // The cursor (frame, time, loops, speed, finished) is kept; only the clip
    // pointer moves to the clip this machine owns.
    if (m_Animator.m_Clip == nullptr) {
        return;
    }
    if (m_Current < m_States.size()) {
        m_Animator.m_Clip = &m_States[m_Current].clip;
    } else {
        m_Animator.Stop();
    }
}

void AnimationStateMachine::ResetToEmpty() noexcept {
    m_States.clear();
    m_Transitions.clear();
    m_Parameters.clear();
    m_Animator.Stop();
    m_Current = kNoState;
    m_TransitionCount = 0;
}

void AnimationStateMachine::Enter(StateId state) {
    m_Current = state;
    m_Animator.Play(&m_States[state].clip, true);
}

void AnimationStateMachine::Start(StateId state) {
    if (state >= m_States.size()) {
        throw std::invalid_argument("animation start names an unknown state");
    }
    Enter(state);
}

bool AnimationStateMachine::Matches(const Transition &transition) const noexcept {
    if (transition.requireFinished) {
        const bool done = m_Animator.IsFinished() || m_Animator.GetLoopCount() > 0;
        if (!done) {
            return false;
        }
    }
    for (const Condition &condition : transition.conditions) {
        const Parameter *parameter = FindParameter(condition.parameter);
        const float value = parameter != nullptr ? parameter->value : 0.0f;
        bool ok = false;
        switch (condition.compare) {
        case Compare::Equal:
            ok = value == condition.value;
            break;
        case Compare::NotEqual:
            ok = value != condition.value;
            break;
        case Compare::Greater:
            ok = value > condition.value;
            break;
        case Compare::GreaterEqual:
            ok = value >= condition.value;
            break;
        case Compare::Less:
            ok = value < condition.value;
            break;
        case Compare::LessEqual:
            ok = value <= condition.value;
            break;
        case Compare::Triggered:
            ok = parameter != nullptr && parameter->trigger;
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return true;
}

void AnimationStateMachine::Update(float deltaTime) {
    if (m_Current >= m_States.size()) {
        if (m_States.empty()) {
            return;
        }
        Enter(0);
    }

    const Transition *fired = nullptr;
    for (int pass = 0; pass < 2 && fired == nullptr; ++pass) {
        for (const Transition &transition : m_Transitions) {
            const bool any = transition.from == kAnyState;
            if ((pass == 0) != any) {
                continue;
            }
            if (!any && transition.from != m_Current) {
                continue;
            }
            if (any && transition.to == m_Current) {
                continue;
            }
            if (Matches(transition)) {
                fired = &transition;
                break;
            }
        }
    }
    if (fired != nullptr) {
        for (const Condition &condition : fired->conditions) {
            if (condition.compare == Compare::Triggered) {
                if (Parameter *parameter = FindParameter(condition.parameter)) {
                    parameter->trigger = false;
                }
            }
        }
        Enter(fired->to);
        ++m_TransitionCount;
    }
    for (Parameter &parameter : m_Parameters) {
        parameter.trigger = false;
    }
    m_Animator.Update(deltaTime);
}

} // namespace Engine::Animation
