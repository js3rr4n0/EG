// More of the `ember` table (4.1): what a whole game written in Lua needs. Making objects from tables, holding things
// with bones, playing clips, looping sounds, reading data files, saving progress, and drawing on the screen with `ui`.
#include "Common.h"
#include "Lua.h"

#include "ember/Assets.h"
#include "ember/Core.h"
#include "ember/GameText.h"
#include "ember/Serializer.h"

#include <nlohmann/json.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace ember { int KeyFromName(std::string k); }   // engine/src/Gameplay.cpp

namespace ember::game {
namespace {
using json = nlohmann::json;

GuiPainter* g_gui = nullptr;

Scene* S(lua_State* L) { return static_cast<Scene*>(lua_touserdata(L, lua_upvalueindex(1))); }
Entity Obj(lua_State* L, int i) {
    if (lua_isnoneornil(L, i)) {
        lua_getfield(L, LUA_REGISTRYINDEX, "ember_self");
        auto id = (entt::entity)(uint32_t)lua_tointeger(L, -1);
        lua_pop(L, 1);
        return Entity(id, S(L));
    }
    return Entity((entt::entity)(uint32_t)luaL_checkinteger(L, i), S(L));
}
int Push(lua_State* L, Entity e) {
    if (e.Valid()) lua_pushinteger(L, (lua_Integer)(uint32_t)e.Handle()); else lua_pushnil(L);
    return 1;
}
std::string Str(lua_State* L, int i, const char* def = "") { return lua_isnoneornil(L, i) ? def : luaL_checkstring(L, i); }
float Num(lua_State* L, int i, float def = 0.0f) { return lua_isnoneornil(L, i) ? def : (float)luaL_checknumber(L, i); }
bool Bool(lua_State* L, int i, bool def) { return lua_isnoneornil(L, i) ? def : (bool)lua_toboolean(L, i); }
glm::vec4 Color(lua_State* L, int i, glm::vec4 def = glm::vec4(1.0f)) {   // {r, g, b, a}
    if (!lua_istable(L, i)) return def;
    glm::vec4 c = def;
    for (int k = 0; k < 4; ++k) {
        lua_rawgeti(L, i, k + 1);
        if (lua_isnumber(L, -1)) c[k] = (float)lua_tonumber(L, -1); else if (k == 3) c[k] = 1.0f;
        lua_pop(L, 1);
    }
    return c;
}

// ------------------------------------------------------------ tables <-> JSON ---
void PushJson(lua_State* L, const json& j) {
    luaL_checkstack(L, 4, "data too deep");
    if (j.is_object()) {
        lua_createtable(L, 0, (int)j.size());
        for (auto& [k, v] : j.items()) { PushJson(L, v); lua_setfield(L, -2, k.c_str()); }
    } else if (j.is_array()) {
        lua_createtable(L, (int)j.size(), 0);
        for (size_t i = 0; i < j.size(); ++i) { PushJson(L, j[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); }
    } else if (j.is_string()) lua_pushstring(L, j.get<std::string>().c_str());
    else if (j.is_boolean()) lua_pushboolean(L, j.get<bool>());
    else if (j.is_number_integer()) lua_pushinteger(L, j.get<lua_Integer>());
    else if (j.is_number()) lua_pushnumber(L, j.get<double>());
    else lua_pushnil(L);
}
json ToJson(lua_State* L, int i, int depth = 0) {
    if (depth > 24) luaL_error(L, "the table is too deep (does it contain itself?)");
    i = lua_absindex(L, i);
    switch (lua_type(L, i)) {
        case LUA_TBOOLEAN: return (bool)lua_toboolean(L, i);
        case LUA_TNUMBER: if (lua_isinteger(L, i)) return (long long)lua_tointeger(L, i); return lua_tonumber(L, i);
        case LUA_TSTRING: return std::string(lua_tostring(L, i));
        case LUA_TTABLE: {
            lua_Integer n = (lua_Integer)lua_rawlen(L, i);
            bool list = n > 0;
            if (list) {
                json a = json::array();
                for (lua_Integer k = 1; k <= n; ++k) { lua_rawgeti(L, i, k); a.push_back(ToJson(L, -1, depth + 1)); lua_pop(L, 1); }
                return a;
            }
            json o = json::object();
            lua_pushnil(L);
            while (lua_next(L, i)) {
                std::string key;
                if (lua_type(L, -2) == LUA_TSTRING) key = lua_tostring(L, -2);
                else if (lua_isinteger(L, -2)) key = std::to_string(lua_tointeger(L, -2));
                if (!key.empty() && !lua_isfunction(L, -1)) o[key] = ToJson(L, -1, depth + 1);
                lua_pop(L, 1);
            }
            return o;
        }
        default: return nullptr;
    }
}
bool Inside(const std::string& p) { return !p.empty() && p.find("..") == std::string::npos && p[0] != '/' && p.find(':') == std::string::npos; }

int l_data(lua_State* L) {   // data("data/nights.json") -> a table (nil when there is no such file)
    std::string path = Str(L, 1), text;
    if (!Inside(path) || !ReadTextFile(AssetPath(path), text)) return 0;
    json j = json::parse(text, nullptr, false, true);
    if (j.is_discarded()) { luaL_error(L, "%s is not valid JSON", path.c_str()); return 0; }
    PushJson(L, j);
    return 1;
}
std::string SaveFile(const std::string& slot) {
    std::string s;
    for (char c : slot) s += (std::isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_';
    return "saves/" + (s.empty() ? std::string("game") : s) + ".data.json";
}
int l_save(lua_State* L) {   // save("progress", table)
    std::string file = SaveFile(Str(L, 1));
    luaL_checktype(L, 2, LUA_TTABLE);
    std::string text = ToJson(L, 2).dump(1);
    std::error_code ec;
    std::filesystem::create_directories("saves", ec);
    {   // written next to it first: a power cut can't leave half a save
        std::ofstream out(file + ".tmp", std::ios::binary);
        out << text;
        if (!out) { lua_pushboolean(L, 0); return 1; }
    }
    std::filesystem::rename(file + ".tmp", file, ec);
    lua_pushboolean(L, !ec);
    return 1;
}
int l_load(lua_State* L) {   // load("progress") -> the table saved, or nil
    std::ifstream in(SaveFile(Str(L, 1)), std::ios::binary);
    if (!in) return 0;
    json j = json::parse(std::string((std::istreambuf_iterator<char>(in)), {}), nullptr, false);
    if (j.is_discarded()) return 0;
    PushJson(L, j);
    return 1;
}
int l_delete_save(lua_State* L) { std::error_code ec; std::filesystem::remove(SaveFile(Str(L, 1)), ec); return 0; }

// ------------------------------------------------------------------ objects ---
int l_create(lua_State* L) {   // create{name=, position={x,y,z}, rotation=, scale=, mesh="...", any component as in a scene file}
    luaL_checktype(L, 1, LUA_TTABLE);
    json t = ToJson(L, 1), e = json::object();
    json tf = {{"position", {0, 0, 0}}, {"rotation", {0, 0, 0}}, {"scale", {1, 1, 1}}};
    for (auto& [k, v] : t.items()) {
        if (k == "position" || k == "rotation") tf[k] = v;
        else if (k == "scale") tf[k] = v.is_number() ? json{v, v, v} : v;
        else if (k == "mesh") e["meshRenderer"]["mesh"] = v;
        else if (k == "front" || k == "hide" || k == "color" || k == "emissive" || k == "surface") e["meshRenderer"][k] = v;
        else if (k == "clip") e["animator"] = {{"clip", v}, {"loop", true}, {"inPlace", false}};
        else e[k] = v;
    }
    if (e.contains("animator") && !e["animator"].contains("inPlace")) e["animator"]["inPlace"] = false;
    if (!e.contains("name")) e["name"] = "Object";
    e["transform"] = tf;
    Entity made;
    try { made = SceneSerializer::EntityFromString(*S(L), e.dump()); }
    catch (const std::exception& ex) { return luaL_error(L, "create: %s", ex.what()); }
    if (made.Valid() && t.contains("position")) made.Transform().position = {tf["position"][0].get<float>(), tf["position"][1].get<float>(), tf["position"][2].get<float>()};
    return Push(L, made);
}
int l_set_mesh(lua_State* L) { Entity e = Obj(L, 1); if (e.Valid()) e.GetOrAdd<MeshRendererComponent>().mesh = Str(L, 2); return 0; }
int l_preload(lua_State* L) { lua_pushboolean(L, Assets::GetModel(Str(L, 1)) != nullptr); return 1; }
int l_hide_parts(lua_State* L) {   // hide_parts(o, {"Flame", "Beam"}); {} shows everything
    Entity e = Obj(L, 1);
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return 0;
    mr->hiddenParts.clear();
    if (lua_istable(L, 2))
        for (lua_Integer k = 1, n = (lua_Integer)lua_rawlen(L, 2); k <= n; ++k) {
            lua_rawgeti(L, 2, k);
            if (lua_isstring(L, -1)) mr->hiddenParts.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    return 0;
}
int l_glow(lua_State* L) {   // glow(o, r, g, b): light of its own (0, 0, 0 = none)
    Entity e = Obj(L, 1);
    if (auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) mr->emissive = {Num(L, 2), Num(L, 3), Num(L, 4)};
    return 0;
}
int l_emit(lua_State* L) {   // emit(o, 6): what the model itself gives off, times this (0 = switched off)
    Entity e = Obj(L, 1);
    if (auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) mr->emit = Num(L, 2, 1.0f);
    return 0;
}
int l_part(lua_State* L) {   // part(o, "Dress", r, g, b, emit, roughness): the look of one part. part(o) gives them all back
    Entity e = Obj(L, 1);
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return 0;
    if (lua_isnoneornil(L, 2)) { mr->looks.clear(); return 0; }
    std::string name = Str(L, 2);
    auto it = std::find_if(mr->looks.begin(), mr->looks.end(), [&](auto& k) { return k.part == name; });
    if (it == mr->looks.end()) { mr->looks.push_back({name}); it = mr->looks.end() - 1; }
    if (!lua_isnoneornil(L, 3)) it->color = {Num(L, 3), Num(L, 4), Num(L, 5)};
    it->emit = Num(L, 6, it->emit);
    it->rough = Num(L, 7, it->rough);
    return 0;
}
int l_active(lua_State* L) { Entity e = Obj(L, 1); lua_pushboolean(L, e.Valid() && e.Get<TagComponent>().active); return 1; }
int l_scale(lua_State* L) { Entity e = Obj(L, 1); if (!e.Valid()) return 0; auto s = e.Transform().scale; lua_pushnumber(L, s.x); lua_pushnumber(L, s.y); lua_pushnumber(L, s.z); return 3; }
int l_attach(lua_State* L) {   // attach(o, "Arms", "Hand", ox, oy, oz, rx, ry, rz, scale)
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& a = e.GetOrAdd<AttachComponent>();
    a.to = Str(L, 2); a.bone = Str(L, 3);
    a.offset = {Num(L, 4), Num(L, 5), Num(L, 6)};
    a.rotation = {Num(L, 7), Num(L, 8), Num(L, 9)};
    a.scale = Num(L, 10, 1.0f);
    return 0;
}
int l_detach(lua_State* L) { Entity e = Obj(L, 1); if (e.Valid() && e.Has<AttachComponent>()) e.Remove<AttachComponent>(); return 0; }
int l_play(lua_State* L) {   // play(o, "Clip", loop, speed, start, blend): from `start` seconds
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& an = e.GetOrAdd<AnimatorComponent>();
    std::string clip = Str(L, 2);
    bool again = an.currentClip == clip;
    an.clip = clip;
    an.loop = Bool(L, 3, false);
    an.speed = Num(L, 4, 1.0f);
    an.inPlace = false;
    an.playing = true;
    an.blendTime = Num(L, 6, 0.15f);
    if (again || !lua_isnoneornil(L, 5)) {
        an.currentClip = clip; an.prevClip.clear(); an.blend = 1.0f;
        an.time = Num(L, 5, 0.0f);
    }
    return 0;
}
int l_anim_time(lua_State* L) {   // anim_time(o) -> seconds into the clip, its length
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto i = S(L)->Animation(e);
    lua_pushnumber(L, i.time); lua_pushnumber(L, i.duration);
    return 2;
}
int l_pause_anim(lua_State* L) { Entity e = Obj(L, 1); if (auto* a = e.Valid() ? e.TryGet<AnimatorComponent>() : nullptr) a->playing = !Bool(L, 2, true); return 0; }
int l_set_anim_time(lua_State* L) { Entity e = Obj(L, 1); if (auto* a = e.Valid() ? e.TryGet<AnimatorComponent>() : nullptr) a->time = Num(L, 2); return 0; }
int l_text_on(lua_State* L) {   // text_on(o, first, second, third): words written on it (the "Text written on it" behaviour)
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& sc = e.GetOrAdd<ScriptComponent>();
    BehaviourSlot* slot = nullptr;
    for (auto& s : sc.slots) if (s.type == "TextOnObject") slot = &s;
    if (!slot) slot = &sc.Add("TextOnObject");
    slot->params.text["text"] = Str(L, 2);
    slot->params.text["title"] = Str(L, 3);
    slot->params.text["message"] = Str(L, 4);
    return 0;
}
int l_param(lua_State* L) {   // param(o, "Behaviour", "name", value): a behaviour's setting while playing
    Entity e = Obj(L, 1);
    auto* sc = e.Valid() ? e.TryGet<ScriptComponent>() : nullptr;
    if (!sc) return 0;
    std::string name = Str(L, 2), key = Str(L, 3);
    for (auto& s : sc->slots)
        if (s.type == name) {
            if (lua_type(L, 4) == LUA_TSTRING) s.params.text[key] = lua_tostring(L, 4);
            else s.params.num[key] = lua_isboolean(L, 4) ? (lua_toboolean(L, 4) ? 1.0f : 0.0f) : Num(L, 4);
        }
    return 0;
}
int l_light(lua_State* L) {   // light(o, intensity, r, g, b, range, cone)
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& p = e.GetOrAdd<PointLightComponent>();
    p.intensity = Num(L, 2, p.intensity);
    if (!lua_isnoneornil(L, 5)) p.color = {Num(L, 3), Num(L, 4), Num(L, 5)};
    if (!lua_isnoneornil(L, 6)) p.range = Num(L, 6);
    if (!lua_isnoneornil(L, 7)) p.cone = Num(L, 7);
    return 0;
}
int l_bone(lua_State* L) {   // bone(o, "Hand") -> x, y, z, pitch, yaw, roll in the world
    Entity e = Obj(L, 1);
    glm::mat4 m;
    if (!e.Valid() || !S(L)->BoneWorld(e, Str(L, 2), m)) return 0;
    TransformComponent t;
    SetFromMatrix(t, m);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, t.position[i]);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, t.rotation[i]);
    return 6;
}

// ------------------------------------------------- what happens to one object ---
ObjectWear* Wear(Entity e) {
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return nullptr;
    if (!mr->wear) mr->wear = std::make_shared<ObjectWear>();
    return mr->wear.get();
}
int l_mark(lua_State* L) {   // mark(o, x, y, z, radius, "water"|"burn"|"oil"|"mud"|"ink"|"blood", strength, embers) in the model's own space -> number of the mark
    ObjectWear* w = Wear(Obj(L, 1));
    if (!w) return 0;
    std::string k = Str(L, 6, "water");
    float kind = k == "burn" ? 1.0f : k == "oil" ? 2.0f : k == "mud" ? 3.0f : k == "ink" ? 4.0f : k == "blood" ? 5.0f : 0.0f;
    glm::vec3 p(Num(L, 2), Num(L, 3), Num(L, 4));
    float r = Num(L, 5, 0.05f), s = Num(L, 7, 1.0f), heat = Num(L, 8, 0.0f);
    int at = -1;
    for (size_t i = 0; i < w->marks.size(); ++i)   // near one of the same kind: that one grows
        if (w->markInfo[i].x == kind && glm::distance(glm::vec3(w->marks[i]), p) < w->marks[i].w * 0.45f) at = (int)i;
    if (at < 0 && (int)w->marks.size() >= ObjectWear::kMarks) {
        float best = 1e9f;
        for (size_t i = 0; i < w->marks.size(); ++i) if (float d = glm::distance(glm::vec3(w->marks[i]), p); w->markInfo[i].x == kind && d < best) { best = d; at = (int)i; }
        if (at < 0) return 0;
    }
    if (at >= 0) {
        w->marks[at].w = std::min(w->marks[at].w + r * 0.12f, std::max(r * 2.2f, w->marks[at].w));
        w->markInfo[at].y = std::min(1.0f, std::max(w->markInfo[at].y, s) + 0.03f);
        w->markInfo[at].w = std::max(w->markInfo[at].w, heat);
    } else {
        w->marks.push_back(glm::vec4(p, r));
        w->markInfo.push_back({kind, s, (float)w->marks.size() * 3.7f, heat});
        at = (int)w->marks.size() - 1;
    }
    lua_pushinteger(L, at + 1);
    return 1;
}
int l_cool(lua_State* L) {   // cool(o, amount): embers go out; water where it burns puts it out
    if (ObjectWear* w = Wear(Obj(L, 1))) for (auto& m : w->markInfo) m.w = std::max(0.0f, m.w - Num(L, 2, 0.01f));
    return 0;
}
int l_dent(lua_State* L) {   // dent(o, x, y, z, px, py, pz, radius): the cardboard goes in by (px, py, pz)
    ObjectWear* w = Wear(Obj(L, 1));
    if (!w) return 0;
    glm::vec4 c(Num(L, 2), Num(L, 3), Num(L, 4), Num(L, 8, 0.1f)), p(Num(L, 5), Num(L, 6), Num(L, 7), 0.0f);
    if ((int)w->dents.size() >= ObjectWear::kDents) { w->dents.erase(w->dents.begin()); w->push.erase(w->push.begin()); }
    w->dents.push_back(c);
    w->push.push_back(p);
    Renderer::RefreshLampShadows();
    return 0;
}
int l_crush(lua_State* L) { if (ObjectWear* w = Wear(Obj(L, 1))) w->crush = glm::clamp(Num(L, 2), 0.0f, 1.0f); Renderer::RefreshLampShadows(); return 0; }   // crush(o, 0..1)
int l_burnt(lua_State* L) { if (ObjectWear* w = Wear(Obj(L, 1))) w->burnt = glm::clamp(Num(L, 2), -1.0f, 1.0f); return 0; }     // burnt(o, 0..1): all of it, from a few black spots to charcoal; below 0 it burnt long ago: no embers
int l_soaked(lua_State* L) { if (ObjectWear* w = Wear(Obj(L, 1))) w->soaked = glm::clamp(Num(L, 2), 0.0f, 1.0f); return 0; }   // soaked(o, 0..1)
int l_stick(lua_State* L) {   // stick(o, "canvas:name", x, y, z, "front"|"top"|"back", width, height, v0, v1): a label on the object
    ObjectWear* w = Wear(Obj(L, 1));
    if (!w) return 0;
    w->labelTexture = Assets::GetTexture(Str(L, 2)).get();
    std::string side = Str(L, 6, "front");
    if ((int)w->labels.size() >= ObjectWear::kLabels) { w->labels.erase(w->labels.begin()); w->labelSize.erase(w->labelSize.begin()); }
    w->labels.push_back({Num(L, 3), Num(L, 4), Num(L, 5), side == "top" ? 1.0f : side == "back" ? 2.0f : 0.0f});
    w->labelSize.push_back({Num(L, 7, 0.1f) * 0.5f, Num(L, 8, 0.1f) * 0.5f, Num(L, 9, 0.0f), Num(L, 10, 1.0f)});
    return 0;
}
int l_tape(lua_State* L) {   // tape(o, ax,ay,az, bx,by,bz, nx,ny,nz, half width, index, depth) -> index: a strip of tape from a to b on the side that looks to n; with an index that strip changes; tape(o, nil, index) takes it off
    ObjectWear* w = Wear(Obj(L, 1));
    if (!w) return 0;
    if (lua_isnoneornil(L, 2)) {
        int i = (int)Num(L, 3) - 1;
        if (i >= 0 && i < (int)w->tapeA.size()) { w->tapeA.erase(w->tapeA.begin() + i); w->tapeB.erase(w->tapeB.begin() + i); w->tapeN.erase(w->tapeN.begin() + i); }
        return 0;
    }
    glm::vec4 a(Num(L, 2), Num(L, 3), Num(L, 4), Num(L, 11, 0.024f)), b(Num(L, 5), Num(L, 6), Num(L, 7), 0.0f), n(Num(L, 8), Num(L, 9), Num(L, 10), Num(L, 13, 0.02f));
    int i = (int)Num(L, 12, 0.0f) - 1;
    if (i < 0 || i >= (int)w->tapeA.size()) {
        if ((int)w->tapeA.size() >= ObjectWear::kTapes) { w->tapeA.erase(w->tapeA.begin()); w->tapeB.erase(w->tapeB.begin()); w->tapeN.erase(w->tapeN.begin()); }
        w->tapeA.push_back(a); w->tapeB.push_back(b); w->tapeN.push_back(n);
        i = (int)w->tapeA.size() - 1;
    }
    b.w = w->tapeB[i].w != 0.0f ? w->tapeB[i].w : 1.0f + (float)(std::rand() % 997);
    w->tapeA[i] = a; w->tapeB[i] = b; w->tapeN[i] = n;
    lua_pushinteger(L, i + 1);
    return 1;
}
int l_clear_wear(lua_State* L) { Entity e = Obj(L, 1); if (auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) mr->wear.reset(); return 0; }
int l_skin_part(lua_State* L) {   // skin_part(o, "Screen", "canvas:crt", glow): a picture on one part ("" takes it off)
    Entity e = Obj(L, 1);
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return 0;
    std::string part = Str(L, 2), tex = Str(L, 3);
    mr->partSkins.erase(std::remove_if(mr->partSkins.begin(), mr->partSkins.end(), [&](auto& p) { return p.part == part; }), mr->partSkins.end());
    if (!tex.empty()) mr->partSkins.push_back({part, tex, Num(L, 4)});
    return 0;
}
int l_turn_part(lua_State* L) {   // turn_part(o, "Needle", rx, ry, rz): degrees around the model's axes
    Entity e = Obj(L, 1);
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return 0;
    std::string part = Str(L, 2);
    if (lua_isnoneornil(L, 3)) { auto& v = mr->partTurns; v.erase(std::remove_if(v.begin(), v.end(), [&](auto& p) { return p.part == part; }), v.end()); return 0; }   // without numbers: the animation moves it again
    for (auto& p : mr->partTurns) if (p.part == part) { p.turn = {Num(L, 3), Num(L, 4), Num(L, 5)}; return 0; }
    mr->partTurns.push_back({part, {Num(L, 3), Num(L, 4), Num(L, 5)}});
    return 0;
}
int l_tint(lua_State* L) { Entity e = Obj(L, 1); if (auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) mr->color = {Num(L, 2, 1), Num(L, 3, 1), Num(L, 4, 1), Num(L, 5, 1)}; return 0; }
int l_to_local(lua_State* L) {   // to_local(o, x, y, z, direction?) -> the same point (or direction) in the object's own space
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    glm::vec3 p = glm::vec3(glm::inverse(e.Transform().Matrix()) * glm::vec4(Num(L, 2), Num(L, 3), Num(L, 4), Bool(L, 5, false) ? 0.0f : 1.0f));
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, p[i]);
    return 3;
}
int l_to_world(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    glm::vec3 p = glm::vec3(e.Transform().Matrix() * glm::vec4(Num(L, 2), Num(L, 3), Num(L, 4), Bool(L, 5, false) ? 0.0f : 1.0f));
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, p[i]);
    return 3;
}
int l_spin(lua_State* L) {   // spin(o, degreesRight, degreesUp): turns it as seen by the camera (looking at something in the hand)
    Entity e = Obj(L, 1), c = S(L)->PrimaryCamera();
    if (!e.Valid() || !c.Valid()) return 0;
    glm::quat cam(glm::radians(c.Transform().rotation)), q(glm::radians(e.Transform().rotation));
    q = glm::angleAxis(glm::radians(Num(L, 2)), cam * glm::vec3(0, 1, 0)) * glm::angleAxis(glm::radians(Num(L, 3)), cam * glm::vec3(1, 0, 0)) * q;
    e.Transform().rotation = glm::degrees(glm::eulerAngles(glm::normalize(q)));
    return 0;
}
int l_rotation_to(lua_State* L) {   // rotation_to(rx,ry,rz, tx,ty,tz, k) -> the turn between two rotations, the short way
    glm::quat a(glm::radians(glm::vec3(Num(L, 1), Num(L, 2), Num(L, 3)))), b(glm::radians(glm::vec3(Num(L, 4), Num(L, 5), Num(L, 6))));
    glm::vec3 r = glm::degrees(glm::eulerAngles(glm::slerp(a, b, glm::clamp(Num(L, 7), 0.0f, 1.0f))));
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, r[i]);
    return 3;
}
int l_size(lua_State* L) {   // size("models/box.glb") -> low x, y, z, high x, y, z
    Model* m = Assets::GetModel(Str(L, 1));
    if (!m) return 0;
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, m->boundsMin[i]);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, m->boundsMax[i]);
    return 6;
}
int l_on_screen(lua_State* L) {   // on_screen(x, y, z) -> where that point is on the screen in ui units (1080 tall), nil behind the camera
    Entity c = S(L)->PrimaryCamera();
    auto* cc = c.Valid() ? c.TryGet<CameraComponent>() : nullptr;
    if (!cc) return 0;
    glm::vec3 p = glm::inverse(glm::quat(glm::radians(c.Transform().rotation))) * (glm::vec3(Num(L, 1), Num(L, 2), Num(L, 3)) - c.Transform().position);
    if (p.z > -0.02f) return 0;
    float fov = Renderer::Settings().fov > 1.0f ? Renderer::Settings().fov : cc->fov;
    float f = 540.0f / std::tan(glm::radians(fov) * 0.5f), w = Num(L, 4, 1920.0f);
    lua_pushnumber(L, w * 0.5f + p.x / -p.z * f);
    lua_pushnumber(L, 540.0f - p.y / -p.z * f);
    return 2;
}
int l_rim(lua_State* L) { Entity e = Obj(L, 1); if (auto* m = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) { m->rim = Num(L, 2); if (!lua_isnoneornil(L, 5)) m->rimColor = {Num(L, 3), Num(L, 4), Num(L, 5)}; } return 0; }
int l_shadows(lua_State* L) { Entity e = Obj(L, 1); if (auto* m = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) m->castShadows = Bool(L, 2, true); return 0; }
int l_held(lua_State* L) { lua_pushboolean(L, Input::MouseDown((int)Num(L, 1, 0))); return 1; }   // held(0): a mouse button is down
int l_head(lua_State* L) {   // head(x, y, z, pitch, yaw, roll): moves the head a little on top of the player's camera (steps, breathing)
    auto& g = S(L)->game;
    g.cameraOffset = {Num(L, 1), Num(L, 2), Num(L, 3)};
    g.cameraTilt = {Num(L, 4), Num(L, 5), Num(L, 6)};
    return 0;
}

