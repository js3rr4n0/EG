// Lua scripts (4.0): a behaviour that runs a .lua file. The file can define these functions (all optional):
//
//   function start() end                 -- when the game starts (and again when you save the file while playing)
//   function update(dt) end              -- every frame
//   function touch(other) end            -- something solid touched it
//   function enter(other) end            -- something walked into it (triggers)
//   function death() end                 -- its health reached 0
//   function interact(user, action) end  -- the player pressed E next to it (set "Prompt (E)"), or a character used it
//
// and call the engine through the `ember` table (see assets/scripts/README.txt). Objects are numbers; functions that
// take an object use this one when it is left out. Scripts can't open files or run programs, and a script that runs
// too long (an endless loop) is stopped with an error instead of freezing the game.
#include "Common.h"
#include "Lua.h"

#include "ember/Core.h"
#include "ember/GameText.h"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <filesystem>
#include <map>

namespace ember {
int KeyFromName(std::string k);   // engine/src/Gameplay.cpp
}

namespace ember::game {
namespace {

std::map<std::string, std::string>& Errors() { static std::map<std::string, std::string> e; return e; }

Scene* S(lua_State* L) { return static_cast<Scene*>(lua_touserdata(L, lua_upvalueindex(1))); }
Entity Self(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "ember_self");
    auto id = (entt::entity)(uint32_t)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return Entity(id, S(L));
}
// the object at argument i (a number), or this one when it is missing / nil
Entity Obj(lua_State* L, int i) {
    if (lua_isnoneornil(L, i)) return Self(L);
    Entity e((entt::entity)(uint32_t)luaL_checkinteger(L, i), S(L));
    return e;
}
int Push(lua_State* L, Entity e) {
    if (e.Valid()) lua_pushinteger(L, (lua_Integer)(uint32_t)e.Handle());
    else lua_pushnil(L);
    return 1;
}
std::string Str(lua_State* L, int i, const char* def = "") { return lua_isnoneornil(L, i) ? def : luaL_checkstring(L, i); }
float Num(lua_State* L, int i, float def = 0.0f) { return lua_isnoneornil(L, i) ? def : (float)luaL_checknumber(L, i); }
// (object?, x, y, z): the object is optional when three numbers follow
int ObjAndVec(lua_State* L, Entity& e, glm::vec3& v) {
    int n = lua_gettop(L);
    int first = n >= 4 ? 2 : 1;
    e = n >= 4 ? Obj(L, 1) : Self(L);
    v = {Num(L, first), Num(L, first + 1), Num(L, first + 2)};
    return first;
}

// ------------------------------------------------------------------ the ember table ---
int l_log(lua_State* L) {
    std::string out;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) { if (i > 1) out += "  "; out += luaL_tolstring(L, i, nullptr); lua_pop(L, 1); }
    EMBER_INFO("[lua] %s", out.c_str());
    return 0;
}
int l_message(lua_State* L) { S(L)->ShowMessage(GT(Str(L, 1)), Num(L, 2, 3.0f)); return 0; }
int l_self(lua_State* L) { return Push(L, Self(L)); }
int l_player(lua_State* L) { return Push(L, S(L)->Player()); }
int l_find(lua_State* L) { return Push(L, S(L)->FindByName(Str(L, 1))); }
int l_find_all(lua_State* L) {
    auto list = S(L)->FindAllWithTag(Str(L, 1));
    lua_createtable(L, (int)list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) { Push(L, list[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); }
    return 1;
}
int l_name(lua_State* L) { Entity e = Obj(L, 1); lua_pushstring(L, e.Valid() ? e.Get<TagComponent>().name.c_str() : ""); return 1; }
int l_tag(lua_State* L) { Entity e = Obj(L, 1); lua_pushstring(L, e.Valid() ? e.Get<TagComponent>().tag.c_str() : ""); return 1; }
int l_exists(lua_State* L) { lua_pushboolean(L, !lua_isnoneornil(L, 1) && Obj(L, 1).Valid()); return 1; }
int l_position(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto p = e.Transform().position;
    lua_pushnumber(L, p.x); lua_pushnumber(L, p.y); lua_pushnumber(L, p.z);
    return 3;
}
int l_set_position(lua_State* L) {
    Entity e; glm::vec3 v;
    ObjAndVec(L, e, v);
    if (e.Valid()) {
        e.Transform().position = v;
        if (auto* rb = e.TryGet<RigidBodyComponent>()) rb->sleeping = false;
    }
    return 0;
}
int l_move(lua_State* L) { Entity e; glm::vec3 v; ObjAndVec(L, e, v); if (e.Valid()) e.Transform().position += v; return 0; }
int l_rotation(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto r = e.Transform().rotation;
    lua_pushnumber(L, r.x); lua_pushnumber(L, r.y); lua_pushnumber(L, r.z);
    return 3;
}
int l_set_rotation(lua_State* L) { Entity e; glm::vec3 v; ObjAndVec(L, e, v); if (e.Valid()) e.Transform().rotation = v; return 0; }
int l_rotate(lua_State* L) { Entity e; glm::vec3 v; ObjAndVec(L, e, v); if (e.Valid()) e.Transform().rotation += v; return 0; }
int l_set_scale(lua_State* L) { Entity e; glm::vec3 v; ObjAndVec(L, e, v); if (e.Valid()) e.Transform().scale = v; return 0; }
int l_velocity(lua_State* L) {
    Entity e = Obj(L, 1);
    auto* rb = e.Valid() ? e.TryGet<RigidBodyComponent>() : nullptr;
    glm::vec3 v = rb ? rb->velocity : glm::vec3(0.0f);
    lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); lua_pushnumber(L, v.z);
    return 3;
}
int l_set_velocity(lua_State* L) {
    Entity e; glm::vec3 v;
    ObjAndVec(L, e, v);
    if (auto* rb = e.Valid() ? e.TryGet<RigidBodyComponent>() : nullptr) { rb->velocity = v; rb->sleeping = false; }
    return 0;
}
int l_distance(lua_State* L) {
    Entity a = Obj(L, 1), b = lua_isnoneornil(L, 2) ? S(L)->Player() : Obj(L, 2);
    lua_pushnumber(L, a.Valid() && b.Valid() ? glm::distance(a.Transform().position, b.Transform().position) : 1e9);
    return 1;
}
int l_key(lua_State* L) { lua_pushboolean(L, Input::KeyDown(KeyFromName(Str(L, 1)))); return 1; }
int l_pressed(lua_State* L) { lua_pushboolean(L, Input::KeyPressed(KeyFromName(Str(L, 1)))); return 1; }
int l_mouse(lua_State* L) { lua_pushboolean(L, Input::MouseDown((int)Num(L, 1, 0))); return 1; }
int l_time(lua_State* L) { lua_pushnumber(L, S(L)->game.time); return 1; }
int l_hour(lua_State* L) { lua_pushnumber(L, S(L)->environment.timeOfDay); return 1; }
int l_score(lua_State* L) { lua_pushinteger(L, S(L)->game.score); return 1; }
int l_add_score(lua_State* L) { S(L)->AddScore((int)Num(L, 1, 1)); return 0; }
int l_give(lua_State* L) {
    Entity e = lua_isnoneornil(L, 3) ? S(L)->Player() : Obj(L, 3);
    S(L)->GiveItemTo(e, Str(L, 1), (int)Num(L, 2, 1));
    return 0;
}
int l_take(lua_State* L) {
    Entity e = lua_isnoneornil(L, 3) ? S(L)->Player() : Obj(L, 3);
    lua_pushboolean(L, S(L)->TakeItemFrom(e, Str(L, 1), (int)Num(L, 2, 1)));
    return 1;
}
int l_count(lua_State* L) {
    Entity e = lua_isnoneornil(L, 2) ? S(L)->Player() : Obj(L, 2);
    lua_pushinteger(L, S(L)->CountItem(e, Str(L, 1)));
    return 1;
}
// without an object: this one when it has the stat, otherwise the player
Entity StatOwner(lua_State* L, const std::string& stat) {
    Entity me = Self(L);
    return S(L)->HasStat(me, stat) ? me : S(L)->Player();
}
// stat("Mana") / stat(obj, "Mana")
int l_stat(lua_State* L) {
    bool obj = lua_type(L, 1) == LUA_TNUMBER;
    Entity e = obj ? Obj(L, 1) : StatOwner(L, Str(L, 1));
    lua_pushnumber(L, S(L)->GetStat(e, Str(L, obj ? 2 : 1)));
    return 1;
}
int l_change_stat(lua_State* L) {
    bool obj = lua_type(L, 1) == LUA_TNUMBER && lua_type(L, 2) == LUA_TSTRING;
    Entity e = obj ? Obj(L, 1) : StatOwner(L, Str(L, 1));
    S(L)->ChangeStat(e, Str(L, obj ? 2 : 1), Num(L, obj ? 3 : 2));
    return 0;
}
int l_set_stat(lua_State* L) {
    bool obj = lua_type(L, 1) == LUA_TNUMBER && lua_type(L, 2) == LUA_TSTRING;
    Entity e = obj ? Obj(L, 1) : StatOwner(L, Str(L, 1));
    S(L)->SetStat(e, Str(L, obj ? 2 : 1), Num(L, obj ? 3 : 2));
    return 0;
}
int l_hurt(lua_State* L) {   // hurt(obj, amount, type?)
    Entity e = Obj(L, 1);
    lua_pushboolean(L, S(L)->Hurt(e, Num(L, 2, 10), Str(L, 3, "Physical"), Self(L), Self(L).Transform().position));
    return 1;
}
int l_heal(lua_State* L) { Entity e = Obj(L, 1); S(L)->Hurt(e, -Num(L, 2, 10), "Physical"); return 0; }
int l_health(lua_State* L) {
    Entity e = Obj(L, 1);
    auto* h = e.Valid() ? e.TryGet<HealthComponent>() : nullptr;
    lua_pushnumber(L, h ? h->hp : 0.0);
    lua_pushnumber(L, h ? h->maxHp : 0.0);
    return 2;
}
int l_status(lua_State* L) { lua_pushboolean(L, S(L)->ApplyStatus(Obj(L, 1), Str(L, 2), Self(L), Num(L, 3, -1.0f))); return 1; }
int l_cure(lua_State* L) { S(L)->RemoveStatus(Obj(L, 1), Str(L, 2)); return 0; }
int l_has_status(lua_State* L) { lua_pushboolean(L, S(L)->HasStatus(Obj(L, 1), Str(L, 2))); return 1; }
int l_flag(lua_State* L) { lua_pushinteger(L, S(L)->Flag(Str(L, 1))); return 1; }
int l_set_flag(lua_State* L) { S(L)->SetFlag(Str(L, 1), (int)Num(L, 2, 1)); return 0; }
int l_effect(lua_State* L) {   // effect("Sparks", x, y, z, scale) or effect("Sparks") at this object
    glm::vec3 p = lua_isnoneornil(L, 2) ? Self(L).Transform().position : glm::vec3(Num(L, 2), Num(L, 3), Num(L, 4));
    return Push(L, S(L)->SpawnEffect(Str(L, 1), p, Num(L, 5, 1.0f)));
}
int l_sound(lua_State* L) {   // sound("sounds/x.ogg", volume) or sound("sounds/x.ogg", volume, obj): from where obj is
    if (lua_gettop(L) >= 3 && lua_type(L, 3) == LUA_TNUMBER) {
        Entity e = Obj(L, 3);
        if (e.Valid()) Audio::PlayAt(Str(L, 1), e.Transform().position, Num(L, 2, 1.0f), 40.0f);
        return 0;
    }
    Audio::Play(Str(L, 1), Num(L, 2, 1.0f));
    return 0;
}
int l_music(lua_State* L) {   // music("music/x.ogg", volume): the level's music from now on ("" = silence)
    S(L)->sound.music = Str(L, 1);
    S(L)->sound.nightMusic.clear();
    if (lua_gettop(L) >= 2) S(L)->sound.musicVolume = Num(L, 2, 0.7f);
    return 0;
}
int l_copy(lua_State* L) {   // copy(obj?, x, y, z): a copy of an object (with its behaviours), placed there
    Entity src = lua_type(L, 1) == LUA_TNUMBER && lua_gettop(L) != 3 ? Obj(L, 1) : Self(L);
    if (!src.Valid()) return Push(L, {});
    Entity c = S(L)->Duplicate(src);
    if (c.Valid() && lua_gettop(L) >= 3) {
        int f = lua_gettop(L) >= 4 ? 2 : 1;
        c.Transform().position = {Num(L, f), Num(L, f + 1), Num(L, f + 2)};
    }
    return Push(L, c);
}
int l_destroy(lua_State* L) {
    Entity e = Obj(L, 1);
    if (e.Valid()) S(L)->DestroyEntity(e);
    return 0;
}
int l_enable(lua_State* L) {
    Entity e = Obj(L, 1);
    if (e.Valid()) e.Get<TagComponent>().active = lua_isnoneornil(L, 2) ? true : lua_toboolean(L, 2);
    return 0;
}
int l_color(lua_State* L) {
    Entity e; glm::vec3 v;
    ObjAndVec(L, e, v);
    if (auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) mr->color = glm::vec4(v, mr->color.a);
    return 0;
}
int l_anim(lua_State* L) {   // anim(obj?, "Run")
    bool obj = lua_type(L, 1) == LUA_TNUMBER;
    Entity e = obj ? Obj(L, 1) : Self(L);
    if (auto* an = e.Valid() ? e.TryGet<AnimatorComponent>() : nullptr) {
        an->clip = Str(L, obj ? 2 : 1);
        an->playing = true;
        an->loop = lua_isnoneornil(L, obj ? 3 : 2) ? true : lua_toboolean(L, obj ? 3 : 2);
    }
    return 0;
}
int l_brain(lua_State* L) {   // brain(obj?, "Flee")
    bool obj = lua_type(L, 1) == LUA_TNUMBER;
    Entity e = obj ? Obj(L, 1) : Self(L);
    S(L)->SetBrainState(e, Str(L, obj ? 2 : 1));
    return 0;
}
int l_equip(lua_State* L) {
    bool obj = lua_type(L, 1) == LUA_TNUMBER;
    Entity e = obj ? Obj(L, 1) : S(L)->Player();
    lua_pushboolean(L, S(L)->Equip(e, Str(L, obj ? 2 : 1)));
    return 1;
}
int l_win(lua_State* L) { S(L)->Win(GT(Str(L, 1))); return 0; }
int l_lose(lua_State* L) { S(L)->Lose(GT(Str(L, 1))); return 0; }
int l_objective(lua_State* L) { S(L)->hudObjective = Str(L, 1); return 0; }
int l_quest(lua_State* L) {   // quest("id", "start" | "step" | "done" | "fail")
    std::string id = Str(L, 1), what = Str(L, 2, "start");
    if (what == "start") S(L)->StartQuest(id);
    else if (what == "step") S(L)->AdvanceQuest(id);
    else if (what == "done") S(L)->CompleteQuest(id);
    else if (what == "fail") S(L)->FailQuest(id);
    lua_pushinteger(L, S(L)->QuestStatus(id));
    return 1;
}
int l_quest_step(lua_State* L) {   // quest_step("id") -> the step it is at (1 = the first), 0 when not started
    std::string id = Str(L, 1);
    lua_pushinteger(L, S(L)->QuestStatus(id) == 0 ? 0 : S(L)->QuestStep(id) + 1);
    return 1;
}
// shake(amount): the camera trembles (0.1 a tap, 0.5 a stomp, 1 an explosion)
int l_shake(lua_State* L) { S(L)->Shake(Num(L, 1, 0.3f)); return 0; }
// hitstop(seconds, scale): the world almost freezes for a blink of real time when a hit lands
int l_hitstop(lua_State* L) { S(L)->HoldTime(Num(L, 1, 0.05f), Num(L, 2, 0.05f)); return 0; }
// time_scale(scale, seconds): slow motion (a boss falls); it ends by itself after `seconds` of real time
int l_time_scale(lua_State* L) { S(L)->HoldTime(Num(L, 2, 1.0f), Num(L, 1, 0.3f)); return 0; }
// set_max_health(obj, n, fill): more (or less) health; fill = true (the default) also fills it up
int l_set_max_health(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& h = e.GetOrAdd<HealthComponent>();
    float n = std::max(1.0f, Num(L, 2, h.maxHp));
    bool fill = lua_isnoneornil(L, 3) ? true : lua_toboolean(L, 3);
    h.maxHp = n;
    h.hp = fill ? n : std::min(h.hp, n);
    return 0;
}
// ability(obj, "Name", target, angle): obj uses one of its abilities now, aimed at target (or straight ahead),
// turned `angle` degrees to the side (fans of shots). The script decides when: the cooldown is not checked.
int l_ability(lua_State* L) {
    Entity e = Obj(L, 1);
    std::string name = Str(L, 2);
    auto* c = e.Valid() ? e.TryGet<AbilitiesComponent>() : nullptr;
    if (!c) { lua_pushboolean(L, 0); return 1; }
    int idx = -1;
    for (int i = 0; i < (int)c->list.size(); ++i) if (c->list[i].name == name) { idx = i; break; }
    if (idx < 0) { luaL_error(L, "%s has no ability called \"%s\"", e.Get<TagComponent>().name.c_str(), name.c_str()); return 0; }
    if ((int)c->cooldown.size() <= idx) c->cooldown.resize(c->list.size(), 0.0f);
    c->cooldown[idx] = 0.0f;
    c->busy = 0.0f;
    glm::vec3 from = e.Transform().position;
    glm::vec3 dir;
    Entity target = lua_isnoneornil(L, 3) ? Entity{} : Obj(L, 3);
    if (target.Valid()) dir = target.Transform().position - from;
    else dir = glm::quat(glm::radians(e.Transform().rotation)) * glm::vec3(0, 0, 1);
    dir.y = 0.0f;
    if (glm::length(dir) < 1e-3f) dir = {0, 0, 1};
    float angle = Num(L, 4, 0.0f);
    if (angle != 0.0f) dir = glm::angleAxis(glm::radians(angle), glm::vec3(0, 1, 0)) * dir;
    lua_pushboolean(L, S(L)->UseAbilityToward(e, idx, glm::normalize(dir)));
    return 1;
}
int l_bake(lua_State* L) { S(L)->BakeNavigation(); return 0; }   // bake_navigation(): map the level again (a gate opened, a bridge fell)
int l_level(lua_State* L) { S(L)->game.nextScene = Str(L, 1); return 0; }   // level("levels/crypt.scene.json#Door")
int l_talk(lua_State* L) {   // talk("conversation id") with this object, or talk("id", obj)
    Entity e = lua_type(L, 2) == LUA_TNUMBER ? Obj(L, 2) : Self(L);
    S(L)->StartConversation(Str(L, 1), e);
    return 0;
}
int l_ground(lua_State* L) {   // ground(x, z): the height of the terrain there (nil when there is none)
    float h;
    if (!S(L)->TerrainHeight(Num(L, 1), Num(L, 2), h)) return 0;
    lua_pushnumber(L, h);
    return 1;
}
// the look of the level, by name: env("fogDensity"), set_env("fogDensity", 0.001)
float* EnvField(Scene& s, const std::string& n) {
    auto& e = s.environment;
    if (n == "fogDensity") return &e.fogDensity;
    if (n == "fogHeightFalloff") return &e.fogHeightFalloff;
    if (n == "timeOfDay") return &e.timeOfDay;
    if (n == "exposure") return &e.exposure;
    if (n == "saturation") return &e.saturation;
    if (n == "contrast") return &e.contrast;
    if (n == "temperature") return &e.temperature;
    if (n == "cloudCover") return &e.cloudCover;
    if (n == "sunIntensity") return &e.sunIntensity;
    if (n == "bloom") return &e.bloom;
    if (n == "godRays") return &e.godRays;
    if (n == "vignette") return &e.vignette;
    if (n == "styleAmount") return &e.styleAmount;
    if (n == "volumetric") return &e.volumetric;
    if (n == "windStrength") return &e.windStrength;
    return nullptr;
}
int l_env(lua_State* L) {
    float* f = EnvField(*S(L), Str(L, 1));
    if (!f) return 0;
    lua_pushnumber(L, *f);
    return 1;
}
int l_set_env(lua_State* L) {
    if (float* f = EnvField(*S(L), Str(L, 1))) *f = Num(L, 2);
    return 0;
}
int l_random(lua_State* L) {   // random() 0..1, random(a, b) a..b
    float r = (float)(std::rand() % 1000000) / 1000000.0f;
    if (lua_isnoneornil(L, 1)) lua_pushnumber(L, r);
    else lua_pushnumber(L, Num(L, 1) + (Num(L, 2, 1.0f) - Num(L, 1)) * r);
    return 1;
}

