// GameStateStack.cpp
// P12: deferred game-state stack operations and layered dispatch.
#include "Engine/Gameplay/GameStateStack.hpp"

#include "Engine/Core/Log.hpp"

#include <stdexcept>
#include <utility>

namespace Engine::Gameplay {
namespace {

struct DispatchGuard {
    explicit DispatchGuard(bool &flag) : m_Flag(flag) {
        if (m_Flag) {
            throw std::logic_error("GameStateStack dispatch is not reentrant");
        }
        m_Flag = true;
    }
    ~DispatchGuard() { m_Flag = false; }
    DispatchGuard(const DispatchGuard &) = delete;
    DispatchGuard &operator=(const DispatchGuard &) = delete;

  private:
    bool &m_Flag;
};

} // namespace

GameStateStack::~GameStateStack() {
    // Destruction does not run hooks: the owner should Clear() and
    // ApplyPending() while its resources are alive if OnExit matters.
    m_Pending.clear();
    m_States.clear();
}

void GameStateStack::Push(std::unique_ptr<GameState> state) {
    if (state) {
        m_Pending.push_back({Operation::Push, std::move(state)});
    }
}

void GameStateStack::Pop() { m_Pending.push_back({Operation::Pop, nullptr}); }

void GameStateStack::Replace(std::unique_ptr<GameState> state) {
    if (state) {
        m_Pending.push_back({Operation::Replace, std::move(state)});
    }
}

void GameStateStack::Clear() { m_Pending.push_back({Operation::Clear, nullptr}); }

void GameStateStack::PopTop(bool resumeBelow) {
    if (m_States.empty()) {
        return;
    }
    std::unique_ptr<GameState> top = std::move(m_States.back());
    m_States.pop_back();
    top->OnExit(*this);
    top.reset();
    if (resumeBelow && !m_States.empty()) {
        m_States.back()->OnResume(*this);
    }
}

void GameStateStack::ApplyPending() {
    // Operations queued by hooks run in the same pass, after earlier ones.
    std::size_t applied = 0;
    while (!m_Pending.empty()) {
        if (++applied > 1024) {
            m_Pending.clear();
            throw std::logic_error("GameStateStack: state hooks keep queueing operations");
        }
        PendingOperation pending = std::move(m_Pending.front());
        m_Pending.erase(m_Pending.begin());
        switch (pending.operation) {
        case Operation::Push: {
            if (!m_States.empty()) {
                m_States.back()->OnPause(*this);
            }
            m_States.push_back(std::move(pending.state));
            Log::Debug("[states] enter ", m_States.back()->GetName());
            m_States.back()->OnEnter(*this);
            break;
        }
        case Operation::Pop:
            PopTop(true);
            break;
        case Operation::Replace:
            PopTop(false);
            m_States.push_back(std::move(pending.state));
            Log::Debug("[states] enter ", m_States.back()->GetName());
            m_States.back()->OnEnter(*this);
            break;
        case Operation::Clear:
            while (!m_States.empty()) {
                PopTop(false);
            }
            break;
        }
    }
}

void GameStateStack::FixedUpdate(float deltaTime) {
    DispatchGuard guard(m_Dispatching);
    ApplyPending();
    for (std::size_t i = m_States.size(); i > 0; --i) {
        GameState &state = *m_States[i - 1];
        state.FixedUpdate(*this, deltaTime);
        if (state.BlocksUpdate()) {
            break;
        }
    }
    ApplyPending();
}

void GameStateStack::Update(float deltaTime) {
    DispatchGuard guard(m_Dispatching);
    ApplyPending();
    for (std::size_t i = m_States.size(); i > 0; --i) {
        GameState &state = *m_States[i - 1];
        state.Update(*this, deltaTime);
        if (state.BlocksUpdate()) {
            break;
        }
    }
    ApplyPending();
}

void GameStateStack::Render() {
    DispatchGuard guard(m_Dispatching);
    if (m_States.empty()) {
        return;
    }
    std::size_t first = m_States.size() - 1;
    while (first > 0 && m_States[first]->IsOverlay()) {
        --first;
    }
    for (std::size_t i = first; i < m_States.size(); ++i) {
        m_States[i]->Render(*this);
    }
}

} // namespace Engine::Gameplay
