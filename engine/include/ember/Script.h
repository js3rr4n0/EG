#pragma once
// Native C++ gameplay scripts. Write a class deriving from Script and register it:
//
//   class Spinner : public ember::Script {
//       void OnUpdate(float dt) override { Transform().rotation.y += 90.0f * dt; }
//   };
//   EMBER_SCRIPT(Spinner)
//
// The class then appears in the editor's "Script" dropdown.
#include "ember/Scene.h"
#include "ember/Window.h"
#include "ember/Audio.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace ember {

class Script {
public:
    virtual ~Script() = default;
    virtual void OnCreate() {}
    virtual void OnUpdate(float dt) { (void)dt; }
    virtual void OnDestroy() {}
    virtual void OnCollision(Entity other) { (void)other; }   // solid contact began
    virtual void OnTrigger(Entity other) { (void)other; }     // entered a trigger

    Entity entity;
    TransformComponent& Transform() { return entity.Transform(); }
    template <typename T> T& Get() { return entity.Get<T>(); }
    template <typename T> T* TryGet() { return entity.TryGet<T>(); }
    Scene& World() { return *entity.GetScene(); }
    void Destroy(Entity e) { World().DestroyEntity(e); }
};

class ScriptRegistry {
public:
    using Factory = std::function<Script*()>;
    static std::map<std::string, Factory>& All();
    static bool Register(const std::string& name, Factory f);
    static Script* Create(const std::string& name);
};

#define EMBER_SCRIPT(ClassName) \
    static const bool ClassName##_registered = ::ember::ScriptRegistry::Register(#ClassName, [] { return static_cast<::ember::Script*>(new ClassName()); });

} // namespace ember