const luaL_Reg kApi[] = {
    {"log", l_log}, {"message", l_message}, {"self", l_self}, {"player", l_player}, {"find", l_find}, {"find_all", l_find_all},
    {"name", l_name}, {"tag", l_tag}, {"exists", l_exists}, {"position", l_position}, {"set_position", l_set_position}, {"move", l_move},
    {"rotation", l_rotation}, {"set_rotation", l_set_rotation}, {"rotate", l_rotate}, {"set_scale", l_set_scale},
    {"velocity", l_velocity}, {"set_velocity", l_set_velocity}, {"distance", l_distance}, {"key", l_key}, {"pressed", l_pressed},
    {"mouse", l_mouse}, {"time", l_time}, {"hour", l_hour}, {"score", l_score}, {"add_score", l_add_score}, {"give", l_give},
    {"take", l_take}, {"count", l_count}, {"stat", l_stat}, {"change_stat", l_change_stat}, {"set_stat", l_set_stat},
    {"hurt", l_hurt}, {"heal", l_heal}, {"health", l_health}, {"status", l_status}, {"cure", l_cure}, {"has_status", l_has_status},
    {"flag", l_flag}, {"set_flag", l_set_flag}, {"effect", l_effect}, {"sound", l_sound}, {"music", l_music}, {"copy", l_copy}, {"destroy", l_destroy},
    {"enable", l_enable}, {"color", l_color}, {"anim", l_anim}, {"brain", l_brain}, {"equip", l_equip}, {"win", l_win},
    {"lose", l_lose}, {"objective", l_objective}, {"quest", l_quest}, {"random", l_random}, {"talk", l_talk}, {"ground", l_ground}, {"quest_step", l_quest_step}, {"level", l_level}, {"bake_navigation", l_bake}, {"shake", l_shake}, {"hitstop", l_hitstop},
        {"time_scale", l_time_scale}, {"set_max_health", l_set_max_health}, {"ability", l_ability},
    {"env", l_env}, {"set_env", l_set_env}, {nullptr, nullptr}};