// ------------------------------------------------------- the camera and the player ---
int l_camera(lua_State* L) {   // camera() -> x, y, z, pitch, yaw, roll
    Entity c = S(L)->PrimaryCamera();
    if (!c.Valid()) return 0;
    auto& t = c.Transform();
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, t.position[i]);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, t.rotation[i]);
    return 6;
}
int l_set_camera(lua_State* L) {   // set_camera(x, y, z, pitch, yaw, roll) takes the camera; set_camera() gives it back
    Entity c = S(L)->PrimaryCamera();
    bool take = !lua_isnoneornil(L, 1);
    S(L)->game.scriptCamera = take;
    if (take && c.Valid()) {
        c.Transform().position = {Num(L, 1), Num(L, 2), Num(L, 3)};
        c.Transform().rotation = {Num(L, 4), Num(L, 5), Num(L, 6)};
    }
    return 0;
}
int l_fov(lua_State* L) {
    Entity c = S(L)->PrimaryCamera();
    auto* cc = c.Valid() ? c.TryGet<CameraComponent>() : nullptr;
    if (!cc) return 0;
    if (!lua_isnoneornil(L, 1)) cc->fov = Num(L, 1);
    lua_pushnumber(L, cc->fov);
    return 1;
}
int l_forward(lua_State* L) {   // where the camera looks: x, y, z
    Entity c = S(L)->PrimaryCamera();
    glm::vec3 d = c.Valid() ? glm::quat(glm::radians(c.Transform().rotation)) * glm::vec3(0, 0, -1) : glm::vec3(0, 0, -1);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, d[i]);
    return 3;
}
int l_set_look(lua_State* L) { auto& g = S(L)->game; g.look = {Num(L, 1), Num(L, 2)}; g.lookSet = true; return 0; }   // set_look(yaw, pitch)
int l_freeze(lua_State* L) { S(L)->game.freeze = Bool(L, 1, true); return 0; }
int l_crouching(lua_State* L) { lua_pushboolean(L, S(L)->game.crouched); return 1; }
int l_free_mouse(lua_State* L) { S(L)->game.freeMouse = Bool(L, 1, true); return 0; }
int l_own_menus(lua_State* L) { S(L)->game.scriptMenus = Bool(L, 1, true); return 0; }
int l_quit(lua_State* L) { S(L)->game.quit = true; return 0; }
int l_settings(lua_State* L) { S(L)->game.openSettings = true; return 0; }
int l_mouse_delta(lua_State* L) { auto d = Input::MouseDelta(); lua_pushnumber(L, d.x); lua_pushnumber(L, d.y); return 2; }
int l_clicked(lua_State* L) { lua_pushboolean(L, Input::MousePressed((int)Num(L, 1, 0))); return 1; }
int l_touch_screen(lua_State* L) { lua_pushboolean(L, Input::TouchDevice()); return 1; }   // a phone: draw buttons with ui.touch()
int l_scroll(lua_State* L) { lua_pushnumber(L, Input::ScrollDelta()); return 1; }
int l_language(lua_State* L) { lua_pushstring(L, GameLanguage().c_str()); return 1; }
int l_stats(lua_State* L) {   // stats() -> memory in MB, pictures on the graphics card in MB, objects drawn
    lua_pushnumber(L, ProcessMemoryMB()); lua_pushnumber(L, Texture::VideoMemory() / 1048576.0); lua_pushinteger(L, Renderer::LastStats().instances);
    return 3;
}

