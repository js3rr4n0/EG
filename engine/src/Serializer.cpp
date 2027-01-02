#include "ember/Serializer.h"
#include "ember/Core.h"
#include "ember/Script.h"
#include "ember/Shapes.h"
#include "ember/GameText.h"

#include <nlohmann/json.hpp>
#include <cstring>

using json = nlohmann::json;

namespace glm {
static void to_json(json& j, const vec2& v) { j = {v.x, v.y}; }
static void to_json(json& j, const vec3& v) { j = {v.x, v.y, v.z}; }
static void to_json(json& j, const vec4& v) { j = {v.x, v.y, v.z, v.w}; }
static void from_json(const json& j, vec2& v) { v = {j.at(0).get<float>(), j.at(1).get<float>()}; }
static void from_json(const json& j, vec3& v) { v = {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()}; }
static void from_json(const json& j, vec4& v) { v = {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>(), j.at(3).get<float>()}; }
}

namespace ember {

// ----------------------------------------------------------- base64 (terrain edits) ---
static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static std::string ToBase64(const std::vector<uint8_t>& in) {
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (size_t i = 0; i < in.size(); i += 3) {
        uint32_t v = in[i] << 16 | (i + 1 < in.size() ? in[i + 1] << 8 : 0) | (i + 2 < in.size() ? in[i + 2] : 0);
        out += kB64[(v >> 18) & 63]; out += kB64[(v >> 12) & 63];
        out += i + 1 < in.size() ? kB64[(v >> 6) & 63] : '=';
        out += i + 2 < in.size() ? kB64[v & 63] : '=';
    }
    return out;
}
static std::vector<uint8_t> FromBase64(const std::string& in) {
    std::vector<uint8_t> out;
    int val = 0, bits = -8;
    for (char ch : in) {
        const char* p = std::strchr(kB64, ch);
        if (!p || ch == 0) continue;
        val = (val << 6) + (int)(p - kB64);
        bits += 6;
        if (bits >= 0) { out.push_back((uint8_t)((val >> bits) & 0xff)); bits -= 8; }
    }
    return out;
}

// Parameter maps: numbers, booleans, text, and [r,g,b,a] / [x,y,z] arrays (expanded to "key.r" / "key.x").
static void ReadParams(const nlohmann::json& j, BehaviourParams& out, const BehaviourInfo* info) {
    for (auto& [k, v] : j.items()) {
        if (v.is_number()) out.num[k] = v.get<float>();
        else if (v.is_boolean()) out.num[k] = v.get<bool>() ? 1.0f : 0.0f;
        else if (v.is_string()) out.text[k] = v.get<std::string>();
        else if (v.is_array()) {
            const ParamInfo* p = info ? info->Find(k) : nullptr;
            const char* comp = p && p->type == ParamType::Vec3 ? "xyz" : "rgba";
            for (size_t i = 0; i < v.size() && i < 4; ++i)
                if (v[i].is_number()) out.num[k + "." + comp[i]] = v[i].get<float>();
        }
    }
}

template <typename T> static void Read(const json& j, const char* key, T& out) {
    if (j.contains(key)) out = j.at(key).get<T>();
}


// ------------------------------------------------------------- systems (3.3) ---
static json StepsToJson(const std::vector<RuleStep>& v) {
    json steps = json::array();
    for (auto& st : v) {
        json js = {{"action", (int)st.action}};
        if (!st.target.empty()) js["target"] = st.target;
        if (!st.text.empty()) js["text"] = st.text;
        if (st.vec != glm::vec3(0.0f)) js["vec"] = st.vec;
        js["value"] = st.value;
        if (st.delay > 0.0f) js["delay"] = st.delay;
        steps.push_back(js);
    }
    return steps;
}
static std::vector<RuleStep> StepsFromJson(const json& j) {
    std::vector<RuleStep> out;
    if (!j.is_array()) return out;
    for (auto& js : j) {
        RuleStep st;
        st.action = (RuleAction)glm::clamp(js.value("action", 0), 0, (int)RuleAction::Count - 1);
        st.target = js.value("target", "");
        st.text = js.value("text", "");
        Read(js, "vec", st.vec);
        st.value = js.value("value", 1.0f);
        st.delay = js.value("delay", 0.0f);
        out.push_back(st);
    }
    return out;
}
static json ChangesToJson(const std::vector<StatChange>& v) {
    json a = json::array();
    for (auto& c : v) a.push_back({c.stat, c.amount});
    return a;
}
static std::vector<StatChange> ChangesFromJson(const json& j) {
    std::vector<StatChange> out;
    if (!j.is_array()) return out;
    for (auto& c : j) if (c.is_array() && c.size() >= 2) out.push_back({c[0].get<std::string>(), c[1].get<float>()});
    return out;
}
static json ConditionsToJson(const std::vector<StoryCondition>& v) {
    json a = json::array();
    for (auto& c : v) a.push_back({{"type", (int)c.type}, {"arg", c.arg}, {"value", c.value}});
    return a;
}
static std::vector<StoryCondition> ConditionsFromJson(const json& j) {
    std::vector<StoryCondition> out;
    if (!j.is_array()) return out;
    for (auto& jc : j) {
        StoryCondition c;
        c.type = (StoryConditionType)glm::clamp(jc.value("type", 0), 0, (int)StoryConditionType::Count - 1);
        c.arg = jc.value("arg", "");
        c.value = jc.value("value", 0);
        out.push_back(c);
    }
    return out;
}
static json AbilityToJson(const AbilityDef& a);   // below (items can give abilities, 3.8)
static AbilityDef AbilityFromJson(const json& j);
static void SystemsToJson(Entity e, json& je) {
    if (auto* c = e.TryGet<StatsComponent>()) {
        json list = json::array();
        for (auto& st : c->stats)
            list.push_back({{"name", st.name}, {"value", st.value}, {"min", st.min}, {"max", st.max - st.bonus}, {"perSecond", st.perSecond},
                            {"color", st.color}, {"hud", st.hud}});
        je["stats"] = {{"list", list}, {"showMood", c->showMood}};
    }
    if (auto* c = e.TryGet<InventoryComponent>()) {
        json items = json::array();
        for (auto& it : c->items) items.push_back({it.item, it.count});
        je["inventory"] = {{"items", items}, {"money", c->money}};
    }
    if (auto* c = e.TryGet<ShopComponent>())
        je["shop"] = {{"name", c->name}, {"sells", c->sells}, {"buysEverything", c->buysEverything}, {"buys", c->buys},
                      {"sellPercent", c->sellPercent}, {"limitedStock", c->limitedStock}};
    if (auto* c = e.TryGet<InteractableComponent>()) {
        json acts = json::array();
        for (auto& d : c->actions) {
            json jd = {{"name", d.name}, {"duration", d.duration}, {"pose", d.pose}, {"anim", d.anim}};
            if (!d.when.empty()) jd["when"] = ConditionsToJson(d.when);
            if (d.cost) jd["cost"] = d.cost;
            if (!d.needsItem.empty()) { jd["needsItem"] = d.needsItem; jd["takesItem"] = d.takesItem; }
            if (!d.stats.empty()) jd["stats"] = ChangesToJson(d.stats);
            if (!d.objectStats.empty()) jd["objectStats"] = ChangesToJson(d.objectStats);
            if (!d.effects.empty()) jd["effects"] = StepsToJson(d.effects);
            if (!d.particles.empty()) jd["particles"] = d.particles;
            if (!d.sound.empty()) jd["sound"] = d.sound;
            if (d.playerOnly) jd["playerOnly"] = true;
            if (d.aiOnly) jd["aiOnly"] = true;
            acts.push_back(jd);
        }
        je["interactable"] = {{"name", c->name}, {"actions", acts}, {"range", c->range}, {"spot", c->spot}, {"oneAtATime", c->oneAtATime},
                              {"holdsUser", c->holdsUser}};
    }
    if (auto* c = e.TryGet<EquipmentComponent>()) {   // 3.8
        json slots = json::object();
        for (auto& [slot, item] : c->slots) if (!item.empty()) slots[slot] = item;
        je["equipment"] = slots;
    }
    if (auto* c = e.TryGet<StatusComponent>(); c && !c->list.empty()) {
        json list = json::array();
        for (auto& a : c->list) list.push_back({a.name, a.timeLeft});
        je["status"] = list;
    }
}
static void SystemsFromJson(Entity e, const json& je) {
    if (je.contains("stats")) {
        auto& c = e.GetOrAdd<StatsComponent>();
        auto& j = je["stats"];
        Read(j, "showMood", c.showMood);
        for (auto& js : j.value("list", json::array())) {
            StatValue st;
            Read(js, "name", st.name); Read(js, "value", st.value); Read(js, "min", st.min); Read(js, "max", st.max);
            Read(js, "perSecond", st.perSecond); Read(js, "color", st.color); Read(js, "hud", st.hud);
            c.stats.push_back(st);
        }
    }
    if (je.contains("inventory")) {
        auto& c = e.GetOrAdd<InventoryComponent>();
        Read(je["inventory"], "money", c.money);
        for (auto& it : je["inventory"].value("items", json::array()))
            if (it.is_array() && it.size() >= 2) c.items.push_back({it[0].get<std::string>(), it[1].get<int>()});
    }
    if (je.contains("shop")) {
        auto& c = e.GetOrAdd<ShopComponent>();
        auto& j = je["shop"];
        Read(j, "name", c.name); Read(j, "sells", c.sells); Read(j, "buysEverything", c.buysEverything); Read(j, "buys", c.buys);
        Read(j, "sellPercent", c.sellPercent); Read(j, "limitedStock", c.limitedStock);
    }
    if (je.contains("interactable")) {
        auto& c = e.GetOrAdd<InteractableComponent>();
        auto& j = je["interactable"];
        Read(j, "name", c.name); Read(j, "range", c.range); Read(j, "spot", c.spot); Read(j, "oneAtATime", c.oneAtATime);
        Read(j, "holdsUser", c.holdsUser);
        for (auto& jd : j.value("actions", json::array())) {
            InteractionDef d;
            Read(jd, "name", d.name); Read(jd, "duration", d.duration); Read(jd, "pose", d.pose); Read(jd, "anim", d.anim);
            Read(jd, "cost", d.cost); Read(jd, "needsItem", d.needsItem); Read(jd, "takesItem", d.takesItem); Read(jd, "particles", d.particles); Read(jd, "sound", d.sound);
            Read(jd, "playerOnly", d.playerOnly); Read(jd, "aiOnly", d.aiOnly);
            if (jd.contains("when")) d.when = ConditionsFromJson(jd["when"]);
            if (jd.contains("stats")) d.stats = ChangesFromJson(jd["stats"]);
            if (jd.contains("objectStats")) d.objectStats = ChangesFromJson(jd["objectStats"]);
            if (jd.contains("effects")) d.effects = StepsFromJson(jd["effects"]);
            c.actions.push_back(d);
        }
    }
    if (je.contains("equipment") && je["equipment"].is_object()) {
        auto& c = e.GetOrAdd<EquipmentComponent>();
        c.slots.clear();
        c.applied.clear();
        for (auto& [slot, item] : je["equipment"].items()) if (item.is_string()) c.slots[slot] = item.get<std::string>();
    }
    if (je.contains("status") && je["status"].is_array()) {
        auto& c = e.GetOrAdd<StatusComponent>();
        c.list.clear();
        for (auto& a : je["status"])
            if (a.is_array() && a.size() >= 2) { StatusComponent::Active s; s.name = a[0].get<std::string>(); s.timeLeft = a[1].get<float>(); s.tick = 1.0f; c.list.push_back(s); }
    }
}
static void SystemsSceneToJson(Scene& scene, json& root) {
    if (!scene.itemDefs.empty()) {
        json list = json::array();
        for (auto& d : scene.itemDefs) {
            json jd = {{"name", d.name}, {"category", d.category}, {"price", d.price}, {"usable", d.usable}, {"consumed", d.consumed},
                       {"color", d.color}};
            if (!d.description.empty()) jd["description"] = d.description;
            if (!d.icon.empty()) jd["icon"] = d.icon;
            if (!d.stats.empty()) jd["stats"] = ChangesToJson(d.stats);
            if (!d.onUse.empty()) jd["onUse"] = StepsToJson(d.onUse);
            if (!d.slot.empty()) {   // equipment (3.8)
                jd["slot"] = d.slot;
                if (!d.bonuses.empty()) jd["bonuses"] = ChangesToJson(d.bonuses);
                if (d.damage) jd["damage"] = d.damage;
                if (d.armor) jd["armor"] = d.armor;
                if (d.speed) jd["speed"] = d.speed;
                if (!d.status.empty()) jd["immuneTo"] = d.status;
                if (!d.part.empty()) jd["part"] = d.part;
                if (!d.model.empty()) {
                    jd["model"] = d.model; jd["bone"] = d.bone;
                    if (d.modelOffset != glm::vec3(0.0f)) jd["modelOffset"] = d.modelOffset;
                    if (d.modelRotation != glm::vec3(0.0f)) jd["modelRotation"] = d.modelRotation;
                    if (d.modelScale != 1.0f) jd["modelScale"] = d.modelScale;
                }
                if (!d.abilities.empty()) {
                    json ab = json::array();
                    for (auto& a : d.abilities) ab.push_back(AbilityToJson(a));
                    jd["abilities"] = ab;
                }
            }
            list.push_back(jd);
        }
        root["items"] = list;
    }
    if (!scene.statusDefs.empty()) {
        json list = json::array();
        for (auto& d : scene.statusDefs) {
            json jd = {{"name", d.name}, {"color", d.color}, {"duration", d.duration}};
            if (d.damagePerSecond) { jd["damagePerSecond"] = d.damagePerSecond; jd["damageType"] = d.damageType; }
            if (!d.perSecond.empty()) jd["perSecond"] = ChangesToJson(d.perSecond);
            if (d.speed != 1.0f) jd["speed"] = d.speed;
            if (d.damageDealt != 1.0f) jd["damageDealt"] = d.damageDealt;
            if (d.damageTaken != 1.0f) jd["damageTaken"] = d.damageTaken;
            if (d.stun) jd["stun"] = true;
            if (!d.effect.empty()) jd["effect"] = d.effect;
            list.push_back(jd);
        }
        root["statusEffects"] = list;
    }
    if (!scene.recipes.empty()) {
        json list = json::array();
        for (auto& r : scene.recipes) {
            json needs = json::array();
            for (auto& n : r.needs) needs.push_back({n.item, n.count});
            json jr = {{"result", r.result}, {"count", r.count}, {"needs", needs}};
            if (!r.station.empty()) jr["station"] = r.station;
            if (!r.needsFlag.empty()) jr["needsFlag"] = r.needsFlag;
            list.push_back(jr);
        }
        root["recipes"] = list;
    }
    auto& c = scene.calendar;
    root["calendar"] = {{"enabled", c.enabled}, {"daysPerSeason", c.daysPerSeason}, {"seasons", c.seasons}, {"wakeUpHour", c.wakeUpHour},
                        {"passOutHour", c.passOutHour}, {"passOutCost", c.passOutCost}};
    {
        auto& so = scene.sound;
        if (!so.music.empty() || !so.steps.empty() || !so.nightMusic.empty()) {
            json steps = json::object();
            for (auto& [k, v] : so.steps) steps[k.empty() ? "*" : k] = v;
            root["sound"] = {{"music", so.music}, {"nightMusic", so.nightMusic}, {"musicVolume", so.musicVolume}, {"steps", steps},
                             {"stepVolume", so.stepVolume}, {"everyoneSteps", so.everyoneSteps}};
        }
    }
    if (scene.navigation.bake || scene.navigation.cell != 0.5f)
        root["navigation"] = {{"bake", scene.navigation.bake}, {"cell", scene.navigation.cell}};
}
static void SystemsSceneFromJson(Scene& scene, const json& root) {
    scene.itemDefs.clear();
    for (auto& jd : root.value("items", json::array())) {
        ItemDef d;
        Read(jd, "name", d.name); Read(jd, "category", d.category); Read(jd, "price", d.price); Read(jd, "usable", d.usable);
        Read(jd, "consumed", d.consumed); Read(jd, "color", d.color); Read(jd, "description", d.description); Read(jd, "icon", d.icon);
        if (jd.contains("stats")) d.stats = ChangesFromJson(jd["stats"]);
        if (jd.contains("onUse")) d.onUse = StepsFromJson(jd["onUse"]);
        Read(jd, "slot", d.slot); Read(jd, "damage", d.damage); Read(jd, "armor", d.armor); Read(jd, "speed", d.speed);
        Read(jd, "immuneTo", d.status);
        Read(jd, "part", d.part); Read(jd, "model", d.model); Read(jd, "bone", d.bone);
        Read(jd, "modelOffset", d.modelOffset); Read(jd, "modelRotation", d.modelRotation); Read(jd, "modelScale", d.modelScale);
        if (jd.contains("bonuses")) d.bonuses = ChangesFromJson(jd["bonuses"]);
        for (auto& ja : jd.value("abilities", json::array())) d.abilities.push_back(AbilityFromJson(ja));
        scene.itemDefs.push_back(d);
    }
    scene.statusDefs.clear();
    for (auto& jd : root.value("statusEffects", json::array())) {
        StatusDef d;
        Read(jd, "name", d.name); Read(jd, "color", d.color); Read(jd, "duration", d.duration); Read(jd, "damagePerSecond", d.damagePerSecond);
        Read(jd, "damageType", d.damageType); Read(jd, "speed", d.speed); Read(jd, "damageDealt", d.damageDealt);
        Read(jd, "damageTaken", d.damageTaken); Read(jd, "stun", d.stun); Read(jd, "effect", d.effect);
        if (jd.contains("perSecond")) d.perSecond = ChangesFromJson(jd["perSecond"]);
        scene.statusDefs.push_back(d);
    }
    scene.recipes.clear();
    for (auto& jr : root.value("recipes", json::array())) {
        RecipeDef r;
        Read(jr, "result", r.result); Read(jr, "count", r.count); Read(jr, "station", r.station); Read(jr, "needsFlag", r.needsFlag);
        r.needs.clear();
        for (auto& n : jr.value("needs", json::array()))
            if (n.is_array() && n.size() >= 2) r.needs.push_back({n[0].get<std::string>(), n[1].get<int>()});
        scene.recipes.push_back(r);
    }
    scene.calendar = CalendarSettings();
    if (root.contains("calendar")) {
        auto& j = root["calendar"];
        auto& c = scene.calendar;
        Read(j, "enabled", c.enabled); Read(j, "daysPerSeason", c.daysPerSeason); Read(j, "seasons", c.seasons);
        Read(j, "wakeUpHour", c.wakeUpHour); Read(j, "passOutHour", c.passOutHour); Read(j, "passOutCost", c.passOutCost);
    }
    scene.sound = Scene::SoundSettings();
    if (root.contains("sound")) {
        auto& j = root["sound"];
        auto& so = scene.sound;
        Read(j, "music", so.music); Read(j, "nightMusic", so.nightMusic); Read(j, "musicVolume", so.musicVolume);
        Read(j, "stepVolume", so.stepVolume); Read(j, "everyoneSteps", so.everyoneSteps);
        if (j.contains("steps") && j["steps"].is_object())
            for (auto& [k, v] : j["steps"].items()) if (v.is_string()) so.steps.push_back({k == "*" ? "" : k, v.get<std::string>()});
    }
    scene.navigation = Scene::NavigationSettings();
    scene.ClearNavigation();
    if (root.contains("navigation")) {
        Read(root["navigation"], "bake", scene.navigation.bake);
        Read(root["navigation"], "cell", scene.navigation.cell);
    }
}

// -------------------------------------------------------------- combat (3.4) ---
static json AbilityToJson(const AbilityDef& a) {
    json j = {{"name", a.name}, {"kind", a.kind}, {"key", a.key}, {"damage", a.damage}, {"damageType", a.damageType}, {"range", a.range},
              {"cooldown", a.cooldown}, {"anim", a.anim}, {"hitEffect", a.hitEffect}};
    if (a.hold) j["hold"] = true;
    if (a.radius != 0.0f) j["radius"] = a.radius;
    if (!a.costStat.empty()) { j["costStat"] = a.costStat; j["cost"] = a.cost; }
    if (a.ammo) j["ammo"] = a.ammo;
    if (!a.needsItem.empty()) { j["needsItem"] = a.needsItem; j["usesItem"] = a.usesItem; }
    if (a.minLevel > 1) j["minLevel"] = a.minLevel;
    if (!a.needsFlag.empty()) j["needsFlag"] = a.needsFlag;
    if (a.kind == (int)AbilityKind::Projectile) { j["speed"] = a.speed; j["gravity"] = a.gravity; }
    if (a.kind == (int)AbilityKind::Projectile || a.kind == (int)AbilityKind::Shot) { j["size"] = a.size; j["color"] = a.color; }
    if (a.knockback != 4.0f) j["knockback"] = a.knockback;
    if (a.hitDelay > 0.0f) j["hitDelay"] = a.hitDelay;
    if (!a.hitSound.empty()) j["hitSound"] = a.hitSound;
    if (!a.selfStats.empty()) j["selfStats"] = ChangesToJson(a.selfStats);
    if (!a.targetStats.empty()) j["targetStats"] = ChangesToJson(a.targetStats);
    if (!a.effect.empty()) j["effect"] = a.effect;
    if (!a.sound.empty()) j["sound"] = a.sound;
    if (a.power != 1.0f) j["power"] = a.power;
    if (!a.realTime) j["realTime"] = false;
    if (!a.turnBased) j["turnBased"] = false;
    if (!a.status.empty()) { j["status"] = a.status; j["statusChance"] = a.statusChance; }
    return j;
}
static AbilityDef AbilityFromJson(const json& j) {
    AbilityDef a;
    Read(j, "name", a.name); Read(j, "kind", a.kind); Read(j, "key", a.key); Read(j, "hold", a.hold); Read(j, "damage", a.damage);
    Read(j, "damageType", a.damageType); Read(j, "range", a.range); Read(j, "radius", a.radius); Read(j, "cooldown", a.cooldown);
    Read(j, "costStat", a.costStat); Read(j, "cost", a.cost); Read(j, "ammo", a.ammo); Read(j, "needsItem", a.needsItem);
    Read(j, "usesItem", a.usesItem); Read(j, "minLevel", a.minLevel); Read(j, "needsFlag", a.needsFlag); Read(j, "speed", a.speed);
    Read(j, "gravity", a.gravity); Read(j, "size", a.size); Read(j, "color", a.color); Read(j, "knockback", a.knockback); Read(j, "hitDelay", a.hitDelay); Read(j, "hitSound", a.hitSound);
    Read(j, "anim", a.anim); Read(j, "effect", a.effect); Read(j, "hitEffect", a.hitEffect); Read(j, "sound", a.sound);
    Read(j, "power", a.power); Read(j, "realTime", a.realTime); Read(j, "turnBased", a.turnBased);
    Read(j, "status", a.status); Read(j, "statusChance", a.statusChance);
    if (j.contains("selfStats")) a.selfStats = ChangesFromJson(j["selfStats"]);
    if (j.contains("targetStats")) a.targetStats = ChangesFromJson(j["targetStats"]);
    return a;
}
static void CombatToJson(Entity e, json& je) {
    if (auto* c = e.TryGet<TeamComponent>()) je["team"] = c->team;
    if (auto* c = e.TryGet<ResistancesComponent>()) {
        json list = json::array();
        for (auto& r : c->list) list.push_back({r.type, r.multiplier});
        je["resistances"] = {{"list", list}, {"armor", c->armor}};
    }
    if (auto* c = e.TryGet<AbilitiesComponent>()) {
        json list = json::array();
        for (auto& a : c->list) if (a.fromItem.empty()) list.push_back(AbilityToJson(a));   // worn items give theirs again
        je["abilities"] = {{"list", list}, {"playerKeys", c->playerKeys}};
    }
    if (auto* c = e.TryGet<ProgressionComponent>()) {
        je["progression"] = {{"level", c->level}, {"maxLevel", c->maxLevel}, {"xp", c->xp}, {"xpFirst", c->xpFirst}, {"xpGrowth", c->xpGrowth},
                             {"perLevel", ChangesToJson(c->perLevel)}, {"xpGives", c->xpGives}, {"moneyGives", c->moneyGives}};
    }
}
static void CombatFromJson(Entity e, const json& je) {
    if (je.contains("team") && je["team"].is_string()) e.GetOrAdd<TeamComponent>().team = je["team"].get<std::string>();
    if (je.contains("resistances")) {
        auto& c = e.GetOrAdd<ResistancesComponent>();
        c.list.clear();
        Read(je["resistances"], "armor", c.armor);
        for (auto& r : je["resistances"].value("list", json::array()))
            if (r.is_array() && r.size() >= 2) c.list.push_back({r[0].get<std::string>(), r[1].get<float>()});
    }
    if (je.contains("abilities")) {
        auto& c = e.GetOrAdd<AbilitiesComponent>();
        c.list.clear();   // what the file says wins over what a behaviour's setup added
        Read(je["abilities"], "playerKeys", c.playerKeys);
        for (auto& ja : je["abilities"].value("list", json::array())) c.list.push_back(AbilityFromJson(ja));
    }
    if (je.contains("progression")) {
        auto& c = e.GetOrAdd<ProgressionComponent>();
        auto& j = je["progression"];
        Read(j, "level", c.level); Read(j, "maxLevel", c.maxLevel); Read(j, "xp", c.xp); Read(j, "xpFirst", c.xpFirst);
        Read(j, "xpGrowth", c.xpGrowth); Read(j, "xpGives", c.xpGives); Read(j, "moneyGives", c.moneyGives);
        if (j.contains("perLevel")) c.perLevel = ChangesFromJson(j["perLevel"]);
    }
}
static void CombatSceneToJson(Scene& scene, json& root) {
    auto& c = scene.combat;
    json teams = json::array();
    for (auto& t : c.teams) {
        json jt = {{"name", t.name}, {"color", t.color}};
        if (!t.friends.empty()) jt["friends"] = t.friends;
        if (t.peaceful) jt["peaceful"] = true;
        teams.push_back(jt);
    }
    root["combat"] = {{"teams", teams}, {"damageTypes", c.damageTypes}, {"lockOn", c.lockOn}, {"lockKey", c.lockKey},
                      {"lockRange", c.lockRange}, {"numbers", c.numbers}, {"friendlyFire", c.friendlyFire}};
}
static void CombatSceneFromJson(Scene& scene, const json& root) {
    scene.combat = CombatSettings();
    if (!root.contains("combat")) return;
    auto& j = root["combat"];
    auto& c = scene.combat;
    for (auto& jt : j.value("teams", json::array())) {
        TeamDef t;
        Read(jt, "name", t.name); Read(jt, "color", t.color); Read(jt, "friends", t.friends); Read(jt, "peaceful", t.peaceful);
        c.teams.push_back(t);
    }
    Read(j, "damageTypes", c.damageTypes); Read(j, "lockOn", c.lockOn); Read(j, "lockKey", c.lockKey); Read(j, "lockRange", c.lockRange);
    Read(j, "numbers", c.numbers); Read(j, "friendlyFire", c.friendlyFire);
}

// ------------------------------------------------------------------ AI (3.5) ---
static void BrainToJson(Entity e, json& je) {
    auto* b = e.TryGet<BrainComponent>();
    if (!b) return;
    json states = json::array();
    for (auto& st : b->states) {
        json js = {{"name", st.name}, {"action", st.action}, {"speed", st.speed}, {"radius", st.radius}};
        if (!st.target.empty()) js["target"] = st.target;
        if (!st.arg.empty()) js["arg"] = st.arg;
        if (st.damage != 10.0f) js["damage"] = st.damage;
        if (!st.anim.empty()) js["anim"] = st.anim;
        json next = json::array();
        for (auto& r : st.next) next.push_back({r.when, r.arg, r.value, r.to});
        if (!next.empty()) js["next"] = next;
        if (!st.onEnter.empty()) js["onEnter"] = StepsToJson(st.onEnter);
        states.push_back(js);
    }
    je["brain"] = {{"states", states}, {"sight", b->sight}, {"paths", b->paths}, {"showState", b->showState}};
}
static void BrainFromJson(Entity e, const json& je) {
    if (!je.contains("brain")) return;
    auto& j = je["brain"];
    auto& b = e.GetOrAdd<BrainComponent>();
    b.states.clear();
    Read(j, "sight", b.sight); Read(j, "paths", b.paths); Read(j, "showState", b.showState);
    for (auto& js : j.value("states", json::array())) {
        BrainState st;
        Read(js, "name", st.name); Read(js, "action", st.action); Read(js, "target", st.target); Read(js, "arg", st.arg);
        Read(js, "speed", st.speed); Read(js, "radius", st.radius); Read(js, "damage", st.damage); Read(js, "anim", st.anim);
        for (auto& r : js.value("next", json::array()))
            if (r.is_array() && r.size() >= 4) st.next.push_back({r[0].get<int>(), r[1].get<std::string>(), r[2].get<float>(), r[3].get<int>()});
        if (js.contains("onEnter")) st.onEnter = StepsFromJson(js["onEnter"]);
        b.states.push_back(st);
    }
}

// ------------------------------------------------------- growth and forms (3.5) ---
static void ChangesEntityToJson(Entity e, json& je) {
    if (auto* g = e.TryGet<GrowthComponent>()) je["growth"] = {{"kind", g->kind}, {"stage", g->stage}, {"progress", g->progress}, {"watered", g->watered}};
    if (auto* f = e.TryGet<FormsComponent>()) {
        json list = json::array();
        for (auto& d : f->forms) {
            json jd = {{"name", d.name}, {"key", d.key}, {"scale", d.scale}, {"speed", d.speed}, {"duration", d.duration}, {"cooldown", d.cooldown},
                       {"effect", d.effect}};
            if (!d.mesh.empty()) jd["mesh"] = d.mesh;
            if (d.tint) jd["color"] = d.color;
            if (d.replaceAbilities) {
                json ab = json::array();
                for (auto& a : d.abilities) ab.push_back(AbilityToJson(a));
                jd["abilities"] = ab;
            }
            if (!d.stats.empty()) jd["stats"] = ChangesToJson(d.stats);
            if (!d.costStat.empty()) { jd["costStat"] = d.costStat; jd["cost"] = d.cost; }
            if (!d.sound.empty()) jd["sound"] = d.sound;
            list.push_back(jd);
        }
        je["forms"] = {{"list", list}, {"playerKeys", f->playerKeys}};
    }
}
static void ChangesEntityFromJson(Entity e, const json& je) {
    if (je.contains("growth")) {
        auto& g = e.GetOrAdd<GrowthComponent>();
        auto& j = je["growth"];
        Read(j, "kind", g.kind); Read(j, "stage", g.stage); Read(j, "progress", g.progress); Read(j, "watered", g.watered);
    }
    if (je.contains("forms")) {
        auto& f = e.GetOrAdd<FormsComponent>();
        f.forms.clear();
        Read(je["forms"], "playerKeys", f.playerKeys);
        for (auto& jd : je["forms"].value("list", json::array())) {
            FormDef d;
            Read(jd, "name", d.name); Read(jd, "key", d.key); Read(jd, "mesh", d.mesh); Read(jd, "scale", d.scale); Read(jd, "speed", d.speed);
            Read(jd, "duration", d.duration); Read(jd, "cooldown", d.cooldown); Read(jd, "effect", d.effect); Read(jd, "costStat", d.costStat);
            Read(jd, "cost", d.cost); Read(jd, "sound", d.sound);
            if (jd.contains("color")) { Read(jd, "color", d.color); d.tint = true; }
            if (jd.contains("abilities")) { d.replaceAbilities = true; for (auto& ja : jd["abilities"]) d.abilities.push_back(AbilityFromJson(ja)); }
            if (jd.contains("stats")) d.stats = ChangesFromJson(jd["stats"]);
            f.forms.push_back(d);
        }
    }
}
static void GrowthSceneToJson(Scene& scene, json& root) {
    json defs = json::array();
    for (auto& d : scene.growthDefs) {
        json stages = json::array();
        for (auto& st : d.stages) {
            json js = {{"scale", st.scale}};
            if (!st.mesh.empty()) js["mesh"] = st.mesh;
            if (st.tint) js["color"] = st.color;
            stages.push_back(js);
        }
        json jd = {{"name", d.name}, {"stages", stages}, {"perStage", d.perStage}, {"byTime", d.byTime}, {"needsWater", d.needsWater},
                   {"harvestCount", d.harvestCount}, {"regrowTo", d.regrowTo}};
        if (!d.seasons.empty()) jd["seasons"] = d.seasons;
        if (!d.seed.empty()) jd["seed"] = d.seed;
        if (!d.harvest.empty()) jd["harvest"] = d.harvest;
        defs.push_back(jd);
    }
    if (!defs.empty()) root["growth"] = defs;
}
static void GrowthSceneFromJson(Scene& scene, const json& root) {
    scene.growthDefs.clear();
    for (auto& jd : root.value("growth", json::array())) {
        GrowthDef d;
        Read(jd, "name", d.name); Read(jd, "perStage", d.perStage); Read(jd, "byTime", d.byTime); Read(jd, "needsWater", d.needsWater);
        Read(jd, "harvestCount", d.harvestCount); Read(jd, "regrowTo", d.regrowTo); Read(jd, "seasons", d.seasons); Read(jd, "seed", d.seed);
        Read(jd, "harvest", d.harvest);
        for (auto& js : jd.value("stages", json::array())) {
            GrowthStage st;
            Read(js, "mesh", st.mesh); Read(js, "scale", st.scale);
            if (js.contains("color")) { Read(js, "color", st.color); st.tint = true; }
            d.stages.push_back(st);
        }
        scene.growthDefs.push_back(d);
    }
}

static json EntityToJson(Entity e) {
    json je;
    auto& tag = e.Get<TagComponent>();
    je["id"] = std::to_string(e.ID());
    je["name"] = tag.name;
    if (!tag.tag.empty()) je["tag"] = tag.tag;
    if (!tag.active) je["active"] = false;
    auto& t = e.Get<TransformComponent>();
    je["transform"] = {{"position", t.position}, {"rotation", t.rotation}, {"scale", t.scale}};
    if (auto* c = e.TryGet<MeshRendererComponent>())
        je["meshRenderer"] = {{"mesh", c->mesh}, {"color", c->color}, {"texture", c->texture}, {"normalMap", c->normalMap},
                              {"ormMap", c->ormMap}, {"tiling", c->tiling}, {"uvOffset", c->uvOffset}, {"pixelArt", c->pixelArt}, {"metallic", c->metallic}, {"roughness", c->roughness},
                              {"normalStrength", c->normalStrength}, {"emissive", c->emissive}, {"emit", c->emit}, {"alphaCutoff", c->alphaCutoff},
                              {"doubleSided", c->doubleSided}, {"unlit", c->unlit}, {"castShadows", c->castShadows},
                              {"triplanar", c->triplanar}, {"triplanarScale", c->triplanarScale}, {"moss", c->moss},
                              {"wind", c->wind}, {"translucency", c->translucency}, {"useModelMaterials", c->useModelMaterials}, {"front", c->front}};
    if (auto* c = e.TryGet<MeshRendererComponent>(); c && (c->shading || c->rim > 0.0f || c->outline > 0.0f)) {
        auto& j = je["meshRenderer"];
        j["shading"] = c->shading; j["toonBands"] = c->toonBands; j["rim"] = c->rim; j["rimColor"] = c->rimColor;
        j["outline"] = c->outline; j["outlineColor"] = c->outlineColor;
    }
    if (auto* c = e.TryGet<MeshRendererComponent>(); c && !c->hiddenParts.empty()) je["meshRenderer"]["hide"] = c->hiddenParts;
    if (auto* c = e.TryGet<MeshRendererComponent>(); c && !c->surface.empty()) je["meshRenderer"]["surface"] = c->surface;
    if (auto* c = e.TryGet<AttachComponent>(); c && c->fromItem.empty())
        je["attach"] = {{"to", c->to}, {"bone", c->bone}, {"offset", c->offset}, {"rotation", c->rotation}, {"scale", c->scale}, {"own", c->own}};
    if (auto* c = e.TryGet<SpriteRendererComponent>())
        je["spriteRenderer"] = {{"color", c->color}, {"texture", c->texture}, {"order", c->order},
                                {"flipX", c->flipX}, {"pixelArt", c->pixelArt}, {"uvRect", c->uvRect}};
    if (auto* c = e.TryGet<CameraComponent>())
        je["camera"] = {{"primary", c->primary}, {"orthographic", c->orthographic}, {"fov", c->fov},
                        {"orthoSize", c->orthoSize}, {"near", c->nearClip}, {"far", c->farClip},
                        {"aperture", c->aperture}, {"focusDistance", c->focusDistance}};
    if (auto* c = e.TryGet<PointLightComponent>()) {
        je["pointLight"] = {{"color", c->color}, {"intensity", c->intensity}, {"range", c->range}, {"nightOnly", c->nightOnly}};
        if (c->cone > 0.0f) { je["pointLight"]["cone"] = c->cone; je["pointLight"]["down"] = c->down; je["pointLight"]["shadows"] = c->shadows; }
        if (c->real) je["pointLight"]["real"] = true;
        if (c->size != 0.06f) je["pointLight"]["size"] = c->size;
        if (c->bounce > 0.0f) je["pointLight"]["bounce"] = c->bounce;
        if (c->air != 1.0f) je["pointLight"]["air"] = c->air;
    }
    if (auto* c = e.TryGet<RigidBodyComponent>())
        je["rigidBody"] = {{"type", (int)c->type}, {"mass", c->mass}, {"gravityScale", c->gravityScale},
                           {"restitution", c->restitution}, {"friction", c->friction},
                           {"linearDrag", c->linearDrag}, {"lockZ", c->lockZ}, {"velocity", c->velocity},
                           {"stepHeight", c->stepHeight}, {"buoyancy", c->buoyancy}, {"freezeRotation", c->freezeRotation}};
    if (auto* c = e.TryGet<BoxColliderComponent>())
        je["boxCollider"] = {{"halfExtents", c->halfExtents}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
    if (auto* c = e.TryGet<SphereColliderComponent>())
        je["sphereCollider"] = {{"radius", c->radius}, {"offset", c->offset}, {"isTrigger", c->isTrigger}};
    if (auto* c = e.TryGet<ScriptComponent>()) {
        json list = json::array();
        for (auto& sl : c->slots) {
            json jb = {{"type", sl.type}};
            if (!sl.enabled) jb["enabled"] = false;
            json params = json::object();
            for (auto& [k, v] : sl.params.num) params[k] = v;
            for (auto& [k, v] : sl.params.text) params[k] = v;
            if (!params.empty()) jb["params"] = params;
            list.push_back(jb);
        }
        je["behaviours"] = list;
    }
    if (auto* c = e.TryGet<HealthComponent>())
        je["health"] = {{"hp", c->hp}, {"maxHp", c->maxHp - c->equipBonus}, {"destroyOnDeath", c->destroyOnDeath}, {"scoreOnDeath", c->scoreOnDeath},
                        {"deathEffect", c->deathEffect}, {"invulnerableTime", c->invulnerableTime}, {"onDeath", c->onDeath},
                        {"ragdoll", c->ragdoll}};
    if (auto* c = e.TryGet<RulesComponent>()) {
        json rules = json::array();
        for (auto& r : c->rules) {
            json steps = json::array();
            for (auto& st : r.steps) {
                json js = {{"action", (int)st.action}};
                if (!st.target.empty()) js["target"] = st.target;
                if (!st.text.empty()) js["text"] = st.text;
                if (st.vec != glm::vec3(0.0f)) js["vec"] = st.vec;
                js["value"] = st.value;
                if (st.delay > 0.0f) js["delay"] = st.delay;
                steps.push_back(js);
            }
            json jr = {{"when", (int)r.trigger}, {"once", r.once}, {"value", r.value}, {"do", steps}};
            if (!r.arg.empty()) jr["arg"] = r.arg;
            if (!r.requires.empty()) jr["requires"] = r.requires;
            rules.push_back(jr);
        }
        je["rules"] = rules;
    }
    if (auto* c = e.TryGet<AudioSourceComponent>())
    {
        je["audioSource"] = {{"clip", c->clip}, {"volume", c->volume}, {"loop", c->loop}, {"playOnStart", c->playOnStart}};
        auto& j = je["audioSource"];
        if (c->spatial) { j["spatial"] = true; j["range"] = c->range; }
        if (c->repeatMax > 0.0f) { j["repeatMin"] = c->repeatMin; j["repeatMax"] = c->repeatMax; }
        if (c->pitchVariation > 0.0f) j["pitchVariation"] = c->pitchVariation;
        if (c->group) j["group"] = c->group;
    }
    if (auto* c = e.TryGet<AnimatorComponent>())
    {
        je["animator"] = {{"clip", c->clip}, {"speed", c->speed}, {"loop", c->loop}, {"playing", c->playing},
                          {"inPlace", c->inPlace}, {"blendTime", c->blendTime}, {"keepPose", c->keepPose}};
        if (!c->clipMap.empty()) {
            json m = json::object();
            for (auto& [from, to] : c->clipMap) if (!from.empty() && !to.empty()) m[from] = to;
            je["animator"]["clipNames"] = m;
        }
    }
    if (auto* c = e.TryGet<TerrainComponent>())
        je["terrain"] = {{"seed", c->seed}, {"chunkSize", c->chunkSize}, {"resolution", c->resolution}, {"viewChunks", c->viewChunks},
                         {"heightScale", c->heightScale}, {"frequency", c->frequency}, {"octaves", c->octaves},
                         {"flatCenter", c->flatCenter}, {"flatRadius", c->flatRadius}, {"flatHeight", c->flatHeight},
                         {"pondCenter", c->pondCenter}, {"pondRadius", c->pondRadius}, {"pondDepth", c->pondDepth},
                         {"grassDensity", c->grassDensity}, {"treeDensity", c->treeDensity}, {"forest", c->forest}, {"rockDensity", c->rockDensity},
                         {"fernDensity", c->fernDensity}, {"bushDensity", c->bushDensity}, {"grassColorBase", c->grassColorBase},
                         {"grassColorTip", c->grassColorTip}, {"grassHeight", c->grassHeight}, {"tint", c->tint},
                         {"islandRadius", c->islandRadius}, {"islandCenter", c->islandCenter}, {"seaLevel", c->seaLevel},
                         {"snowHeight", c->snowHeight}};
    if (auto* c = e.TryGet<TerrainComponent>(); c && c->edits && !c->edits->tiles.empty()) {
        json tiles = json::array();
        for (auto& [key, t] : c->edits->tiles) {
            std::vector<uint8_t> bytes(t->h.size() * 2);
            bool any = false;
            for (size_t i = 0; i < t->h.size(); ++i) {
                int v = (int)std::lround(glm::clamp(t->h[i], -327.0f, 327.0f) * 100.0f);
                any |= v != 0;
                bytes[i * 2] = (uint8_t)(v & 0xff);
                bytes[i * 2 + 1] = (uint8_t)((v >> 8) & 0xff);
            }
            if (any) tiles.push_back({{"x", t->tx}, {"z", t->tz}, {"h", ToBase64(bytes)}});
        }
        je["terrain"]["edits"] = tiles;
    }
    if (auto* c = e.TryGet<WaterComponent>())
        je["water"] = {{"shallowColor", c->shallowColor}, {"deepColor", c->deepColor}, {"clarity", c->clarity}, {"waveStrength", c->waveStrength},
                       {"ocean", c->ocean}, {"waveHeight", c->waveHeight}, {"waveLength", c->waveLength}};
    if (auto* c = e.TryGet<GroundSnapComponent>()) je["snap"] = {{"offset", c->offset}, {"align", c->align}};
    if (auto* c = e.TryGet<ShapeComponent>()) {
        json params = json::object();
        for (auto& [k, v] : c->params.num) params[k] = v;
        je["shape"] = {{"type", c->type}, {"params", params}, {"collision", c->collision}};
    }
    if (auto* c = e.TryGet<FlammableComponent>())
        je["flammable"] = {{"burning", c->burning}, {"burnTime", c->burnTime}, {"spreadRadius", c->spreadRadius}, {"catchTime", c->catchTime},
                           {"damage", c->damage}, {"destroyWhenBurnt", c->destroyWhenBurnt}};
    if (auto* c = e.TryGet<ClothComponent>())
        je["cloth"] = {{"width", c->width}, {"height", c->height}, {"columns", c->columns}, {"rows", c->rows}, {"pin", c->pin},
                       {"stiffness", c->stiffness}, {"wind", c->wind}, {"gravity", c->gravity}, {"color", c->color},
                       {"texture", c->texture}, {"collidePlayer", c->collidePlayer}};
    if (auto* c = e.TryGet<HairComponent>())
        je["hair"] = {{"style", c->style}, {"strands", c->strands}, {"length", c->length}, {"width", c->width}, {"color", c->color},
                      {"stiffness", c->stiffness}, {"bone", c->bone}, {"offset", c->offset}, {"radius", c->radius}};
    if (auto* c = e.TryGet<DecalComponent>())
        je["decal"] = {{"texture", c->texture}, {"color", c->color}, {"roughness", c->roughness}, {"wetness", c->wetness}};
    if (auto* c = e.TryGet<ParticleEmitterComponent>())
        je["particles"] = {{"preset", c->preset}, {"texture", c->texture}, {"emitting", c->emitting}, {"loop", c->loop},
                           {"rate", c->rate}, {"burst", c->burst}, {"lifetime", c->lifetime}, {"lifetimeVariance", c->lifetimeVariance},
                           {"speed", c->speed}, {"speedVariance", c->speedVariance}, {"direction", c->direction}, {"spread", c->spread},
                           {"spawnBox", c->spawnBox}, {"gravity", c->gravity}, {"drag", c->drag}, {"startSize", c->startSize},
                           {"endSize", c->endSize}, {"startColor", c->startColor}, {"endColor", c->endColor}, {"spin", c->spin},
                           {"additive", c->additive}, {"lit", c->lit}, {"maxParticles", c->maxParticles}, {"duration", c->duration},
                           {"destroyWhenDone", c->destroyWhenDone}, {"wind", c->wind}, {"stretch", c->stretch}};
    if (auto* c = e.TryGet<DestructibleComponent>())
        je["destructible"] = {{"pieces", c->pieces}, {"force", c->force}, {"debrisLifetime", c->debrisLifetime}, {"dust", c->dust},
                              {"breakOnImpact", c->breakOnImpact}, {"impactSpeed", c->impactSpeed}, {"sound", c->sound}};
    if (auto* c = e.TryGet<CinematicComponent>()) {
        json keys = json::array();
        for (auto& k : c->keys)
            keys.push_back({{"time", k.time}, {"position", k.position}, {"rotation", k.rotation}, {"fov", k.fov},
                            {"focusDistance", k.focusDistance}, {"aperture", k.aperture}});
        je["cinematic"] = {{"keys", keys}, {"duration", c->duration}, {"playOnStart", c->playOnStart}, {"loop", c->loop},
                           {"letterbox", c->letterbox}, {"skippable", c->skippable}, {"subtitle", c->subtitle}};
    }
    SystemsToJson(e, je);
    CombatToJson(e, je);
    BrainToJson(e, je);
    ChangesEntityToJson(e, je);
    return je;
}

// ---------------------------------------------------------------- story ----
static json ActionsToJson(const std::vector<StoryAction>& v) {
    json a = json::array();
    for (auto& x : v) a.push_back({{"type", (int)x.type}, {"arg", x.arg}, {"value", x.value}});
    return a;
}
static std::vector<StoryAction> ActionsFromJson(const json& j) {
    std::vector<StoryAction> v;
    if (!j.is_array()) return v;
    for (auto& x : j) {
        StoryAction a;
        int t = 0; Read(x, "type", t); a.type = (StoryActionType)glm::clamp(t, 0, (int)StoryActionType::Count - 1);
        Read(x, "arg", a.arg); Read(x, "value", a.value);
        v.push_back(a);
    }
    return v;
}
static json StoryToJson(const std::vector<Dialogue>& ds) {
    json list = json::array();
    for (auto& d : ds) {
        json lines = json::array();
        for (auto& l : d.lines) {
            json jl = {{"speaker", l.speaker}, {"text", l.text}, {"next", l.next}, {"camera", (int)l.camera}};
            if (!l.actions.empty()) jl["actions"] = ActionsToJson(l.actions);
            if (!l.choices.empty()) {
                json cs = json::array();
                for (auto& c : l.choices) {
                    json jc = {{"text", c.text}, {"next", c.next}};
                    if (c.condition.type != StoryConditionType::Always)
                        jc["if"] = {{"type", (int)c.condition.type}, {"arg", c.condition.arg}, {"value", c.condition.value}};
                    if (!c.actions.empty()) jc["actions"] = ActionsToJson(c.actions);
                    cs.push_back(jc);
                }
                jl["choices"] = cs;
            }
            lines.push_back(jl);
        }
        json jd = {{"id", d.id}, {"speakerName", d.speakerName}, {"lines", lines}};
        if (d.when.type != StoryConditionType::Always) jd["when"] = {{"type", (int)d.when.type}, {"arg", d.when.arg}, {"value", d.when.value}};
        list.push_back(jd);
    }
    return list;
}
static std::vector<Dialogue> StoryFromJson(const json& j) {
    std::vector<Dialogue> ds;
    if (!j.is_array()) return ds;
    for (auto& jd : j) {
        Dialogue d;
        Read(jd, "id", d.id); Read(jd, "speakerName", d.speakerName);
        if (jd.contains("when")) {
            int t = 0; Read(jd["when"], "type", t);
            d.when.type = (StoryConditionType)glm::clamp(t, 0, (int)StoryConditionType::Count - 1);
            Read(jd["when"], "arg", d.when.arg); Read(jd["when"], "value", d.when.value);
        }
        for (auto& jl : jd.value("lines", json::array())) {
            DialogueLine l;
            Read(jl, "speaker", l.speaker); Read(jl, "text", l.text); Read(jl, "next", l.next);
            int cam = 0; Read(jl, "camera", cam); l.camera = (DialogueCamera)glm::clamp(cam, 0, (int)DialogueCamera::Count - 1);
            if (jl.contains("actions")) l.actions = ActionsFromJson(jl["actions"]);
            for (auto& jc : jl.value("choices", json::array())) {
                DialogueChoice c;
                Read(jc, "text", c.text); Read(jc, "next", c.next);
                if (jc.contains("if")) {
                    int t = 0; Read(jc["if"], "type", t);
                    c.condition.type = (StoryConditionType)glm::clamp(t, 0, (int)StoryConditionType::Count - 1);
                    Read(jc["if"], "arg", c.condition.arg); Read(jc["if"], "value", c.condition.value);
                }
                if (jc.contains("actions")) c.actions = ActionsFromJson(jc["actions"]);
                l.choices.push_back(c);
            }
            d.lines.push_back(l);
        }
        ds.push_back(d);
    }
    return ds;
}

std::string SceneSerializer::ToString(Scene& scene) {
    json root;
    root["engine"] = "Ember";
    root["version"] = 1;
    root["name"] = scene.name;
    if (scene.gameLanguage != "en") root["language"] = scene.gameLanguage;
    if (!scene.translations.empty()) {
        json tr = json::object();
        for (auto& [lang, table] : scene.translations) {
            json t = json::object();
            for (auto& [en, text] : table) if (!text.empty()) t[en] = text;
            if (!t.empty()) tr[lang] = t;
        }
        if (!tr.empty()) root["translations"] = tr;
    }
    root["gravity"] = scene.gravity;
    root["hud"] = {{"title", scene.hudTitle}, {"objective", scene.hudObjective}, {"compass", scene.hud.compass},
                   {"minimap", scene.hud.minimap}, {"health", scene.hud.health}, {"score", scene.hud.score}, {"timer", scene.hud.timer},
                   {"crosshair", scene.hud.crosshair}, {"scoreLabel", scene.hud.scoreLabel}, {"classSelect", scene.hud.classSelect}};
    if (!scene.hud.font.empty()) root["hud"]["font"] = scene.hud.font;
    if (!scene.hud.titleFont.empty()) root["hud"]["titleFont"] = scene.hud.titleFont;
    if (!scene.hud.elements.empty()) {
        json els = json::array();
        for (auto& el : scene.hud.elements) {
            json je = {{"type", el.type}, {"anchor", el.anchor}, {"offset", el.offset}, {"size", el.size}, {"color", el.color}, {"back", el.back},
                       {"fontSize", el.fontSize}};
            if (el.type == 0) je["text"] = el.text;
            if (el.type == 1) { je["stat"] = el.stat; je["text"] = el.text; }
            if (el.type == 2) je["image"] = el.image;
            if (!el.showIf.empty()) je["showIf"] = el.showIf;
            els.push_back(je);
        }
        root["hud"]["elements"] = els;
    }
    if (!scene.classes.empty()) {
        json list = json::array();
        for (auto& c : scene.classes)
            list.push_back({{"name", c.name}, {"description", c.description}, {"hp", c.hp}, {"stamina", c.stamina}, {"mana", c.mana},
                            {"speed", c.speed}, {"damage", c.damage}, {"attackSpeed", c.attackSpeed}, {"jumps", c.jumps},
                            {"attack", c.attack}, {"canBlock", c.canBlock}, {"healSpell", c.healSpell}, {"spellCost", c.spellCost},
                            {"healCost", c.healCost}, {"spellDamage", c.spellDamage}, {"dodgeCost", c.dodgeCost},
                            {"weaponRight", c.weaponRight}, {"weaponLeft", c.weaponLeft}, {"color", c.color}});
        root["classes"] = list;
    }
    if (!scene.dialogues.empty()) root["dialogues"] = StoryToJson(scene.dialogues);
    {
        auto& m = scene.menus;
        auto buttons = [](const std::vector<Scene::MenuButton>& v) {
            json a = json::array();
            for (auto& b : v) a.push_back({{"label", b.label}, {"action", b.action}, {"arg", b.arg}});
            return a;
        };
        root["menus"] = {{"titleScreen", m.titleScreen}, {"title", m.title}, {"subtitle", m.subtitle}, {"layout", m.layout},
                         {"buttonStyle", m.buttonStyle}, {"accent", m.accent}, {"textColor", m.textColor}, {"dim", m.dim},
                         {"titleSize", m.titleSize}, {"slowCamera", m.slowCamera}, {"pauseTitle", m.pauseTitle},
                         {"titleButtons", buttons(m.titleButtons)}, {"pauseButtons", buttons(m.pauseButtons)}};
    }
    if (!scene.quests.empty()) {
        json list = json::array();
        for (auto& q : scene.quests)
            list.push_back({{"id", q.id}, {"title", q.title}, {"description", q.description}, {"steps", q.steps}, {"main", q.mainStory},
                            {"rewardScore", q.rewardScore}, {"rewardItem", q.rewardItem}});
        root["quests"] = list;
    }
    auto& env = scene.environment;
    SystemsSceneToJson(scene, root);
    CombatSceneToJson(scene, root);
    GrowthSceneToJson(scene, root);
    root["environment"] = {
        {"skyTop", env.skyTop}, {"skyHorizon", env.skyHorizon}, {"ambient", env.ambient},
        {"sunDirection", env.sunDirection}, {"sunColor", env.sunColor}, {"sunIntensity", env.sunIntensity},
        {"shadows", env.shadows}, {"shadowDistance", env.shadowDistance}, {"fogDensity", env.fogDensity},
        {"drawSky", env.drawSky}, {"clearColor", env.clearColor}, {"ambientIntensity", env.ambientIntensity},
        {"fogHeightFalloff", env.fogHeightFalloff}, {"fogColor", env.fogColor}, {"clouds", env.clouds}, {"tonemap", env.tonemap},
        {"exposure", env.exposure}, {"bloom", env.bloom}, {"godRays", env.godRays}, {"contrast", env.contrast},
        {"saturation", env.saturation}, {"temperature", env.temperature}, {"vignette", env.vignette}, {"windStrength", env.windStrength},
        {"windDirection", env.windDirection}, {"dayNight", env.dayNight}, {"timeOfDay", env.timeOfDay}, {"dayLength", env.dayLength},
        {"weather", env.weather}, {"cloudCover", env.cloudCover}, {"volumetric", env.volumetric},
        {"aoIntensity", env.aoIntensity}, {"aoRadius", env.aoRadius}, {"cloudBase", env.cloudBase}, {"cloudThickness", env.cloudThickness},
        {"cloudDensity", env.cloudDensity}, {"cloudSpeed", env.cloudSpeed}, {"heat", env.heat}, {"dust", env.dust},
        {"lensEffects", env.lensEffects}, {"style", env.style}, {"styleAmount", env.styleAmount}, {"stylePixel", env.stylePixel},
        {"styleOutline", env.styleOutline}};
    if (!env.styleLayers.empty()) {
        json layers = json::array();
        for (auto& l : env.styleLayers) layers.push_back({{"style", l.style}, {"amount", l.amount}});
        root["environment"]["styleLayers"] = layers;
    }
    if (!env.lut.empty()) { root["environment"]["lut"] = env.lut; root["environment"]["lutAmount"] = env.lutAmount; }
    if (!env.postShader.empty()) { root["environment"]["postShader"] = env.postShader; root["environment"]["postParams"] = env.postParams; }

    json entities = json::array();
    scene.Each([&](Entity e) { if (e.Get<TagComponent>().tag != "__held") entities.push_back(EntityToJson(e)); });
    root["entities"] = entities;
    return root.dump(2);
}

static Entity EntityFromJson(Scene& scene, const json& je, bool keepId) {
            uint64_t id = 0;
    if (keepId && je.contains("id")) id = std::stoull(je["id"].get<std::string>());
    Entity e = scene.CreateEntity(je.value("name", "Entity"), id);
    auto& tag = e.Get<TagComponent>();
    Read(je, "tag", tag.tag);
    Read(je, "active", tag.active);
    if (je.contains("transform")) {
        auto& j = je["transform"]; auto& t = e.Get<TransformComponent>();
        Read(j, "position", t.position); Read(j, "rotation", t.rotation); Read(j, "scale", t.scale);
    }
    // "setup": true runs the behaviour's own setup first (adds rigid body, collider, tag...), so templates and
    // generated scenes stay short; anything written in the file still overrides it
    if (je.contains("behaviours"))
        for (auto& jb : je["behaviours"])
            if (jb.value("setup", false))
                if (const BehaviourInfo* info = ScriptRegistry::Info(jb.value("type", "")))
                    if (info->setup) info->setup(e);
    Read(je, "tag", e.Get<TagComponent>().tag);
    if (je.contains("meshRenderer")) {
        auto& j = je["meshRenderer"]; auto& c = e.Add<MeshRendererComponent>();
        Read(j, "mesh", c.mesh); Read(j, "color", c.color); Read(j, "texture", c.texture);
        Read(j, "normalMap", c.normalMap); Read(j, "ormMap", c.ormMap); Read(j, "tiling", c.tiling); Read(j, "uvOffset", c.uvOffset); Read(j, "pixelArt", c.pixelArt);
        Read(j, "metallic", c.metallic); Read(j, "roughness", c.roughness); Read(j, "normalStrength", c.normalStrength);
        Read(j, "emissive", c.emissive); Read(j, "emit", c.emit); Read(j, "alphaCutoff", c.alphaCutoff); Read(j, "doubleSided", c.doubleSided);
        Read(j, "unlit", c.unlit); Read(j, "castShadows", c.castShadows); Read(j, "triplanar", c.triplanar);
        Read(j, "triplanarScale", c.triplanarScale); Read(j, "moss", c.moss); Read(j, "wind", c.wind);
        Read(j, "translucency", c.translucency); Read(j, "useModelMaterials", c.useModelMaterials);
        Read(j, "front", c.front); Read(j, "surface", c.surface);
        Read(j, "shading", c.shading); Read(j, "toonBands", c.toonBands); Read(j, "rim", c.rim); Read(j, "rimColor", c.rimColor);
        Read(j, "outline", c.outline); Read(j, "outlineColor", c.outlineColor);
        Read(j, "hide", c.hiddenParts);
    }
    if (je.contains("attach")) {
        auto& j = je["attach"]; auto& c = e.Add<AttachComponent>();
        Read(j, "to", c.to); Read(j, "bone", c.bone); Read(j, "own", c.own); Read(j, "offset", c.offset); Read(j, "rotation", c.rotation); Read(j, "scale", c.scale);
    }
    if (je.contains("spriteRenderer")) {
        auto& j = je["spriteRenderer"]; auto& c = e.Add<SpriteRendererComponent>();
        Read(j, "color", c.color); Read(j, "texture", c.texture); Read(j, "order", c.order);
        Read(j, "flipX", c.flipX); Read(j, "pixelArt", c.pixelArt); Read(j, "uvRect", c.uvRect);
    }
    if (je.contains("camera")) {
        auto& j = je["camera"]; auto& c = e.Add<CameraComponent>();
        Read(j, "primary", c.primary); Read(j, "orthographic", c.orthographic); Read(j, "fov", c.fov);
        Read(j, "orthoSize", c.orthoSize); Read(j, "near", c.nearClip); Read(j, "far", c.farClip);
        Read(j, "aperture", c.aperture); Read(j, "focusDistance", c.focusDistance);
    }
    if (je.contains("pointLight")) {
        auto& j = je["pointLight"]; auto& c = e.Add<PointLightComponent>();
        Read(j, "color", c.color); Read(j, "intensity", c.intensity); Read(j, "range", c.range);
        Read(j, "nightOnly", c.nightOnly);
        Read(j, "cone", c.cone); Read(j, "down", c.down); Read(j, "shadows", c.shadows);
        Read(j, "real", c.real); Read(j, "size", c.size); Read(j, "bounce", c.bounce); Read(j, "air", c.air);
    }
    if (je.contains("rigidBody")) {
        auto& j = je["rigidBody"]; auto& c = e.Add<RigidBodyComponent>();
        int type = 1; Read(j, "type", type); c.type = (BodyType)type;
        Read(j, "mass", c.mass); Read(j, "gravityScale", c.gravityScale); Read(j, "restitution", c.restitution);
        Read(j, "friction", c.friction); Read(j, "linearDrag", c.linearDrag); Read(j, "lockZ", c.lockZ);
        Read(j, "velocity", c.velocity); Read(j, "stepHeight", c.stepHeight);
        Read(j, "buoyancy", c.buoyancy); Read(j, "freezeRotation", c.freezeRotation);
    }
    if (je.contains("boxCollider")) {
        auto& j = je["boxCollider"]; auto& c = e.Add<BoxColliderComponent>();
        Read(j, "halfExtents", c.halfExtents); Read(j, "offset", c.offset); Read(j, "isTrigger", c.isTrigger);
    }
    if (je.contains("sphereCollider")) {
        auto& j = je["sphereCollider"]; auto& c = e.Add<SphereColliderComponent>();
        Read(j, "radius", c.radius); Read(j, "offset", c.offset); Read(j, "isTrigger", c.isTrigger);
    }
    if (je.contains("script")) {   // 1.x / 2.x scenes: one script class
        std::string cls = je["script"].value("class", "");
        if (!cls.empty()) e.GetOrAdd<ScriptComponent>().Add(cls);
    }
    if (je.contains("behaviours")) {
        auto& sc = e.GetOrAdd<ScriptComponent>();
        for (auto& jb : je["behaviours"]) {
            BehaviourSlot sl;
            sl.type = jb.value("type", "");
            if (sl.type.empty()) continue;
            sl.enabled = jb.value("enabled", true);
            if (jb.contains("params")) ReadParams(jb["params"], sl.params, ScriptRegistry::Info(sl.type));
            sc.slots.push_back(sl);
        }
    }
    if (je.contains("health")) {
        auto& j = je["health"]; auto& c = e.Add<HealthComponent>();
        Read(j, "hp", c.hp); Read(j, "maxHp", c.maxHp); Read(j, "destroyOnDeath", c.destroyOnDeath);
        Read(j, "scoreOnDeath", c.scoreOnDeath); Read(j, "deathEffect", c.deathEffect);
        Read(j, "invulnerableTime", c.invulnerableTime); Read(j, "onDeath", c.onDeath); Read(j, "ragdoll", c.ragdoll);
    }
    if (je.contains("rules")) {
        auto& c = e.Add<RulesComponent>();
        for (auto& jr : je["rules"]) {
            Rule r;
            r.trigger = (RuleTrigger)jr.value("when", 1);
            r.once = jr.value("once", true);
            r.value = jr.value("value", 1.0f);
            r.arg = jr.value("arg", "");
            r.requires = jr.value("requires", "");
            for (auto& js : jr.value("do", json::array())) {
                RuleStep st;
                st.action = (RuleAction)js.value("action", 0);
                st.target = js.value("target", "");
                st.text = js.value("text", "");
                Read(js, "vec", st.vec);
                st.value = js.value("value", 1.0f);
                st.delay = js.value("delay", 0.0f);
                r.steps.push_back(st);
            }
            c.rules.push_back(r);
        }
    }
    if (je.contains("animator")) {
        auto& j = je["animator"]; auto& c = e.Add<AnimatorComponent>();
        Read(j, "clip", c.clip); Read(j, "speed", c.speed); Read(j, "loop", c.loop); Read(j, "playing", c.playing);
        Read(j, "inPlace", c.inPlace); Read(j, "blendTime", c.blendTime); Read(j, "keepPose", c.keepPose);
        if (j.contains("clipNames") && j["clipNames"].is_object())
            for (auto& [k, v] : j["clipNames"].items()) if (v.is_string()) c.clipMap.push_back({k, v.get<std::string>()});
    }
    if (je.contains("terrain")) {
        auto& j = je["terrain"]; auto& c = e.Add<TerrainComponent>();
        Read(j, "seed", c.seed); Read(j, "chunkSize", c.chunkSize); Read(j, "resolution", c.resolution);
        Read(j, "viewChunks", c.viewChunks); Read(j, "heightScale", c.heightScale); Read(j, "frequency", c.frequency);
        Read(j, "octaves", c.octaves); Read(j, "flatCenter", c.flatCenter); Read(j, "flatRadius", c.flatRadius);
        Read(j, "flatHeight", c.flatHeight); Read(j, "pondCenter", c.pondCenter); Read(j, "pondRadius", c.pondRadius);
        Read(j, "pondDepth", c.pondDepth); Read(j, "grassDensity", c.grassDensity); Read(j, "treeDensity", c.treeDensity); Read(j, "forest", c.forest);
        Read(j, "rockDensity", c.rockDensity); Read(j, "fernDensity", c.fernDensity); Read(j, "bushDensity", c.bushDensity);
        Read(j, "grassColorBase", c.grassColorBase); Read(j, "grassColorTip", c.grassColorTip);
        Read(j, "grassHeight", c.grassHeight); Read(j, "tint", c.tint);
        Read(j, "islandRadius", c.islandRadius); Read(j, "islandCenter", c.islandCenter);
        Read(j, "seaLevel", c.seaLevel); Read(j, "snowHeight", c.snowHeight);
        if (j.contains("edits") && j["edits"].is_array() && !j["edits"].empty()) {
            auto ed = std::make_shared<TerrainEdits>();
            for (auto& jt : j["edits"]) {
                auto t = std::make_shared<TerrainEdits::Tile>();
                t->tx = jt.value("x", 0); t->tz = jt.value("z", 0);
                auto bytes = FromBase64(jt.value("h", std::string()));
                t->h.assign(TerrainEdits::kRes * TerrainEdits::kRes, 0.0f);
                for (size_t i = 0; i < t->h.size() && i * 2 + 1 < bytes.size(); ++i)
                    t->h[i] = (int16_t)(bytes[i * 2] | (bytes[i * 2 + 1] << 8)) / 100.0f;
                ed->tiles[TerrainEdits::Key(t->tx, t->tz)] = t;
            }
            c.edits = ed;
        }
    }
    if (je.contains("water")) {
        auto& j = je["water"]; auto& c = e.Add<WaterComponent>();
        Read(j, "shallowColor", c.shallowColor); Read(j, "deepColor", c.deepColor); Read(j, "clarity", c.clarity);
        Read(j, "waveStrength", c.waveStrength);
        Read(j, "ocean", c.ocean); Read(j, "waveHeight", c.waveHeight); Read(j, "waveLength", c.waveLength);
    }
    if (je.contains("shape")) {
        auto& j = je["shape"]; auto& c = e.Add<ShapeComponent>();
        Read(j, "type", c.type); Read(j, "collision", c.collision);
        if (j.contains("params")) ReadParams(j["params"], c.params, ShapeRegistry::Info(c.type));
        c.dirty = true;
    }
    if (je.contains("snap")) {
        auto& j = je["snap"]; auto& c = e.Add<GroundSnapComponent>();
        Read(j, "offset", c.offset); Read(j, "align", c.align);
    }
    if (je.contains("flammable")) {
        auto& j = je["flammable"]; auto& c = e.Add<FlammableComponent>();
        Read(j, "burning", c.burning); Read(j, "burnTime", c.burnTime); Read(j, "spreadRadius", c.spreadRadius);
        Read(j, "catchTime", c.catchTime); Read(j, "damage", c.damage); Read(j, "destroyWhenBurnt", c.destroyWhenBurnt);
    }
    if (je.contains("cloth")) {
        auto& j = je["cloth"]; auto& c = e.Add<ClothComponent>();
        Read(j, "width", c.width); Read(j, "height", c.height); Read(j, "columns", c.columns); Read(j, "rows", c.rows);
        Read(j, "pin", c.pin); Read(j, "stiffness", c.stiffness); Read(j, "wind", c.wind); Read(j, "gravity", c.gravity);
        Read(j, "color", c.color); Read(j, "texture", c.texture); Read(j, "collidePlayer", c.collidePlayer);
    }
    if (je.contains("hair")) {
        auto& j = je["hair"]; auto& c = e.Add<HairComponent>();
        Read(j, "style", c.style); Read(j, "strands", c.strands); Read(j, "length", c.length); Read(j, "width", c.width);
        Read(j, "color", c.color); Read(j, "stiffness", c.stiffness); Read(j, "bone", c.bone); Read(j, "offset", c.offset);
        Read(j, "radius", c.radius);
    }
    if (je.contains("decal")) {
        auto& j = je["decal"]; auto& c = e.Add<DecalComponent>();
        Read(j, "texture", c.texture); Read(j, "color", c.color); Read(j, "roughness", c.roughness); Read(j, "wetness", c.wetness);
    }
    if (je.contains("particles")) {
        auto& j = je["particles"]; auto& c = e.Add<ParticleEmitterComponent>();
        if (j.contains("preset")) ApplyParticlePreset(c, j["preset"].get<std::string>());   // preset first, fields override
        Read(j, "texture", c.texture); Read(j, "emitting", c.emitting); Read(j, "loop", c.loop);
        Read(j, "rate", c.rate); Read(j, "burst", c.burst); Read(j, "lifetime", c.lifetime); Read(j, "lifetimeVariance", c.lifetimeVariance);
        Read(j, "speed", c.speed); Read(j, "speedVariance", c.speedVariance); Read(j, "direction", c.direction); Read(j, "spread", c.spread);
        Read(j, "spawnBox", c.spawnBox); Read(j, "gravity", c.gravity); Read(j, "drag", c.drag); Read(j, "startSize", c.startSize);
        Read(j, "endSize", c.endSize); Read(j, "startColor", c.startColor); Read(j, "endColor", c.endColor); Read(j, "spin", c.spin);
        Read(j, "additive", c.additive); Read(j, "lit", c.lit); Read(j, "maxParticles", c.maxParticles); Read(j, "duration", c.duration);
        Read(j, "destroyWhenDone", c.destroyWhenDone); Read(j, "wind", c.wind); Read(j, "stretch", c.stretch);
    }
    if (je.contains("destructible")) {
        auto& j = je["destructible"]; auto& c = e.Add<DestructibleComponent>();
        Read(j, "pieces", c.pieces); Read(j, "force", c.force); Read(j, "debrisLifetime", c.debrisLifetime); Read(j, "dust", c.dust);
        Read(j, "breakOnImpact", c.breakOnImpact); Read(j, "impactSpeed", c.impactSpeed); Read(j, "sound", c.sound);
    }
    if (je.contains("cinematic")) {
        auto& j = je["cinematic"]; auto& c = e.Add<CinematicComponent>();
        Read(j, "duration", c.duration); Read(j, "playOnStart", c.playOnStart); Read(j, "loop", c.loop);
        Read(j, "letterbox", c.letterbox); Read(j, "skippable", c.skippable); Read(j, "subtitle", c.subtitle);
        for (auto& k : j.value("keys", json::array())) {
            CameraKey ck;
            Read(k, "time", ck.time); Read(k, "position", ck.position); Read(k, "rotation", ck.rotation); Read(k, "fov", ck.fov);
            Read(k, "focusDistance", ck.focusDistance); Read(k, "aperture", ck.aperture);
            c.keys.push_back(ck);
        }
    }
    if (je.contains("audioSource")) {
        auto& j = je["audioSource"]; auto& c = e.Add<AudioSourceComponent>();
        Read(j, "clip", c.clip); Read(j, "volume", c.volume); Read(j, "loop", c.loop); Read(j, "playOnStart", c.playOnStart);
        Read(j, "spatial", c.spatial); Read(j, "range", c.range); Read(j, "repeatMin", c.repeatMin); Read(j, "repeatMax", c.repeatMax);
        Read(j, "pitchVariation", c.pitchVariation); Read(j, "group", c.group);
    }
    SystemsFromJson(e, je);
    CombatFromJson(e, je);
    BrainFromJson(e, je);
    ChangesEntityFromJson(e, je);
    return e;
}

bool SceneSerializer::FromString(Scene& scene, const std::string& text) {
    json root = json::parse(text, nullptr, false);
    if (root.is_discarded()) { EMBER_ERROR("Scene file is not valid JSON"); return false; }
    try {
        scene.Clear();
        Read(root, "name", scene.name);
        scene.gameLanguage = root.value("language", std::string("en"));
        for (auto& [lang, table] : scene.translations) ForgetGameTexts(&table);
        scene.translations.clear();
        if (root.contains("translations") && root["translations"].is_object())
            for (auto& [lang, t] : root["translations"].items())
                if (t.is_object()) for (auto& [en, text] : t.items()) if (text.is_string()) scene.translations[lang][en] = text.get<std::string>();
        Read(root, "gravity", scene.gravity);
        scene.hudTitle.clear(); scene.hudObjective.clear();
        scene.hud = Scene::HudSettings();
        scene.classes.clear();
        for (auto& jc : root.value("classes", json::array())) {
            Scene::CharacterClass c;
            Read(jc, "name", c.name); Read(jc, "description", c.description); Read(jc, "hp", c.hp); Read(jc, "stamina", c.stamina);
            Read(jc, "mana", c.mana); Read(jc, "speed", c.speed); Read(jc, "damage", c.damage); Read(jc, "attackSpeed", c.attackSpeed);
            Read(jc, "jumps", c.jumps); Read(jc, "attack", c.attack); Read(jc, "canBlock", c.canBlock); Read(jc, "healSpell", c.healSpell);
            Read(jc, "spellCost", c.spellCost); Read(jc, "healCost", c.healCost); Read(jc, "spellDamage", c.spellDamage);
            Read(jc, "dodgeCost", c.dodgeCost); Read(jc, "weaponRight", c.weaponRight); Read(jc, "weaponLeft", c.weaponLeft);
            Read(jc, "color", c.color);
            scene.classes.push_back(c);
        }
        scene.dialogues.clear();
        if (root.contains("dialogues")) scene.dialogues = StoryFromJson(root["dialogues"]);
        scene.menus = Scene::MenuSettings();
        if (root.contains("menus")) {
            auto& j = root["menus"];
            auto& m = scene.menus;
            Read(j, "titleScreen", m.titleScreen); Read(j, "title", m.title); Read(j, "subtitle", m.subtitle); Read(j, "layout", m.layout);
            Read(j, "buttonStyle", m.buttonStyle); Read(j, "accent", m.accent); Read(j, "textColor", m.textColor); Read(j, "dim", m.dim);
            Read(j, "titleSize", m.titleSize); Read(j, "slowCamera", m.slowCamera); Read(j, "pauseTitle", m.pauseTitle);
            auto buttons = [&](const char* key, std::vector<Scene::MenuButton>& out) {
                if (!j.contains(key) || !j[key].is_array()) return;
                out.clear();
                for (auto& jb : j[key]) { Scene::MenuButton b; Read(jb, "label", b.label); Read(jb, "action", b.action); Read(jb, "arg", b.arg); out.push_back(b); }
            };
            buttons("titleButtons", m.titleButtons);
            buttons("pauseButtons", m.pauseButtons);
        }
        SystemsSceneFromJson(scene, root);
        CombatSceneFromJson(scene, root);
        GrowthSceneFromJson(scene, root);
        scene.quests.clear();
        for (auto& jq : root.value("quests", json::array())) {
            Quest q;
            Read(jq, "id", q.id); Read(jq, "title", q.title); Read(jq, "description", q.description); Read(jq, "main", q.mainStory);
            Read(jq, "rewardScore", q.rewardScore); Read(jq, "rewardItem", q.rewardItem);
            for (auto& st : jq.value("steps", json::array())) if (st.is_string()) q.steps.push_back(st.get<std::string>());
            scene.quests.push_back(q);
        }
        if (root.contains("hud")) {
            auto& j = root["hud"];
            Read(j, "title", scene.hudTitle); Read(j, "objective", scene.hudObjective);
            Read(j, "compass", scene.hud.compass); Read(j, "minimap", scene.hud.minimap); Read(j, "health", scene.hud.health);
            Read(j, "score", scene.hud.score); Read(j, "timer", scene.hud.timer); Read(j, "crosshair", scene.hud.crosshair);
            Read(j, "scoreLabel", scene.hud.scoreLabel); Read(j, "classSelect", scene.hud.classSelect);
            scene.hud.font = j.value("font", std::string()); scene.hud.titleFont = j.value("titleFont", std::string());
            for (auto& je : j.value("elements", json::array())) {
                Scene::HudSettings::Element el;
                Read(je, "type", el.type); Read(je, "text", el.text); Read(je, "stat", el.stat); Read(je, "image", el.image);
                Read(je, "anchor", el.anchor); Read(je, "offset", el.offset); Read(je, "size", el.size); Read(je, "color", el.color);
                Read(je, "back", el.back); Read(je, "fontSize", el.fontSize); Read(je, "showIf", el.showIf);
                scene.hud.elements.push_back(el);
            }
        }
        if (root.contains("environment")) {
            auto& j = root["environment"];
            auto& env = scene.environment;
            Read(j, "skyTop", env.skyTop); Read(j, "skyHorizon", env.skyHorizon); Read(j, "ambient", env.ambient);
            Read(j, "sunDirection", env.sunDirection); Read(j, "sunColor", env.sunColor);
            Read(j, "sunIntensity", env.sunIntensity); Read(j, "shadows", env.shadows);
            Read(j, "shadowDistance", env.shadowDistance); Read(j, "fogDensity", env.fogDensity);
            Read(j, "drawSky", env.drawSky); Read(j, "clearColor", env.clearColor);
            Read(j, "ambientIntensity", env.ambientIntensity); Read(j, "fogHeightFalloff", env.fogHeightFalloff);
            Read(j, "fogColor", env.fogColor); Read(j, "clouds", env.clouds); Read(j, "tonemap", env.tonemap);
            Read(j, "exposure", env.exposure); Read(j, "bloom", env.bloom); Read(j, "godRays", env.godRays);
            Read(j, "contrast", env.contrast); Read(j, "saturation", env.saturation); Read(j, "temperature", env.temperature);
            Read(j, "vignette", env.vignette); Read(j, "windStrength", env.windStrength);
            Read(j, "windDirection", env.windDirection); Read(j, "dayNight", env.dayNight); Read(j, "timeOfDay", env.timeOfDay);
            Read(j, "dayLength", env.dayLength); Read(j, "weather", env.weather); Read(j, "cloudCover", env.cloudCover);
            Read(j, "volumetric", env.volumetric); Read(j, "aoIntensity", env.aoIntensity); Read(j, "aoRadius", env.aoRadius);
            Read(j, "cloudBase", env.cloudBase); Read(j, "cloudThickness", env.cloudThickness);
            Read(j, "cloudDensity", env.cloudDensity); Read(j, "cloudSpeed", env.cloudSpeed);
            Read(j, "heat", env.heat); Read(j, "dust", env.dust); Read(j, "lensEffects", env.lensEffects);
            Read(j, "style", env.style); Read(j, "styleAmount", env.styleAmount); Read(j, "stylePixel", env.stylePixel);
            Read(j, "styleOutline", env.styleOutline);
            env.styleLayers.clear();
            if (j.contains("styleLayers") && j["styleLayers"].is_array())
                for (auto& l : j["styleLayers"]) env.styleLayers.push_back({l.value("style", 0), l.value("amount", 1.0f)});
            env.lut = j.value("lut", std::string()); env.lutAmount = j.value("lutAmount", 1.0f);
            env.postShader = j.value("postShader", std::string()); Read(j, "postParams", env.postParams);
        }
        for (auto& je : root.value("entities", json::array())) EntityFromJson(scene, je, true);
    } catch (const std::exception& ex) {
        EMBER_ERROR("Failed to read scene: %s", ex.what());
        return false;
    }
    scene.SnapToGround();
    return true;
}

std::string SceneSerializer::EntityToString(Entity e) {
    json je = EntityToJson(e);
    je.erase("id");
    return je.dump(1);
}

Entity SceneSerializer::EntityFromString(Scene& scene, const std::string& text) {
    json je = json::parse(text, nullptr, false);
    if (je.is_discarded() || !je.is_object()) { EMBER_ERROR("Object data is not valid JSON"); return {}; }
    try {
        Entity e = EntityFromJson(scene, je, false);
        scene.SnapToGround();
        return e;
    } catch (const std::exception& ex) {
        EMBER_ERROR("Failed to read object: %s", ex.what());
        return {};
    }
}

bool SceneSerializer::Save(Scene& scene, const std::string& path) {
    bool ok = WriteTextFile(path, ToString(scene));
    if (ok) EMBER_INFO("Saved scene '%s'", path.c_str());
    else EMBER_ERROR("Could not write '%s'", path.c_str());
    return ok;
}

bool SceneSerializer::Load(Scene& scene, const std::string& path) {
    std::string text;
    if (!ReadTextFile(AssetPath(path), text)) { EMBER_ERROR("Scene '%s' not found", path.c_str()); return false; }
    bool ok = FromString(scene, text);
    if (ok) EMBER_INFO("Loaded scene '%s' (%zu entities)", path.c_str(), scene.EntityCount());
    return ok;
}

} // namespace ember
