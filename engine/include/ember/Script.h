#pragma once
// Behaviours: what objects do (player controls, enemies, collectibles, doors...).
//
// Game makers pick them in the editor and tweak their parameters - no code needed.
// Programmers add new ones by deriving from Script and registering them with a description:
//
//   class Spinner : public ember::Script {
//       void OnUpdate(float dt) override { Transform().rotation.y += P("speed") * dt; }
//   };
//   EMBER_BEHAVIOUR(Spinner, ember::BehaviourInfo("Spinner", "Movement", "Rotates forever.")
//                                .Float("speed", "Speed", 90, 0, 720, "Degrees per second"))
//
// EMBER_SCRIPT(Class) still works for behaviours without a description.
#include "ember/Scene.h"
#include "ember/Window.h"
#include "ember/Audio.h"

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ember {

enum class ParamType { Float, Int, Bool, Text, Vec3, Color, Choice, Entity, Sound, Model, Texture, Key, Tag, ClassRef, Script };   // Script: a .lua file (4.0)

struct ParamInfo {
    std::string key, label, tip;
    ParamType type = ParamType::Float;
    float def = 0.0f, min = 0.0f, max = 1.0f;
    glm::vec4 defVec{0.0f};
    std::string defText;
    std::string choices;              // Choice: "A|B|C"
};

struct BehaviourInfo {
    std::string id, name, category, description, icon;
    std::vector<ParamInfo> params;
    std::function<void(Entity)> setup;   // adds what it needs (rigid body, collider, tag...) when added in the editor
    bool hidden = false;                 // legacy / internal: not offered in the picker

    BehaviourInfo() = default;
    BehaviourInfo(std::string displayName, std::string cat, std::string desc, std::string ic = "")
        : name(std::move(displayName)), category(std::move(cat)), description(std::move(desc)), icon(std::move(ic)) {}
    BehaviourInfo& Float(const char* k, const char* l, float d, float lo, float hi, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Float; p.def = d; p.min = lo; p.max = hi; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Int(const char* k, const char* l, int d, int lo, int hi, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Int; p.def = (float)d; p.min = (float)lo; p.max = (float)hi; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Bool(const char* k, const char* l, bool d, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Bool; p.def = d ? 1.0f : 0.0f; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Text(const char* k, const char* l, const char* d, const char* t = "", ParamType type = ParamType::Text) {
        ParamInfo p; p.key = k; p.label = l; p.type = type; p.defText = d; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Vec3(const char* k, const char* l, glm::vec3 d, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Vec3; p.defVec = glm::vec4(d, 0.0f); p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Color(const char* k, const char* l, glm::vec4 d, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Color; p.defVec = d; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Choice(const char* k, const char* l, const char* options, int d, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::Choice; p.choices = options; p.def = (float)d; p.tip = t;
        params.push_back(p); return *this;
    }
    // Index into the scene's character classes (the editor lists their names).
    BehaviourInfo& Class(const char* k, const char* l, int d, const char* t = "") {
        ParamInfo p; p.key = k; p.label = l; p.type = ParamType::ClassRef; p.def = (float)d; p.min = 0; p.max = 31; p.tip = t;
        params.push_back(p); return *this;
    }
    BehaviourInfo& Icon(const char* i) { icon = i; return *this; }
    BehaviourInfo& Setup(std::function<void(Entity)> fn) { setup = std::move(fn); return *this; }
    BehaviourInfo& Hidden() { hidden = true; return *this; }
    const ParamInfo* Find(const std::string& key) const {
        for (auto& p : params) if (p.key == key) return &p;
        return nullptr;
    }
};

class Script {
public:
    virtual ~Script() = default;
    virtual void OnCreate() {}
    virtual void OnUpdate(float dt) { (void)dt; }
    virtual void OnDestroy() {}
    virtual void OnCollision(Entity other) { (void)other; }   // solid contact began
    virtual void OnTrigger(Entity other) { (void)other; }     // entered a trigger
    virtual void OnDeath() {}                                  // its HealthComponent reached 0
    virtual void OnInteract(Entity user, const std::string& action) { (void)user; (void)action; }   // someone finished an interaction with it (4.0)

    Entity entity;
    BehaviourSlot* slot = nullptr;
    const BehaviourInfo* info = nullptr;
    TransformComponent& Transform() { return entity.Transform(); }
    template <typename T> T& Get() { return entity.Get<T>(); }
    template <typename T> T* TryGet() { return entity.TryGet<T>(); }
    Scene& World() { return *entity.GetScene(); }
    void Destroy(Entity e) { World().DestroyEntity(e); }

    // Parameters (editor values, falling back to the registered defaults)
    float P(const std::string& key) const;
    bool PB(const std::string& key) const { return P(key) > 0.5f; }
    int PI(const std::string& key) const { return (int)std::lround(P(key)); }
    std::string PS(const std::string& key) const;
    glm::vec3 PV(const std::string& key) const;
    glm::vec4 PC(const std::string& key) const;
};

class ScriptRegistry {
public:
    using Factory = std::function<Script*()>;
    struct Entry { Factory create; BehaviourInfo info; };
    static std::map<std::string, Entry>& All();
    static bool Register(const std::string& name, Factory f, BehaviourInfo info = {});
    static Script* Create(const std::string& name);
    static const BehaviourInfo* Info(const std::string& name);
    // Fills a slot's parameters with the registered defaults (keeps existing values).
    static void ApplyDefaults(BehaviourSlot& slot);
};

#define EMBER_SCRIPT(ClassName) \
    static const bool ClassName##_registered = ::ember::ScriptRegistry::Register(#ClassName, [] { return static_cast<::ember::Script*>(new ClassName()); });
#define EMBER_BEHAVIOUR(ClassName, ...) \
    static const bool ClassName##_registered = ::ember::ScriptRegistry::Register(#ClassName, [] { return static_cast<::ember::Script*>(new ClassName()); }, __VA_ARGS__);

} // namespace ember
