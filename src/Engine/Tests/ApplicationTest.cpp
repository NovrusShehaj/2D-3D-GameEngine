#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Testing/TestSeams.hpp"
#include "FakePlatform.hpp"
#include "TestFramework.hpp"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>
namespace {
struct App : Engine::Application {
    explicit App(const Engine::Config &c = {}) : Application(c) {}
    int stage = 0, initialized = 0, updates = 0, renders = 0, shutdowns = 0;
    int focusEvents = 0, resizeEvents = 0;
    float delta = -1;
    void Initialize() override {
        ++initialized;
        if (stage == 1)
            throw std::runtime_error("init");
    }
    void Update(float d) override {
        delta = d;
        ++updates;
        if (stage == 2)
            throw std::runtime_error("update");
        Close();
    }
    void Render() override {
        ++renders;
        if (stage == 3)
            throw std::runtime_error("render");
    }
    void Shutdown() override {
        ++shutdowns;
        if (stage == 4)
            throw std::runtime_error("shutdown");
    }
    void OnWindowEvent(const Engine::WindowEvent &event) override {
        if (event.type == Engine::WindowEventType::FocusGained ||
            event.type == Engine::WindowEventType::FocusLost) {
            ++focusEvents;
        }
        if (event.type == Engine::WindowEventType::Resize ||
            event.type == Engine::WindowEventType::FramebufferResize) {
            ++resizeEvents;
        }
    }
};
} // namespace
ENGINE_TEST(application, destruction_and_100_cycles) {
    Fake::Reset();
    for (int i = 0; i < 100; ++i) {
        {
            App app;
            CHECK(Fake::liveWindows == 1);
        }
        CHECK(Fake::liveWindows == 0);
        CHECK(!Engine::Memory::IsInitialized());
    }
    CHECK(Fake::destroyCount == 100);
    CHECK(Fake::terminateCount == 100);
    CHECK(Fake::attachedAtDestroy == 0);
}
ENGINE_TEST(application, frame_arena_resets_each_frame) {
    Fake::Reset();
    struct ArenaApp final : Engine::Application {
        explicit ArenaApp(const Engine::Config &config = {}) : Application(config) {}
        std::vector<std::size_t> usedAtEntry;
        void Update(float) override {
            auto *arena = Engine::Memory::GetLinearAllocator();
            REQUIRE(arena != nullptr);
            usedAtEntry.push_back(arena->GetUsed());
            CHECK(arena->Allocate(64) != nullptr);
            if (usedAtEntry.size() == 3) {
                Close();
            }
        }
    };

    ArenaApp app;
    app.Run();
    REQUIRE(app.usedAtEntry.size() == 3);
    for (std::size_t used : app.usedAtEntry) {
        CHECK(used == 0);
    }
}

ENGINE_TEST(application, fixed_update_accumulator_and_alpha) {
    Fake::Reset();
    Engine::Config config;
    config.fixedUpdateRate = 50.0; // fixed step 0.02 s
    config.maxCatchUpSteps = 8;
    Fake::step = 0.01;

    struct FixedApp final : Engine::Application {
        explicit FixedApp(const Engine::Config &c) : Application(c) {}
        int fixedUpdates = 0;
        int updates = 0;
        float lastFixedDelta = 0.0f;
        std::vector<float> alphas;
        void FixedUpdate(float dt) override {
            ++fixedUpdates;
            lastFixedDelta = dt;
        }
        void Update(float) override {
            ++updates;
            alphas.push_back(GetInterpolationAlpha());
            if (updates == 5) {
                Close();
            }
        }
    };

    FixedApp app(config);
    app.Run();
    REQUIRE(app.updates == 5);
    // RenderDevice owns viewport state. A loop-level glViewport bypasses its
    // cache and stretches letterboxed cameras on subsequent frames (P10 sample).
    CHECK(Fake::viewports == 0);
    CHECK(app.fixedUpdates == 2); // floor(5 * 0.01 s * 50 Hz)
    CHECK(std::abs(app.lastFixedDelta - 0.02f) < 1e-5f);
    REQUIRE(app.alphas.size() == 5);
    for (float alpha : app.alphas) {
        CHECK(alpha >= 0.0f);
        CHECK(alpha < 1.0f);
    }
    CHECK(std::abs(app.alphas.back() - 0.5f) < 1e-4f);
}

