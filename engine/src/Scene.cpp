#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Script.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Assets.h"
#include "ember/Model.h"
#include "ember/Terrain.h"
#include "ember/Noise.h"
#include "ember/Shapes.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <glm/gtx/quaternion.hpp>

namespace ember {

// ------------------------------------------------------------ registry -----
std::map<std::string, ScriptRegistry::Entry>& ScriptRegistry::All() {
    static std::map<std::string, Entry> m;
    return m;
}
bool ScriptRegistry::Register(const std::string& name, Factory f, BehaviourInfo info) {
    info.id = name;
    if (info.name.empty()) { info.name = name; info.category = "Custom"; }
    All()[name] = {std::move(f), std::move(info)};
    return true;
}
Script* ScriptRegistry::Create(const std::string& name) {
    auto it = All().find(name);
    if (it == All().end()) return nullptr;
    Script* s = it->second.create();
    s->info = &it->second.info;
    return s;
}
const BehaviourInfo* ScriptRegistry::Info(const std::string& name) {
    auto it = All().find(name);
    return it == All().end() ? nullptr : &it->second.info;
}
void ScriptRegistry::ApplyDefaults(BehaviourSlot& slot) {
    const BehaviourInfo* info = Info(slot.type);
    if (!info) return;
    auto& p = slot.params;
    for (auto& pi : info->params) {
        switch (pi.type) {
            case ParamType::Float: case ParamType::Int: case ParamType::Bool: case ParamType::Choice: case ParamType::ClassRef:
                if (!p.num.count(pi.key)) p.num[pi.key] = pi.def;
                break;
            case ParamType::Vec3:
                for (int i = 0; i < 3; ++i) { std::string k = pi.key + "." + "xyz"[i]; if (!p.num.count(k)) p.num[k] = pi.defVec[i]; }
                break;
            case ParamType::Color:
                for (int i = 0; i < 4; ++i) { std::string k = pi.key + "." + "rgba"[i]; if (!p.num.count(k)) p.num[k] = pi.defVec[i]; }
                break;
            default:
                if (!p.text.count(pi.key)) p.text[pi.key] = pi.defText;
                break;
        }
    }
}

// ----------------------------------------------------------- parameters -----
float Script::P(const std::string& key) const {
    if (slot) { auto it = slot->params.num.find(key); if (it != slot->params.num.end()) return it->second; }
    if (info) if (auto* p = info->Find(key)) return p->def;
    return 0.0f;
}
std::string Script::PS(const std::string& key) const {
    if (slot) { auto it = slot->params.text.find(key); if (it != slot->params.text.end()) return it->second; }
    if (info) if (auto* p = info->Find(key)) return p->defText;
    return "";
}
glm::vec3 Script::PV(const std::string& key) const {
    glm::vec3 d(0.0f);
    if (info) if (auto* p = info->Find(key)) d = glm::vec3(p->defVec);
    if (!slot) return d;
    for (int i = 0; i < 3; ++i) { auto it = slot->params.num.find(key + "." + "xyz"[i]); if (it != slot->params.num.end()) d[i] = it->second; }
    return d;
}
glm::vec4 Script::PC(const std::string& key) const {
    glm::vec4 d(1.0f);
    if (info) if (auto* p = info->Find(key)) d = p->defVec;
    if (!slot) return d;
    for (int i = 0; i < 4; ++i) { auto it = slot->params.num.find(key + "." + "rgba"[i]); if (it != slot->params.num.end()) d[i] = it->second; }
    return d;
}

static void DestroyScripts(ScriptComponent& sc) {
    for (auto& sl : sc.slots)
        if (sl.instance) { sl.instance->OnDestroy(); delete sl.instance; sl.instance = nullptr; }
}

static uint64_t NewID() {
    static std::mt19937_64 rng{std::random_device{}()};
    uint64_t v = 0;
    while (v == 0) v = rng();
    return v;
}

struct Scene::AnimState {
    int clip = -1, prevClip = -1;
    Pose a, b, out, rest;
    std::vector<glm::mat4> globals, unreached;   // unreached: before the arms went to their places
    bool reached = false;
    std::vector<std::vector<glm::mat4>> skins;   // per submesh
    float duration = 0.0f;
    // ragdoll: every bone becomes a point joined to its parent by a stick, thrown with the hit and dropped by gravity
    struct Ragdoll {
        std::vector<glm::vec3> p, prev, d0;
        std::vector<glm::mat4> start;            // world matrices of the bones when it started
        std::vector<int> child;
        struct Stick { int a, b; float len, k; };
        std::vector<Stick> sticks;
        float time = 0.0f, groundTimer = 0.0f, ground = -1e9f;
        bool settled = false;
    };
    std::unique_ptr<Ragdoll> rag;
};

// -------------------------------------------------------------- Entity -----
bool Entity::Valid() const { return m_scene && m_scene->m_registry.valid(m_handle); }
uint64_t Entity::ID() { return Get<IDComponent>().id; }
const std::string& Entity::Name() { return Get<TagComponent>().name; }

// --------------------------------------------------------------- Scene -----
Scene::Scene() = default;
Scene::~Scene() {
    if (m_running) Stop();
    for (auto& [lang, table] : translations) ForgetGameTexts(&table);   // GT must not read a table that is gone
}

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
    if (auto* sc = e.TryGet<ScriptComponent>()) DestroyScripts(*sc);
    m_registry.destroy(e.Handle());
}

