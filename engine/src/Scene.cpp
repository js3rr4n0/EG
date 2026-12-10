#include "ember/Scene.h"
#include "ember/Script.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Assets.h"
#include "ember/Model.h"
#include "ember/Terrain.h"
#include "ember/Noise.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <glm/gtx/quaternion.hpp>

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

struct Scene::AnimState {
    int clip = -1, prevClip = -1;
    Pose a, b, out;
    std::vector<glm::mat4> globals;
    std::vector<std::vector<glm::mat4>> skins;   // per submesh
    float duration = 0.0f;
};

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
    CopyIf<TerrainComponent>(src, e);
    CopyIf<WaterComponent>(src, e);
    CopyIf<DecalComponent>(src, e);
    CopyIf<ParticleEmitterComponent>(src, e);
    CopyIf<DestructibleComponent>(src, e);
    CopyIf<CinematicComponent>(src, e);
    if (auto* a = src.TryGet<AnimatorComponent>()) {
        auto& c = e.Add<AnimatorComponent>(*a);
        c.currentClip.clear(); c.time = 0; c.prevClip.clear(); c.blend = 1;
    }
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
    m_anim.clear();
    m_particles.clear();
    m_breaks.clear();
    m_cinematic = entt::null;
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
    for (auto [h, c] : m_registry.view<CinematicComponent>().each())
        if (c.playOnStart) { PlayCinematic({h, this}); break; }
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
    hudPrompt.clear();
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

    UpdateAnimations(dt);
    UpdateParticles(dt);

    const float step = 1.0f / 60.0f;
    m_accumulator += dt;
    int steps = 0;
    while (m_accumulator >= step && steps < 4) {
        StepPhysics(step);
        m_accumulator -= step;
        ++steps;
    }
    UpdateEffects(dt);
    ProcessBreaks();
    FlushDestroyed();
}

// -------------------------------------------------------------- physics ----
// Oriented boxes (SAT) + spheres, terrain, water buoyancy, step climbing, tumbling debris.
struct Shape {
    entt::entity e;
    bool box;
    glm::vec3 center;
    glm::mat3 axes;           // box orientation (columns)
    glm::vec3 half;           // box half extents
    float radius;             // sphere radius
    glm::vec3 aabbMin, aabbMax;
    bool trigger;
    RigidBodyComponent* rb;   // null = static
    TransformComponent* tf;
};

static void UpdateAabb(Shape& s) {
    glm::vec3 ext;
    if (s.box) {
        for (int i = 0; i < 3; ++i)
            ext[i] = std::abs(s.axes[0][i]) * s.half.x + std::abs(s.axes[1][i]) * s.half.y + std::abs(s.axes[2][i]) * s.half.z;
    } else {
        ext = glm::vec3(s.radius);
    }
    s.aabbMin = s.center - ext;
    s.aabbMax = s.center + ext;
}

// Separating-axis test between two oriented boxes; n points from b to a.
static bool ObbObb(const Shape& a, const Shape& b, glm::vec3& n, float& depth) {
    glm::vec3 d = a.center - b.center;
    glm::vec3 axes[15];
    int count = 0;
    for (int i = 0; i < 3; ++i) axes[count++] = a.axes[i];
    for (int i = 0; i < 3; ++i) axes[count++] = b.axes[i];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            glm::vec3 c = glm::cross(a.axes[i], b.axes[j]);
            float l = glm::length(c);
            if (l > 1e-4f) axes[count++] = c / l;
        }
    depth = 1e30f;
    for (int k = 0; k < count; ++k) {
        const glm::vec3& L = axes[k];
        float ra = 0, rb = 0;
        for (int i = 0; i < 3; ++i) {
            ra += std::abs(glm::dot(a.axes[i], L)) * a.half[i];
            rb += std::abs(glm::dot(b.axes[i], L)) * b.half[i];
        }
        float dist = glm::dot(d, L);
        float o = ra + rb - std::abs(dist);
        if (o <= 0.0f) return false;
        // prefer face axes slightly to avoid jittery edge normals
        float bias = k < 6 ? 0.0f : 0.01f;
        if (o + bias < depth) { depth = o + bias; n = dist >= 0 ? L : -L; }
    }
    depth = std::max(depth - 0.0f, 0.0f);
    return true;
}