ENGINE_TEST(application, fixed_update_stall_is_capped) {
    Fake::Reset();
    Engine::Config config;
    config.fixedUpdateRate = 60.0;
    config.maxCatchUpSteps = 3;
    Fake::step = 10.0; // Capped frame delta is 0.25 s; fixed step is ~0.0167 s.

    struct StallApp final : Engine::Application {
        explicit StallApp(const Engine::Config &c) : Application(c) {}
        int fixedUpdates = 0;
        int updates = 0;
        void FixedUpdate(float) override { ++fixedUpdates; }
        void Update(float) override {
            ++updates;
            Close();
        }
    };

    StallApp app(config);
    app.Run();
    CHECK(app.updates == 1);
    CHECK(app.fixedUpdates == 3); // Exactly the catch-up budget, not 15.
}

ENGINE_TEST(application, pause_waits_and_does_not_spin) {
    Fake::Reset();
    Engine::Config config;
    config.pauseWhenUnfocused = true;

    struct PauseApp final : Engine::Application {
        explicit PauseApp(const Engine::Config &c) : Application(c) {}
        int updates = 0;
        void Update(float) override {
            ++updates;
            Close();
        }
    };

    PauseApp app(config);
    Fake::focused = false;
    int waits = 0;
    Fake::wait = [&](double timeout) {
        ++waits;
        CHECK(timeout > 0.0);
        CHECK(timeout <= 0.2);
        if (waits == 3) {
            Fake::focused = true;
        }
    };
    app.Run();
    CHECK(Fake::waitCalls == 3);
    CHECK(Fake::lastWaitTimeout > 0.0);
    CHECK(app.updates == 1);
}

ENGINE_TEST(application, minimized_waits_and_does_not_spin) {
    Fake::Reset();
    Engine::Config config;

    struct MinimizedApp final : Engine::Application {
        explicit MinimizedApp(const Engine::Config &c) : Application(c) {}
        int updates = 0;
        void Update(float) override {
            ++updates;
            Close();
        }
    };

    MinimizedApp app(config);
    Fake::fbWidth = 0;
    Fake::fbHeight = 0;
    int waits = 0;
    Fake::wait = [&](double timeout) {
        ++waits;
        CHECK(timeout > 0.0);
        CHECK(timeout <= 0.2);
        if (waits == 2) {
            Fake::fbWidth = 64;
            Fake::fbHeight = 64;
        }
    };
    app.Run();
    CHECK(Fake::waitCalls == 2);
    CHECK(Fake::lastWaitTimeout > 0.0);
    CHECK(app.updates == 1);
}

ENGINE_TEST(application, invalid_timing_config_is_rejected) {
    Fake::Reset();
    Engine::Config config;

    config.fixedUpdateRate = 0.0;
    REQUIRE_THROWS_AS(App{config}, std::invalid_argument);

    config = {};
    config.fixedUpdateRate = std::numeric_limits<double>::quiet_NaN();
    REQUIRE_THROWS_AS(App{config}, std::invalid_argument);

    config = {};
    config.maxCatchUpSteps = 0;
    REQUIRE_THROWS_AS(App{config}, std::invalid_argument);

    config = {};
    config.frameLimiter = true;
    config.frameLimitRate = 0.0;
    REQUIRE_THROWS_AS(App{config}, std::invalid_argument);

    CHECK(!Engine::Memory::IsInitialized());
}