void Scene::FlushDestroyed() {
    for (auto h : m_pendingDestroy) {
        if (!m_registry.valid(h)) continue;
        if (m_running) NotifyRules({h, this}, RuleTrigger::Destroyed);
        if (auto* sc = m_registry.try_get<ScriptComponent>(h)) DestroyScripts(*sc);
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
    CopyIf<AttachComponent>(src, e);
    CopyIf<TerrainComponent>(src, e);
    CopyIf<WaterComponent>(src, e);
    CopyIf<DecalComponent>(src, e);
    CopyIf<ParticleEmitterComponent>(src, e);
    CopyIf<DestructibleComponent>(src, e);
    CopyIf<CinematicComponent>(src, e);
    CopyIf<HealthComponent>(src, e);
    CopyIf<FlammableComponent>(src, e);
    CopyIf<ClothComponent>(src, e);
    CopyIf<HairComponent>(src, e);
    CopyIf<ShapeComponent>(src, e);
    CopyIf<GroundSnapComponent>(src, e);
    if (auto* r = src.TryGet<RulesComponent>()) {
        auto& c = e.Add<RulesComponent>(*r);
        for (auto& rule : c.rules) { rule.fired = 0; rule.timer = 0; rule.inside = false; }
    }
    if (auto* a = src.TryGet<AnimatorComponent>()) {
        auto& c = e.Add<AnimatorComponent>(*a);
        c.currentClip.clear(); c.time = 0; c.prevClip.clear(); c.blend = 1;
    }
    if (auto* sc = src.TryGet<ScriptComponent>()) {
        auto& c = e.Add<ScriptComponent>();
        for (auto& sl : sc->slots) { BehaviourSlot copy = sl; copy.instance = nullptr; c.slots.push_back(copy); }
    }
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
    // OnCreate may add behaviours / entities, so index-based and re-fetching each time
    for (size_t i = 0; i < sc.slots.size(); ++i) {
        auto& sl = sc.slots[i];
        if (sl.instance || sl.type.empty() || !sl.enabled) continue;
        Script* s = ScriptRegistry::Create(sl.type);
        if (!s) {
            EMBER_WARN("Unknown behaviour '%s'", sl.type.c_str());
            sl.enabled = false;
            continue;
        }
        sl.instance = s;
        s->entity = Entity(h, scene);
        s->slot = &sl;
        s->OnCreate();
        if (!scene->Registry().valid(h)) return;
    }
}

void Scene::Start() {
    if (m_running) return;
    m_running = true;
    {
        bool god = game.godMode;
        game = GameState();
        m_doing.clear();
        game.popups.clear(); game.lockTarget = entt::null;
        m_lastHour = -1.0f;
        if (calendar.enabled) game.season = SeasonName();
        m_talk = TalkState();
        m_corpses.clear();
        m_pendingHits.clear();
        game.godMode = god;
        game.choosingClass = hud.classSelect && !m_restoring;
        if (Entity p = Player()) { game.checkpoint = p.Transform().position + glm::vec3(0, 0.2f, 0); game.hasCheckpoint = true; }
        for (auto [h, sc] : m_registry.view<ScriptComponent>().each())
            if (sc.Has("Collectible")) ++game.collectiblesTotal;
        for (auto [h, r] : m_registry.view<RulesComponent>().each())
            for (auto& rule : r.rules) { rule.fired = 0; rule.timer = 0.0f; rule.inside = false; }
    }
    m_accumulator = 0.0f;
    m_contacts.clear();
    m_prevContacts.clear();
    if (navigation.bake) BakeNavigation();
    for (auto [h, a] : m_registry.view<AudioSourceComponent>().each()) { a.handle = 0; a.timer = a.playOnStart ? 0.0f : -1.0f; }
    m_steps.clear();
    m_musicNow.clear();
    std::vector<entt::entity> scripted;
    for (auto h : m_registry.view<ScriptComponent>()) scripted.push_back(h);
    for (auto h : scripted)
        if (m_registry.valid(h)) EnsureScript(this, h, m_registry.get<ScriptComponent>(h));
    if (m_restoring) return;   // a loaded game goes on: no intro, no "when the game starts" rules again
    for (auto [h, c] : m_registry.view<CinematicComponent>().each())
        if (c.playOnStart) { PlayCinematic({h, this}); break; }
    std::vector<entt::entity> ruled;
    for (auto h : m_registry.view<RulesComponent>()) ruled.push_back(h);
    for (auto h : ruled) if (m_registry.valid(h)) NotifyRules({h, this}, RuleTrigger::GameStart);
}

void Scene::Stop() {
    if (!m_running) return;
    for (auto [h, sc] : m_registry.view<ScriptComponent>().each()) DestroyScripts(sc);
    Audio::StopAll();
    for (auto [h, a] : m_registry.view<AudioSourceComponent>().each()) a.handle = 0;
    m_pendingSteps.clear();
    m_tweens.clear();
    m_wx.rainLoop = -1;
    for (entt::entity* h : {&m_wx.nearDrops, &m_wx.splash, &m_wx.bounce}) {
        if (m_registry.valid(*h)) m_registry.destroy(*h);
        *h = entt::null;
    }
    m_wx.lens = glm::vec4(0.0f);
    m_talk = TalkState();
    m_doing.clear();
    game.popups.clear(); game.lockTarget = entt::null;
    m_fires.clear();
    m_pendingDestroy.clear();
    m_running = false;
}

void Scene::Update(float dt) {
    if (!m_running || paused) return;
    if (!m_pendingLoad.empty()) ApplyLoad();   // a saved game replaces the level before anything moves
    UpdateShapes();
    hudPrompt.clear();
    float scale = timeScale;
    if (timeHold > 0.0f) {   // hit-stop / slow motion, counted in real seconds
        timeHold = std::max(0.0f, timeHold - std::min(dt, 0.1f));
        if (timeHold > 0.0f) scale *= timeHoldScale;
    }
    dt = std::min(dt, 0.1f) * scale;

    std::vector<entt::entity> scripted;
    for (auto h : m_registry.view<ScriptComponent>()) scripted.push_back(h);
    for (auto h : scripted) {
        if (!m_registry.valid(h)) continue;
        if (!m_registry.get<TagComponent>(h).active) continue;
        EnsureScript(this, h, m_registry.get<ScriptComponent>(h));
        for (size_t i = 0; m_registry.valid(h) && i < m_registry.get<ScriptComponent>(h).slots.size(); ++i) {
            auto& sl = m_registry.get<ScriptComponent>(h).slots[i];
            if (sl.instance && sl.enabled) sl.instance->OnUpdate(dt);
        }
    }
    UpdateGame(dt);
    UpdateSounds(dt);
    UpdateWorld(dt);

    UpdateAnimations(dt);
    UpdateAttachments();
    UpdateParticles(dt);
    UpdatePieces(dt);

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

void Scene::DrawGui(GuiPainter& g) {
    std::vector<entt::entity> scripted;
    for (auto h : m_registry.view<ScriptComponent>()) scripted.push_back(h);
    for (auto h : scripted) {
        if (!m_registry.valid(h) || !m_registry.get<TagComponent>(h).active) continue;
        for (size_t i = 0; m_registry.valid(h) && i < m_registry.get<ScriptComponent>(h).slots.size(); ++i) {
            auto& sl = m_registry.get<ScriptComponent>(h).slots[i];
            if (sl.instance && sl.enabled) sl.instance->OnGui(g);
        }
    }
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

float OceanHeight(float x, float z, float t, float H, float L, glm::vec2 wind);   // World.cpp

bool Scene::WaterLevel(float x, float z, float& level) {
    for (auto [e, w, tf, tag] : m_registry.view<WaterComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        if (w.ocean) {
            level = tf.position.y + OceanHeight(x, z, Renderer::Time(), w.waveHeight, w.waveLength, environment.windDirection);
            return true;
        }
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

    // Shapes (buildings, stairs, roads...) bring their own collision boxes
    for (auto [h, sh, tf, tag] : m_registry.view<ShapeComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !sh.collision) continue;
        if (m_registry.any_of<BoxColliderComponent, SphereColliderComponent>(h)) continue;
        auto* mr = m_registry.try_get<MeshRendererComponent>(h);
        if (!mr || !ShapeRegistry::IsShape(mr->mesh)) continue;
        auto* rb = m_registry.try_get<RigidBodyComponent>(h);
        if (rb && rb->type == BodyType::Dynamic) continue;     // moving shapes need their own collider
        if (rb && rb->type == BodyType::Static) rb = nullptr;
        const auto& ph = ShapeRegistry::PhysicsOf(mr->mesh);
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        for (auto& lb : ph.colliders) {
            Shape s{};
            s.e = h; s.box = true; s.trigger = false; s.rb = rb; s.tf = &tf;
            s.axes = R * glm::mat3_cast(glm::quat(glm::radians(lb.rotation)));
            s.center = tf.position + R * (lb.center * tf.scale);
            s.half = glm::max(lb.half * glm::abs(tf.scale), glm::vec3(1e-3f));
            UpdateAabb(s);
            shapes.push_back(s);
        }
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
            if (auto* sc = m_registry.try_get<ScriptComponent>(self)) {
                for (size_t i = 0; i < sc->slots.size(); ++i) {
                    Script* inst = sc->slots[i].instance;
                    if (!inst || !sc->slots[i].enabled) continue;
                    if (trigger) inst->OnTrigger({other, this}); else inst->OnCollision({other, this});
                    if (!m_registry.valid(self) || !m_registry.valid(other)) return;
                    sc = m_registry.try_get<ScriptComponent>(self);
                    if (!sc) break;
                }
            }
            if (m_registry.all_of<RulesComponent>(self)) {
                auto* tag = m_registry.try_get<TagComponent>(other);
                bool isPlayer = tag && tag->tag == "Player";
                if (isPlayer) NotifyRules({self, this}, RuleTrigger::PlayerTouches, {other, this});
                NotifyRules({self, this}, RuleTrigger::AnythingTouches, {other, this});
            }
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
    float farClip = cam.farClip, nearClip = cam.nearClip;
    if (!cam.orthographic && m_registry.view<TerrainComponent>().size() > 0 && Renderer::Settings().viewDistance > farClip) {
        farClip = Renderer::Settings().viewDistance * 1.05f;           // see the horizon
        nearClip = std::max(nearClip, 0.15f);
    }
    if (!cam.orthographic && (fovOverride > 1.0f || farClip != cam.farClip))
        rc.projection = glm::perspective(glm::radians(fovOverride > 1.0f ? fovOverride : cam.fov), aspect, nearClip, farClip);
    rc.position = tf.position;
    rc.orthographic = cam.orthographic;
    rc.nearClip = nearClip;
    rc.farClip = farClip;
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
    Render(OverrideCamera(TalkCamera(CameraFor(PrimaryCamera(), w, h), w, h), w, h), w, h);
}

static bool IsPrimitive(const std::string& n) {
    static const char* prims[] = {"Cube", "Sphere", "Plane", "Quad", "Cylinder", "Arch", "Stairs"};
    for (auto* p : prims) if (n == p) return true;
    return n.size() > 4 && n.compare(n.size() - 4, 4, ".obj") == 0;
}

// the object's own style (3.7) on any material, its own or the model's
static void StyleFrom(const MeshRendererComponent& mr, Material& m) {
    if (mr.unlit || mr.shading == 2) m.unlit = true;
    m.toon = mr.shading == 1 ? (float)std::clamp(mr.toonBands, 2, 8) : 0.0f;
    m.rim = mr.rim;
    m.rimColor = mr.rimColor;
    m.outline = mr.outline;
    m.outlineColor = mr.outlineColor;
}

static Material MaterialFrom(const MeshRendererComponent& mr) {
    Material m;
    m.color = mr.color;
    m.albedo = mr.texture.empty() ? nullptr : Assets::GetTexture(mr.texture, mr.pixelArt).get();
    m.normal = mr.normalMap.empty() ? nullptr : Assets::GetTexture(mr.normalMap).get();
    m.orm = mr.ormMap.empty() ? nullptr : Assets::GetTexture(mr.ormMap).get();
    m.tiling = mr.tiling;
    m.uvOffset = mr.uvOffset;
    m.cutAbove = mr.cutAbove;
    m.metallic = mr.metallic;
    m.roughness = mr.roughness;
    m.normalStrength = mr.normalStrength;
    m.emissive = mr.emissive;
    m.alphaCutoff = mr.alphaCutoff;
    m.doubleSided = mr.doubleSided;
    m.unlit = mr.unlit || mr.shading == 2;
    m.triplanar = mr.triplanar;
    m.triplanarScale = mr.triplanarScale;
    m.moss = mr.moss;
    m.wind = mr.wind;
    m.translucency = mr.translucency;
    StyleFrom(mr, m);
    return m;
}

bool Scene::BoneWorld(Entity e, const std::string& bone, glm::mat4& out) {
    auto* mr = e.TryGet<MeshRendererComponent>();
    if (!mr) return false;
    Model* model = Assets::GetModel(mr->mesh);
    if (!model || model->nodes.empty()) return false;
    int node = -1;
    std::string want = bone;
    std::transform(want.begin(), want.end(), want.begin(), ::tolower);
    for (size_t i = 0; i < model->nodes.size(); ++i) {
        std::string n = model->nodes[i].name;
        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
        if (n == want) { node = (int)i; break; }
        if (node < 0 && n.find(want) != std::string::npos) node = (int)i;
    }
    if (node < 0) return false;
    glm::mat4 local;
    auto it = m_anim.find(e.Handle());
    if (it != m_anim.end() && it->second && (int)it->second->globals.size() > node) local = it->second->globals[node];
    else {
        Pose p;
        std::vector<glm::mat4> globals;
        model->BindPose(p);
        model->NodeGlobals(p, globals);
        if ((int)globals.size() <= node) return false;
        local = globals[node];
    }
    glm::mat4 world = e.Transform().Matrix();
    if (mr->FacesBackward()) world = world * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
    out = world * local;
    return true;
}

void Scene::UpdateAnimations(float dt) {
    for (auto [e, an, mr] : m_registry.view<AnimatorComponent, MeshRendererComponent>().each()) {
        Model* model = Assets::GetModel(mr.mesh);
        if (!model || model->clips.empty()) continue;
        if (an.keepPose && an.clip.empty()) continue;   // nothing moved it yet: it is drawn as a still object
        auto& st = m_anim[e];
        if (!st) st = std::make_shared<AnimState>();
        if (st->rag) { StepRagdoll(Entity(e, this), *model, *st, dt); continue; }
        int desired = an.clip.empty() ? 0 : model->FindClip(an.clip, an.clipMap);
        if (desired < 0) desired = 0;
        if (desired != st->clip) {
            if (an.keepPose && !st->out.t.empty()) st->rest = st->out;
            if (st->clip >= 0 && an.blendTime > 0.0f) { st->prevClip = st->clip; an.prevTime = an.time; an.blend = 0.0f; }
            else an.blend = 1.0f;
            st->clip = desired;
            if (an.currentClip != model->clips[desired].name) an.time = 0.0f;   // a script may have asked for another moment to start at
            an.currentClip = model->clips[desired].name;
        }
        if (an.playing) {
            an.time += dt * an.speed;
            an.prevTime += dt * an.speed;
            an.blend = std::min(1.0f, an.blend + dt / std::max(an.blendTime, 1e-3f));
        }
        st->duration = model->clips[desired].duration;
        model->Sample(st->clip, an.time, an.loop, st->a, an.keepPose ? &st->rest : nullptr);
        if (an.blend < 1.0f && st->prevClip >= 0) {
            model->Sample(st->prevClip, an.prevTime, true, st->b, an.keepPose ? &st->rest : nullptr);
            Model::Blend(st->b, st->a, an.blend, st->out);
        } else {
            st->out = st->a;
        }
        if (an.inPlace && model->rootMotionNode >= 0) {
            auto& t = st->out.t[model->rootMotionNode];
            t.x = model->nodes[model->rootMotionNode].t.x;
            t.z = model->nodes[model->rootMotionNode].t.z;
        }
        for (auto& pt : mr.partTurns)   // a needle, a knob, a valve turned by a script (4.1)
            for (size_t n = 0; n < model->nodes.size(); ++n) {
                if (model->nodes[n].name != pt.part) continue;
                glm::quat up(1, 0, 0, 0);
                for (int q = model->nodes[n].parent; q >= 0; q = model->nodes[q].parent) up = st->out.r[q] * up;
                st->out.r[n] = glm::inverse(up) * glm::quat(glm::radians(pt.turn)) * up * model->nodes[n].r;
            }
        for (auto& pp : mr.partPoses) {   // each finger where the script wants it (4.2)
            if (pp.weight <= 0.0f) continue;
            if (pp.node < 0 || pp.node >= (int)model->nodes.size() || model->nodes[pp.node].name != pp.part) {
                pp.node = -1;
                for (size_t n = 0; n < model->nodes.size(); ++n) if (model->nodes[n].name == pp.part) { pp.node = (int)n; break; }
                if (pp.node < 0) continue;
            }
            glm::quat to = model->nodes[pp.node].r * pp.turn;
            auto& r = st->out.r[pp.node];
            r = glm::slerp(r, glm::dot(r, to) < 0.0f ? -to : to, std::min(pp.weight, 1.0f));
        }
        model->NodeGlobals(st->out, st->globals);
        st->reached = false;
        st->skins.resize(model->meshes.size());
        for (size_t i = 0; i < model->meshes.size(); ++i)
            if (model->meshes[i].mesh->Skinned()) model->SkinMatrices(model->meshes[i], st->globals, st->skins[i]);
    }
}

static glm::mat4 ModelWorld(Entity e) {
    glm::mat4 world = e.Transform().Matrix();
    if (auto* mr = e.TryGet<MeshRendererComponent>(); mr && mr->FacesBackward()) world = world * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
    return world;
}

bool Scene::StartRagdoll(Entity e, const glm::vec3& push) {
    if (!e.Valid() || !e.Has<MeshRendererComponent>()) return false;
    Model* model = Assets::GetModel(e.Get<MeshRendererComponent>().mesh);
    auto it = m_anim.find(e.Handle());
    if (!model || !model->skinned || it == m_anim.end() || !it->second || it->second->globals.empty()) return false;
    auto& st = *it->second;
    if (st.rag) return true;
    auto r = std::make_unique<AnimState::Ragdoll>();
    size_t n = model->nodes.size();
    glm::mat4 world = ModelWorld(e);
    r->p.resize(n); r->prev.resize(n); r->d0.resize(n); r->start.resize(n); r->child.assign(n, -1);
    for (size_t i = 0; i < n; ++i) {
        r->start[i] = world * st.globals[i];
        r->p[i] = glm::vec3(r->start[i][3]);
    }
    for (size_t i = 0; i < n; ++i) if (int pa = model->nodes[i].parent; pa >= 0 && r->child[pa] < 0) r->child[pa] = (int)i;
    for (size_t i = 0; i < n; ++i) {
        int c = r->child[i];
        glm::vec3 d = c >= 0 ? r->p[c] - r->p[i] : glm::vec3(0.0f);
        r->d0[i] = glm::length(d) > 1e-5f ? glm::normalize(d) : glm::vec3(0, 1, 0);
        int pa = model->nodes[i].parent;
        if (pa >= 0) {
            r->sticks.push_back({(int)i, pa, glm::length(r->p[i] - r->p[pa]), 1.0f});
            if (int gp = model->nodes[pa].parent; gp >= 0) r->sticks.push_back({(int)i, gp, glm::length(r->p[i] - r->p[gp]), 0.25f});   // keeps limbs from folding flat
        }
    }
    // thrown: the hit plus whatever the body was already doing
    glm::vec3 v = push;
    if (auto* rb = e.TryGet<RigidBodyComponent>()) v += rb->velocity * 0.6f;
    for (size_t i = 0; i < n; ++i) {
        float up = glm::clamp((r->p[i].y - e.Transform().position.y) / 1.8f, 0.0f, 1.0f);   // the top of the body goes first
        r->prev[i] = r->p[i] - v * (0.4f + 0.6f * up) / 60.0f;
    }
    st.rag = std::move(r);
    return true;
}

void Scene::StopRagdoll(Entity e) {
    auto it = m_anim.find(e.Handle());
    if (it != m_anim.end() && it->second) it->second->rag.reset();
}

bool Scene::HasRagdoll(Entity e) const {
    auto it = m_anim.find(e.Handle());
    return it != m_anim.end() && it->second && it->second->rag;
}

void Scene::StepRagdoll(Entity e, Model& model, AnimState& st, float dt) {
    auto& r = *st.rag;
    r.time += dt;
    // ground under the body (terrain or anything solid), refreshed a few times a second
    if ((r.groundTimer -= dt) <= 0.0f && !r.p.empty()) {
        r.groundTimer = 0.2f;
        glm::vec3 c(0.0f);
        for (auto& q : r.p) c += q;
        c /= (float)r.p.size();
        float g = -1e9f;
        RayHit hit;
        if (Raycast(c + glm::vec3(0, 1.5f, 0), {0, -1, 0}, 30.0f, hit, e)) g = hit.point.y;
        float th;
        if (TerrainHeight(c.x, c.z, th)) g = std::max(g, th);
        r.ground = g;
    }
    const float step = 1.0f / 120.0f;
    int steps = r.settled ? 0 : glm::clamp((int)std::ceil(dt / step), 1, 4);
    glm::vec3 grav = gravity;
    for (int s = 0; s < steps; ++s) {
        for (size_t i = 0; i < r.p.size(); ++i) {   // verlet: velocity is what moved last step
            glm::vec3 v = (r.p[i] - r.prev[i]) * 0.995f;
            r.prev[i] = r.p[i];
            r.p[i] += v + grav * step * step;
        }
        for (int it = 0; it < 6; ++it) {
            for (auto& k : r.sticks) {
                glm::vec3 d = r.p[k.b] - r.p[k.a];
                float len = glm::length(d);
                if (len < 1e-6f) continue;
                glm::vec3 corr = d * ((len - k.len) / len) * 0.5f * k.k;
                r.p[k.a] += corr;
                r.p[k.b] -= corr;
            }
            for (size_t i = 0; i < r.p.size(); ++i) {   // floor with friction
                float floorY = r.ground + 0.04f;
                if (r.p[i].y < floorY) {
                    r.p[i].y = floorY;
                    r.prev[i].x = glm::mix(r.prev[i].x, r.p[i].x, 0.25f);
                    r.prev[i].z = glm::mix(r.prev[i].z, r.p[i].z, 0.25f);
                }
            }
        }
    }
    // rests once nothing moves (saves the work)
    if (!r.settled && r.time > 1.0f) {
        float m = 0.0f;
        for (size_t i = 0; i < r.p.size(); ++i) m = std::max(m, glm::length(r.p[i] - r.prev[i]));
        if (m < 0.0004f) r.settled = true;
    }
    // bones follow the points: each one turns by how much its stick to the child turned
    glm::mat4 inv = glm::inverse(ModelWorld(e));
    size_t n = r.p.size();
    std::vector<glm::quat> turn(n, glm::quat(1, 0, 0, 0));
    for (size_t i = 0; i < n; ++i) {
        int c = r.child[i];
        if (c >= 0) {
            glm::vec3 d = r.p[c] - r.p[i];
            if (glm::length(d) > 1e-5f) turn[i] = glm::rotation(r.d0[i], glm::normalize(d));
        } else if (int pa = model.nodes[i].parent; pa >= 0) turn[i] = turn[pa];
    }
    st.globals.resize(n);
    for (size_t i = 0; i < n; ++i) {
        glm::mat4 rs = r.start[i];
        rs[3] = glm::vec4(0, 0, 0, 1);
        glm::mat4 w = glm::translate(glm::mat4(1.0f), r.p[i]) * glm::mat4_cast(turn[i]) * rs;
        st.globals[i] = inv * w;
    }
    st.skins.resize(model.meshes.size());
    for (size_t i = 0; i < model.meshes.size(); ++i)
        if (model.meshes[i].mesh->Skinned()) model.SkinMatrices(model.meshes[i], st.globals, st.skins[i]);
}

void Scene::AnimatePreview(float dt) {
    UpdateShapes();
    UpdateWorld(dt); UpdateAnimations(dt); UpdateAttachments(); UpdateParticles(dt); UpdatePieces(dt); }

void Scene::UpdateAttachments() {
    if (Entity cam = PrimaryCamera(); cam.Valid() && !game.scriptCamera && m_running && !paused) {   // steps, breathing, leaning (4.1)
        auto& tf = cam.Transform();
        glm::quat q(glm::radians(tf.rotation));
        tf.position += q * game.cameraOffset;
        // the body moves 60 times a second; the eye goes on between two of those steps, so walking is smooth at 120 or 144 Hz
        if (Entity p = Player(); p.Valid() && p.Has<RigidBodyComponent>()) {
            glm::vec3 v = p.Get<RigidBodyComponent>().velocity; v.y = 0.0f;
            tf.position += v * std::min(m_accumulator, 1.0f / 60.0f);
        }
        tf.rotation = glm::degrees(glm::eulerAngles(q * glm::quat(glm::radians(game.cameraTilt))));
    }
    // the camera of a scripted moment: from the player's eyes to a bone of an animated object (4.1)
    if (game.cameraBlend > 0.0f && m_registry.valid(game.cameraFrom)) {
        glm::mat4 b;
        Entity cam = PrimaryCamera();
        if (cam.Valid() && BoneWorld({game.cameraFrom, this}, game.cameraBone, b)) {
            auto& tf = cam.Transform();
            glm::quat q = glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(b[0])), glm::normalize(glm::vec3(b[1])), glm::normalize(glm::vec3(b[2]))));
            float k = glm::smoothstep(0.0f, 1.0f, glm::min(game.cameraBlend, 1.0f));
            tf.position = glm::mix(tf.position, glm::vec3(b[3]), k);
            tf.rotation = glm::degrees(glm::eulerAngles(glm::slerp(glm::quat(glm::radians(tf.rotation)), q, k)));
        }
    }
    // things held by things held: the first ones first (a hand that reaches for something waits for that thing)
    std::vector<std::pair<int, entt::entity>> order;
    std::function<int(entt::entity, int)> depthOf = [&](entt::entity h, int left) {
        int d = 0;
        if (left <= 0) return d;
        auto after = [&](const std::string& name) {
            if (name.empty()) return;
            Entity t = FindByName(name);
            if (t.Valid() && t.Handle() != h && (t.Has<AttachComponent>() || t.Has<ReachComponent>())) d = std::max(d, 1 + depthOf(t.Handle(), left - 1));
        };
        if (auto* a = m_registry.try_get<AttachComponent>(h)) after(a->to);
        if (auto* r = m_registry.try_get<ReachComponent>(h)) for (auto& [bone, goal] : r->hands) after(goal.to);
        return d;
    };
    for (auto h : m_registry.view<AttachComponent, TransformComponent>()) order.push_back({depthOf(h, 8), h});
    for (auto h : m_registry.view<ReachComponent, TransformComponent>()) if (!m_registry.all_of<AttachComponent>(h)) order.push_back({depthOf(h, 8), h});
    std::stable_sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (auto& [depth, h] : order) {
        struct Later { Scene& s; entt::entity h; ~Later() { s.SolveReach({h, &s}); } } reach{*this, h};   // once it is in its place
        auto* held = m_registry.try_get<AttachComponent>(h);
        if (!held) continue;
        auto& at = *held;
        auto& tf = m_registry.get<TransformComponent>(h);
        if (at.to.empty()) continue;
        Entity target = FindByName(at.to);
        if (!target || target.Handle() == h) continue;
        glm::mat4 base;
        if (at.bone.empty() || !BoneWorld(target, at.bone, base)) base = target.Transform().Matrix();
        glm::mat4 m = base * glm::translate(glm::mat4(1.0f), at.offset) * glm::mat4_cast(glm::quat(glm::radians(at.rotation))) *
                      glm::scale(glm::mat4(1.0f), glm::vec3(at.scale));
        if (glm::mat4 own; !at.own.empty() && BoneWorld({h, this}, at.own, own)) m = m * glm::inverse(glm::inverse(tf.Matrix()) * own);
        glm::vec3 c0(m[0]), c1(m[1]), c2(m[2]);
        glm::vec3 s(glm::length(c0), glm::length(c1), glm::length(c2));
        glm::mat3 r(c0 / std::max(s.x, 1e-6f), c1 / std::max(s.y, 1e-6f), c2 / std::max(s.z, 1e-6f));
        tf.position = glm::vec3(m[3]);
        tf.rotation = glm::degrees(glm::eulerAngles(glm::quat_cast(r)));
        tf.scale = s;
        if (auto* tag = m_registry.try_get<TagComponent>(h)) tag->active = target.Get<TagComponent>().active;
    }
}

void Scene::SolveReach(Entity e) {
    auto* rc = e.TryGet<ReachComponent>();
    auto it = m_anim.find(e.Handle());
    if (!rc || rc->hands.empty() || it == m_anim.end() || !it->second || it->second->globals.empty()) return;
    auto& st = *it->second;
    Model* model = Assets::GetModel(e.Get<MeshRendererComponent>().mesh);
    if (!model || st.globals.size() != model->nodes.size()) return;
    if (!st.reached) { st.unreached = st.globals; st.reached = true; } else st.globals = st.unreached;
    const auto& old = st.unreached;
    auto& now = st.globals;
    auto find = [&](const std::string& n) { for (size_t i = 0; i < model->nodes.size(); ++i) if (model->nodes[i].name == n) return (int)i; return -1; };
    auto pos = [](const glm::mat4& m) { return glm::vec3(m[3]); };
    auto turnOf = [](const glm::mat4& m) { return glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])))); };
    // the same piece, turned by q around its old place, longer by k along an axis, in a new place
    auto moved = [&](int n, const glm::quat& q, const glm::vec3& axis, float k, const glm::vec3& to) {
        glm::mat3 along = glm::mat3(1.0f) + (k - 1.0f) * glm::outerProduct(axis, axis);
        glm::mat4 m = glm::mat4(glm::mat3_cast(q) * along * glm::mat3(old[n]));
        m[3] = glm::vec4(to, 1.0f);
        return m;
    };
    glm::mat4 inv = glm::inverse(ModelWorld(e));
    for (auto& [name, g] : rc->hands) {
        if (g.weight <= 0.0f) continue;
        int hand = find(name);
        if (hand < 0) continue;
        int lower = g.lower.empty() ? model->nodes[hand].parent : find(g.lower);
        int upper = g.upper.empty() ? (lower >= 0 ? model->nodes[lower].parent : -1) : find(g.upper);
        if (lower < 0 || upper < 0) continue;
        glm::mat4 space(1.0f);
        if (!g.to.empty()) { Entity t = FindByName(g.to); if (!t.Valid()) continue; space = t.Transform().Matrix(); }
        space = inv * space;
        glm::vec3 a0 = pos(old[upper]), b0 = pos(old[lower]), c0 = pos(old[hand]);
        glm::quat hand0 = turnOf(old[hand]), turn = g.hasTurn ? glm::normalize(turnOf(space) * g.turn) : hand0;
        if (glm::dot(turn, hand0) < 0.0f) turn = -turn;
        glm::vec3 t = glm::mix(c0, glm::vec3(space * glm::vec4(g.at, 1.0f)), g.weight);
        turn = glm::slerp(hand0, turn, g.weight);
        glm::vec3 a = g.hasShoulder ? glm::mix(a0, glm::vec3(space * glm::vec4(g.shoulder, 1.0f)), g.weight) : a0;
        glm::vec3 side = glm::mat3(space) * g.elbow;
        float l1 = glm::length(b0 - a0), l2 = glm::length(c0 - b0), d = glm::length(t - a);
        if (l1 < 1e-5f || l2 < 1e-5f || d < 1e-5f) continue;
        glm::vec3 dir = (t - a) / d;
        float k = glm::clamp(d / ((l1 + l2) * 0.985f), 1.0f, std::max(1.0f, g.stretch));
        if (float reach = (l1 + l2) * 0.985f * k; d > reach) { a += dir * (d - reach); d = reach; }   // the body leans after the hand
        l1 *= k; l2 *= k;
        d = std::max(d, std::abs(l1 - l2) + 1e-4f);
        float x = glm::clamp((l1 * l1 - l2 * l2 + d * d) / (2.0f * d), -l1, l1), h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
        side -= dir * glm::dot(side, dir);
        if (glm::length(side) < 1e-4f) { side = (b0 - a0) - dir * glm::dot(b0 - a0, dir); if (glm::length(side) < 1e-4f) side = glm::vec3(0, 1, 0); }
        glm::vec3 b = a + dir * x + glm::normalize(side) * h;
        glm::vec3 u0 = (b0 - a0) / glm::length(b0 - a0), f0 = (c0 - b0) / glm::length(c0 - b0), u1 = glm::normalize(b - a), f1 = glm::normalize(t - b);
        glm::quat qu = glm::rotation(u0, u1), ql = glm::rotation(f0, f1), qh = turn * glm::inverse(hand0);
        // what the hand turns around the forearm is shared along it, so the wrist does not wring
        glm::quat rest = qh * glm::inverse(ql);
        glm::vec3 v(rest.x, rest.y, rest.z);
        float twist = 2.0f * std::atan2(glm::dot(v, f1), rest.w);
        if (twist > glm::pi<float>()) twist -= glm::two_pi<float>(); else if (twist < -glm::pi<float>()) twist += glm::two_pi<float>();
        glm::quat qmid = glm::angleAxis(twist * 0.7f, f1) * ql;
        ql = glm::angleAxis(twist * 0.25f, f1) * ql;
        // what hangs from the upper arm that is not a piece of the arm also turns with it
        glm::quat q2 = glm::dot(qu, ql) < 0.0f ? -ql : ql, q3 = glm::dot(qmid, qh) < 0.0f ? -qh : qh;
        glm::quat elbow = glm::slerp(qu, q2, 0.5f), wrist = glm::slerp(qmid, q3, 0.5f);
        std::vector<char> set(now.size(), 0);
        now[upper] = moved(upper, qu, u0, k, a); set[upper] = 1;
        now[lower] = moved(lower, ql, f0, k, b); set[lower] = 1;
        std::vector<char> chain(now.size(), 0);
        for (int n = model->nodes[hand].parent; n >= 0 && n != lower; n = model->nodes[n].parent) chain[n] = 1;
        for (size_t n = 0; n < now.size(); ++n) {   // parents come first
            if (set[n]) continue;
            int pa = model->nodes[n].parent;
            if ((int)n == hand) { now[n] = moved(hand, qh, f0, 1.0f, t); set[n] = 1; continue; }
            if (pa < 0 || !set[pa]) continue;
            set[n] = 1;
            glm::vec3 p = pos(old[n]);
            if (chain[n]) { glm::vec3 r = p - b0; float s = glm::dot(r, f0); now[n] = moved((int)n, qmid, f0, k, b + f1 * (s * k) + ql * (r - f0 * s)); }
            else if (glm::distance(p, b0) < 0.004f) now[n] = moved((int)n, elbow, u0, 1.0f, b);      // helpers that keep the elbow and the wrist round
            else if (glm::distance(p, c0) < 0.004f) now[n] = moved((int)n, wrist, f0, 1.0f, t);
            else now[n] = now[pa] * glm::inverse(old[pa]) * old[n];
        }
    }
    for (size_t i = 0; i < model->meshes.size() && i < st.skins.size(); ++i)
        if (model->meshes[i].mesh->Skinned()) model->SkinMatrices(model->meshes[i], now, st.skins[i]);
}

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

