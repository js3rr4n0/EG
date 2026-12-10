#include "ember/Scene.h"
#include "ember/Script.h"
#include "ember/Audio.h"
#include "ember/Core.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace ember {

// ------------------------------------------------------------ registry -----
std::map<std::string, ScriptRegistry::Factory>& ScriptRegistry::All() {
    static std::map<std::string, Factory> m;
    return m;
}
bool ScriptRegistry::Register(const std::string& name, Factory f) { All()[name] = std::move(f); return true; }
Script* ScriptRegistry::Create(const std::string& name) {
    auto it = All().find(name);
    return it == All().end() ? nullptr : it->second();
}

static uint64_t NewID() {
    static std::mt19937_64 rng{std::random_device{}()};
    uint64_t v = 0;
    while (v == 0) v = rng();
    return v;
}

// -------------------------------------------------------------- Entity -----
bool Entity::Valid() const { return m_scene && m_scene->m_registry.valid(m_handle); }
uint64_t Entity::ID() { return Get<IDComponent>().id; }
const std::string& Entity::Name() { return Get<TagComponent>().name; }

// --------------------------------------------------------------- Scene -----
Scene::Scene() = default;
Scene::~Scene() { if (m_running) Stop(); }

Entity Scene::CreateEntity(const std::string& name, uint64_t id) {
    Entity e(m_registry.create(), this);
    e.Add<IDComponent>(IDComponent{id ? id : NewID()});
    e.Add<TagComponent>().name = name;
    e.Add<TransformComponent>();
    return e;
}

void Scene::DestroyEntity(Entity e) {
    if (!e.Valid()) return;
    if (m_running) { m_pendingDestroy.push_back(e.Handle()); return; }
    if (auto* sc = e.TryGet<ScriptComponent>(); sc && sc->instance) { sc->instance->OnDestroy(); delete sc->instance; }
    m_registry.destroy(e.Handle());
}

void Scene::FlushDestroyed() {
    for (auto h : m_pendingDestroy) {
        if (!m_registry.valid(h)) continue;
        if (auto* sc = m_registry.try_get<ScriptComponent>(h); sc && sc->instance) { sc->instance->OnDestroy(); delete sc->instance; }
        m_registry.destroy(h);
    }
    m_pendingDestroy.clear();
}

template <typename T> static void CopyIf(Entity src, Entity dst) {
    if (auto* c = src.TryGet<T>()) dst.Add<T>(*c);
}

Entity Scene::Duplicate(Entity src) {
    Entity e = CreateEntity(src.Name());
    e.Get<TagComponent>() = src.Get<TagComponent>();
    e.Get<TransformComponent>() = src.Get<TransformComponent>();
    CopyIf<MeshRendererComponent>(src, e);
    CopyIf<SpriteRendererComponent>(src, e);
    CopyIf<CameraComponent>(src, e);
    CopyIf<PointLightComponent>(src, e);
    CopyIf<RigidBodyComponent>(src, e);
    CopyIf<BoxColliderComponent>(src, e);
    CopyIf<SphereColliderComponent>(src, e);
    CopyIf<AudioSourceComponent>(src, e);
    if (auto* sc = src.TryGet<ScriptComponent>()) e.Add<ScriptComponent>().className = sc->className;
    return e;
}

Entity Scene::FindByName(const std::string& name) {
    for (auto [h, tag] : m_registry.view<TagComponent>().each())
        if (tag.name == name) return {h, this};
    return {};
}

Entity Scene::FindByID(uint64_t id) {
    for (auto [h, c] : m_registry.view<IDComponent>().each())
        if (c.id == id) return {h, this};
    return {};
}

std::vector<Entity> Scene::FindAllWithTag(const std::string& tagName) {
    std::vector<Entity> out;
    for (auto [h, tag] : m_registry.view<TagComponent>().each())
        if (tag.tag == tagName) out.push_back({h, this});
    return out;
}

Entity Scene::PrimaryCamera() {
    Entity fallback;
    for (auto [h, cam, tag] : m_registry.view<CameraComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        if (cam.primary) return {h, this};
        if (!fallback) fallback = {h, this};
    }
    return fallback;
}

size_t Scene::EntityCount() const { return const_cast<entt::registry&>(m_registry).storage<IDComponent>().size(); }

void Scene::Clear() {
    if (m_running) Stop();
    m_registry.clear();
}