// stops scripts stuck in a loop
void Watchdog(lua_State* L, lua_Debug*) { luaL_error(L, "the script ran too long (an endless loop?)"); }

}   // namespace

const std::string& LuaError(const std::string& file) {
    static const std::string none;
    auto it = Errors().find(file);
    return it == Errors().end() ? none : it->second;
}

const char* kLuaTemplate =
    "-- %s: a script for Ember (Lua). Every function here is optional.\n"
    "-- The ember table talks to the game: see scripts/README.txt for everything it can do.\n"
    "\n"
    "local speed = 90   -- your own values\n"
    "\n"
    "function start()\n"
    "  ember.log(\"Hello from \" .. ember.name())\n"
    "end\n"
    "\n"
    "function update(dt)\n"
    "  ember.rotate(0, speed * dt, 0)   -- spin\n"
    "  if ember.distance() < 3 and ember.pressed(\"E\") then\n"
    "    ember.message(\"You found me!\")\n"
    "  end\n"
    "end\n"
    "\n"
    "function enter(other)\n"
    "  if other == ember.player() then ember.add_score(1) end\n"
    "end\n";

class LuaScript : public Script {
public:
    lua_State* L = nullptr;
    std::vector<std::pair<std::string, long long>> parts;   // files brought in with ember.include
    std::string file;
    long long stamp = 0;
    float check = 0.0f;
    bool started = false;