// Roads, plazas and buildings keep grass and plants off their footprint. Rebuilt a few times a second;
// only the chunks under footprints that changed are regenerated.
void Scene::UpdateVegetationBlockers(TerrainComponent& tc) {
    float now = Renderer::Time();
    if (m_blockers && std::abs(now - m_blockerTimer) < 0.5f) { tc.blockers = m_blockers; return; }
    m_blockerTimer = now;
    auto list = std::make_shared<std::vector<VegetationBlocker>>();
    auto add = [&](const TransformComponent& tf, glm::vec3 lc, glm::vec3 lh) {
        glm::mat3 R = glm::mat3_cast(glm::quat(glm::radians(tf.rotation)));
        glm::vec3 c = tf.position + R * (lc * tf.scale);
        glm::vec3 half = lh * glm::abs(tf.scale);
        if (half.x < 0.3f && half.z < 0.3f) return;
        float g;
        if (TerrainHeight(c.x, c.z, g) && c.y - half.y > g + 1.5f) return;   // floating above the ground
        list->push_back({glm::vec2(c.x, c.z), glm::vec2(half.x, half.z), glm::radians(tf.rotation.y)});
    };
    for (auto [h, sh, mr, tf, tag] : m_registry.view<ShapeComponent, MeshRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || !ShapeRegistry::IsShape(mr.mesh)) continue;
        if (auto* rb = m_registry.try_get<RigidBodyComponent>(h); rb && rb->type != BodyType::Static) continue;
        const auto& ph = ShapeRegistry::PhysicsOf(mr.mesh);
        add(tf, (ph.bmin + ph.bmax) * 0.5f, (ph.bmax - ph.bmin) * 0.5f);
    }
    for (auto [h, bc, tf, tag] : m_registry.view<BoxColliderComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active || bc.isTrigger || m_registry.all_of<ShapeComponent>(h)) continue;
        if (auto* rb = m_registry.try_get<RigidBodyComponent>(h); rb && rb->type != BodyType::Static) continue;
        if (m_registry.all_of<TerrainComponent>(h)) continue;
        glm::vec3 half = bc.halfExtents * glm::abs(tf.scale);
        if (half.x < 1.0f && half.z < 1.0f) continue;   // posts, trees: leave the grass
        add(tf, bc.offset, bc.halfExtents);
    }
    if (m_blockers && *m_blockers == *list) { tc.blockers = m_blockers; return; }
    // regenerate only where footprints appeared / disappeared
    std::vector<VegetationBlocker> changed;
    auto missing = [](const std::vector<VegetationBlocker>& a, const std::vector<VegetationBlocker>& b, std::vector<VegetationBlocker>& out) {
        for (auto& x : a) if (std::find(b.begin(), b.end(), x) == b.end()) out.push_back(x);
    };
    static const std::vector<VegetationBlocker> none;
    missing(*list, m_blockers ? *m_blockers : none, changed);
    if (m_blockers) missing(*m_blockers, *list, changed);
    m_blockers = list;
    tc.blockers = list;
    if (m_terrain) {
        m_terrain->Configure(tc);
        for (auto& b : changed) {
            float r = glm::length(b.half) + 3.0f;
            m_terrain->Invalidate(b.center - glm::vec2(r), b.center + glm::vec2(r));
        }
    }
}