static bool SphereObb(const glm::vec3& c, float r, const Shape& b, glm::vec3& n, float& depth) {
    glm::vec3 d = c - b.center;
    glm::vec3 local(glm::dot(d, b.axes[0]), glm::dot(d, b.axes[1]), glm::dot(d, b.axes[2]));
    glm::vec3 cl = glm::clamp(local, -b.half, b.half);
    glm::vec3 diff = local - cl;
    float dist2 = glm::dot(diff, diff);
    if (dist2 > r * r) return false;
    if (dist2 < 1e-10f) {   // centre inside the box: push out along the closest face
        glm::vec3 pen = b.half - glm::abs(local);
        int axis = pen.x < pen.y ? (pen.x < pen.z ? 0 : 2) : (pen.y < pen.z ? 1 : 2);
        glm::vec3 ln(0);
        ln[axis] = local[axis] >= 0 ? 1.0f : -1.0f;
        n = b.axes * ln;
        depth = pen[axis] + r;
        return true;
    }
    float dist = std::sqrt(dist2);
    n = b.axes * (diff / dist);
    depth = r - dist;
    return true;
}

static bool Overlap(const Shape& a, const Shape& b, glm::vec3& n, float& depth) {
    for (int i = 0; i < 3; ++i) if (a.aabbMax[i] < b.aabbMin[i] || b.aabbMax[i] < a.aabbMin[i]) return false;
    if (a.box && b.box) return ObbObb(a, b, n, depth);
    if (!a.box && !b.box) {
        glm::vec3 d = a.center - b.center;
        float dist = glm::length(d), r = a.radius + b.radius;
        if (dist >= r) return false;
        n = dist > 1e-5f ? d / dist : glm::vec3(0, 1, 0);
        depth = r - dist;
        return true;
    }
    if (!a.box) return SphereObb(a.center, a.radius, b, n, depth);
    if (!SphereObb(b.center, b.radius, a, n, depth)) return false;
    n = -n;
    return true;
}

bool Scene::WaterLevel(float x, float z, float& level) {
    for (auto [e, w, tf, tag] : m_registry.view<WaterComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        glm::vec3 hs = glm::abs(tf.scale) * 0.5f;
        if (std::abs(x - tf.position.x) <= hs.x && std::abs(z - tf.position.z) <= hs.z) { level = tf.position.y; return true; }
    }
    return false;
}

