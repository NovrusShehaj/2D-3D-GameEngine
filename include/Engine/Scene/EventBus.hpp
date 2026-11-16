// EventBus.hpp
//
// P09: typed gameplay event bus. Publish copies matching handlers first, so a
// handler may subscribe/unsubscribe safely during dispatch.
#pragma once

#include "Engine/Core/Log.hpp"

#include <cstdint>
#include <functional>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

namespace Engine::Scene {

class EventBus {
  public:
    using Subscription = std::uint64_t;

    template <typename T> Subscription Subscribe(std::function<void(const T &)> handler) {
        const Subscription id = m_NextId++;
        if (m_NextId == 0) {
            m_NextId = 1;
        }
        Entry entry;
        entry.id = id;
        entry.type = std::type_index(typeid(T));
        entry.callback = [handler = std::move(handler)](const void *event) {
            handler(*static_cast<const T *>(event));
        };
        m_Entries.push_back(std::move(entry));
        return id;
    }

    template <typename T> bool Publish(const T &event) {
        std::vector<std::function<void(const void *)>> callbacks;
        for (const Entry &entry : m_Entries) {
            if (entry.active && entry.type == std::type_index(typeid(T))) {
                callbacks.push_back(entry.callback);
            }
        }
        for (const auto &callback : callbacks) {
            try {
                callback(&event);
            } catch (const std::exception &exception) {
                Log::Error("[events] handler threw: ", exception.what());
            } catch (...) {
                Log::Error("[events] handler threw a non-standard exception");
            }
        }
        return !callbacks.empty();
    }

    bool Unsubscribe(Subscription id) noexcept {
        for (auto iterator = m_Entries.begin(); iterator != m_Entries.end(); ++iterator) {
            if (iterator->id == id) {
                m_Entries.erase(iterator);
                return true;
            }
        }
        return false;
    }

    void Clear() noexcept { m_Entries.clear(); }

  private:
    struct Entry {
        Subscription id = 0;
        std::type_index type = std::type_index(typeid(void));
        std::function<void(const void *)> callback;
        bool active = true;
    };

    std::vector<Entry> m_Entries;
    Subscription m_NextId = 1;
};

} // namespace Engine::Scene