    ~LuaScript() override { Close(); }
    void Close() { if (L) { lua_close(L); L = nullptr; } }

    static long long Stamp(const std::string& path) {
        std::error_code ec;
        auto t = std::filesystem::last_write_time(AssetPath(path), ec);
        return ec ? 0 : (long long)t.time_since_epoch().count();
    }
    void Fail(const std::string& what) {
        Errors()[file] = what;
        EMBER_ERROR("Lua %s: %s", file.c_str(), what.c_str());
    }
    bool Call(const char* fn, int nargs = 0) {   // arguments already pushed
        if (!L) return false;
        lua_getglobal(L, fn);
        if (!lua_isfunction(L, -1)) { lua_pop(L, 1 + nargs); return false; }
        if (nargs) lua_insert(L, -1 - nargs);
        lua_sethook(L, Watchdog, LUA_MASKCOUNT, 20000000);
        int r = lua_pcall(L, nargs, 0, 0);
        lua_sethook(L, nullptr, 0, 0);
        if (r != LUA_OK) {
            Fail(lua_tostring(L, -1) ? lua_tostring(L, -1) : "error");
            lua_pop(L, 1);
            Close();   // a broken script stops until the file is saved again
            return false;
        }
        return true;
    }
    // include("scripts/other.lua"): runs another file in this same script (big games split in several files)
    static int Include(lua_State* L) {
        auto* me = static_cast<LuaScript*>(lua_touserdata(L, lua_upvalueindex(1)));
        std::string path = luaL_checkstring(L, 1), code;
        if (path.find("..") != std::string::npos || !ReadTextFile(AssetPath(path), code)) return luaL_error(L, "can't read %s", path.c_str());
        me->parts.push_back({path, Stamp(path)});
        if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + path).c_str()) != LUA_OK) return lua_error(L);
        lua_call(L, 0, 0);
        return 0;
    }
    void Load() {
        Close();
        parts.clear();
        file = PS("file");
        stamp = Stamp(file);
        Errors().erase(file);
        if (file.empty()) return;
        std::string code;
        if (!ReadTextFile(AssetPath(file), code)) { Fail("can't read the file"); return; }
        L = luaL_newstate();
        // a safe set of libraries: no files, no programs
        luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
        luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
        luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
        luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
        luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
        luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
        lua_pop(L, 6);
        for (const char* unsafe : {"dofile", "loadfile", "load", "require", "collectgarbage"}) { lua_pushnil(L); lua_setglobal(L, unsafe); }
        lua_newtable(L);
        lua_pushlightuserdata(L, &World());
        luaL_setfuncs(L, kApi, 1);
        RegisterLuaGame(L, &World());
        lua_pushlightuserdata(L, this);
        lua_pushcclosure(L, Include, 1);
        lua_setfield(L, -2, "include");
        lua_setglobal(L, "ember");
        lua_pushinteger(L, (lua_Integer)(uint32_t)entity.Handle());
        lua_setfield(L, LUA_REGISTRYINDEX, "ember_self");
        lua_sethook(L, Watchdog, LUA_MASKCOUNT, 20000000);
        int r = luaL_loadbuffer(L, code.data(), code.size(), ("@" + file).c_str());
        if (r == LUA_OK) r = lua_pcall(L, 0, 0, 0);
        lua_sethook(L, nullptr, 0, 0);
        if (r != LUA_OK) { Fail(lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"); Close(); return; }
        Call("start");
        if (!PS("prompt").empty()) {
            auto& ic = entity.GetOrAdd<InteractableComponent>();
            if (ic.actions.empty()) { InteractionDef d; d.name = PS("prompt"); ic.actions.push_back(d); }
        }
    }
    void OnCreate() override { Load(); }
    void OnUpdate(float dt) override {
        if ((check -= dt) <= 0.0f) {   // saved the file? run the new one
            check = 0.5f;
            bool changed = PS("file") != file || Stamp(PS("file")) != stamp;
            for (auto& [p, t] : parts) if (Stamp(p) != t) changed = true;
            if (changed) Load();
        }
        if (!L) return;
        lua_pushnumber(L, dt);
        Call("update", 1);
    }
    void OnGui(GuiPainter& g) override {   // gui(): draw on the screen with the ui table
        if (!L) return;
        SetLuaPainter(&g);
        Call("gui");
        SetLuaPainter(nullptr);
    }
    void OnCollision(Entity other) override { if (L) { Push(L, other); Call("touch", 1); } }
    void OnTrigger(Entity other) override { if (L) { Push(L, other); Call("enter", 1); } }
    void OnDeath() override { Call("death"); }
    void OnInteract(Entity user, const std::string& action) override {   // someone pressed E here (or a character used it)
        if (!L) return;
        Push(L, user);
        lua_pushstring(L, action.c_str());
        Call("interact", 2);
    }
};
EMBER_BEHAVIOUR(LuaScript,
    BehaviourInfo("Lua script", "Logic", "Runs a script you write in Lua: start(), update(dt), touch(other), enter(other), death(), "
                  "interact(), with the ember table to move things, give items, hurt, talk... It reloads when you save the file.", "code")
        .Text("file", "Script file", "", "A .lua file in the scripts folder", ParamType::Script)
        .Text("prompt", "Prompt (E)", "", "When set, the player can press E here and the script's interact() runs"))

}   // namespace ember::game