ENGINE_TEST(application, frame_limiter_runs_without_changing_fixed_steps) {
    Fake::Reset();
    Engine::Config config;
    config.vsync = false;
    config.frameLimiter = true;
    config.frameLimitRate = 1000.0;
    config.fixedUpdateRate = 100.0;
    Fake::step = 0.01;

    struct LimiterApp final : Engine::Application {
        explicit LimiterApp(const Engine::Config &c) : Application(c) {}
        int fixedUpdates = 0;
        int updates = 0;
        void FixedUpdate(float) override { ++fixedUpdates; }
        void Update(float) override {
            ++updates;
            if (updates == 2) {
                Close();
            }
        }
    };

    LimiterApp app(config);
    app.Run();
    CHECK(app.updates == 2);
    CHECK(app.fixedUpdates >= 1); // The limiter must not suppress simulation.
}

ENGINE_TEST(application, hooks_and_single_owner) {
    for (int stage = 0; stage <= 4; ++stage) {
        Fake::Reset();
        {
            App app;
            app.stage = stage;
            REQUIRE_THROWS_AS(App{}, std::logic_error);
            if (stage) {
                REQUIRE_THROWS_AS(app.Run(), std::runtime_error);
            } else {
                app.Run();
            }
            CHECK(app.shutdowns == (stage == 1 ? 0 : 1));
            // ENG-P1-007: Run ends input borrows; the window and memory service
            // live until the application itself is destroyed.
            CHECK(Fake::liveWindows == 1);
            CHECK(Fake::terminateCount == 0);
            CHECK(Engine::Memory::IsInitialized());
            REQUIRE_THROWS_AS(app.Run(), std::logic_error);
            REQUIRE_THROWS_AS(app.GetInputSystem(), std::logic_error);
        }
        CHECK(Fake::liveWindows == 0);
        CHECK(Fake::attachedAtDestroy == 0);
        CHECK(Fake::terminateCount == 1);
        CHECK(!Engine::Memory::IsInitialized());
    }
}

// ENG-P1-007 (F10): a derived application's members are destroyed while the
// window and memory service still exist, whichever hook threw, so RAII GPU
// objects and pool allocations are released while their owners are alive.
ENGINE_TEST(application, derived_members_outlive_nothing_they_depend_on) {
    struct Witness {
        const Engine::Application *owner = nullptr;
        int *observed = nullptr;
        ~Witness() {
            if (owner != nullptr && owner->GetWindow().IsValid() &&
                Engine::Memory::IsInitialized()) {
                ++*observed;
            }
        }
    };
    struct Owner : App {
        explicit Owner(int *observed) { witness.owner = this, witness.observed = observed; }
        Witness witness;
    };
    for (int stage = 0; stage <= 4; ++stage) {
        Fake::Reset();
        int observed = 0;
        {
            Owner app(&observed);
            app.stage = stage;
            try {
                app.Run();
            } catch (const std::runtime_error &) {
            }
        }
        CHECK(observed == 1);
        CHECK(Fake::liveWindows == 0);
        CHECK(!Engine::Memory::IsInitialized());
    }
    // An application destroyed without Run releases everything too.
    Fake::Reset();
    int observed = 0;
    { Owner app(&observed); }
    CHECK(observed == 1 && Fake::liveWindows == 0);
}