void Scene::StepPhysics(float dt) {
    // Integrate
    for (auto [h, rb, tf, tag] : m_registry.view<RigidBodyComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || rb.type == BodyType::Static) continue;
        rb.speedBeforeStep = glm::length(rb.velocity);
        if (rb.sleeping) {
            if (glm::length(rb.velocity) > 0.05f) rb.sleeping = false; else continue;
        }
        if (rb.type == BodyType::Dynamic) {
            rb.velocity += gravity * rb.gravityScale * dt;
            rb.velocity *= 1.0f / (1.0f + rb.linearDrag * dt);
        }
        if (rb.lockZ) rb.velocity.z = 0.0f;
        tf.position += rb.velocity * dt;
        if (!rb.freezeRotation) {
            tf.rotation += rb.angularVelocity * dt;
            rb.angularVelocity *= 1.0f / (1.0f + 0.4f * dt);
        }
        rb.grounded = false;
    }

    // Gather shapes
    std::vector<Shape> shapes;
    shapes.reserve(m_registry.storage<BoxColliderComponent>().size() + m_registry.storage<SphereColliderComponent>().size());
    for (auto [h, c, tf, tag] : m_registry.view<BoxColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto* rb = m_registry.try_get<RigidBodyComponent>(h);
        if (rb && rb->type == BodyType::Static) rb = nullptr;
        Shape s{};
        s.e = h; s.box = true; s.trigger = c.isTrigger; s.rb = rb; s.tf = &tf;
        s.axes = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        s.center = tf.position + s.axes * (c.offset * tf.scale);
        s.half = glm::max(c.halfExtents * glm::abs(tf.scale), glm::vec3(1e-3f));
        UpdateAabb(s);
        shapes.push_back(s);
    }
    for (auto [h, c, tf, tag] : m_registry.view<SphereColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto* rb = m_registry.try_get<RigidBodyComponent>(h);
        if (rb && rb->type == BodyType::Static) rb = nullptr;
        glm::vec3 sc = glm::abs(tf.scale);
        Shape s{};
        s.e = h; s.box = false; s.trigger = c.isTrigger; s.rb = rb; s.tf = &tf;
        s.axes = glm::mat3(1.0f);
        s.center = tf.position + glm::mat3_cast(glm::quat(glm::radians(tf.rotation))) * (c.offset * tf.scale);
        s.radius = c.radius * std::max(sc.x, std::max(sc.y, sc.z));
        UpdateAabb(s);
        shapes.push_back(s);
    }

    // Narrow phase: sort-and-sweep on X keeps this fast with hundreds of bodies
    std::vector<int> order(shapes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return shapes[a].aabbMin.x < shapes[b].aabbMin.x; });
    std::swap(m_prevContacts, m_contacts);
    m_contacts.clear();
    for (size_t oi = 0; oi < order.size(); ++oi) {
        for (size_t oj = oi + 1; oj < order.size(); ++oj) {
            Shape& A = shapes[order[oi]];
            Shape& B = shapes[order[oj]];
            if (B.aabbMin.x > A.aabbMax.x) break;
            if (!A.rb && !B.rb) continue;
            if (A.e == B.e) continue;
            bool aSleep = A.rb && A.rb->sleeping, bSleep = B.rb && B.rb->sleeping;
            if ((aSleep || !A.rb) && (bSleep || !B.rb) && !(A.trigger || B.trigger)) continue;
            glm::vec3 n; float depth;
            if (!Overlap(A, B, n, depth)) continue;
            m_contacts.push_back({std::min(A.e, B.e), std::max(A.e, B.e)});
            if (A.trigger || B.trigger) continue;

            bool aDyn = A.rb && A.rb->type == BodyType::Dynamic;
            bool bDyn = B.rb && B.rb->type == BodyType::Dynamic;
            if (!aDyn && !bDyn) continue;
            if (aDyn && bDyn && (A.rb->ignoreDynamic || B.rb->ignoreDynamic)) continue;
            if (aDyn && A.rb->sleeping) A.rb->sleeping = false;
            if (bDyn && B.rb->sleeping) B.rb->sleeping = false;
            // Step up small ledges (stairs) instead of being blocked by them
            auto tryStep = [&](Shape& self, const Shape& other, glm::vec3 nrm) {
                if (!self.rb || self.rb->stepHeight <= 0.0f || std::abs(nrm.y) > 0.3f) return false;
                float selfBottom = self.aabbMin.y;
                float rise = other.aabbMax.y - selfBottom;
                if (rise <= 0.0f || rise > self.rb->stepHeight) return false;
                self.tf->position.y += rise + 0.01f;
                self.center.y += rise + 0.01f;
                UpdateAabb(self);
                if (self.rb->velocity.y < 0.0f) self.rb->velocity.y = 0.0f;
                self.rb->grounded = true;
                return true;
            };
            if (aDyn && !bDyn && tryStep(A, B, n)) continue;
            if (bDyn && !aDyn && tryStep(B, A, -n)) continue;
            float wa = aDyn ? (bDyn ? B.rb->mass / (A.rb->mass + B.rb->mass) : 1.0f) : 0.0f;
            float wb = bDyn ? (aDyn ? A.rb->mass / (A.rb->mass + B.rb->mass) : 1.0f) : 0.0f;
            // dynamic-dynamic overlaps resolve gradually so stacked debris never squeezes through the floor
            glm::vec3 corr = n * (aDyn && bDyn ? std::min(depth, 0.08f) : depth);
            if (aDyn) { A.tf->position += corr * wa; A.center += corr * wa; UpdateAabb(A); }
            if (bDyn) { B.tf->position -= corr * wb; B.center -= corr * wb; UpdateAabb(B); }

            auto respond = [&](RigidBodyComponent* rb, glm::vec3 normal, float otherRest, RigidBodyComponent* other) {
                glm::vec3 rel = rb->velocity - (other ? other->velocity : glm::vec3(0));
                float vn = glm::dot(rel, normal);
                if (vn < 0.0f) {
                    float e = std::max(rb->restitution, otherRest);
                    float share = other && other->type == BodyType::Dynamic ? 0.5f : 1.0f;
                    rb->velocity -= (1.0f + e) * vn * normal * share;
                    glm::vec3 vt = rb->velocity - glm::dot(rb->velocity, normal) * normal;
                    rb->velocity -= vt * glm::clamp(rb->friction * 8.0f * dt, 0.0f, 1.0f);
                    if (!rb->freezeRotation) {   // tumbling: impacts add spin, friction removes it
                        glm::vec3 spin = glm::cross(normal, vt) * 40.0f;
                        rb->angularVelocity = rb->angularVelocity * 0.85f + spin * 0.15f;
                    }
                }
                if (normal.y > 0.6f) rb->grounded = true;
            };
            if (aDyn) respond(A.rb, n, B.rb ? B.rb->restitution : 0.0f, B.rb);
            if (bDyn) respond(B.rb, -n, A.rb ? A.rb->restitution : 0.0f, A.rb);
        }
    }

    // Terrain ground + water + resting
    TerrainComponent* terr = nullptr;
    if (auto tv = m_registry.view<TerrainComponent>(); tv.begin() != tv.end()) terr = &m_registry.get<TerrainComponent>(*tv.begin());
    for (auto& sh : shapes) {
        if (!sh.rb || sh.rb->type != BodyType::Dynamic || sh.trigger || sh.rb->sleeping) continue;
        auto* rb = sh.rb;
        float bottom = sh.aabbMin.y;
        if (terr) {
            float h = TerrainSystem::Height(*terr, sh.center.x, sh.center.z);
            if (bottom < h) {
                float lift = h - bottom;
                sh.tf->position.y += lift;
                sh.center.y += lift;
                glm::vec3 nrm = TerrainSystem::Normal(*terr, sh.center.x, sh.center.z);
                float vn = glm::dot(rb->velocity, nrm);
                if (vn < 0.0f) rb->velocity -= (1.0f + rb->restitution * 0.5f) * vn * nrm;
                if (nrm.y > 0.6f) rb->grounded = true;
                glm::vec3 vt = rb->velocity - glm::dot(rb->velocity, nrm) * nrm;
                if (!rb->freezeRotation) {
                    rb->velocity -= vt * glm::clamp(rb->friction * 10.0f * dt, 0.0f, 1.0f);
                    rb->angularVelocity *= 0.9f;
                }
            }
        }
        // Water buoyancy + drag
        float wasSubmerged = rb->submerged;
        rb->submerged = 0.0f;
        float level;
        if (rb->buoyancy > 0.0f && WaterLevel(sh.center.x, sh.center.z, level) && bottom < level) {
            float height = std::max(sh.aabbMax.y - sh.aabbMin.y, 0.1f);
            rb->submerged = glm::clamp((level - bottom) / height, 0.0f, 1.0f);
            rb->velocity -= gravity * rb->gravityScale * rb->buoyancy * rb->submerged * dt;
            rb->velocity *= 1.0f / (1.0f + 2.5f * rb->submerged * dt);
            rb->angularVelocity *= 1.0f / (1.0f + 2.0f * rb->submerged * dt);
            if (wasSubmerged <= 0.0f && rb->speedBeforeStep > 2.5f)
                m_effectQueue.push_back({"Splash", glm::vec4(sh.center.x, level, sh.center.z, std::min(2.0f, 0.5f + rb->speedBeforeStep * 0.08f))});
        }
        // Debris settles flat and then sleeps
        if (!rb->freezeRotation && rb->grounded) {
            glm::quat q(glm::radians(sh.tf->rotation));
            glm::mat3 m = glm::mat3_cast(q);
            int best = 0; float bestDot = 0;
            for (int i = 0; i < 3; ++i) if (std::abs(m[i].y) > bestDot) { bestDot = std::abs(m[i].y); best = i; }
            glm::vec3 axis = m[best] * (m[best].y >= 0 ? 1.0f : -1.0f);
            glm::quat fix = glm::rotation(axis, glm::vec3(0, 1, 0));
            if (glm::length(rb->angularVelocity) < 120.0f) {
                q = glm::slerp(q, fix * q, std::min(1.0f, 4.0f * dt));
                sh.tf->rotation = glm::degrees(glm::eulerAngles(q));
            }
        }
        if (!rb->freezeRotation || rb->stepHeight <= 0.0f) {
            bool still = rb->grounded && glm::length(rb->velocity) < 0.15f && glm::length(rb->angularVelocity) < 15.0f;
            rb->sleepTimer = still ? rb->sleepTimer + dt : 0.0f;
            if (rb->sleepTimer > 1.0f && !m_registry.all_of<ScriptComponent>(sh.e)) {
                rb->sleeping = true;
                rb->velocity = glm::vec3(0);
                rb->angularVelocity = glm::vec3(0);
            }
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
        if (!trigger) {   // hard impacts shatter destructibles
            for (auto [self, other] : {std::make_pair(c.first, c.second), std::make_pair(c.second, c.first)}) {
                auto* d = m_registry.try_get<DestructibleComponent>(self);
                auto* rb = m_registry.try_get<RigidBodyComponent>(other);
                if (!d || !d->breakOnImpact || !rb) continue;
                float speed = rb->speedBeforeStep;
                if (speed >= d->impactSpeed) Break({self, this}, m_registry.get<TransformComponent>(other).position, speed * 0.6f);
            }
        }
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
        rc.farClip = 500.0f;
        return rc;
    }
    auto& tf = e.Transform();
    auto& cam = e.Get<CameraComponent>();
    glm::mat4 world = glm::translate(glm::mat4(1.0f), tf.position) * glm::toMat4(glm::quat(glm::radians(tf.rotation)));
    rc.view = glm::inverse(world);
    rc.projection = cam.Projection(aspect);
    float fovOverride = Renderer::Settings().fov;
    if (!cam.orthographic && fovOverride > 1.0f)   // player's FOV setting from the options menu
        rc.projection = glm::perspective(glm::radians(fovOverride), aspect, cam.nearClip, cam.farClip);
    rc.position = tf.position;
    rc.orthographic = cam.orthographic;
    rc.nearClip = cam.nearClip;
    rc.farClip = cam.farClip;
    rc.aperture = cam.aperture;
    rc.focusDistance = cam.focusDistance;
    if (cameraShake > 0.0f) {   // trauma-style shake
        float s2 = cameraShake * cameraShake, t = m_shakeTime * 25.0f;
        glm::vec3 off(noise::Perlin(t, 1.3f), noise::Perlin(t, 7.1f), noise::Perlin(t, 3.7f));
        world = glm::translate(glm::mat4(1.0f), off * s2 * 0.35f) * world *
                glm::toMat4(glm::quat(glm::radians(glm::vec3(noise::Perlin(t, 11.f), noise::Perlin(t, 17.f), noise::Perlin(t, 23.f)) * s2 * 4.0f)));
        rc.view = glm::inverse(world);
        rc.position = glm::vec3(world[3]);
    }
    return rc;
}

