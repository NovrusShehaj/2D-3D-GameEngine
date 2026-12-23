#include "Engine/Scripting/LuaRuntime.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <lualib.h>
#include <stdexcept>
#include <thread>
namespace Engine::Scripting {
namespace {
void Need(bool b, const char *s) {
    if (!b)
        throw std::runtime_error(s);
}
std::string Text(Assets::AssetManager *assets, const std::string &path, std::size_t maxBytes) {
    Need(assets != nullptr, "asset service unavailable");
    std::filesystem::path file;
    Need(assets->ResolvePath(path, file), "asset path rejected");
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const auto n = in.tellg();
    Need(bool(in) && n >= 0 && static_cast<std::uintmax_t>(n) <= maxBytes,
         "asset read limit or missing file");
    std::string text(static_cast<std::size_t>(n), '\0');
    in.seekg(0);
    if (n > 0)
        Need(bool(in.read(text.data(), n)), "asset read failed");
    return text;
}
} // namespace
struct LuaRuntime::Impl {
    ScriptHost host;
    ScriptLimits limits;
    std::thread::id owner = std::this_thread::get_id();
    std::string sourcePath, lastSource;
    std::uint64_t reloads = 0;
    struct VM {
        Impl &runtime;
        lua_State *state = nullptr;
        std::size_t used = 0;
        std::uint64_t remaining = 0;
        bool staging = true, exhausted = false;
        std::vector<Scene::Entity> entities;
        std::vector<Audio::VoiceId> voices;
        std::string source, query;
        double delta = 0, number = 0;
        bool found = false;
        explicit VM(Impl &r) : runtime(r) {
            state = lua_newstate(Allocate, this, 0);
            if (!state)
                throw std::runtime_error("Lua state memory limit");
            *static_cast<VM **>(lua_getextraspace(state)) = this;
        }
        ~VM() {
            if (state)
                lua_close(state);
            if (runtime.host.audio)
                for (auto voice : voices)
                    runtime.host.audio->Stop(voice);
            if (runtime.host.scene)
                for (auto e : entities)
                    runtime.host.scene->DestroyEntity(e);
        }
        static void *Allocate(void *data, void *ptr, std::size_t oldSize, std::size_t size) {
            auto &v = *static_cast<VM *>(data);
            const auto old = ptr ? oldSize : 0;
            if (size == 0) {
                std::free(ptr);
                v.used -= old;
                return nullptr;
            }
            if (size > v.runtime.limits.memoryBytes - (v.used - old))
                return nullptr;
            void *result = std::realloc(ptr, size);
            if (result)
                v.used = v.used - old + size;
            return result;
        }
        static VM &Self(lua_State *L) { return **static_cast<VM **>(lua_getextraspace(L)); }
        static void Hook(lua_State *L, lua_Debug *) {
            auto &v = Self(L);
            if (v.exhausted || v.remaining <= 100) {
                v.exhausted = true;
                luaL_error(L, "script instruction budget exceeded");
                return;
            }
            v.remaining -= 100;
        }
        static std::string String(lua_State *L, int n, std::size_t cap = 1024) {
            std::size_t size = 0;
            const char *s = luaL_checklstring(L, n, &size);
            if (size > cap)
                luaL_error(L, "string exceeds binding limit");
            return {s, size};
        }
        static float Number(lua_State *L, int n) {
            const auto d = luaL_checknumber(L, n);
            if (!std::isfinite(d) || std::abs(d) > 1e9)
                luaL_error(L, "nonfinite/out-of-range number");
            return float(d);
        }
        static Vec3 Vector(lua_State *L, int start) {
            return {Number(L, start), Number(L, start + 1), Number(L, start + 2)};
        }
        static Scene::Entity Entity(lua_State *L, int n) {
            luaL_checktype(L, n, LUA_TTABLE);
            lua_getfield(L, n, "index");
            const auto index = luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, n, "generation");
            const auto generation = luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, n, "world");
            const auto world = luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            if (index <= 0 || index > std::numeric_limits<std::uint32_t>::max() ||
                generation <= 0 || generation > std::numeric_limits<std::uint32_t>::max() ||
                world <= 0 || world > std::numeric_limits<std::uint32_t>::max())
                luaL_error(L, "invalid entity handle");
            return {std::uint32_t(index), std::uint32_t(generation), std::uint32_t(world)};
        }
        static void PushEntity(lua_State *L, Scene::Entity e) {
            lua_createtable(L, 0, 3);
            lua_pushinteger(L, e.index);
            lua_setfield(L, -2, "index");
            lua_pushinteger(L, e.generation);
            lua_setfield(L, -2, "generation");
            lua_pushinteger(L, e.world);
            lua_setfield(L, -2, "world");
        }
        static void PushVector(lua_State *L, Vec3 v) {
            lua_createtable(L, 0, 3);
            lua_pushnumber(L, v.x);
            lua_setfield(L, -2, "x");
            lua_pushnumber(L, v.y);
            lua_setfield(L, -2, "y");
            lua_pushnumber(L, v.z);
            lua_setfield(L, -2, "z");
        }
        void Mutation() { Need(!staging, "host mutation is unavailable during reload staging"); }
        template <int (*Function)(lua_State *)> static int Boundary(lua_State *L) {
            try {
                return Function(L);
            } catch (const std::exception &e) {
                return luaL_error(L, "%s", e.what());
            }
        }
        static int Create(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            auto *scene = v.runtime.host.scene;
            Need(scene, "scene unavailable");
            Need(v.entities.size() < v.runtime.limits.maxEntities, "script entity limit");
            const auto p = Vector(L, 1);
            v.entities.reserve(v.entities.size() + 1);
            const auto e = scene->CreateEntity();
            v.entities.push_back(e);
            scene->Add(e, Scene::Transform3D{p, {}, {1, 1, 1}});
            PushEntity(L, e);
            return 1;
        }
        static int Destroy(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            Need(v.runtime.host.scene, "scene unavailable");
            auto e = Entity(L, 1);
            const auto i = std::find(v.entities.begin(), v.entities.end(), e);
            Need(i != v.entities.end(), "entity is not owned by script");
            const bool removed = v.runtime.host.scene->DestroyEntity(e);
            v.entities.erase(i);
            lua_pushboolean(L, removed);
            return 1;
        }
        static int Position(lua_State *L) {
            auto &v = Self(L);
            Need(v.runtime.host.scene, "scene unavailable");
            const auto *t = v.runtime.host.scene->Get<Scene::Transform3D>(Entity(L, 1));
            Need(t, "stale entity or missing transform");
            PushVector(L, t->position);
            return 1;
        }
        static int SetPosition(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            Need(v.runtime.host.scene, "scene unavailable");
            auto *t = v.runtime.host.scene->Get<Scene::Transform3D>(Entity(L, 1));
            Need(t, "stale entity or missing transform");
            const auto position = Vector(L, 2);
            t->position = position;
            return 0;
        }
        static int Input(lua_State *L) {
            auto &v = Self(L);
            const auto id = luaL_checkinteger(L, 1);
            Need(id >= 0 && id < 32, "invalid input action");
            const auto *input = v.runtime.host.input;
            lua_pushnumber(L, input ? input->GetValue(ActionId(id)) : 0);
            lua_pushboolean(L, input && input->IsDown(ActionId(id)));
            lua_pushboolean(L, input && input->WasPressed(ActionId(id)));
            return 3;
        }
        static int Read(lua_State *L) {
            auto &v = Self(L);
            const auto path = String(L, 1);
            const auto text = Text(v.runtime.host.assets, path, v.runtime.limits.maxAssetReadBytes);
            lua_pushlstring(L, text.data(), text.size());
            return 1;
        }
        static int Ray(lua_State *L) {
            auto &v = Self(L);
            Need(v.runtime.host.physics, "physics unavailable");
            const auto origin = Vector(L, 1), direction = Vector(L, 4);
            const auto hit = v.runtime.host.physics->RayCast(origin, direction);
            if (!hit.body) {
                lua_pushnil(L);
                return 1;
            }
            lua_createtable(L, 0, 5);
            lua_pushinteger(L, lua_Integer(hit.body));
            lua_setfield(L, -2, "body");
            lua_pushnumber(L, hit.fraction);
            lua_setfield(L, -2, "fraction");
            PushVector(L, hit.position);
            lua_setfield(L, -2, "position");
            PushVector(L, hit.normal);
            lua_setfield(L, -2, "normal");
            lua_pushboolean(L, hit.character);
            lua_setfield(L, -2, "character");
            return 1;
        }
        static int Overlap(lua_State *L) {
            auto &v = Self(L);
            Need(v.runtime.host.physics, "physics unavailable");
            Physics3D::Shape s;
            s.kind = Physics3D::Shape::Kind::Sphere;
            s.radius = Number(L, 4);
            const auto ids = v.runtime.host.physics->Overlap(s, {Vector(L, 1), {}});
            Need(ids.size() <= 1024, "overlap result limit");
            lua_createtable(L, int(ids.size()), 0);
            int index = 1;
            for (auto id : ids) {
                lua_pushinteger(L, lua_Integer(id));
                lua_rawseti(L, -2, index++);
            }
            return 1;
        }
        static int Play(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            Need(v.runtime.host.audio && v.runtime.host.assets, "audio unavailable");
            v.runtime.host.audio->CollectFinished();
            v.voices.erase(
                std::remove_if(v.voices.begin(), v.voices.end(),
                               [&](auto voice) { return !v.runtime.host.audio->HasVoice(voice); }),
                v.voices.end());
            Need(v.voices.size() < v.runtime.limits.maxVoices, "script voice limit");
            const auto path = String(L, 1);
            (void)Text(v.runtime.host.assets, path, v.runtime.limits.maxAssetReadBytes);
            const bool loop = lua_toboolean(L, 2) != 0;
            v.voices.reserve(v.voices.size() + 1);
            auto asset = v.runtime.host.assets->Load<Assets::AudioAsset>(path);
            Audio::VoiceId voice = 0;
            try {
                const auto *loaded = v.runtime.host.assets->Get(asset);
                const auto encoded = loaded ? loaded->GetEncodedData() : nullptr;
                Need(encoded && encoded->size() <= v.runtime.limits.maxAssetReadBytes,
                     "audio payload exceeds script limit");
                voice = v.runtime.host.audio->Play(*loaded, Audio::Bus::SFX, loop);
            } catch (...) {
                v.runtime.host.assets->Release(asset);
                throw;
            }
            v.runtime.host.assets->Release(asset);
            if (voice)
                v.voices.push_back(voice);
            lua_pushinteger(L, lua_Integer(voice));
            return 1;
        }
        static int Stop(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            Need(v.runtime.host.audio, "audio unavailable");
            const auto raw = luaL_checkinteger(L, 1);
            Need(raw > 0, "invalid voice");
            auto i = std::find(v.voices.begin(), v.voices.end(), Audio::VoiceId(raw));
            Need(i != v.voices.end(), "voice not owned by script");
            v.runtime.host.audio->Stop(*i);
            v.voices.erase(i);
            return 0;
        }
        static int Volume(lua_State *L) {
            auto &v = Self(L);
            v.Mutation();
            Need(v.runtime.host.audio, "audio unavailable");
            const auto bus = luaL_checkinteger(L, 1);
            Need(bus >= 0 && bus <= 2, "invalid bus");
            v.runtime.host.audio->SetVolume(Audio::Bus(bus), Number(L, 2));
            return 0;
        }
        static int Initialize(lua_State *L) {
            luaL_requiref(L, "_G", luaopen_base, 1);
            lua_pop(L, 1);
            const char *removed[] = {"dofile",       "loadfile",     "load",   "collectgarbage",
                                     "print",        "warn",         "pcall",  "xpcall",
                                     "getmetatable", "setmetatable", "rawget", "rawset",
                                     "rawequal",     "rawlen"};
            for (auto name : removed) {
                lua_pushnil(L);
                lua_setglobal(L, name);
            }
            const luaL_Reg libs[] = {{LUA_MATHLIBNAME, luaopen_math},
                                     {LUA_TABLIBNAME, luaopen_table},
                                     {LUA_STRLIBNAME, luaopen_string},
                                     {LUA_UTF8LIBNAME, luaopen_utf8},
                                     {nullptr, nullptr}};
            for (const auto *lib = libs; lib->name; ++lib) {
                luaL_requiref(L, lib->name, lib->func, 1);
                lua_pop(L, 1);
            }
            lua_getglobal(L, "string");
            for (auto name : {"dump", "find", "match", "gmatch", "gsub"}) {
                lua_pushnil(L);
                lua_setfield(L, -2, name);
            }
            lua_pop(L, 1);
            lua_createtable(L, 0, 12);
            const luaL_Reg functions[] = {
                {"create", Boundary<Create>},     {"destroy", Boundary<Destroy>},
                {"position", Boundary<Position>}, {"set_position", Boundary<SetPosition>},
                {"input", Boundary<Input>},       {"read_asset", Boundary<Read>},
                {"ray", Boundary<Ray>},           {"overlap", Boundary<Overlap>},
                {"play", Boundary<Play>},         {"stop", Boundary<Stop>},
                {"volume", Boundary<Volume>},     {nullptr, nullptr}};
            luaL_setfuncs(L, functions, 0);
            lua_setglobal(L, "engine");
            return 0;
        }
        static int Execute(lua_State *L) {
            auto &v = Self(L);
            if (luaL_loadbufferx(L, v.source.data(), v.source.size(), "@asset-script", "t") !=
                LUA_OK)
                return lua_error(L);
            lua_call(L, 0, 0);
            return 0;
        }
        static int Tick(lua_State *L) {
            auto &v = Self(L);
            lua_getglobal(L, "update");
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                return 0;
            }
            luaL_checktype(L, -1, LUA_TFUNCTION);
            lua_pushnumber(L, v.delta);
            lua_call(L, 1, 0);
            return 0;
        }
        static int Query(lua_State *L) {
            auto &v = Self(L);
            lua_getglobal(L, v.query.c_str());
            v.found = lua_type(L, -1) == LUA_TNUMBER;
            v.number = v.found ? lua_tonumber(L, -1) : 0;
            lua_pop(L, 1);
            return 0;
        }
        bool Run(lua_CFunction fn, std::string &error) {
            error.clear();
            remaining = runtime.limits.instructionsPerCall;
            exhausted = false;
            if (!lua_checkstack(state, 8)) {
                error = "Lua stack memory limit";
                return false;
            }
            lua_sethook(state, Hook, LUA_MASKCOUNT, 100);
            lua_pushcfunction(state, fn);
            const auto status = lua_pcall(state, 0, 0, 0);
            lua_sethook(state, nullptr, 0, 0);
            if (status != LUA_OK) {
                std::size_t size = 0;
                const char *text =
                    lua_type(state, -1) == LUA_TSTRING ? lua_tolstring(state, -1, &size) : nullptr;
                error = text ? std::string(text, std::min<std::size_t>(size, 4096))
                             : "script failed with non-string error";
                lua_settop(state, 0);
                return false;
            }
            return true;
        }
    };
    std::unique_ptr<VM> vm;
    Impl(ScriptHost h, ScriptLimits l) : host(h), limits(l) {}
    void Check() const {
        if (owner != std::this_thread::get_id())
            throw std::logic_error("Lua runtime requires owner thread");
    }
};
LuaRuntime::LuaRuntime(ScriptHost h, ScriptLimits l) {
    if (l.memoryBytes < 65536 || l.memoryBytes > 64u * 1024u * 1024u || l.maxSourceBytes == 0 ||
        l.maxSourceBytes > 4u * 1024u * 1024u || l.maxAssetReadBytes == 0 ||
        l.maxAssetReadBytes > 1024u * 1024u || l.instructionsPerCall < 100 ||
        l.instructionsPerCall > 100000000 || l.maxEntities > 4096 || l.maxVoices > 256)
        throw std::invalid_argument("invalid script limits");
    m_Impl = std::make_unique<Impl>(h, l);
}
LuaRuntime::~LuaRuntime() = default;
bool LuaRuntime::Load(std::string source, std::string &error) {
    auto &p = *m_Impl;
    p.Check();
    error.clear();
    if (source.size() > p.limits.maxSourceBytes) {
        error = "script source limit";
        return false;
    }
    try {
        auto candidate = std::make_unique<Impl::VM>(p);
        candidate->source = std::move(source);
        if (!candidate->Run(Impl::VM::Initialize, error) ||
            !candidate->Run(Impl::VM::Execute, error))
            return false;
        candidate->staging = false;
        p.vm = std::move(candidate);
        ++p.reloads;
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool LuaRuntime::LoadAsset(const std::string &path, std::string &error) {
    auto &p = *m_Impl;
    p.Check();
    try {
        const auto source = Text(p.host.assets, path, p.limits.maxSourceBytes);
        if (!Load(source, error))
            return false;
        p.sourcePath = path;
        p.lastSource = source;
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool LuaRuntime::ReloadIfChanged(std::string &error) {
    auto &p = *m_Impl;
    p.Check();
    error.clear();
    if (p.sourcePath.empty())
        return true;
    try {
        const auto source = Text(p.host.assets, p.sourcePath, p.limits.maxSourceBytes);
        if (source == p.lastSource)
            return true;
        return LoadAsset(p.sourcePath, error);
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool LuaRuntime::Update(float delta, std::string &error) {
    auto &p = *m_Impl;
    p.Check();
    if (!std::isfinite(delta) || delta < 0 || delta > 10) {
        error = "invalid script delta";
        return false;
    }
    if (!p.vm) {
        error = "script not loaded";
        return false;
    }
    p.vm->delta = delta;
    return p.vm->Run(Impl::VM::Tick, error);
}
bool LuaRuntime::GetNumber(const std::string &name, double &out) const {
    auto &p = *m_Impl;
    p.Check();
    if (!p.vm || name.size() > 128 || name.find('\0') != name.npos)
        return false;
    p.vm->query = name;
    std::string error;
    if (!p.vm->Run(Impl::VM::Query, error) || !p.vm->found)
        return false;
    out = p.vm->number;
    return true;
}
std::size_t LuaRuntime::GetMemoryBytes() const {
    m_Impl->Check();
    return m_Impl->vm ? m_Impl->vm->used : 0;
}
std::uint64_t LuaRuntime::GetReloadCount() const {
    m_Impl->Check();
    return m_Impl->reloads;
}
} // namespace Engine::Scripting