// ENG-P1-007: one window per process. A second Window cannot be created while
// the application's window is live, and the first window is unaffected.
ENGINE_TEST(application, a_second_window_is_rejected) {
    Fake::Reset();
    {
        App app;
        Engine::Window second;
        Engine::WindowConfig config;
        CHECK(!second.Create(config));
        CHECK(!second.IsValid());
        CHECK(app.GetWindow().IsValid());
        CHECK(Fake::liveWindows == 1 && Fake::terminateCount == 0);
    }
    CHECK(Fake::liveWindows == 0 && Fake::terminateCount == 1);
    // Once the first window is gone, a new one can be created.
    Engine::Window later;
    Engine::WindowConfig config;
    CHECK(later.Create(config));
    later.Destroy();
    CHECK(Fake::liveWindows == 0);
}
ENGINE_TEST(application, acquisition_failures) {
    Fake::Reset();
    Engine::Config c;
    c.width = 0;
    REQUIRE_THROWS_AS(App{c}, std::invalid_argument);
    c.width = std::numeric_limits<std::size_t>::max();
    REQUIRE_THROWS_AS(App{c}, std::invalid_argument);
    Fake::failInit = true;
    REQUIRE_THROWS_AS(App{}, std::runtime_error);
    CHECK(Fake::terminateCount == 0);
    CHECK(!Engine::Memory::IsInitialized());
    Fake::Reset();
    Fake::failWindow = true;
    REQUIRE_THROWS_AS(App{}, std::runtime_error);
    CHECK(Fake::terminateCount == 1);
    CHECK(Fake::liveWindows == 0);
    Fake::Reset();
    Fake::monitor = false;
    c = {};
    c.fullscreen = true;
    REQUIRE_THROWS_AS(App{c}, std::runtime_error);
    CHECK(Fake::terminateCount == 1);
    Fake::Reset();
    CHECK(Engine::Memory::Init());
    REQUIRE_THROWS_AS(App{}, std::runtime_error);
    CHECK(Engine::Memory::IsInitialized());
    Engine::Memory::Shutdown();
}
ENGINE_TEST(application, clock_bounds_and_baseline) {
    for (double step : {0.0, 0.016, 100.0, -1.0, std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity()}) {
        Fake::Reset();
        Fake::time = 1e9;
        Fake::step = step;
        App app;
        app.Run();
        CHECK(std::isfinite(app.delta));
        CHECK(app.delta >= 0);
        CHECK(app.delta <= 0.25f);
        if (step == 0.016)
            CHECK(std::abs(app.delta - 0.016f) < 0.0001f);
    }
}
ENGINE_TEST(application, close_poll_pause_resize_and_input) {
    Fake::Reset();
    {
        App app;
        Fake::poll = [&] { app.GetWindow().RequestClose(); };
        app.Run();
        CHECK(app.updates == 0);
        CHECK(app.renders == 0);
    }
    Fake::Reset();
    Engine::Config c;
    c.pauseWhenUnfocused = true;
    {
        App app(c);
        int polls = 0;
        Fake::poll = [&] {
            ++polls;
            Fake::Focus(app.GetWindow(), polls > 1);
            Fake::Resize(app.GetWindow(), 100, 50, polls == 1 ? 0 : 200, polls == 1 ? 0 : 100);
        };
        app.Run();
        CHECK(polls == 2);
        CHECK(app.updates == 1);
        CHECK(app.GetWidth() == 100);
        CHECK(app.GetFramebufferWidth() == 200);
        CHECK(app.focusEvents == 2);  // Lost then regained.
        CHECK(app.resizeEvents == 4); // Logical + framebuffer per poll.
    }
    Fake::Reset();
    {
        App app;
        auto &input = app.GetInputSystem();
        input.GetKeyboard().StartTextInput();
        Fake::Key(app.GetWindow(), GLFW_KEY_A, GLFW_PRESS);
        Fake::Character(app.GetWindow(), 0x1F600);
        CHECK(input.GetKeyboard().GetTextInput().size() == 4);
        CHECK(input.GetKeyboard().IsKeyPressed(GLFW_KEY_A));
        Fake::Focus(app.GetWindow(), 0);
        CHECK(!input.GetKeyboard().IsKeyPressed(GLFW_KEY_A));
    }
    Fake::Reset();
    c = {};
    c.createOpenGLContext = false;
    {
        App app(c);
        app.Run();
        CHECK(app.renders == 0);
        CHECK(Fake::viewports == 0);
        CHECK(Fake::swaps == 0);
    }
}
ENGINE_TEST(input, sparse_hotplug_failed_fetch_and_stable_borrow) {
    Fake::Reset();
    {
        App app;
        auto &input = app.GetInputSystem();
        Fake::pads[3].present = true;
        Fake::pads[3].state.buttons[0] = GLFW_PRESS;
        Fake::Hotplug(3, GLFW_CONNECTED);
        auto *retained = input.GetGamepad(3);
        REQUIRE(retained);
        CHECK(input.GetFirstGamepad() == retained);
        CHECK(input.GetConnectedGamepadCount() == 1);
        CHECK(retained->IsButtonPressed(0));
        Fake::pads[7].present = true;
        Fake::Hotplug(7, GLFW_CONNECTED);
        CHECK(input.GetConnectedGamepadCount() == 2);
        Fake::pads[3].fetch = false;
        Fake::Hotplug(3, GLFW_CONNECTED);
        CHECK(input.GetConnectedGamepadCount() == 1);
        input.Update();
        CHECK(!retained->IsButtonPressed(0));
        CHECK(input.GetGamepad(3) == nullptr);
        Fake::pads[3].fetch = true;
        input.Update();
        CHECK(input.GetGamepad(3) == retained);
        Fake::pads[3].present = false;
        Fake::Hotplug(3, GLFW_DISCONNECTED);
        CHECK(!retained->IsConnected());
        CHECK(!retained->IsButtonPressed(0));
        Fake::pads[3].present = true;
        Fake::pads[3].supported = false;
        Fake::Hotplug(3, GLFW_CONNECTED);
        CHECK(input.GetGamepad(3) == nullptr);
        Fake::pads[3].supported = true;
        Fake::Hotplug(3, GLFW_CONNECTED);
        CHECK(input.GetGamepad(3) == retained);
    }
    Fake::Reset();
}