int l_camera_bone(lua_State* L) {   // camera_bone(o, "Camera", 0..1): the camera goes from the player's eyes to that bone; camera_bone() lets go
    auto& g = S(L)->game;
    if (lua_isnoneornil(L, 1)) { g.cameraBlend = 0.0f; g.cameraFrom = entt::null; return 0; }
    g.cameraFrom = Obj(L, 1).Handle();
    g.cameraBone = Str(L, 2);
    g.cameraBlend = Num(L, 3, 1.0f);
    return 0;
}
int l_hold_by(lua_State* L) { Entity e = Obj(L, 1); if (e.Valid()) e.GetOrAdd<AttachComponent>().own = Str(L, 2); return 0; }   // hold_by(o, "Camera"): after attach(), which of its own bones lands on the target
// reach(o, "Hand", {to="Cam", at={x,y,z}, turn={w,x,y,z}, weight=1, shoulder={x,y,z}, elbow={x,y,z}, upper="Arm", lower="Forearm", stretch=1.2}):
// the hand goes to that place (in the space of "to", or the world) and the arm follows; reach(o, "Hand") lets go
int l_reach(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    std::string hand = Str(L, 2);
    if (!lua_istable(L, 3)) { if (auto* r = e.TryGet<ReachComponent>()) { if (hand.empty()) r->hands.clear(); else r->hands.erase(hand); } return 0; }
    ArmReach g;
    auto list = [&](const char* key, float* out, int n) {
        bool ok = lua_getfield(L, 3, key) == LUA_TTABLE;
        if (ok) for (int i = 0; i < n; ++i) { lua_rawgeti(L, -1, i + 1); out[i] = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
        lua_pop(L, 1);
        return ok;
    };
    auto word = [&](const char* key, std::string& out) { if (lua_getfield(L, 3, key) == LUA_TSTRING) out = lua_tostring(L, -1); lua_pop(L, 1); };
    auto num = [&](const char* key, float& out) { if (lua_getfield(L, 3, key) == LUA_TNUMBER) out = (float)lua_tonumber(L, -1); lua_pop(L, 1); };
    word("to", g.to); word("upper", g.upper); word("lower", g.lower);
    num("weight", g.weight); num("stretch", g.stretch);
    list("at", &g.at.x, 3); list("elbow", &g.elbow.x, 3);
    g.hasShoulder = list("shoulder", &g.shoulder.x, 3);
    float q[4] = {1, 0, 0, 0};
    g.hasTurn = list("turn", q, 4);
    g.turn = glm::quat(q[0], q[1], q[2], q[3]);
    e.GetOrAdd<ReachComponent>().hands[hand] = g;
    return 0;
}
// pose_parts(o, {Indice_1_Der={w,x,y,z}, ...}, weight): bones turned in their own space, mixed with the animation (each finger); pose_parts(o) lets go
int l_pose_parts(lua_State* L) {
    Entity e = Obj(L, 1);
    auto* mr = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr;
    if (!mr) return 0;
    if (!lua_istable(L, 2)) { mr->partPoses.clear(); return 0; }
    float weight = Num(L, 3, 1.0f);
    for (lua_pushnil(L); lua_next(L, 2) != 0; lua_pop(L, 1)) {
        if (lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1)) continue;
        float q[4] = {1, 0, 0, 0};
        for (int i = 0; i < 4; ++i) { lua_rawgeti(L, -1, i + 1); q[i] = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
        const char* part = lua_tostring(L, -2);
        auto it = std::find_if(mr->partPoses.begin(), mr->partPoses.end(), [&](auto& p) { return p.part == part; });
        if (it == mr->partPoses.end()) { mr->partPoses.push_back({part}); it = mr->partPoses.end() - 1; }
        it->turn = glm::normalize(glm::quat(q[0], q[1], q[2], q[3]));
        it->weight = weight;
    }
    return 0;
}
// morph(o, "models/Ball.glb", 0..1): turns into that model (the same points); "pop": its loose parts go flat one by one
int l_morph(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    auto& m = e.GetOrAdd<MorphComponent>();
    m.to = Str(L, 2); m.amount = Num(L, 3);
    return 0;
}
// pieces(o, {mesh={"a.glb","b.glb"}, radius=.012, size=1, box={w,h,d}, floor=0, count=300}): loose things in that room, which begins at the floor of o
int l_pieces(lua_State* L) {
    Entity e = Obj(L, 1);
    if (!e.Valid()) return 0;
    if (!lua_istable(L, 2)) { if (e.Has<PiecesComponent>()) e.Remove<PiecesComponent>(); return 0; }
    PiecesComponent c;
    auto num = [&](const char* k, float d) { lua_getfield(L, 2, k); float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : d; lua_pop(L, 1); return v; };
    if (lua_getfield(L, 2, "mesh") == LUA_TTABLE) for (int i = 1; lua_rawgeti(L, -1, i) == LUA_TSTRING || (lua_pop(L, 1), false); ++i) { c.meshes.push_back(lua_tostring(L, -1)); lua_pop(L, 1); }
    lua_pop(L, 1);
    if (lua_getfield(L, 2, "box") == LUA_TTABLE) for (int i = 0; i < 3; ++i) { lua_rawgeti(L, -1, i + 1); c.box[i] = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
    lua_pop(L, 1);
    c.radius = std::max(0.002f, num("radius", c.radius)); c.size = num("size", 1.0f); c.floor = num("floor", 0.0f); c.count = (int)num("count", 300);
    e.GetOrAdd<PiecesComponent>() = std::move(c);
    return 0;
}
// pieces_set(o, {lid=, hidden=, burnt=, height=, floor=, bodies={{x,y,z, half x,y,z, yaw}, ...}}): what changed
int l_pieces_set(lua_State* L) {
    Entity e = Obj(L, 1);
    auto* c = e.Valid() ? e.TryGet<PiecesComponent>() : nullptr;
    if (!c || !lua_istable(L, 2)) return 0;
    auto num = [&](const char* k, float& v) { if (lua_getfield(L, 2, k) == LUA_TNUMBER) v = (float)lua_tonumber(L, -1); lua_pop(L, 1); };
    auto yes = [&](const char* k, bool& v) { if (lua_getfield(L, 2, k) == LUA_TBOOLEAN) v = lua_toboolean(L, -1); lua_pop(L, 1); };
    yes("lid", c->lid); yes("hidden", c->hidden); num("burnt", c->burnt); num("height", c->box.y); num("floor", c->floor);
    if (lua_getfield(L, 2, "bodies") == LUA_TTABLE) {
        c->bodies.clear();
        for (int i = 1; lua_rawgeti(L, -1, i) == LUA_TTABLE || (lua_pop(L, 1), false); ++i) {
            float v[7] = {};
            for (int k = 0; k < 7; ++k) { lua_rawgeti(L, -1, k + 1); v[k] = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
            c->bodies.push_back({{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, glm::quat(glm::vec3(0.0f, glm::radians(v[6]), 0.0f))});
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return 0;
}
int l_pieces_push(lua_State* L) { Entity e = Obj(L, 1); if (auto* c = e.Valid() ? e.TryGet<PiecesComponent>() : nullptr) c->push.push_back({Num(L, 2), Num(L, 3), Num(L, 4), Num(L, 5, 0.05f)}); return 0; }   // a hand among them: x, y, z, radius
int l_front(lua_State* L) { Entity e = Obj(L, 1); if (auto* m = e.Valid() ? e.TryGet<MeshRendererComponent>() : nullptr) m->front = (int)Num(L, 2); return 0; }
int l_ray(lua_State* L) {   // ray(x, y, z, dx, dy, dz, distance, ignore) -> distance, object, x, y, z, and where the surface looks: nx, ny, nz (nil when nothing is hit)
    glm::vec3 o(Num(L, 1), Num(L, 2), Num(L, 3)), d(Num(L, 4), Num(L, 5), Num(L, 6));
    if (glm::length(d) < 1e-5f) return 0;
    Scene::RayHit hit;
    if (!S(L)->Raycast(o, glm::normalize(d), Num(L, 7, 100.0f), hit, lua_isnoneornil(L, 8) ? S(L)->Player() : Obj(L, 8))) return 0;
    lua_pushnumber(L, hit.distance);
    Push(L, hit.entity);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, hit.point[i]);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, hit.normal[i]);
    return 8;
}
int l_path(lua_State* L) {   // path(o, x, y, z) -> {{x, y, z}, ...} around the walls, or nil when there is no way
    std::vector<glm::vec3> out;
    Entity e = Obj(L, 1);
    if (!e.Valid() || !S(L)->FindPath(e, {Num(L, 2), Num(L, 3), Num(L, 4)}, out)) return 0;
    lua_createtable(L, (int)out.size(), 0);
    for (size_t i = 0; i < out.size(); ++i) {
        lua_createtable(L, 3, 0);
        for (int k = 0; k < 3; ++k) { lua_pushnumber(L, out[i][k]); lua_rawseti(L, -2, k + 1); }
        lua_rawseti(L, -2, (lua_Integer)i + 1);
    }
    return 1;
}
int l_ambient(lua_State* L) {   // ambient(r, g, b, strength)
    auto& e = S(L)->environment;
    e.ambient = {Num(L, 1), Num(L, 2), Num(L, 3)};
    e.ambientIntensity = Num(L, 4, 1.0f);
    return 0;
}
int l_tr(lua_State* L) { lua_pushstring(L, GT(Str(L, 1).c_str())); return 1; }

// -------------------------------------------------------------------- sound ---
int l_loop(lua_State* L) {   // loop("sounds/hum.ogg", volume, "ambience" | "music" | "effects", o, range) -> a handle
    std::string group = Str(L, 3, "effects");
    int g = group == "ambience" ? kSoundAmbience : group == "music" ? kSoundMusic : kSoundEffects;
    int h;
    if (!lua_isnoneornil(L, 4)) {
        Entity e = Obj(L, 4);
        h = e.Valid() ? Audio::PlayLoopAt(Str(L, 1), e.Transform().position, Num(L, 2, 1.0f), Num(L, 5, 20.0f), g) : 0;
    } else h = Audio::PlayLoop(Str(L, 1), Num(L, 2, 1.0f), g);
    lua_pushinteger(L, h);
    return 1;
}
int l_loop_volume(lua_State* L) { Audio::SetLoopVolume((int)Num(L, 1), Num(L, 2)); return 0; }
int l_loop_position(lua_State* L) { Audio::SetLoopPosition((int)Num(L, 1), {Num(L, 2), Num(L, 3), Num(L, 4)}); return 0; }
int l_stop_loop(lua_State* L) { Audio::Stop((int)Num(L, 1), Num(L, 2, 0.2f)); return 0; }
int l_sound_at(lua_State* L) {   // sound_at("x.ogg", x, y, z, volume, range, pitch)
    Audio::PlayAt(Str(L, 1), {Num(L, 2), Num(L, 3), Num(L, 4)}, Num(L, 5, 1.0f), Num(L, 6, 25.0f), Num(L, 7, 1.0f));
    return 0;
}

// ------------------------------------------------------------ the ui table (inside gui()) ---
GuiPainter& G(lua_State* L) { if (!g_gui) luaL_error(L, "ui functions only work inside gui()"); return *g_gui; }
int u_width(lua_State* L) { lua_pushnumber(L, G(L).Width()); return 1; }
int u_rect(lua_State* L) { G(L).Rect(Num(L, 1), Num(L, 2), Num(L, 3), Num(L, 4), Color(L, 5), Num(L, 6), Num(L, 7)); return 0; }   // x, y, w, h, color, round, border
int u_gradient(lua_State* L) { G(L).Gradient(Num(L, 1), Num(L, 2), Num(L, 3), Num(L, 4), Color(L, 5), Color(L, 6)); return 0; }
int u_line(lua_State* L) { G(L).Line(Num(L, 1), Num(L, 2), Num(L, 3), Num(L, 4), Color(L, 5), Num(L, 6, 2.0f)); return 0; }
int u_circle(lua_State* L) { G(L).Circle(Num(L, 1), Num(L, 2), Num(L, 3), Color(L, 4), Num(L, 5)); return 0; }
int u_text(lua_State* L) {   // text(x, y, size, "words", color, font, "left" | "center" | "right", wrap) -> height
    std::string al = Str(L, 7, "left");
    lua_pushnumber(L, G(L).Text(Num(L, 1), Num(L, 2), Num(L, 3, 24.0f), Str(L, 4), Color(L, 5), Str(L, 6), al == "center" ? 1 : al == "right" ? 2 : 0, Num(L, 8)));
    return 1;
}
int u_measure(lua_State* L) { auto s = G(L).Measure(Num(L, 1, 24.0f), Str(L, 2), Str(L, 3), Num(L, 4)); lua_pushnumber(L, s.x); lua_pushnumber(L, s.y); return 2; }
int u_image(lua_State* L) { G(L).Image(Str(L, 1), Num(L, 2), Num(L, 3), Num(L, 4), Num(L, 5), Color(L, 6), Num(L, 7)); return 0; }
int u_canvas(lua_State* L) {   // canvas("crt", 640, 480, {r,g,b,a}) ... canvas(): what is drawn in between goes on the picture "canvas:crt"
    if (lua_isnoneornil(L, 1)) G(L).EndCanvas(); else G(L).BeginCanvas(Str(L, 1), (int)Num(L, 2, 512), (int)Num(L, 3, 512), Color(L, 4, glm::vec4(0, 0, 0, 1)));
    return 0;
}
int u_mouse(lua_State* L) { auto m = G(L).Mouse(); lua_pushnumber(L, m.x); lua_pushnumber(L, m.y); return 2; }
// touch("E", x, y, w, h, "toggle"): on a phone, a finger in that rectangle holds that key ("Mouse1", "Mouse2" = the mouse buttons);
// "toggle": one tap turns it on and another off -> true while it is held
int u_touch(lua_State* L) {
    std::string key = Str(L, 1);
    G(L).Touch(key, Num(L, 2), Num(L, 3), Num(L, 4), Num(L, 5), Str(L, 6) == "toggle");
    lua_pushboolean(L, Input::TouchHeld(key == "Mouse1" ? -2 : key == "Mouse2" ? -3 : KeyFromName(key)));
    return 1;
}
int u_clicked(lua_State* L) { lua_pushboolean(L, G(L).Clicked((int)Num(L, 1, 0))); return 1; }
int u_typed(lua_State* L) { lua_pushstring(L, G(L).Typed().c_str()); return 1; }        // the letters typed since the last frame
int u_key(lua_State* L) { lua_pushboolean(L, G(L).Tapped(Str(L, 1))); return 1; }        // key("Enter"): pressed now, repeats while held

const luaL_Reg kApi[] = {
    {"data", l_data}, {"save", l_save}, {"load", l_load}, {"delete_save", l_delete_save}, {"create", l_create}, {"set_mesh", l_set_mesh}, {"preload", l_preload},
    {"hide_parts", l_hide_parts}, {"glow", l_glow}, {"emit", l_emit}, {"part", l_part}, {"active", l_active}, {"scale", l_scale}, {"attach", l_attach}, {"detach", l_detach}, {"play", l_play},
    {"anim_time", l_anim_time}, {"set_anim_time", l_set_anim_time}, {"pause_anim", l_pause_anim}, {"text_on", l_text_on}, {"param", l_param}, {"light", l_light}, {"bone", l_bone}, {"mark", l_mark}, {"cool", l_cool}, {"dent", l_dent}, {"crush", l_crush}, {"stick", l_stick}, {"tape", l_tape}, {"burnt", l_burnt}, {"soaked", l_soaked}, {"reach", l_reach}, {"pose_parts", l_pose_parts}, {"morph", l_morph}, {"pieces", l_pieces}, {"pieces_set", l_pieces_set}, {"pieces_push", l_pieces_push},
    {"clear_wear", l_clear_wear}, {"skin_part", l_skin_part}, {"turn_part", l_turn_part}, {"tint", l_tint}, {"to_local", l_to_local}, {"to_world", l_to_world}, {"spin", l_spin},
    {"rotation_to", l_rotation_to}, {"size", l_size}, {"head", l_head}, {"on_screen", l_on_screen}, {"rim", l_rim}, {"shadows", l_shadows}, {"held", l_held},
    {"camera", l_camera}, {"set_camera", l_set_camera}, {"fov", l_fov}, {"forward", l_forward}, {"set_look", l_set_look}, {"freeze", l_freeze}, {"crouching", l_crouching},
    {"camera_bone", l_camera_bone}, {"hold_by", l_hold_by}, {"front", l_front}, {"ray", l_ray}, {"path", l_path}, {"ambient", l_ambient}, {"tr", l_tr},
    {"free_mouse", l_free_mouse}, {"own_menus", l_own_menus}, {"quit", l_quit}, {"settings", l_settings}, {"mouse_delta", l_mouse_delta}, {"clicked", l_clicked},
    {"scroll", l_scroll}, {"touch_screen", l_touch_screen}, {"language", l_language}, {"stats", l_stats}, {"loop", l_loop}, {"loop_volume", l_loop_volume}, {"loop_position", l_loop_position},
    {"stop_loop", l_stop_loop}, {"sound_at", l_sound_at}, {nullptr, nullptr}};
const luaL_Reg kUi[] = {
    {"width", u_width}, {"rect", u_rect}, {"gradient", u_gradient}, {"line", u_line}, {"circle", u_circle}, {"text", u_text}, {"measure", u_measure}, {"image", u_image},
    {"mouse", u_mouse}, {"canvas", u_canvas}, {"clicked", u_clicked}, {"typed", u_typed}, {"key", u_key}, {"touch", u_touch}, {nullptr, nullptr}};

}   // namespace

void SetLuaPainter(GuiPainter* g) { g_gui = g; }

// the ember table is on top of the stack
void RegisterLuaGame(lua_State* L, Scene* scene) {
    lua_pushlightuserdata(L, scene);
    luaL_setfuncs(L, kApi, 1);
    lua_newtable(L);
    lua_pushlightuserdata(L, scene);
    luaL_setfuncs(L, kUi, 1);
    lua_setglobal(L, "ui");
}

}   // namespace ember::game