void Scene::Render(const RenderCamera& camera, int w, int h) {
    Audio::SetListener(camera.position, -glm::vec3(glm::inverse(camera.view)[2]));
    m_lastViewProj = camera.projection * camera.view;
    UpdateShapes();
    Environment env = EffectiveEnvironment();
    {   // camera under water: tint the picture
        float level;
        env.underwater = 0.0f;
        if (WaterLevel(camera.position.x, camera.position.z, level) && camera.position.y < level - 0.05f) {
            env.underwater = 1.0f;
            for (auto [e, wc, tag] : m_registry.view<WaterComponent, TagComponent>().each())
                if (tag.active) { env.underwaterColor = wc.deepColor * 2.0f + wc.shallowColor * 0.4f; break; }
        }
    }
    if (m_registry.valid(m_wx.emitter)) m_registry.get<TransformComponent>(m_wx.emitter).position = camera.position + glm::vec3(0, 9.0f, 0);
    m_wx.camPos = camera.position;
    m_wx.camValid = true;
    Renderer::BeginScene(camera, env, w, h);
    SubmitWorld(camera);
    // Terrain (first one wins)
    {
        auto tv = m_registry.view<TerrainComponent, TagComponent>();
        bool found = false;
        for (auto [e, tc, tag] : tv.each()) {
            if (!tag.active) continue;
            if (!m_terrain) m_terrain = std::make_unique<TerrainSystem>();
            UpdateVegetationBlockers(tc);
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
        if (mr.FacesBackward()) world = world * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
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
        if (auto* st = m_registry.try_get<StatusComponent>(e); st && !st->list.empty() && m_running)   // status effects glow (3.8)
            if (const StatusDef* sd = FindStatus(st->list.back().name)) {
                float pulse = 0.5f + 0.5f * std::sin(game.time * 6.0f);
                tint = glm::mix(tint, glm::vec4(sd->color * 1.4f, tint.a), 0.25f + 0.2f * pulse);
            }
        own.color = glm::vec4(1.0f);
        std::vector<std::string> hidden = mr.hiddenParts;
        for (auto& sk : mr.partSkins) {   // a picture on one part: that part on its own
            hidden.push_back(sk.part);
            Texture* tex = Assets::GetTexture(sk.texture).get();
            for (auto& part : model->Still({}, sk.part)) {
                Material mat = part.material >= 0 && part.material < (int)model->materials.size() ? model->materials[part.material].material : own;
                if (tex) {
                    mat.albedo = tex; mat.color = glm::vec4(1.0f); mat.blend = false; mat.normal = nullptr; mat.orm = nullptr; mat.metallic = 0.0f; mat.roughness = 0.35f;
                    if (sk.texture.rfind("canvas:", 0) == 0) { mat.tiling = {1.0f, -1.0f}; mat.uvOffset = {0.0f, 1.0f}; }   // models count v from the top
                    if (sk.glow > 0.0f) { mat.albedo = Assets::White(); mat.color = glm::vec4(0.02f, 0.02f, 0.02f, 1.0f); mat.emissiveMap = tex; mat.emissive = glm::vec3(sk.glow); }
                }
                Renderer::SubmitMesh(part.mesh.get(), world, mat, mr.castShadows, tint);
            }
        }
        if (mr.wear) { mr.wear->lo = model->boundsMin; mr.wear->hi = model->boundsMax; }
        auto* morph = m_registry.try_get<MorphComponent>(e);
        if (morph && morph->amount > 0.0005f) MakeMorph(*model, mr.mesh, *morph); else morph = nullptr;
        const bool moving = anim && std::any_of(anim->skins.begin(), anim->skins.end(), [](auto& s) { return !s.empty(); });
        auto look = [&](int node, Material& m) {
            m.emissive *= mr.emit;
            if (mr.looks.empty() || node < 0 || node >= (int)model->nodes.size()) return;
            for (auto& k : mr.looks) if (k.part == model->nodes[node].name) { m.color *= glm::vec4(k.color, 1.0f); m.emissive *= k.emit; if (k.rough >= 0.0f) m.roughness = k.rough; }
        };
        if (!primitive && !moving && !morph && mr.looks.empty() && !model->materials.empty() && (model->skinned || model->meshes.size() > model->materials.size())) {
            for (auto& part : model->Still(hidden)) {
                Material mat = own;
                if (part.material >= 0 && part.material < (int)model->materials.size()) {
                    mat = model->materials[part.material].material;
                    look(-1, mat);
                    mat.emissive += mr.emissive;
                    StyleFrom(mr, mat);
                }
                mat.wear = mr.wear.get();
                Renderer::SubmitMesh(part.mesh.get(), world, mat, mr.castShadows, tint);
            }
            continue;
        }
        std::vector<glm::mat4> restGlobals;   // worked out once for all the pieces
        for (size_t i = 0; i < model->meshes.size(); ++i) {
            const SubMesh& sm = model->meshes[i];
            if (!hidden.empty() && sm.node >= 0 && sm.node < (int)model->nodes.size() &&
                std::find(hidden.begin(), hidden.end(), model->nodes[sm.node].name) != hidden.end()) continue;
            Material mat = own;
            if (!primitive && sm.material >= 0 && sm.material < (int)model->materials.size()) {
                mat = model->materials[sm.material].material;
                look(sm.node, mat);
                mat.emissive += mr.emissive;
                StyleFrom(mr, mat);
            }
            mat.wear = mr.wear.get();
            if (sm.mesh->Skinned()) {
                static std::vector<glm::mat4> bind;
                mat.color *= tint;
                if (anim && i < anim->skins.size() && !anim->skins[i].empty()) {
                    Renderer::SubmitSkinned(sm.mesh.get(), world, mat, anim->skins[i], mr.castShadows);
                } else {
                    // bind pose
                    std::vector<glm::mat4> skin;
                    if (restGlobals.empty()) { Pose p; model->BindPose(p); model->NodeGlobals(p, restGlobals); }
                    model->SkinMatrices(sm, restGlobals, skin);
                    Renderer::SubmitSkinned(sm.mesh.get(), world, mat, skin, mr.castShadows);
                }
            } else {
                const Mesh* shown = morph && i < morph->meshes.size() && morph->meshes[i] ? morph->meshes[i].get() : sm.mesh.get();
                Renderer::SubmitMesh(shown, world, mat, mr.castShadows, tint);
            }
        }
    }
    SubmitPieces();
    for (auto [e, sr, tf, tag] : m_registry.view<SpriteRendererComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Texture* tex = sr.texture.empty() ? nullptr : Assets::GetTexture(sr.texture, sr.pixelArt).get();
        Renderer::SubmitSprite(tf.Matrix(), sr.color, tex, sr.order, sr.flipX, sr.uvRect);
    }
    for (auto [e, pl, tf, tag] : m_registry.view<PointLightComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        float on = pl.nightOnly ? glm::smoothstep(0.15f, 0.7f, env.night) : 1.0f;
        if (on <= 0.001f) continue;
        if (pl.intensity <= 0.001f) continue;
        glm::vec3 dir = pl.down ? glm::vec3(0, -1, 0) : glm::quat(glm::radians(tf.rotation)) * glm::vec3(0, 0, -1);
        Renderer::SubmitPointLight({tf.position, pl.color, pl.intensity * on, pl.range, pl.cone, dir, pl.shadows, (uint32_t)e + 1, pl.size, pl.real, pl.air});
        if (pl.bounce > 0.0f && pl.cone > 0.0f) {   // one bounce: what the lamp hits sends light back, soft and with no shadow
            if (std::abs(game.time - pl.hitAge) > 0.5f || glm::distance(pl.hitFrom, tf.position) > 0.05f || glm::dot(pl.hitWay, dir) < 0.995f) {
                RayHit h;
                pl.hitFrom = tf.position; pl.hitWay = dir; pl.hitAge = game.time;
                pl.hit = tf.position + dir * (Raycast(tf.position + dir * 0.2f, dir, pl.range, h, Entity{e, this}) ? h.distance + 0.2f : pl.range * 0.6f);
            }
            const float far_ = glm::distance(pl.hit, tf.position), weak = glm::clamp(1.0f - far_ / std::max(pl.range, 0.1f), 0.0f, 1.0f);
            Renderer::SubmitPointLight({pl.hit - dir * 0.03f, pl.color, pl.intensity * on * pl.bounce * weak * (pl.real ? 0.16f : 0.5f), std::max(3.2f, pl.range * 0.75f), 178.0f, -dir, false, 0, 0.06f, false, 0.0f});
        }
    }
    for (auto [e, wc, tf, tag] : m_registry.view<WaterComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        WaterParams wp;
        wp.transform = tf.Matrix();
        wp.shallowColor = wc.shallowColor;
        wp.deepColor = wc.deepColor;
        wp.clarity = wc.clarity;
        wp.waveStrength = wc.waveStrength;
        wp.ocean = wc.ocean;
        wp.waveHeight = wc.waveHeight;
        wp.waveLength = wc.waveLength;
        wp.level = tf.position.y;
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
    if (!paused) {   // anything moving through water leaves rings behind it (falling in makes a splash)
        int made = 0;
        for (auto [e, rb, tf, tag] : m_registry.view<RigidBodyComponent, TransformComponent, TagComponent>().each()) {
            if (!tag.active || rb.type == BodyType::Static || made >= 24) continue;
            if (glm::length(tf.position - camera.position) > 34.0f) continue;
            float level;
            if (!WaterLevel(tf.position.x, tf.position.z, level)) continue;
            float r = 0.3f + std::max(std::abs(tf.scale.x), std::abs(tf.scale.z)) * 0.4f;
            if (auto* b = m_registry.try_get<BoxColliderComponent>(e)) r = std::max(b->halfExtents.x * std::abs(tf.scale.x), b->halfExtents.z * std::abs(tf.scale.z));
            float height = 2.0f;
            if (auto* b = m_registry.try_get<BoxColliderComponent>(e)) height = b->halfExtents.y * std::abs(tf.scale.y) * 2.0f;
            if (tf.position.y > level + 0.4f || tf.position.y + height < level - 0.2f) continue;   // not touching the surface
            float speed = glm::length(glm::vec2(rb.velocity.x, rb.velocity.z)) + std::max(-rb.velocity.y, 0.0f) * 0.6f;
            if (speed < 0.15f) continue;
            float strength = std::min(speed * 0.06f, 0.5f) + (rb.velocity.y < -4.0f ? 1.2f : 0.0f);
            Renderer::AddWaterRipple({tf.position.x, level, tf.position.z}, std::min(std::max(r, 0.25f), 1.5f), strength);
            ++made;
        }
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