#include "AllocationProbe.hpp"
#if !defined(ENGINE_STL_ALLOCATES_IN_NOEXCEPT)
ENGINE_TEST(application, every_cpp_allocation_failure_rolls_back) {
    bool reachedSuccess = false;
    for (int point = 0; point < 80; ++point) {
        Fake::Reset();
        const auto before = Engine::Memory::GetLiveBackingCount();
        Probe::failAfter = point;
        try {
            App app;
            Probe::failAfter = -1;
            reachedSuccess = true;
        } catch (const std::bad_alloc &) {
            Probe::failAfter = -1;
        }
        CHECK(Fake::liveWindows == 0);
        CHECK(Fake::attachedAtDestroy == 0);
        CHECK(!Engine::Memory::IsInitialized());
        CHECK(Engine::Memory::GetLiveBackingCount() == before);
        if (reachedSuccess)
            break;
    }
    CHECK(reachedSuccess);
}
#endif

ENGINE_TEST(application, minimize_restore_and_backing_failures) {
    for (int point : {0, 1}) {
        Fake::Reset();
        Engine::Testing::SetBackingFailureCountdown(point);
        REQUIRE_THROWS_AS(App{}, std::bad_alloc);
        Engine::Testing::ResetBackingFailureCountdown();
        CHECK(!Engine::Memory::IsInitialized());
        CHECK(Engine::Memory::GetLiveBackingCount() == 0);
    }
    Fake::Reset();
    {
        App app;
        int polls = 0;
        Fake::poll = [&] {
            ++polls;
            Fake::Resize(app.GetWindow(), 64, 64, polls == 1 ? 0 : 128, polls == 1 ? 0 : 128);
            if (polls == 1) {
                CHECK(app.GetFramebufferWidth() == 0);
                CHECK(app.updates == 0);
            }
        };
        app.Run();
        CHECK(polls == 2);
        CHECK(app.updates == 1);
        CHECK(app.renders == 1);
        CHECK(Fake::swaps == 1);
    }
    Fake::Reset();
}
