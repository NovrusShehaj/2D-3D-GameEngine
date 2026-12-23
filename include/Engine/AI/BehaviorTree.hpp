#pragma once
#include "Engine/Math/Vec3.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <variant>
#include <vector>
// P23 behaviour framework (ADR 0010): an immutable behaviour-tree definition
// shared by many agents, plus small per-agent BehaviorInstance state. Ticks are
// deterministic for identical blackboards/deltas. Owner-thread objects; leaf
// callbacks must not mutate the tree they are ticked from.
namespace Engine::AI {
enum class Status { Success, Failure, Running };
using BlackboardValue = std::variant<bool, std::int64_t, float, Vec3, std::uint64_t, std::string>;
class Blackboard {
  public:
    void Set(const std::string &key, BlackboardValue value);
    bool Has(const std::string &key) const;
    void Erase(const std::string &key);
    template <class T> T Get(const std::string &key, T fallback = {}) const {
        auto it = m_Values.find(key);
        if (it == m_Values.end())
            return fallback;
        if (const T *v = std::get_if<T>(&it->second))
            return *v;
        return fallback;
    }
    std::size_t Size() const noexcept { return m_Values.size(); }

  private:
    std::map<std::string, BlackboardValue> m_Values;
};
struct ActionContext {
    Blackboard &blackboard;
    float delta = 0;
    void *user = nullptr;
    bool entering = false; // first tick since start/halt
    float elapsed = 0;     // seconds since entering
};
using NodeId = std::uint32_t;
using ActionFn = std::function<Status(ActionContext &)>;
using HaltFn = std::function<void(ActionContext &)>;
using ConditionFn = std::function<bool(const Blackboard &, void *user)>;
class BehaviorTree {
  public:
    enum class Kind {
        Sequence,         // runs children in order, resumes at the running child
        Selector,         // first success wins, resumes at the running child
        ReactiveSequence, // re-checks earlier children every tick
        ReactiveSelector, // higher-priority children pre-empt (halt) lower ones
        Parallel,         // ticks all; succeeds at threshold successes
        Inverter,
        Succeeder,
        Repeat,   // child repeated `count` times (0 = forever) while it succeeds
        Retry,    // child retried up to `count` times while it fails
        Cooldown, // after completion the child is blocked for `seconds` (Failure)
        Timeout,  // child fails if it runs longer than `seconds`
        Condition,
        Action,
        Wait
    };
    NodeId Sequence(std::vector<NodeId> children, std::string name = "sequence");
    NodeId Selector(std::vector<NodeId> children, std::string name = "selector");
    NodeId ReactiveSequence(std::vector<NodeId> children, std::string name = "reactive-sequence");
    NodeId ReactiveSelector(std::vector<NodeId> children, std::string name = "reactive-selector");
    NodeId Parallel(std::vector<NodeId> children, std::size_t successThreshold,
                    std::string name = "parallel");
    NodeId Inverter(NodeId child, std::string name = "inverter");
    NodeId Succeeder(NodeId child, std::string name = "succeeder");
    NodeId Repeat(NodeId child, std::uint32_t count, std::string name = "repeat");
    NodeId Retry(NodeId child, std::uint32_t count, std::string name = "retry");
    NodeId Cooldown(NodeId child, float seconds, std::string name = "cooldown");
    NodeId Timeout(NodeId child, float seconds, std::string name = "timeout");
    NodeId Condition(ConditionFn condition, std::string name = "condition");
    NodeId Action(ActionFn action, HaltFn halt = {}, std::string name = "action");
    // Waits a fixed time, or a per-agent time read from a float blackboard key.
    NodeId Wait(float seconds, std::string blackboardKey = {}, std::string name = "wait");
    void SetRoot(NodeId root);
    NodeId GetRoot() const;
    std::size_t GetNodeCount() const noexcept { return m_Nodes.size(); }
    const std::string &GetName(NodeId node) const;
    Kind GetKind(NodeId node) const;
    // Validates structure: root set, every node reachable once (a tree, no cycles).
    void Validate() const;

  private:
    friend class BehaviorInstance;
    struct Node {
        Kind kind;
        std::string name;
        std::vector<NodeId> children;
        std::size_t threshold = 0;
        std::uint32_t count = 0;
        float seconds = 0;
        std::string key;
        ActionFn action;
        HaltFn halt;
        ConditionFn condition;
    };
    static Node Make(Kind kind, std::string name, std::vector<NodeId> children = {});
    NodeId Add(Node node);
    std::vector<Node> m_Nodes;
    NodeId m_Root = ~0u;
    mutable bool m_Validated = false;
};
class BehaviorInstance {
  public:
    explicit BehaviorInstance(const BehaviorTree &tree);
    Status Tick(Blackboard &blackboard, float delta, void *user = nullptr);
    // Halts running nodes (calling action halt hooks) and clears all memory.
    void Reset(Blackboard &blackboard, void *user = nullptr);
    // Last status of each node this tick; nodes not ticked keep older values.
    Status GetLastStatus(NodeId node) const;
    bool WasTicked(NodeId node) const;
    std::uint64_t GetTickCount() const noexcept { return m_Ticks; }
    // Names of the running path from the root (for debugging overlays).
    std::vector<std::string> RunningPath() const;

  private:
    struct State {
        Status last = Status::Failure;
        std::uint64_t tickedAt = 0;
        bool running = false;
        std::size_t index = 0; // current child for composites
        std::uint32_t counter = 0;
        float elapsed = 0, cooldownUntil = -1;
        std::vector<std::int8_t> results; // parallel: -1 pending, else Status
    };
    Status Run(NodeId node, Blackboard &blackboard, float delta, void *user);
    void Halt(NodeId node, Blackboard &blackboard, void *user);
    const BehaviorTree *m_Tree;
    std::vector<State> m_States;
    std::uint64_t m_Ticks = 0;
    float m_Clock = 0;
};
} // namespace Engine::AI
