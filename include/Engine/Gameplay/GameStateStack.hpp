// GameStateStack.hpp
//
// P12: stack of game states (title menu, play, pause overlay, ...).
//
// Contract:
//  * Push/Pop/Replace/Clear are deferred: they are queued and applied, in call
//    order, by ApplyPending(), which FixedUpdate() and Update() call before and
//    after dispatching. A state may therefore pop or replace itself from inside
//    its own update; it is destroyed only after its hook returns.
//  * Hook order: Push -> top.OnPause, new.OnEnter. Pop -> top.OnExit (then
//    destroyed), new top.OnResume. Replace -> top.OnExit, new.OnEnter (the state
//    below is neither paused nor resumed). Clear -> OnExit for every state, top
//    to bottom.
//  * Update dispatch starts at the top and continues downward while the state
//    just updated returns BlocksUpdate() == false.
//  * Render draws from the lowest visible state upward: states below the top
//    are drawn while each state above them reports IsOverlay() == true.
//  * Hook exceptions propagate to the caller after the stack is left
//    consistent: a throwing OnEnter still leaves the state on the stack.
//  * Main-thread only. Not reentrant: hooks must not call FixedUpdate(),
//    Update(), Render(), or ApplyPending() on the same stack.
#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace Engine::Gameplay {

class GameStateStack;

class GameState {
  public:
    virtual ~GameState() = default;

    virtual const char *GetName() const noexcept = 0;

    virtual void OnEnter(GameStateStack &) {}
    virtual void OnExit(GameStateStack &) {}
    virtual void OnPause(GameStateStack &) {}
    virtual void OnResume(GameStateStack &) {}

    virtual void FixedUpdate(GameStateStack &, float) {}
    virtual void Update(GameStateStack &, float) {}
    virtual void Render(GameStateStack &) {}

    // True: states below are drawn first (e.g. a pause menu over gameplay).
    virtual bool IsOverlay() const noexcept { return false; }
    // False: the state below is also updated (e.g. a non-modal HUD message).
    virtual bool BlocksUpdate() const noexcept { return true; }
};

class GameStateStack {
  public:
    GameStateStack() = default;
    ~GameStateStack();

    GameStateStack(const GameStateStack &) = delete;
    GameStateStack &operator=(const GameStateStack &) = delete;

    // Null states are ignored.
    void Push(std::unique_ptr<GameState> state);
    void Pop();
    void Replace(std::unique_ptr<GameState> state);
    void Clear();

    void ApplyPending();
    bool HasPending() const noexcept { return !m_Pending.empty(); }

    void FixedUpdate(float deltaTime);
    void Update(float deltaTime);
    void Render();

    bool IsEmpty() const noexcept { return m_States.empty(); }
    std::size_t GetSize() const noexcept { return m_States.size(); }
    GameState *GetTop() noexcept { return m_States.empty() ? nullptr : m_States.back().get(); }
    const GameState *GetTop() const noexcept {
        return m_States.empty() ? nullptr : m_States.back().get();
    }
    // 0 is the bottom of the stack. Null when out of range.
    GameState *Get(std::size_t index) noexcept {
        return index < m_States.size() ? m_States[index].get() : nullptr;
    }

  private:
    enum class Operation { Push, Pop, Replace, Clear };
    struct PendingOperation {
        Operation operation;
        std::unique_ptr<GameState> state;
    };

    void PopTop(bool resumeBelow);

    std::vector<std::unique_ptr<GameState>> m_States;
    std::vector<PendingOperation> m_Pending;
    bool m_Dispatching = false;
};

} // namespace Engine::Gameplay
