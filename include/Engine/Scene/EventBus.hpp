// EventBus.hpp
//
// P09: typed gameplay event bus.
//
// ENG-P1-002 (F04) dispatch contract:
//  * Handler identity is retained: each subscription owns one callable, and
//    Publish invokes that same object every time, so a mutable lambda's state
//    persists between publishes (Publish never copies handlers).
//  * Publish snapshots the matching subscriptions first. A subscription added
//    during a publish is first called by the next publish. Unsubscribe and
//    Clear take effect immediately (a removed handler that has not run yet in
//    the current publish is skipped), but storage is only compacted when the
//    outermost publish returns, so a handler may remove itself or others.
//  * A handler may publish (nested publish) up to kMaxPublishDepth levels;
//    deeper publishes are refused with a logged error and return false.
//  * A throwing handler is logged and does not stop the remaining handlers.
//  * Main-thread only.
#pragma once

#include "Engine/Core/Log.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

namespace Engine::Scene {

class EventBus {
  public:
    using Subscription = std::uint64_t;
    static constexpr std::size_t kMaxPublishDepth = 32;

    // Throws std::invalid_argument for an empty handler.
    template <typename T> Subscription Subscribe(std::function<void(const T &)> handler) {
        if (!handler) {
            throw std::invalid_argument("event handler must be callable");
        }
        auto stored = std::make_shared<Handler>();
        stored->callback = [handler = std::move(handler)](const void *event) mutable {
            handler(*static_cast<const T *>(event));
        };
        Entry entry;
        entry.id = m_NextId;
        entry.type = std::type_index(typeid(T));
        entry.handler = std::move(stored);
        m_Entries.push_back(std::move(entry));
        const Subscription id = m_NextId++;
        if (m_NextId == 0) {
            m_NextId = 1;
        }
        return id;
    }

    // Returns true when at least one live handler was subscribed to T at the
    // start of this publish.
    template <typename T> bool Publish(const T &event) {
        if (m_Depth >= kMaxPublishDepth) {
            Log::Error("[events] nested publish deeper than ", kMaxPublishDepth, " refused");
            return false;
        }
        std::vector<std::shared_ptr<Handler>> snapshot;
        for (const Entry &entry : m_Entries) {
            if (entry.handler->active && entry.type == std::type_index(typeid(T))) {
                snapshot.push_back(entry.handler);
            }
        }
        DepthGuard guard(*this);
        for (const std::shared_ptr<Handler> &handler : snapshot) {
            if (!handler->active) {
                continue; // unsubscribed earlier in this publish
            }
            try {
                handler->callback(&event);
            } catch (const std::exception &exception) {
                Log::Error("[events] handler threw: ", exception.what());
            } catch (...) {
                Log::Error("[events] handler threw a non-standard exception");
            }
        }
        return !snapshot.empty();
    }

    bool Unsubscribe(Subscription id) noexcept {
        for (auto iterator = m_Entries.begin(); iterator != m_Entries.end(); ++iterator) {
            if (iterator->id == id && iterator->handler->active) {
                iterator->handler->active = false;
                if (m_Depth == 0) {
                    m_Entries.erase(iterator);
                } else {
                    m_Compact = true;
                }
                return true;
            }
        }
        return false;
    }

    void Clear() noexcept {
        for (Entry &entry : m_Entries) {
            entry.handler->active = false;
        }
        if (m_Depth == 0) {
            m_Entries.clear();
        } else {
            m_Compact = true;
        }
    }

    // Live subscriptions (removed ones awaiting compaction are not counted).
    std::size_t GetSubscriptionCount() const noexcept {
        std::size_t count = 0;
        for (const Entry &entry : m_Entries) {
            count += entry.handler->active ? 1u : 0u;
        }
        return count;
    }

  private:
    struct Handler {
        std::function<void(const void *)> callback;
        bool active = true;
    };
    struct Entry {
        Subscription id = 0;
        std::type_index type = std::type_index(typeid(void));
        std::shared_ptr<Handler> handler;
    };
    struct DepthGuard {
        explicit DepthGuard(EventBus &bus) noexcept : m_Bus(bus) { ++m_Bus.m_Depth; }
        ~DepthGuard() {
            if (--m_Bus.m_Depth == 0 && m_Bus.m_Compact) {
                m_Bus.Compact();
            }
        }
        DepthGuard(const DepthGuard &) = delete;
        DepthGuard &operator=(const DepthGuard &) = delete;
        EventBus &m_Bus;
    };

    void Compact() noexcept {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < m_Entries.size(); ++i) {
            if (m_Entries[i].handler->active) {
                if (kept != i) {
                    m_Entries[kept] = std::move(m_Entries[i]);
                }
                ++kept;
            }
        }
        while (m_Entries.size() > kept) {
            m_Entries.pop_back();
        }
        m_Compact = false;
    }

    std::vector<Entry> m_Entries;
    Subscription m_NextId = 1;
    std::size_t m_Depth = 0;
    bool m_Compact = false;
};

} // namespace Engine::Scene