void Scene::Each(const std::function<void(Entity)>& fn) {
    // IDComponent storage keeps insertion order (reversed), iterate oldest first.
    const entt::sparse_set& set = m_registry.storage<IDComponent>();
    std::vector<entt::entity> list(set.rbegin(), set.rend());
    for (auto h : list) if (m_registry.valid(h)) fn({h, this});
}

// -------------------------------------------------------------- runtime ----
static void EnsureScript(Scene* scene, entt::entity h, ScriptComponent& sc) {
    if (sc.instance || sc.className.empty()) return;
    sc.instance = ScriptRegistry::Create(sc.className);
    if (!sc.instance) {
        EMBER_WARN("Unknown script '%s'", sc.className.c_str());
        sc.className.clear();
        return;
    }
    sc.instance->entity = Entity(h, scene);
    sc.instance->OnCreate();
}

void Scene::Start() {
    if (m_running) return;
    m_running = true;
    m_accumulator = 0.0f;
    m_contacts.clear();
    m_prevContacts.clear();
    for (auto [h, a] : m_registry.view<AudioSourceComponent>().each()) {
        if (!a.playOnStart || a.clip.empty()) continue;
        if (a.loop) Audio::PlayLoop(a.clip, a.volume); else Audio::Play(a.clip, a.volume);
    }
    std::vector<entt::entity> scripted;
    for (auto h : m_registry.view<ScriptComponent>()) scripted.push_back(h);
    for (auto h : scripted)
        if (m_registry.valid(h)) EnsureScript(this, h, m_registry.get<ScriptComponent>(h));
}

void Scene::Stop() {
    if (!m_running) return;
    for (auto [h, sc] : m_registry.view<ScriptComponent>().each()) {
        if (sc.instance) { sc.instance->OnDestroy(); delete sc.instance; sc.instance = nullptr; }
    }
    Audio::StopAll();
    m_pendingDestroy.clear();
    m_running = false;
}

void Scene::Update(float dt) {
    if (!m_running || paused) return;
    dt = std::min(dt, 0.1f) * timeScale;

    std::vector<entt::entity> scripted;
    for (auto h : m_registry.view<ScriptComponent>()) scripted.push_back(h);
    for (auto h : scripted) {
        if (!m_registry.valid(h)) continue;
        if (!m_registry.get<TagComponent>(h).active) continue;
        auto& sc = m_registry.get<ScriptComponent>(h);
        EnsureScript(this, h, sc);
        if (sc.instance) sc.instance->OnUpdate(dt);
    }

    const float step = 1.0f / 60.0f;
    m_accumulator += dt;
    int steps = 0;
    while (m_accumulator >= step && steps < 4) {
        StepPhysics(step);
        m_accumulator -= step;
        ++steps;
    }
    FlushDestroyed();
}

// -------------------------------------------------------------- physics ----
struct Shape {
    entt::entity e;
    bool box;
    glm::vec3 center;
    glm::vec3 half;   // box half extents
    float radius;     // sphere radius
    bool trigger;
    RigidBodyComponent* rb;   // null = static
    TransformComponent* tf;
};

static bool Overlap(const Shape& a, const Shape& b, glm::vec3& n, float& depth) {
    auto boxBox = [&](glm::vec3 ca, glm::vec3 ha, glm::vec3 cb, glm::vec3 hb) {
        glm::vec3 d = ca - cb;
        glm::vec3 o = (ha + hb) - glm::abs(d);
        if (o.x <= 0 || o.y <= 0 || o.z <= 0) return false;
        int axis = o.x < o.y ? (o.x < o.z ? 0 : 2) : (o.y < o.z ? 1 : 2);
        n = glm::vec3(0);
        n[axis] = d[axis] >= 0 ? 1.0f : -1.0f;
        depth = o[axis];
        return true;
    };
    auto sphereBox = [&](glm::vec3 cs, float r, glm::vec3 cb, glm::vec3 hb, glm::vec3& outN) {
        glm::vec3 closest = glm::clamp(cs, cb - hb, cb + hb);
        glm::vec3 d = cs - closest;
        float dist2 = glm::dot(d, d);
        if (dist2 > r * r) return false;
        if (dist2 < 1e-8f) return boxBox(cs, glm::vec3(r), cb, hb) ? (outN = n, true) : false;
        float dist = std::sqrt(dist2);
        outN = d / dist;
        depth = r - dist;
        return true;
    };
    if (a.box && b.box) return boxBox(a.center, a.half, b.center, b.half);
    if (!a.box && !b.box) {
        glm::vec3 d = a.center - b.center;
        float dist = glm::length(d), r = a.radius + b.radius;
        if (dist >= r) return false;
        n = dist > 1e-5f ? d / dist : glm::vec3(0, 1, 0);
        depth = r - dist;
        return true;
    }
    if (!a.box) return sphereBox(a.center, a.radius, b.center, b.half, n);
    glm::vec3 tmp;
    if (!sphereBox(b.center, b.radius, a.center, a.half, tmp)) return false;
    n = -tmp;
    return true;
}

