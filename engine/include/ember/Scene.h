#pragma once
#include "ember/Components.h"
#include "ember/Renderer.h"

#include <entt/entt.hpp>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <unordered_map>

namespace ember {

class Scene;
class TerrainSystem;
class Model;
struct Pose;

// Lightweight handle to an entity inside a Scene.
class Entity {
public:
    Entity() = default;
    Entity(entt::entity h, Scene* s) : m_handle(h), m_scene(s) {}

    template <typename T, typename... Args> T& Add(Args&&... args);
    template <typename T> T& Get();
    template <typename T> T* TryGet();
    template <typename T> bool Has() const;
    template <typename T> void Remove();
    template <typename T, typename... Args> T& GetOrAdd(Args&&... args);

    bool Valid() const;
    uint64_t ID();
    const std::string& Name();
    TransformComponent& Transform() { return Get<TransformComponent>(); }

    entt::entity Handle() const { return m_handle; }
    Scene* GetScene() const { return m_scene; }
    explicit operator bool() const { return Valid(); }
    bool operator==(const Entity& o) const { return m_handle == o.m_handle && m_scene == o.m_scene; }
    bool operator!=(const Entity& o) const { return !(*this == o); }

private:
    entt::entity m_handle = entt::null;
    Scene* m_scene = nullptr;
};

class Scene {
public:
    Scene();
    ~Scene();

    Entity CreateEntity(const std::string& name = "Entity", uint64_t id = 0);
    void DestroyEntity(Entity e);          // deferred while playing
    Entity Duplicate(Entity e);
    Entity FindByName(const std::string& name);
    Entity FindByID(uint64_t id);
    std::vector<Entity> FindAllWithTag(const std::string& tag);
    Entity PrimaryCamera();
    size_t EntityCount() const;
    void Clear();

    // Runtime
    void Start();                          // scripts OnCreate, audio playOnStart
    void Stop();
    void Update(float dt);                 // scripts + physics + animation
    void AnimatePreview(float dt);         // advance animations only (editor preview)
    bool Running() const { return m_running; }
    bool paused = false;
    float timeScale = 1.0f;

    // Rendering: these call Renderer::BeginScene and submit everything; call Renderer::EndScene() after
    // adding any extra debug drawing.
    void Render(int width, int height);                                 // through primary camera
    void Render(const RenderCamera& camera, int width, int height);    // explicit camera (editor)
    void DrawColliders();                                               // debug wireframes
    RenderCamera CameraFor(Entity camera, int width, int height);
    // Ground height from a Terrain component, if any.
    bool TerrainHeight(float x, float z, float& height);
    TerrainSystem* Terrain() { return m_terrain.get(); }
    // Animation info for the editor's animation viewer
    struct AnimInfo { float time = 0, duration = 0; int clip = -1; };
    AnimInfo Animation(Entity e);

    // Scene settings
    std::string name = "Untitled";
    Environment environment;
    glm::vec3 gravity{0.0f, -20.0f, 0.0f};
    // Simple on-screen quest text shown by the player app (scripts can change it).
    std::string hudTitle, hudObjective;

    entt::registry& Registry() { return m_registry; }

    // Iterate every entity (in creation order).
    void Each(const std::function<void(Entity)>& fn);

private:
    friend class Entity;
    void StepPhysics(float dt);
    void FlushDestroyed();
    void UpdateAnimations(float dt);

    struct AnimState;
    std::unordered_map<entt::entity, std::shared_ptr<AnimState>> m_anim;
    std::unique_ptr<TerrainSystem> m_terrain;

    entt::registry m_registry;
    bool m_running = false;
    float m_accumulator = 0.0f;
    std::vector<entt::entity> m_pendingDestroy;
    std::vector<std::pair<entt::entity, entt::entity>> m_contacts, m_prevContacts;
};

// ---- Entity template implementations --------------------------------------
template <typename T, typename... Args> T& Entity::Add(Args&&... args) {
    return m_scene->m_registry.emplace_or_replace<T>(m_handle, std::forward<Args>(args)...);
}
template <typename T> T& Entity::Get() { return m_scene->m_registry.get<T>(m_handle); }
template <typename T> T* Entity::TryGet() { return m_scene->m_registry.try_get<T>(m_handle); }
template <typename T> bool Entity::Has() const { return m_scene->m_registry.all_of<T>(m_handle); }
template <typename T> void Entity::Remove() { m_scene->m_registry.remove<T>(m_handle); }
template <typename T, typename... Args> T& Entity::GetOrAdd(Args&&... args) {
    return m_scene->m_registry.get_or_emplace<T>(m_handle, std::forward<Args>(args)...);
}

} // namespace ember
