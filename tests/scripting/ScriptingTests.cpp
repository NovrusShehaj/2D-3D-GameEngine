#include "Engine/Scripting/LuaRuntime.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
using namespace Engine;
void Need(bool b, const char *s) {
    if (!b)
        throw std::runtime_error(s);
}
int main() {
    try {
        const auto root =
            std::filesystem::temp_directory_path() /
            ("lua-sandbox-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        std::filesystem::copy_file(std::filesystem::path(SCRIPT_ASSET_ROOT) / "audio/tone.wav",
                                   root / "tone.wav");
        std::ofstream(root / "text.txt") << "inside";
        std::filesystem::copy_file(std::filesystem::path(SCRIPT_ASSET_ROOT) /
                                       "scripts/controller.lua",
                                   root / "controller.lua");
        Assets::AssetManager assets(nullptr, root);
        Scene::Scene scene;
        ActionFrame input;
        input.Set(0, true, true, false, 127);
        Audio::AudioSystem audio(true);
        Physics3D::World physics;
        Physics3D::BodyDesc floor;
        floor.shape.halfExtents = {5, .5f, 5};
        floor.pose.position = {0, -.5f, 0};
        physics.AddBody(floor);
        Scripting::LuaRuntime vm({&scene, &input, &audio, &physics, &assets});
        std::string error;
        double number = 0;
        Need(vm.LoadAsset("controller.lua", error), error.c_str());
        Need(vm.Update(.5f, error), error.c_str());
        Need(vm.GetNumber("count", number) && number == 1, "counter mismatch");
        Need(scene.GetEntityCount() == 1, "script entity missing");
        auto entities = scene.GetEntities();
        Need(scene.Get<Scene::Transform3D>(entities.front())->position.x == 1.5f,
             "input/transform binding mismatch");
        Need(!vm.Load("engine.create(0,0,0)", error) && scene.GetEntityCount() == 1,
             "staging changed host scene");
        Need(!vm.Load("function broken(", error) && vm.GetNumber("count", number) && number == 1,
             "failed reload lost old state");
        Need(vm.Load("value=0; function update(dt) local h=engine.ray(0,5,0,0,-10,0); "
                     "value=h.position.y; hits=#engine.overlap(0,0,0,1); "
                     "text=engine.read_asset('text.txt'); assert(text=='inside'); "
                     "voice=engine.play('tone.wav',true); "
                     "engine.volume(2,.5); end",
                     error),
             error.c_str());
        Need(scene.GetEntityCount() == 0, "reload leaked old entity");
        Need(vm.Update(.1f, error), error.c_str());
        Need(vm.GetNumber("value", number) && std::abs(number) < .0001, "ray binding mismatch");
        Need(vm.GetNumber("hits", number) && number == 1, "overlap binding mismatch");
        Need(audio.GetLiveVoiceCount() == 1 && audio.GetVolume(Audio::Bus::SFX) == .5f,
             "audio bindings mismatch");
        std::vector<std::string> malicious = {
            "return os.execute('echo escape')",
            "return io.open('/etc/passwd')",
            "return package.loadlib('x','x')",
            "return require('io')",
            "return debug.getregistry()",
            "return dofile('/etc/passwd')",
            "return loadfile('/etc/passwd')",
            "return load('return 1')",
            "return engine.read_asset('../escape')",
            "return engine.read_asset('/etc/passwd')",
            "return engine.read_asset('a\\0b')",
            "while true do end",
            "local function recurse() return 1+recurse() end recurse()",
            "local x=string.rep('x',100000000)",
            "local x={} while true do x[#x+1]=string.rep('x',1024) end",
            "return coroutine.create(function() while true do end end)",
            "return pcall(function() while true do end end)",
            "return setmetatable({}, {__gc=function() while true do end end})",
            "return string.find(string.rep('a',10000),'a?a?a?a?a?a?a?a?a?a?b')"};
        const auto outside = root.parent_path() / (root.filename().string() + "-outside.txt");
        std::ofstream(outside) << "outside root";
        std::error_code symlinkError;
        std::filesystem::create_symlink(outside, root / "escape-link.txt", symlinkError);
        if (!symlinkError)
            malicious.push_back("return engine.read_asset('escape-link.txt')");
        for (const auto &source : malicious) {
            const auto start = std::chrono::steady_clock::now();
            Need(!vm.Load(source, error) && !error.empty(), "malicious script accepted");
            Need(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() <
                     1,
                 "malicious script stalled host");
        }
        Need(audio.GetLiveVoiceCount() == 1, "failed load changed live audio");
        Need(vm.Load("function update(dt) local e=engine.create(0,0,0); "
                     "assert(engine.destroy(e)); local v=engine.play('tone.wav',true); "
                     "engine.stop(v); end",
                     error),
             error.c_str());
        Need(vm.Update(.1f, error) && scene.GetEntityCount() == 0 && audio.GetLiveVoiceCount() == 0,
             "explicit destroy/stop bindings failed");
        // Host-side replacement can leave a larger old payload in the cache.
        std::filesystem::copy_file(root / "tone.wav", root / "cached.wav");
        std::ofstream(root / "cached.wav", std::ios::binary | std::ios::app)
            << std::string(65536, '\0');
        auto oversized = assets.Load<Assets::AudioAsset>("cached.wav");
        Need(assets.Get(oversized)->GetEncodedData()->size() > 65536,
             "oversized cached fixture missing");
        std::filesystem::copy_file(root / "tone.wav", root / "cached.wav",
                                   std::filesystem::copy_options::overwrite_existing);
        Need(vm.Load("function update(dt) engine.play('cached.wav',true) end", error),
             error.c_str());
        Need(!vm.Update(.1f, error) && error.find("audio payload") != error.npos &&
                 audio.GetLiveVoiceCount() == 0 && assets.GetReferenceCount(oversized) == 1,
             "cached audio bypassed script payload cap or leaked a reference");
        assets.Release(oversized);
        Need(vm.Load("function update(dt) while true do end end", error), error.c_str());
        Need(audio.GetLiveVoiceCount() == 0, "reload leaked voices");
        Need(!vm.Update(.1f, error) && error.find("budget") != error.npos,
             "update instruction limit failed");
        Need(vm.Load("function update(dt) error({}) end", error), error.c_str());
        Need(!vm.Update(.1f, error), "script error escaped containment");
        Need(vm.Load("function update(dt) engine.position({index=4294967295,generation=1}) end",
                     error),
             error.c_str());
        Need(!vm.Update(.1f, error), "stale entity accepted");
        Need(vm.LoadAsset("controller.lua", error), error.c_str());
        Need(vm.Update(.1f, error), error.c_str());
        auto oldCount = vm.GetReloadCount();
        std::ofstream(root / "controller.lua") << "count=99; function update(dt) count=count+1 end";
        auto start = std::chrono::steady_clock::now();
        Need(vm.ReloadIfChanged(error) && vm.GetReloadCount() == oldCount + 1,
             "hot reload not applied");
        const auto reloadMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
        Need(scene.GetEntityCount() == 0, "hot reload leaked scene");
        Need(vm.Update(.1f, error) && vm.GetNumber("count", number) && number == 100,
             "hot reloaded script not running");
        std::ofstream(root / "controller.lua") << "bad syntax(";
        Need(!vm.ReloadIfChanged(error) && vm.GetNumber("count", number) && number == 100,
             "bad file reload lost old VM");
        for (unsigned i = 0; i < 200; ++i) {
            Need(vm.Load("x=0; function update(dt) x=x+dt end", error), error.c_str());
            Need(vm.Update(.016f, error), error.c_str());
        }
        Need(vm.GetMemoryBytes() <= 4u * 1024u * 1024u, "VM memory ceiling exceeded");
        Need(assets.GetLiveAssetCount() == 0 && audio.GetLiveVoiceCount() == 0 &&
                 scene.GetEntityCount() == 0,
             "binding resource leak");
        std::cout << "Lua sandbox passed malicious=" << malicious.size()
                  << " reload_ms=" << reloadMs << " retained_vm_bytes=" << vm.GetMemoryBytes()
                  << " reloads=" << vm.GetReloadCount() << '\n';
        std::filesystem::remove_all(root);
        std::filesystem::remove(outside);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
