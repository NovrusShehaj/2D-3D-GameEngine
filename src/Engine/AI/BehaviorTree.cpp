#include "Engine/AI/BehaviorTree.hpp"
#include <cmath>
#include <stdexcept>
namespace Engine::AI {
void Blackboard::Set(const std::string &key, BlackboardValue value) {
    if (key.empty() || key.size() > 128)
        throw std::invalid_argument("invalid blackboard key");
    if (const float *f = std::get_if<float>(&value); f && !std::isfinite(*f))
        throw std::invalid_argument("nonfinite blackboard value");
    if (const Vec3 *v = std::get_if<Vec3>(&value); v && !IsFinite(*v))
        throw std::invalid_argument("nonfinite blackboard value");
    m_Values[key] = std::move(value);
}
bool Blackboard::Has(const std::string &key) const { return m_Values.count(key) != 0; }
void Blackboard::Erase(const std::string &key) { m_Values.erase(key); }
BehaviorTree::Node BehaviorTree::Make(Kind kind, std::string name, std::vector<NodeId> children) {
    Node n;
    n.kind = kind;
    n.name = std::move(name);
    n.children = std::move(children);
    return n;
}
NodeId BehaviorTree::Add(Node node) {
    if (m_Nodes.size() >= 65535)
        throw std::length_error("behaviour tree too large");
    for (auto child : node.children)
        if (child >= m_Nodes.size())
            throw std::invalid_argument("behaviour tree child must exist before its parent");
    if (!std::isfinite(node.seconds) || node.seconds < 0)
        throw std::invalid_argument("invalid behaviour tree duration");
    m_Validated = false;
    m_Nodes.push_back(std::move(node));
    return static_cast<NodeId>(m_Nodes.size() - 1);
}
namespace {
BehaviorTree::Kind Checked(std::vector<NodeId> &children, BehaviorTree::Kind kind) {
    if (children.empty() || children.size() > 256)
        throw std::invalid_argument("composite needs 1..256 children");
    return kind;
}
} // namespace
NodeId BehaviorTree::Sequence(std::vector<NodeId> c, std::string name) {
    const auto kind = Checked(c, Kind::Sequence);
    return Add(Make(kind, std::move(name), std::move(c)));
}
NodeId BehaviorTree::Selector(std::vector<NodeId> c, std::string name) {
    const auto kind = Checked(c, Kind::Selector);
    return Add(Make(kind, std::move(name), std::move(c)));
}
NodeId BehaviorTree::ReactiveSequence(std::vector<NodeId> c, std::string name) {
    const auto kind = Checked(c, Kind::ReactiveSequence);
    return Add(Make(kind, std::move(name), std::move(c)));
}
NodeId BehaviorTree::ReactiveSelector(std::vector<NodeId> c, std::string name) {
    const auto kind = Checked(c, Kind::ReactiveSelector);
    return Add(Make(kind, std::move(name), std::move(c)));
}
NodeId BehaviorTree::Parallel(std::vector<NodeId> c, std::size_t threshold, std::string name) {
    const auto kind = Checked(c, Kind::Parallel);
    if (threshold == 0 || threshold > c.size())
        throw std::invalid_argument("parallel threshold");
    auto n = Make(kind, std::move(name), std::move(c));
    n.threshold = threshold;
    return Add(std::move(n));
}
NodeId BehaviorTree::Inverter(NodeId child, std::string name) {
    return Add(Make(Kind::Inverter, std::move(name), {child}));
}
NodeId BehaviorTree::Succeeder(NodeId child, std::string name) {
    return Add(Make(Kind::Succeeder, std::move(name), {child}));
}
NodeId BehaviorTree::Repeat(NodeId child, std::uint32_t count, std::string name) {
    auto n = Make(Kind::Repeat, std::move(name), {child});
    n.count = count;
    return Add(std::move(n));
}
NodeId BehaviorTree::Retry(NodeId child, std::uint32_t count, std::string name) {
    if (count == 0)
        throw std::invalid_argument("retry count");
    auto n = Make(Kind::Retry, std::move(name), {child});
    n.count = count;
    return Add(std::move(n));
}
NodeId BehaviorTree::Cooldown(NodeId child, float seconds, std::string name) {
    auto n = Make(Kind::Cooldown, std::move(name), {child});
    n.seconds = seconds;
    return Add(std::move(n));
}
NodeId BehaviorTree::Timeout(NodeId child, float seconds, std::string name) {
    auto n = Make(Kind::Timeout, std::move(name), {child});
    n.seconds = seconds;
    return Add(std::move(n));
}
NodeId BehaviorTree::Condition(ConditionFn condition, std::string name) {
    if (!condition)
        throw std::invalid_argument("empty condition");
    auto n = Make(Kind::Condition, std::move(name), {});
    n.condition = std::move(condition);
    return Add(std::move(n));
}
NodeId BehaviorTree::Action(ActionFn action, HaltFn halt, std::string name) {
    if (!action)
        throw std::invalid_argument("empty action");
    auto n = Make(Kind::Action, std::move(name), {});
    n.action = std::move(action);
    n.halt = std::move(halt);
    return Add(std::move(n));
}
NodeId BehaviorTree::Wait(float seconds, std::string key, std::string name) {
    auto n = Make(Kind::Wait, std::move(name), {});
    n.seconds = seconds;
    n.key = std::move(key);
    return Add(std::move(n));
}
void BehaviorTree::SetRoot(NodeId root) {
    if (root >= m_Nodes.size())
        throw std::invalid_argument("invalid behaviour tree root");
    m_Root = root;
    m_Validated = false;
}
NodeId BehaviorTree::GetRoot() const { return m_Root; }
const std::string &BehaviorTree::GetName(NodeId node) const { return m_Nodes.at(node).name; }
BehaviorTree::Kind BehaviorTree::GetKind(NodeId node) const { return m_Nodes.at(node).kind; }
void BehaviorTree::Validate() const {
    if (m_Validated)
        return;
    if (m_Root >= m_Nodes.size())
        throw std::logic_error("behaviour tree has no root");
    std::vector<int> visits(m_Nodes.size(), 0);
    std::vector<NodeId> stack{m_Root};
    while (!stack.empty()) {
        const auto n = stack.back();
        stack.pop_back();
        if (++visits[n] > 1)
            throw std::logic_error("behaviour tree node shared by two parents");
        for (auto c : m_Nodes[n].children)
            stack.push_back(c);
    }
    for (std::size_t i = 0; i < visits.size(); ++i)
        if (visits[i] == 0)
            throw std::logic_error("unreachable behaviour tree node: " + m_Nodes[i].name);
    m_Validated = true;
}
BehaviorInstance::BehaviorInstance(const BehaviorTree &tree) : m_Tree(&tree) {
    tree.Validate();
    m_States.resize(tree.m_Nodes.size());
}
Status BehaviorInstance::Tick(Blackboard &bb, float delta, void *user) {
    if (!std::isfinite(delta) || delta < 0 || delta > 10)
        throw std::invalid_argument("invalid behaviour delta");
    if (m_States.size() != m_Tree->m_Nodes.size())
        throw std::logic_error("behaviour tree changed after instance creation");
    ++m_Ticks;
    m_Clock += delta;
    return Run(m_Tree->m_Root, bb, delta, user);
}
void BehaviorInstance::Reset(Blackboard &bb, void *user) {
    Halt(m_Tree->m_Root, bb, user);
    for (auto &s : m_States)
        s = State{};
}
Status BehaviorInstance::GetLastStatus(NodeId node) const { return m_States.at(node).last; }
bool BehaviorInstance::WasTicked(NodeId node) const {
    return m_States.at(node).tickedAt == m_Ticks && m_Ticks != 0;
}
std::vector<std::string> BehaviorInstance::RunningPath() const {
    std::vector<std::string> out;
    auto n = m_Tree->m_Root;
    while (m_States[n].running) {
        out.push_back(m_Tree->m_Nodes[n].name);
        NodeId next = n;
        for (auto c : m_Tree->m_Nodes[n].children)
            if (m_States[c].running) {
                next = c;
                break;
            }
        if (next == n)
            break;
        n = next;
    }
    return out;
}
void BehaviorInstance::Halt(NodeId node, Blackboard &bb, void *user) {
    auto &s = m_States[node];
    if (!s.running)
        return;
    const auto &n = m_Tree->m_Nodes[node];
    for (auto c : n.children)
        Halt(c, bb, user);
    if (n.kind == BehaviorTree::Kind::Action && n.halt) {
        ActionContext ctx{bb, 0, user, false, s.elapsed};
        n.halt(ctx);
    }
    s.running = false;
    s.index = 0;
    s.counter = 0;
    s.elapsed = 0;
    s.results.clear();
}
Status BehaviorInstance::Run(NodeId node, Blackboard &bb, float delta, void *user) {
    using K = BehaviorTree::Kind;
    const auto &n = m_Tree->m_Nodes[node];
    auto &s = m_States[node];
    s.tickedAt = m_Ticks;
    const bool entering = !s.running;
    Status r = Status::Failure;
    const auto haltAfter = [&](std::size_t i) {
        for (std::size_t j = i + 1; j < n.children.size(); ++j)
            Halt(n.children[j], bb, user);
    };
    switch (n.kind) {
    case K::Sequence:
    case K::Selector: {
        const Status stop = n.kind == K::Sequence ? Status::Failure : Status::Success;
        r = n.kind == K::Sequence ? Status::Success : Status::Failure;
        for (std::size_t i = entering ? 0 : s.index; i < n.children.size(); ++i) {
            const auto c = Run(n.children[i], bb, delta, user);
            if (c == Status::Running) {
                s.index = i;
                r = Status::Running;
                break;
            }
            if (c == stop) {
                r = stop;
                break;
            }
        }
        if (r != Status::Running)
            s.index = 0;
        break;
    }
    case K::ReactiveSequence:
    case K::ReactiveSelector: {
        const Status stop = n.kind == K::ReactiveSequence ? Status::Failure : Status::Success;
        r = n.kind == K::ReactiveSequence ? Status::Success : Status::Failure;
        for (std::size_t i = 0; i < n.children.size(); ++i) {
            const auto c = Run(n.children[i], bb, delta, user);
            if (c == Status::Running || c == stop) {
                haltAfter(i);
                r = c;
                break;
            }
        }
        break;
    }
    case K::Parallel: {
        if (entering)
            s.results.assign(n.children.size(), -1);
        std::size_t success = 0, failure = 0;
        for (std::size_t i = 0; i < n.children.size(); ++i) {
            if (s.results[i] < 0) {
                const auto c = Run(n.children[i], bb, delta, user);
                if (c != Status::Running)
                    s.results[i] = static_cast<std::int8_t>(c);
            }
            success += s.results[i] == static_cast<std::int8_t>(Status::Success) ? 1u : 0u;
            failure += s.results[i] == static_cast<std::int8_t>(Status::Failure) ? 1u : 0u;
        }
        if (success >= n.threshold || failure > n.children.size() - n.threshold) {
            for (auto child : n.children)
                Halt(child, bb, user);
            r = success >= n.threshold ? Status::Success : Status::Failure;
            s.results.clear();
        } else
            r = Status::Running;
        break;
    }
    case K::Inverter: {
        const auto c = Run(n.children[0], bb, delta, user);
        r = c == Status::Running ? c : (c == Status::Success ? Status::Failure : Status::Success);
        break;
    }
    case K::Succeeder: {
        const auto c = Run(n.children[0], bb, delta, user);
        r = c == Status::Running ? c : Status::Success;
        break;
    }
    case K::Repeat: {
        const auto c = Run(n.children[0], bb, delta, user);
        if (c == Status::Running)
            r = c;
        else if (c == Status::Failure) {
            s.counter = 0;
            r = Status::Failure;
        } else if (n.count != 0 && ++s.counter >= n.count) {
            s.counter = 0;
            r = Status::Success;
        } else
            r = Status::Running;
        break;
    }
    case K::Retry: {
        const auto c = Run(n.children[0], bb, delta, user);
        if (c == Status::Running)
            r = c;
        else if (c == Status::Success) {
            s.counter = 0;
            r = Status::Success;
        } else if (++s.counter >= n.count) {
            s.counter = 0;
            r = Status::Failure;
        } else
            r = Status::Running;
        break;
    }
    case K::Cooldown: {
        if (entering && m_Clock < s.cooldownUntil) {
            r = Status::Failure;
            break;
        }
        r = Run(n.children[0], bb, delta, user);
        if (r != Status::Running)
            s.cooldownUntil = m_Clock + n.seconds;
        break;
    }
    case K::Timeout: {
        s.elapsed = entering ? 0 : s.elapsed + delta;
        if (s.elapsed > n.seconds) {
            Halt(n.children[0], bb, user);
            r = Status::Failure;
        } else
            r = Run(n.children[0], bb, delta, user);
        break;
    }
    case K::Condition:
        r = n.condition(bb, user) ? Status::Success : Status::Failure;
        break;
    case K::Action: {
        s.elapsed = entering ? 0 : s.elapsed + delta;
        ActionContext ctx{bb, delta, user, entering, s.elapsed};
        r = n.action(ctx);
        break;
    }
    case K::Wait: {
        const float seconds = n.key.empty() ? n.seconds : bb.Get<float>(n.key, n.seconds);
        s.elapsed = entering ? 0 : s.elapsed + delta;
        r = s.elapsed + 1e-6f >= seconds ? Status::Success : Status::Running;
        break;
    }
    }
    s.running = r == Status::Running;
    if (!s.running && n.kind != K::Cooldown) {
        s.index = 0;
        s.elapsed = 0;
    }
    s.last = r;
    return r;
}
} // namespace Engine::AI