void Scene::Render(int w, int h) {
    if (Entity c = ActiveCinematic()) {
        RenderCamera rc = EvaluateCinematic(c.Get<CinematicComponent>(), c.Get<CinematicComponent>().time, w, h);
        Render(rc, w, h);
        return;
    }
    Render(CameraFor(PrimaryCamera(), w, h), w, h);
}

static bool IsPrimitive(const std::string& n) {
    static const char* prims[] = {"Cube", "Sphere", "Plane", "Quad", "Cylinder", "Arch", "Stairs"};
    for (auto* p : prims) if (n == p) return true;
    return n.size() > 4 && n.compare(n.size() - 4, 4, ".obj") == 0;
}

static Material MaterialFrom(const MeshRendererComponent& mr) {
    Material m;
    m.color = mr.color;
    m.albedo = mr.texture.empty() ? nullptr : Assets::GetTexture(mr.texture).get();
    m.normal = mr.normalMap.empty() ? nullptr : Assets::GetTexture(mr.normalMap).get();
    m.orm = mr.ormMap.empty() ? nullptr : Assets::GetTexture(mr.ormMap).get();
    m.tiling = mr.tiling;
    m.metallic = mr.metallic;
    m.roughness = mr.roughness;
    m.normalStrength = mr.normalStrength;
    m.emissive = mr.emissive;
    m.alphaCutoff = mr.alphaCutoff;
    m.doubleSided = mr.doubleSided;
    m.unlit = mr.unlit;
    m.triplanar = mr.triplanar;
    m.triplanarScale = mr.triplanarScale;
    m.moss = mr.moss;
    m.wind = mr.wind;
    m.translucency = mr.translucency;
    return m;
}

