// SpriteAnimation.hpp
//
// P12: frame-based sprite animation clips, a playback cursor, and a small
// parameter-driven state machine for 2D characters.
//
// Contract:
//  * A clip is a list of source rectangles with per-frame durations (> 0,
//    finite). Looping clips wrap; non-looping clips hold the last frame and
//    report IsFinished().
//  * SpriteAnimator::Update(dt) may cross several frame boundaries in one call,
//    so playback is frame-rate independent. dt must be finite and >= 0.
//    ENG-P1-005 (F06): whole loops of a looping clip are skipped from the
//    playback phase (time since the start of the current loop), so one large
//    update lands on the same frame as many small ones; the loop counter
//    saturates at 0xFFFFFFFF instead of wrapping, and any finite dt (even with
//    a large speed) is bounded work.
//  * A SpriteAnimator does not own its clip: the clip must outlive it, and a
//    copied animator refers to the same clip.
//  * The state machine owns its clips. Copying or moving a state machine
//    (ENG-P1-005) gives the destination its own clips and rebinds its animator
//    to them with the playback cursor (frame, time, loops, speed) preserved;
//    a moved-from machine is left empty with no current state.
//  * Update(dt) first evaluates transitions
//    (at most one per call): "any state" transitions are checked before those
//    of the current state, each list in insertion order, and the first
//    transition whose conditions all hold fires. A transition with
//    requireFinished waits for a non-looping clip to finish (or for one full
//    loop of a looping clip). Triggers are consumed by the transition that
//    reads them and cleared at the end of Update(). Then the animator advances.
//  * Unknown parameters read as 0. Everything is deterministic and main-thread.
#pragma once

#include "Engine/Math/Rect.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Animation {

struct AnimationFrame {
    Rect source;
    float duration = 0.1f;
};

struct AnimationClip {
    std::string name;
    std::vector<AnimationFrame> frames;
    bool loop = true;

    bool IsValid() const noexcept;
    float GetDuration() const noexcept;
};

class SpriteAnimator {
  public:
    // Null or invalid clips stop playback. Playing the clip that is already
    // active continues it unless restart is true.
    void Play(const AnimationClip *clip, bool restart = false) noexcept;
    void Stop() noexcept;
    void Update(float deltaTime) noexcept;

    // Rate multiplier >= 0 (0 pauses).
    void SetSpeed(float speed) noexcept;
    float GetSpeed() const noexcept { return m_Speed; }

    const AnimationClip *GetClip() const noexcept { return m_Clip; }
    const AnimationFrame *GetFrame() const noexcept;
    std::size_t GetFrameIndex() const noexcept { return m_Frame; }
    float GetFrameTime() const noexcept { return m_FrameTime; }
    bool IsFinished() const noexcept { return m_Finished; }
    std::uint32_t GetLoopCount() const noexcept { return m_Loops; }

  private:
    friend class AnimationStateMachine;
    void AddLoops(double loops) noexcept;

    const AnimationClip *m_Clip = nullptr;
    std::size_t m_Frame = 0;
    float m_FrameTime = 0.0f;
    float m_Speed = 1.0f;
    std::uint32_t m_Loops = 0;
    bool m_Finished = false;
};

class AnimationStateMachine {
  public:
    using StateId = std::uint32_t;
    static constexpr StateId kAnyState = 0xFFFFFFFFu;
    static constexpr StateId kNoState = 0xFFFFFFFEu;

    enum class Compare { Equal, NotEqual, Greater, GreaterEqual, Less, LessEqual, Triggered };

    AnimationStateMachine() = default;
    ~AnimationStateMachine() = default;
    AnimationStateMachine(const AnimationStateMachine &other);
    AnimationStateMachine &operator=(const AnimationStateMachine &other);
    AnimationStateMachine(AnimationStateMachine &&other);
    AnimationStateMachine &operator=(AnimationStateMachine &&other) noexcept;

    struct Condition {
        std::string parameter;
        Compare compare = Compare::Equal;
        float value = 0.0f;
    };

    // Throws std::invalid_argument for an invalid clip or duplicate name.
    StateId AddState(std::string name, AnimationClip clip);
    // Throws std::invalid_argument for unknown states.
    void AddTransition(StateId from, StateId to, std::vector<Condition> conditions,
                       bool requireFinished = false);

    StateId Find(std::string_view name) const noexcept;
    std::size_t GetStateCount() const noexcept { return m_States.size(); }

    void SetFloat(std::string_view name, float value);
    void SetBool(std::string_view name, bool value) { SetFloat(name, value ? 1.0f : 0.0f); }
    void SetTrigger(std::string_view name);
    float GetFloat(std::string_view name) const noexcept;

    // Enters a state immediately and restarts its clip.
    void Start(StateId state);
    void Update(float deltaTime);

    StateId GetCurrentState() const noexcept { return m_Current; }
    const std::string &GetCurrentStateName() const noexcept;
    const AnimationFrame *GetFrame() const noexcept { return m_Animator.GetFrame(); }
    const SpriteAnimator &GetAnimator() const noexcept { return m_Animator; }
    std::uint64_t GetTransitionCount() const noexcept { return m_TransitionCount; }

  private:
    struct State {
        std::string name;
        AnimationClip clip;
    };
    struct Transition {
        StateId from;
        StateId to;
        std::vector<Condition> conditions;
        bool requireFinished;
    };
    struct Parameter {
        std::string name;
        float value = 0.0f;
        bool trigger = false;
    };

    bool Matches(const Transition &transition) const noexcept;
    // Points the animator at this machine's own clip for m_Current.
    void RebindAnimator() noexcept;
    void ResetToEmpty() noexcept;
    Parameter *FindParameter(std::string_view name) noexcept;
    const Parameter *FindParameter(std::string_view name) const noexcept;
    void Enter(StateId state);

    std::deque<State> m_States;
    std::vector<Transition> m_Transitions;
    std::vector<Parameter> m_Parameters;
    SpriteAnimator m_Animator;
    StateId m_Current = kNoState;
    std::uint64_t m_TransitionCount = 0;
};

} // namespace Engine::Animation