void Scene::StepPhysics(float dt) {
    // Integrate
    for (auto [h, rb, tf, tag] : m_registry.view<RigidBodyComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || rb.type == BodyType::Static) continue;
        if (rb.type == BodyType::Dynamic) {
            rb.velocity += gravity * rb.gravityScale * dt;
            rb.velocity *= 1.0f / (1.0f + rb.linearDrag * dt);
        }
        if (rb.lockZ) rb.velocity.z = 0.0f;
        tf.position += rb.velocity * dt;
        rb.grounded = false;
    }

    // Gather shapes
    std::vector<Shape> shapes;
    shapes.reserve(m_registry.storage<BoxColliderComponent>().size() + m_registry.storage<SphereColliderComponent>().size());
    for (auto [h, c, tf, tag] : m_registry.view<BoxColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto* rb = m_registry.try_get<RigidBodyComponent>(h);
        if (rb && rb->type == BodyType::Static) rb = nullptr;
        shapes.push_back({h, true, tf.position + c.offset * tf.scale, c.halfExtents * glm::abs(tf.scale), 0.0f, c.isTrigger, rb, &tf});
    }
    for (auto [h, c, tf, tag] : m_registry.view<SphereColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto* rb = m_registry.try_get<RigidBodyComponent>(h);
        if (rb && rb->type == BodyType::Static) rb = nullptr;
        glm::vec3 s = glm::abs(tf.scale);
        shapes.push_back({h, false, tf.position + c.offset * tf.scale, glm::vec3(0), c.radius * std::max(s.x, std::max(s.y, s.z)), c.isTrigger, rb, &tf});
    }

    // Narrow phase (O(n^2) - fine for small games; only pairs with a moving body)
    std::swap(m_prevContacts, m_contacts);
    m_contacts.clear();
    for (size_t i = 0; i < shapes.size(); ++i) {
        for (size_t j = i + 1; j < shapes.size(); ++j) {
            Shape& A = shapes[i];
            Shape& B = shapes[j];
            if (!A.rb && !B.rb) continue;
            if (A.e == B.e) continue;
            glm::vec3 n; float depth;
            if (!Overlap(A, B, n, depth)) continue;
            m_contacts.push_back({std::min(A.e, B.e), std::max(A.e, B.e)});
            if (A.trigger || B.trigger) continue;

            bool aDyn = A.rb && A.rb->type == BodyType::Dynamic;
            bool bDyn = B.rb && B.rb->type == BodyType::Dynamic;
            if (!aDyn && !bDyn) continue;
            float wa = aDyn ? (bDyn ? B.rb->mass / (A.rb->mass + B.rb->mass) : 1.0f) : 0.0f;
            float wb = bDyn ? (aDyn ? A.rb->mass / (A.rb->mass + B.rb->mass) : 1.0f) : 0.0f;
            glm::vec3 corr = n * depth;
            if (aDyn) { A.tf->position += corr * wa; A.center += corr * wa; }
            if (bDyn) { B.tf->position -= corr * wb; B.center -= corr * wb; }

            auto respond = [&](RigidBodyComponent* rb, glm::vec3 normal, float otherRest) {
                float vn = glm::dot(rb->velocity, normal);
                if (vn < 0.0f) {
                    float e = std::max(rb->restitution, otherRest);
                    rb->velocity -= (1.0f + e) * vn * normal;
                    glm::vec3 vt = rb->velocity - glm::dot(rb->velocity, normal) * normal;
                    rb->velocity -= vt * glm::clamp(rb->friction * 8.0f * dt, 0.0f, 1.0f);
                }
                if (normal.y > 0.6f) rb->grounded = true;
            };
            if (aDyn) respond(A.rb, n, B.rb ? B.rb->restitution : 0.0f);
            if (bDyn) respond(B.rb, -n, A.rb ? A.rb->restitution : 0.0f);
        }
    }

    // Events (fire once when a contact begins)
    std::sort(m_contacts.begin(), m_contacts.end());
    m_contacts.erase(std::unique(m_contacts.begin(), m_contacts.end()), m_contacts.end());
    for (auto& c : m_contacts) {
        if (std::binary_search(m_prevContacts.begin(), m_prevContacts.end(), c)) continue;
        bool trigger = false;
        for (auto h : {c.first, c.second}) {
            if (auto* b = m_registry.try_get<BoxColliderComponent>(h); b && b->isTrigger) trigger = true;
            if (auto* s = m_registry.try_get<SphereColliderComponent>(h); s && s->isTrigger) trigger = true;
        }
        auto notify = [&](entt::entity self, entt::entity other) {
            if (!m_registry.valid(self) || !m_registry.valid(other)) return;
            auto* sc = m_registry.try_get<ScriptComponent>(self);
            if (!sc || !sc->instance) return;
            if (trigger) sc->instance->OnTrigger({other, this});
            else sc->instance->OnCollision({other, this});
        };
        notify(c.first, c.second);
        notify(c.second, c.first);
    }
}