void Scene::UpdateAnimations(float dt) {
    for (auto [e, an, mr] : m_registry.view<AnimatorComponent, MeshRendererComponent>().each()) {
        Model* model = Assets::GetModel(mr.mesh);
        if (!model || model->clips.empty()) continue;
        auto& st = m_anim[e];
        if (!st) st = std::make_shared<AnimState>();
        int desired = an.clip.empty() ? 0 : model->FindClip(an.clip);
        if (desired < 0) desired = 0;
        if (desired != st->clip) {
            if (st->clip >= 0 && an.blendTime > 0.0f) { st->prevClip = st->clip; an.prevTime = an.time; an.blend = 0.0f; }
            else an.blend = 1.0f;
            st->clip = desired;
            an.time = 0.0f;
            an.currentClip = model->clips[desired].name;
        }
        if (an.playing) {
            an.time += dt * an.speed;
            an.prevTime += dt * an.speed;
            an.blend = std::min(1.0f, an.blend + dt / std::max(an.blendTime, 1e-3f));
        }
        st->duration = model->clips[desired].duration;
        model->Sample(st->clip, an.time, an.loop, st->a);
        if (an.blend < 1.0f && st->prevClip >= 0) {
            model->Sample(st->prevClip, an.prevTime, true, st->b);
            Model::Blend(st->b, st->a, an.blend, st->out);
        } else {
            st->out = st->a;
        }
        if (an.inPlace && model->rootMotionNode >= 0) {
            auto& t = st->out.t[model->rootMotionNode];
            t.x = model->nodes[model->rootMotionNode].t.x;
            t.z = model->nodes[model->rootMotionNode].t.z;
        }
        model->NodeGlobals(st->out, st->globals);
        st->skins.resize(model->meshes.size());
        for (size_t i = 0; i < model->meshes.size(); ++i)
            if (model->meshes[i].mesh->Skinned()) model->SkinMatrices(model->meshes[i], st->globals, st->skins[i]);
    }
}