// ------------------------------------------------------------ rendering ----
RenderCamera Scene::CameraFor(Entity e, int w, int h) {
    RenderCamera rc;
    float aspect = (float)std::max(w, 1) / (float)std::max(h, 1);
    if (!e) {
        rc.position = {0, 6, 12};
        rc.view = glm::lookAt(rc.position, glm::vec3(0), glm::vec3(0, 1, 0));
        rc.projection = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 500.0f);
        return rc;
    }
    auto& tf = e.Transform();
    auto& cam = e.Get<CameraComponent>();
    glm::mat4 world = glm::translate(glm::mat4(1.0f), tf.position) * glm::toMat4(glm::quat(glm::radians(tf.rotation)));
    rc.view = glm::inverse(world);
    rc.projection = cam.Projection(aspect);
    rc.position = tf.position;
    rc.orthographic = cam.orthographic;
    return rc;
}

void Scene::Render(int w, int h) { Render(CameraFor(PrimaryCamera(), w, h), w, h); }

void Scene::Render(const RenderCamera& camera, int w, int h) {
    Renderer::BeginScene(camera, environment, w, h);
    for (auto [e, mr, tf, tag] : m_registry.view<MeshRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Material m;
        m.color = mr.color;
        m.texture = mr.texture.empty() ? nullptr : Assets::GetTexture(mr.texture).get();
        m.tiling = mr.tiling;
        m.specular = mr.specular;
        m.shininess = mr.shininess;
        m.emissive = mr.emissive;
        m.unlit = mr.unlit;
        Renderer::SubmitMesh(Assets::GetMesh(mr.mesh), tf.Matrix(), m, mr.castShadows);
    }
    for (auto [e, sr, tf, tag] : m_registry.view<SpriteRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Texture* tex = sr.texture.empty() ? nullptr : Assets::GetTexture(sr.texture, sr.pixelArt).get();
        Renderer::SubmitSprite(tf.Matrix(), sr.color, tex, sr.order, sr.flipX, sr.uvRect);
    }
    for (auto [e, pl, tf, tag] : m_registry.view<PointLightComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Renderer::SubmitPointLight({tf.position, pl.color, pl.intensity, pl.range});
    }
}

void Scene::DrawColliders() {
    const glm::vec4 solid{0.3f, 1.0f, 0.4f, 1.0f}, trig{1.0f, 0.8f, 0.2f, 1.0f};
    for (auto [e, c, tf] : m_registry.view<BoxColliderComponent, TransformComponent>().each()) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), tf.position + c.offset * tf.scale);
        Renderer::DrawWireBox(m, c.halfExtents * glm::abs(tf.scale), c.isTrigger ? trig : solid);
    }
    for (auto [e, c, tf] : m_registry.view<SphereColliderComponent, TransformComponent>().each()) {
        glm::vec3 s = glm::abs(tf.scale);
        Renderer::DrawWireSphere(tf.position + c.offset * tf.scale, c.radius * std::max(s.x, std::max(s.y, s.z)), c.isTrigger ? trig : solid);
    }
}

} // namespace ember