void Scene::AnimatePreview(float dt) { UpdateAnimations(dt); UpdateParticles(dt); }

Scene::AnimInfo Scene::Animation(Entity e) {
    AnimInfo info;
    auto it = m_anim.find(e.Handle());
    if (it == m_anim.end() || !it->second) return info;
    info.clip = it->second->clip;
    info.duration = it->second->duration;
    if (auto* a = e.TryGet<AnimatorComponent>()) info.time = info.duration > 0 && a->loop ? std::fmod(a->time, info.duration) : a->time;
    return info;
}

bool Scene::TerrainHeight(float x, float z, float& h) {
    auto v = m_registry.view<TerrainComponent>();
    if (v.begin() == v.end()) return false;
    h = TerrainSystem::Height(m_registry.get<TerrainComponent>(*v.begin()), x, z);
    return true;
}

void Scene::Render(const RenderCamera& camera, int w, int h) {
    Renderer::BeginScene(camera, environment, w, h);
    // Terrain (first one wins)
    {
        auto tv = m_registry.view<TerrainComponent, TagComponent>();
        bool found = false;
        for (auto [e, tc, tag] : tv.each()) {
            if (!tag.active) continue;
            if (!m_terrain) m_terrain = std::make_unique<TerrainSystem>();
            m_terrain->Configure(tc);
            m_terrain->Update(camera.position);
            m_terrain->Submit(camera.position);
            found = true;
            break;
        }
        if (!found) m_terrain.reset();
    }
    for (auto [e, mr, tf, tag] : m_registry.view<MeshRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Model* model = Assets::GetModel(mr.mesh);
        if (!model) continue;
        glm::mat4 world = tf.Matrix();
        if (!model->lods.empty()) {
            float d = glm::length(tf.position - camera.position) / Renderer::Settings().lodBias;
            for (size_t q = 0; q < model->lodDistances.size(); ++q)
                if (d > model->lodDistances[q] && q + 1 < model->lods.size() && model->lods[q + 1]) model = model->lods[q + 1];
        }
        bool primitive = IsPrimitive(mr.mesh) || !mr.useModelMaterials;
        Material own = MaterialFrom(mr);
        AnimState* anim = nullptr;
        if (auto it = m_anim.find(e); it != m_anim.end() && m_registry.all_of<AnimatorComponent>(e)) anim = it->second.get();
        // Colour goes through the per-instance tint so identical materials batch into one draw call.
        glm::vec4 tint = mr.color;
        own.color = glm::vec4(1.0f);
        for (size_t i = 0; i < model->meshes.size(); ++i) {
            const SubMesh& sm = model->meshes[i];
            Material mat = own;
            if (!primitive && sm.material >= 0 && sm.material < (int)model->materials.size()) {
                mat = model->materials[sm.material].material;
                mat.emissive += mr.emissive;
                if (mr.unlit) mat.unlit = true;
            }
            if (sm.mesh->Skinned()) {
                static std::vector<glm::mat4> bind;
                mat.color *= tint;
                if (anim && i < anim->skins.size() && !anim->skins[i].empty()) {
                    Renderer::SubmitSkinned(sm.mesh.get(), world, mat, anim->skins[i], mr.castShadows);
                } else {
                    // bind pose
                    Pose p;
                    model->BindPose(p);
                    std::vector<glm::mat4> globals, skin;
                    model->NodeGlobals(p, globals);
                    model->SkinMatrices(sm, globals, skin);
                    Renderer::SubmitSkinned(sm.mesh.get(), world, mat, skin, mr.castShadows);
                }
            } else {
                Renderer::SubmitMesh(sm.mesh.get(), world, mat, mr.castShadows, tint);
            }
        }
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
    for (auto [e, wc, tf, tag] : m_registry.view<WaterComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        WaterParams wp;
        wp.transform = tf.Matrix();
        wp.shallowColor = wc.shallowColor;
        wp.deepColor = wc.deepColor;
        wp.clarity = wc.clarity;
        wp.waveStrength = wc.waveStrength;
        Renderer::SubmitWater(wp);
    }
    SubmitParticles();
    {   // dynamic bodies push the grass aside (nearest first)
        std::vector<std::pair<float, GrassBender>> bend;
        for (auto [e, rb, tf, tag] : m_registry.view<RigidBodyComponent, TransformComponent, TagComponent>().each()) {
            if (!tag.active || rb.type == BodyType::Static || rb.sleeping) continue;
            float d = glm::length(tf.position - camera.position);
            if (d > 60.0f) continue;
            float r = 0.25f + std::max(std::abs(tf.scale.x), std::abs(tf.scale.z)) * 0.5f;
            if (auto* b = m_registry.try_get<BoxColliderComponent>(e)) r = std::max(b->halfExtents.x * std::abs(tf.scale.x), b->halfExtents.z * std::abs(tf.scale.z)) + 0.35f;
            bend.push_back({d, {tf.position, std::min(r, 2.5f)}});
        }
        std::sort(bend.begin(), bend.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < bend.size() && i < 16; ++i) Renderer::AddGrassBender(bend[i].second);
    }
    for (auto [e, dc, tf, tag] : m_registry.view<DecalComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        DecalData d;
        d.transform = tf.Matrix();
        d.texture = dc.texture.empty() ? nullptr : Assets::GetTexture(dc.texture).get();
        d.color = dc.color;
        d.roughness = dc.roughness;
        d.wetness = dc.wetness;
        Renderer::SubmitDecal(d);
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
