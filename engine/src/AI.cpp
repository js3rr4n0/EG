// Brains for any character (AI.h): states with actions and "when ... go to" rules, path finding on a grid, and the
// life-sim free will (choosing the Interaction that best fills one's stats), shared by brains and the Sim behaviours.
#include "ember/Assets.h"
#include "ember/Core.h"
#include "ember/Model.h"
#include "ember/Scene.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace ember {

const char* BrainActionName(BrainAction a) {
    static const char* n[] = {"Idle", "Wander", "Patrol", "Go to", "Follow", "Chase", "Fight", "Keep away", "Flee", "Needs", "Use something"};
    int i = (int)a;
    return i >= 0 && i < (int)BrainAction::Count ? n[i] : "?";
}
const char* BrainConditionName(BrainCondition c) {
    static const char* n[] = {"Always", "Sees a foe", "No foe for (s)", "Health below (%)", "Health above (%)", "Stat below", "Stat above",
                              "In this state for (s)", "Hour is after", "Hour is before", "Flag is set", "Player closer than (m)",
                              "Player further than (m)", "Further from home than (m)", "Arrived / done", "Gets hit", "Chance per second (%)",
                              "Hour is between", "Has a status effect"};
    int i = (int)c;
    return i >= 0 && i < (int)BrainCondition::Count ? n[i] : "?";
}

namespace {

float YawOfDir(const glm::vec3& d) { return glm::degrees(std::atan2(-d.x, -d.z)); }
float Wrap(float a) { while (a > 180.0f) a -= 360.0f; while (a < -180.0f) a += 360.0f; return a; }
float Rand01(uint32_t& s) { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0f; }

void Play(Entity e, std::initializer_list<std::string> names, float speed = 1.0f, bool loop = true) {
    auto* an = e.TryGet<AnimatorComponent>();
    auto* mr = e.TryGet<MeshRendererComponent>();
    if (!an || !mr) return;
    Model* m = Assets::GetModel(mr->mesh);
    if (!m) return;
    for (auto& n : names)
        if (!n.empty() && m->FindClip(n, an->clipMap) >= 0) { an->clip = n; an->speed = speed; an->loop = loop; an->playing = true; return; }
}

}   // namespace

// =================================================================== NavGrid ===
void NavGrid::Build(Scene& w, const glm::vec3& centre, float feetY, entt::entity self, float radius) {
    origin = centre - glm::vec3(N * cell * 0.5f, 0.0f, N * cell * 0.5f);
    blocked.assign(N * N, 0);
    auto& reg = w.Registry();
    for (auto [h, tf, bc] : reg.view<TransformComponent, BoxColliderComponent>().each()) {
        if (bc.isTrigger || h == self) continue;
        Entity e(h, &w);
        if (!e.Get<TagComponent>().active) continue;
        if (e.Has<AnimatorComponent>() || e.Has<BrainComponent>()) continue;   // other walkers move out of the way
        if (auto* sc = e.TryGet<ScriptComponent>(); sc && (sc->Has("SimPlayer") || sc->Has("SimResident"))) continue;
        if (auto* rb = e.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) continue;
        glm::quat q(glm::radians(tf.rotation));
        glm::vec3 half = bc.halfExtents * glm::abs(tf.scale);
        glm::vec3 c = tf.position + q * (bc.offset * tf.scale);
        glm::mat3 R = glm::mat3_cast(q);
        glm::vec3 ext(0.0f);
        for (int k = 0; k < 3; ++k) ext += glm::abs(R[k]) * half[k];
        if (c.y + ext.y < feetY + 0.3f || c.y - ext.y > feetY + 1.7f) continue;   // floors and things overhead
        glm::quat iq = glm::inverse(q);
        int x0 = std::max(0, (int)((c.x - ext.x - radius - origin.x) / cell)), x1 = std::min(N - 1, (int)((c.x + ext.x + radius - origin.x) / cell));
        int z0 = std::max(0, (int)((c.z - ext.z - radius - origin.z) / cell)), z1 = std::min(N - 1, (int)((c.z + ext.z + radius - origin.z) / cell));
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                glm::vec3 p = origin + glm::vec3((x + 0.5f) * cell, 0.0f, (z + 0.5f) * cell);
                p.y = c.y;
                glm::vec3 l = iq * (p - c);
                if (std::abs(l.x) <= half.x + radius && std::abs(l.z) <= half.z + radius) blocked[z * N + x] = 1;
            }
    }
}

bool NavGrid::Cell(const glm::vec3& p, int& x, int& z) const {
    x = (int)std::floor((p.x - origin.x) / cell);
    z = (int)std::floor((p.z - origin.z) / cell);
    return x >= 0 && z >= 0 && x < N && z < N;
}

glm::vec3 NavGrid::Centre(int x, int z, float y) const { return origin + glm::vec3((x + 0.5f) * cell, y, (z + 0.5f) * cell); }

bool NavGrid::NearestFree(int& x, int& z, int maxRing) const {
    if (Free(x, z)) return true;
    for (int r = 1; r <= maxRing; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                if (Free(x + dx, z + dz)) { x += dx; z += dz; return true; }
            }
    return false;
}

bool NavGrid::LineFree(int ax, int az, int bx, int bz) const {
    int n = std::max(std::abs(bx - ax), std::abs(bz - az)) * 2 + 1;
    for (int i = 0; i <= n; ++i) {
        float t = (float)i / n;
        if (!Free((int)std::round(ax + (bx - ax) * t), (int)std::round(az + (bz - az) * t))) return false;
    }
    return true;
}

bool NavGrid::FindPath(const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& out) const {
    out.clear();
    int sx, sz, gx, gz;
    if (!Cell(from, sx, sz) || !Cell(to, gx, gz)) return false;
    NearestFree(sx, sz, 4);
    if (!NearestFree(gx, gz)) return false;
    std::vector<float> cost(N * N, 1e9f);
    std::vector<int> prev(N * N, -1);
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    auto hdist = [&](int x, int z) { return std::sqrt((float)((x - gx) * (x - gx) + (z - gz) * (z - gz))); };
    cost[sz * N + sx] = 0.0f;
    open.push({hdist(sx, sz), sz * N + sx});
    int goal = gz * N + gx, found = -1, expanded = 0;
    while (!open.empty() && expanded < 40000) {
        auto [f, id] = open.top();
        open.pop();
        if (id == goal) { found = id; break; }
        ++expanded;
        int x = id % N, z = id / N;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dz) continue;
                int nx = x + dx, nz = z + dz;
                if (!Free(nx, nz)) continue;
                if (dx && dz && (!Free(x + dx, z) || !Free(x, z + dz))) continue;   // no corner cutting
                float c = cost[id] + (dx && dz ? 1.4142f : 1.0f);
                int nid = nz * N + nx;
                if (c < cost[nid]) { cost[nid] = c; prev[nid] = id; open.push({c + hdist(nx, nz), nid}); }
            }
    }
    if (found < 0) return false;
    std::vector<int> cells;
    for (int id = found; id >= 0; id = prev[id]) cells.push_back(id);
    std::reverse(cells.begin(), cells.end());
    size_t i = 0;   // string pulling: keep only the corners
    while (i + 1 < cells.size()) {
        size_t j = cells.size() - 1;
        while (j > i + 1 && !LineFree(cells[i] % N, cells[i] / N, cells[j] % N, cells[j] / N)) --j;
        out.push_back(Centre(cells[j] % N, cells[j] / N, from.y));
        i = j;
    }
    if (!out.empty() && found == goal) out.back() = glm::vec3(to.x, from.y, to.z);
    return true;
}

bool Scene::FindPath(Entity walker, const glm::vec3& to, std::vector<glm::vec3>& out, float radius) {
    out.clear();
    if (!walker.Valid()) return false;
    glm::vec3 from = walker.Transform().position;
    float d = glm::length(glm::vec2(to.x - from.x, to.z - from.z));
    const LevelNav* level = LevelNavigation();
    // the baked map of the level for long walks and other floors (stairs, ramps, upstairs rooms)
    if (level && (d > 14.0f || std::abs(to.y - from.y) > 1.2f) && level->FindPath(from, to, out)) return true;
    NavGrid g;
    g.cell = d < 20.0f ? 0.25f : d < 40.0f ? 0.5f : 1.0f;
    if (d <= g.cell * NavGrid::N * 0.45f) {
        g.Build(*this, (from + to) * 0.5f, from.y, walker.Handle(), radius);
        if (g.FindPath(from, to, out)) return true;
    }
    return level && level->FindPath(from, to, out);
}

// ============================================================== free will ===
float Scene::InteractionScore(Entity me, const InteractionDef& d, float dist) const {
    float s = 0.0f;
    for (auto& c : d.stats) {   // emptier stats count more (squared), far away counts less
        if (!HasStat(me, c.stat)) continue;
        float mx = std::max(StatMax(me, c.stat), 1.0f), v = GetStat(me, c.stat);
        float need = 1.0f - v / mx;
        if (c.amount > 0.0f) s += std::min(c.amount, mx - v) / mx * (need * need * 3.0f + 0.1f);
        else s += c.amount / mx * 0.15f;
    }
    return s / (1.0f + dist * 0.04f);
}

bool Scene::ChooseInteraction(Entity user, Entity& object, int& action, bool asPlayer) {
    if (!user.Valid()) return false;
    glm::vec3 me = user.Transform().position;
    float best = 0.02f;
    bool found = false;
    for (auto [h, ic, tag] : m_registry.view<InteractableComponent, TagComponent>().each()) {
        if (!tag.active || h == user.Handle()) continue;
        Entity e(h, this);
        if (Doing(e)) continue;   // busy people
        if (auto* b = e.TryGet<BrainComponent>(); b && b->moving) continue;   // walking people
        float dist = glm::length(e.Transform().position - me);
        for (int i = 0; i < (int)ic.actions.size(); ++i) {
            const auto& d = ic.actions[i];
            if (asPlayer ? d.aiOnly : d.playerOnly) continue;
            if (!CanInteract(user, e, i)) continue;
            if (asPlayer && d.cost > game.score) continue;
            float s = InteractionScore(user, d, dist);
            if (s > best) { best = s; object = e; action = i; found = true; }
        }
    }
    return found;
}

// ================================================================= brains ===
void Scene::SetBrainState(Entity e, const std::string& state) {
    if (!e.Valid()) return;
    auto* b = e.TryGet<BrainComponent>();
    if (!b) return;
    for (size_t i = 0; i < b->states.size(); ++i)
        if (b->states[i].name == state) { BrainEnter(e, *b, (int)i); return; }
}

std::string Scene::BrainStateName(Entity e) const {
    if (!e.Valid()) return "";
    auto* b = e.TryGet<BrainComponent>();
    if (!b || b->current < 0 || b->current >= (int)b->states.size()) return "";
    return b->states[b->current].name;
}

void Scene::BrainEnter(Entity e, BrainComponent& b, int state) {
    if (state < 0 || state >= (int)b.states.size()) return;
    if (Doing(e)) StopInteraction(e, false);
    b.current = state;
    b.time = 0.0f;
    b.wait = 0.0f;
    b.arrived = false;
    b.acting = false;
    b.path.clear();
    b.pathGoal = glm::vec3(1e9f);
    b.job = entt::null;
    b.goal = e.Transform().position;
    b.think = 0.0f;
    std::vector<RuleStep> steps = b.states[state].onEnter;   // copy: the steps may change the brain
    if (!steps.empty()) RunSteps(e, Entity(b.foe, this), steps);
}

static float GroundAt(Scene& w, Entity self, const glm::vec3& p, float fallback) {
    Scene::RayHit hit;
    if (w.Raycast(p + glm::vec3(0, 1.0f, 0), {0, -1, 0}, 3.0f, hit, self)) return hit.point.y;
    float g;
    if (w.TerrainHeight(p.x, p.z, g) && std::abs(g - p.y) < 2.0f) return g;
    return fallback;
}

void Scene::BrainStop(Entity e, BrainComponent& b) {
    if (auto* rb = e.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) { rb->velocity.x *= 0.3f; rb->velocity.z *= 0.3f; }
    b.moving = false;
}

void Scene::BrainFace(Entity e, BrainComponent& b, const glm::vec3& at, float dt) {
    glm::vec3 d = at - e.Transform().position;
    d.y = 0.0f;
    if (glm::length(d) < 1e-3f) return;
    b.facing += Wrap(YawOfDir(d) - b.facing) * std::min(1.0f, 8.0f * dt);
    e.Transform().rotation.y = b.facing;
}

bool Scene::BrainMove(Entity e, BrainComponent& b, const glm::vec3& target, float speed, float stopDist, float dt) {
    speed *= SpeedMultiplier(e);   // forms, status effects (slow, haste, stun), equipment
    auto& tf = e.Transform();
    glm::vec3 pos = tf.position;
    glm::vec3 flat = target - pos;
    flat.y = 0.0f;
    float dist = glm::length(flat);
    if (dist <= stopDist) { BrainStop(e, b); b.path.clear(); return true; }
    glm::vec3 aim = target;
    if (b.paths) {
        // straight there when nothing is in the way (open fields, chasing); a path around walls and furniture otherwise
        RayHit hit;
        glm::vec3 knee = pos + glm::vec3(0, 0.5f, 0);
        glm::vec3 to = glm::vec3(target.x, knee.y, target.z) - knee;
        bool clear = !Raycast(knee, to, glm::length(to), hit, e) || hit.distance > dist - 0.3f ||
                     (hit.entity.Valid() && (hit.entity.Has<AnimatorComponent>() || hit.entity.Has<BrainComponent>()));
        if (clear && LevelNavigation() && std::abs(target.y - pos.y) > 1.2f) clear = false;   // another floor: find the stairs
        b.repath -= dt;
        if (clear) b.path.clear();
        else if (b.path.empty() || (glm::distance(b.pathGoal, target) > 1.0f && b.repath <= 0.0f) || b.stuck > 1.0f) {
            if (!FindPath(e, target, b.path)) b.path.clear();
            b.pathIdx = 0;
            b.pathGoal = target;
            b.repath = 0.5f;
            b.stuck = 0.0f;
        }
        if (!b.path.empty()) {
            while (b.pathIdx + 1 < b.path.size() && glm::length(glm::vec2(b.path[b.pathIdx].x - pos.x, b.path[b.pathIdx].z - pos.z)) < 0.35f) ++b.pathIdx;
            aim = b.path[b.pathIdx];
        }
    }
    glm::vec3 d = aim - pos;
    d.y = 0.0f;
    if (glm::length(d) < 1e-4f) d = flat;
    glm::vec3 dir = glm::normalize(d);
    float v = speed * std::min(1.0f, dist * 2.0f + 0.3f);
    if (auto* rb = e.TryGet<RigidBodyComponent>(); rb && rb->type == BodyType::Dynamic) {
        rb->velocity.x = dir.x * v;
        rb->velocity.z = dir.z * v;
        rb->sleeping = false;
    } else {
        tf.position += dir * v * dt;
        tf.position.y = GroundAt(*this, e, tf.position, tf.position.y);
    }
    b.facing += Wrap(YawOfDir(dir) - b.facing) * std::min(1.0f, 10.0f * dt);
    tf.rotation.y = b.facing;
    float moved = glm::length(glm::vec2(tf.position.x - b.lastPos.x, tf.position.z - b.lastPos.z));
    b.stuck = moved < v * dt * 0.2f ? b.stuck + dt : 0.0f;
    b.lastPos = tf.position;
    b.moving = true;
    return false;
}

bool Scene::BrainCheck(Entity e, BrainComponent& b, const BrainRule& r) {
    Entity player = Player();
    auto* h = e.TryGet<HealthComponent>();
    float hpPct = h && h->maxHp > 0.0f ? 100.0f * h->hp / h->maxHp : 100.0f;
    switch ((BrainCondition)r.when) {
        case BrainCondition::Always: return true;
        case BrainCondition::SeesFoe: return Entity(b.foe, this).Valid();
        case BrainCondition::NoFoe: return !Entity(b.foe, this).Valid() && b.noFoe >= r.value;
        case BrainCondition::HealthBelow: return hpPct < r.value;
        case BrainCondition::HealthAbove: return hpPct > r.value;
        case BrainCondition::StatBelow: return HasStat(e, r.arg) && GetStat(e, r.arg) < r.value;
        case BrainCondition::StatAbove: return HasStat(e, r.arg) && GetStat(e, r.arg) > r.value;
        case BrainCondition::InStateFor: return b.time >= r.value;
        case BrainCondition::HourAfter: return environment.timeOfDay >= r.value;
        case BrainCondition::HourBefore: return environment.timeOfDay < r.value;
        case BrainCondition::FlagSet: return Flag(r.arg) != 0;
        case BrainCondition::PlayerNear: return player && player != e && glm::distance(player.Transform().position, e.Transform().position) < r.value;
        case BrainCondition::PlayerFar: return !player || glm::distance(player.Transform().position, e.Transform().position) > r.value;
        case BrainCondition::FarFromHome: return glm::distance(b.home, e.Transform().position) > r.value;
        case BrainCondition::Arrived: return b.arrived;
        case BrainCondition::GetsHit: return b.hit;
        case BrainCondition::Chance: return Rand01(b.rng) < r.value * 0.01f * m_brainDt;   // percent per second
        case BrainCondition::HasStatus: return HasStatus(e, r.arg);
        case BrainCondition::HourBetween: {
            float t = environment.timeOfDay, a = r.value, z = r.arg.empty() ? 24.0f : (float)std::atof(r.arg.c_str());
            return a <= z ? (t >= a && t < z) : (t >= a || t < z);
        }
        default: return false;
    }
}

void Scene::BrainAct(Entity e, BrainComponent& b, float dt) {
    const BrainState& st = b.states[b.current];
    auto& tf = e.Transform();
    glm::vec3 pos = tf.position;
    Entity foe(b.foe, this);
    Entity player = Player();
    auto named = [&](const std::string& n) -> Entity { return n.empty() ? Entity() : FindByName(n); };
    bool animated = false;
    switch ((BrainAction)st.action) {
        case BrainAction::Idle:
            BrainStop(e, b);
            b.arrived = true;
            break;
        case BrainAction::Wander: {
            if (b.wait > 0.0f) { b.wait -= dt; BrainStop(e, b); break; }
            if (glm::length(glm::vec2(b.goal.x - pos.x, b.goal.z - pos.z)) < 0.4f || b.stuck > 2.0f) {
                float a = Rand01(b.rng) * 6.2831f, r = Rand01(b.rng) * std::max(st.radius, 0.5f);
                b.goal = b.home + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
                b.stuck = 0.0f;
            }
            if (BrainMove(e, b, b.goal, st.speed, 0.35f, dt)) { b.wait = 1.0f + Rand01(b.rng) * 3.0f; b.arrived = true; b.goal = pos; }
            break;
        }
        case BrainAction::Patrol: {
            std::vector<std::pair<std::string, Entity>> pts;
            for (auto [h, tag, t] : m_registry.view<TagComponent, TransformComponent>().each())
                if (tag.active && !st.target.empty() && tag.name.rfind(st.target, 0) == 0) pts.push_back({tag.name, Entity(h, this)});
            if (pts.empty()) { BrainStop(e, b); break; }
            std::sort(pts.begin(), pts.end(), [](auto& a, auto& c) { return a.first < c.first; });
            b.patrolIdx %= (int)pts.size();
            if (b.wait > 0.0f) { b.wait -= dt; BrainStop(e, b); break; }
            if (BrainMove(e, b, pts[b.patrolIdx].second.Transform().position, st.speed, 0.5f, dt)) {
                b.patrolIdx = (b.patrolIdx + 1) % (int)pts.size();
                b.wait = 1.0f;
                b.arrived = true;
            }
            break;
        }
        case BrainAction::GoTo: {
            Entity t = named(st.target);
            glm::vec3 to = t ? t.Transform().position : b.home;
            if (BrainMove(e, b, to, st.speed, t ? 1.0f : 0.4f, dt)) b.arrived = true;
            break;
        }
        case BrainAction::Follow: {
            Entity t = st.target.empty() ? player : named(st.target);
            if (!t || t == e) { BrainStop(e, b); break; }
            float d = glm::distance(t.Transform().position, pos);
            float speed = d > st.radius * 3.0f ? st.speed * 1.8f : st.speed;
            if (d > st.radius) BrainMove(e, b, t.Transform().position, speed, st.radius * 0.7f, dt);
            else { BrainStop(e, b); b.arrived = true; BrainFace(e, b, t.Transform().position, dt * 0.3f); }
            break;
        }
        case BrainAction::Chase:
            if (!foe) { BrainStop(e, b); break; }
            if (BrainMove(e, b, foe.Transform().position, st.speed, 1.3f, dt)) { b.arrived = true; BrainFace(e, b, foe.Transform().position, dt); }
            break;
        case BrainAction::Fight:
        case BrainAction::KeepAway: {
            if (!foe) { BrainStop(e, b); break; }
            bool away = (BrainAction)st.action == BrainAction::KeepAway;
            auto* c = e.TryGet<AbilitiesComponent>();
            // reach: the longest of its abilities (melee range, shots and projectiles), else a hit up close
            float reach = 1.6f;
            if (c) for (auto& a : c->list) {
                if (!a.realTime || a.damage <= 0.0f || (AbilityKind)a.kind == AbilityKind::Self) continue;
                if (away && (AbilityKind)a.kind == AbilityKind::Melee) continue;
                reach = std::max(reach, (AbilityKind)a.kind == AbilityKind::Area ? std::max(a.radius, 1.0f) : a.range);
            }
            float d = glm::distance(foe.Transform().position, pos);
            glm::vec3 fp = foe.Transform().position;
            if (away && d < st.radius * 0.8f) {   // too close: step back
                glm::vec3 back = pos - fp;
                back.y = 0.0f;
                back = glm::length(back) > 1e-3f ? glm::normalize(back) : glm::vec3(0, 0, 1);
                BrainMove(e, b, pos + back * 3.0f, st.speed, 0.2f, dt);
            } else if (d > (away ? std::min(st.radius * 1.25f, reach) : reach * 0.85f)) {
                BrainMove(e, b, fp, st.speed, 0.5f, dt);
            } else {
                BrainStop(e, b);
                BrainFace(e, b, fp, dt);
                b.arrived = true;
                b.attack -= dt;
                bool used = false;
                if (c && !c->list.empty()) {
                    if (c->busy <= 0.0f)
                        for (size_t i = 0; i < c->list.size() && !used; ++i) {
                            const AbilityDef& a = c->list[i];
                            if (!a.realTime) continue;
                            if ((AbilityKind)a.kind == AbilityKind::Self) {
                                auto* h = e.TryGet<HealthComponent>();
                                if (h && h->hp < h->maxHp * 0.4f && CanUseAbility(e, (int)i)) used = UseAbility(e, (int)i);
                                continue;
                            }
                            float r = (AbilityKind)a.kind == AbilityKind::Area ? std::max(a.radius, 1.0f) : a.range;
                            if (d <= r + 0.3f && CanUseAbility(e, (int)i)) used = UseAbility(e, (int)i, foe);
                        }
                } else if (b.attack <= 0.0f) {
                    b.attack = 1.0f;
                    Hurt(foe, st.damage, "Physical", e, pos);
                    used = true;
                }
                if (used) { Play(e, {st.anim, "Attack", "Attack1", "Punch", "Strike"}, 1.0f, false); animated = true; }
                else if (c && c->busy > 0.0f) animated = true;   // the ability's animation plays
            }
            break;
        }
        case BrainAction::Flee: {
            Entity threat = foe ? foe : player;
            if (!threat || threat == e) { BrainStop(e, b); break; }
            glm::vec3 away = pos - threat.Transform().position;
            away.y = 0.0f;
            away = glm::length(away) > 1e-3f ? glm::normalize(away) : glm::vec3(0, 0, 1);
            BrainMove(e, b, pos + away * 4.0f, st.speed, 0.1f, dt);
            break;
        }
        case BrainAction::Needs:
        case BrainAction::Interact: {
            bool needs = (BrainAction)st.action == BrainAction::Needs;
            if (Doing(e)) { b.acting = true; BrainStop(e, b); animated = true; break; }
            if (b.acting) {   // the action ended
                b.acting = false;
                b.arrived = true;
                b.job = entt::null;
                b.think = needs ? 0.5f : 1e9f;
            }
            if (Entity u = UserOf(e); u.Valid()) { BrainStop(e, b); BrainFace(e, b, u.Transform().position, dt); break; }   // someone talks to me
            Entity job(b.job, this);
            if (!job) {
                b.think -= dt;
                if (b.think > 0.0f) {
                    if (needs && b.wait > 0.0f) { b.wait -= dt; BrainStop(e, b); }
                    else if (needs && glm::length(glm::vec2(b.goal.x - pos.x, b.goal.z - pos.z)) > 0.4f) BrainMove(e, b, b.goal, st.speed * 0.7f, 0.35f, dt);
                    else BrainStop(e, b);
                    break;
                }
                b.think = 1.5f;
                Entity obj;
                int act = -1;
                if (needs) {
                    if (!ChooseInteraction(e, obj, act, false)) {   // nothing worth doing: stroll a little
                        float a = Rand01(b.rng) * 6.2831f;
                        b.goal = pos + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 2.0f;
                        b.wait = 1.0f;
                        break;
                    }
                } else if ((obj = named(st.target))) {
                    act = 0;
                    if (auto* ic = obj.TryGet<InteractableComponent>())
                        for (size_t i = 0; i < ic->actions.size(); ++i) if (ic->actions[i].name == st.arg) act = (int)i;
                    if (!CanInteract(e, obj, act)) { obj = {}; b.arrived = true; }
                }
                if (obj) { b.job = obj.Handle(); b.jobAction = act; job = obj; }
                else break;
            }
            glm::vec3 spot = InteractionSpot(job);
            if (auto* ic = job.TryGet<InteractableComponent>(); ic && ic->holdsUser) {   // people: stand next to them, on my side
                glm::vec3 d = pos - job.Transform().position;
                d.y = 0.0f;
                spot = job.Transform().position + (glm::length(d) > 0.01f ? glm::normalize(d) : glm::vec3(0, 0, 1)) * 0.95f;
            }
            if (BrainMove(e, b, spot, st.speed, 0.2f, dt)) {
                if (StartInteraction(e, job, b.jobAction)) b.acting = true;
                else { b.job = entt::null; b.think = 1.0f; }
            }
            break;
        }
        default: break;
    }
    if (animated) return;
    if (!st.anim.empty() && !b.moving) Play(e, {st.anim, "Idle"});
    else if (b.moving) Play(e, st.speed > 3.2f ? std::initializer_list<std::string>{"Run", "Walk"} : std::initializer_list<std::string>{"Walk", "Run"},
                           std::clamp(st.speed / (st.speed > 3.2f ? 5.0f : 1.8f), 0.6f, 1.6f));
    else Play(e, {"Idle", "Survey"});
}

void Scene::UpdateBrains(float dt) {
    m_brainDt = dt;
    std::vector<entt::entity> list;
    for (auto [h, b] : m_registry.view<BrainComponent>().each()) list.push_back(h);
    for (auto h : list) {
        if (!m_registry.valid(h)) continue;
        Entity e(h, this);
        auto& b = e.Get<BrainComponent>();
        if (!e.Get<TagComponent>().active || b.states.empty()) continue;
        auto* hc = e.TryGet<HealthComponent>();
        if (hc && hc->dead) continue;
        if (!b.homeSet) {
            b.home = b.lastPos = b.goal = e.Transform().position;
            b.facing = e.Transform().rotation.y;
            b.rng = (uint32_t)h * 2654435761u | 1u;
            b.homeSet = true;
        }
        if (b.current < 0 || b.current >= (int)b.states.size()) BrainEnter(e, b, 0);
        float hp = hc ? hc->hp : -1.0f;
        b.hit = b.lastHp >= 0.0f && hp < b.lastHp - 0.01f;
        b.lastHp = hp;
        // the foe: the nearest one it sees (looked for a few times a second), or whoever just hurt it
        Entity foe(b.foe, this);
        if (foe && (!foe.Get<TagComponent>().active || (foe.TryGet<HealthComponent>() && foe.Get<HealthComponent>().dead) || !Hostile(e, foe) ||
                    glm::distance(foe.Transform().position, e.Transform().position) > b.sight * 1.4f))
            foe = {};
        b.repath = std::min(b.repath, 10.0f);
        if (std::fmod(game.time + (float)((uint32_t)h % 97) * 0.0031f, 0.25f) < dt) {
            if (Entity seen = NearestHostile(e, b.sight, true)) foe = seen;
        }
        if (b.hit && hc) {
            Entity by(hc->lastAttacker, this);
            if (by && Hostile(e, by)) foe = by;
        }
        b.foe = foe ? foe.Handle() : entt::null;
        b.noFoe = foe ? 0.0f : b.noFoe + dt;
        b.time += dt;
        // "when ... go to"
        for (auto& r : b.states[b.current].next) {
            if (r.to == b.current && (BrainCondition)r.when != BrainCondition::Always) continue;
            if (BrainCheck(e, b, r)) { BrainEnter(e, b, r.to); break; }
        }
        if (!e.Valid() || !e.Has<BrainComponent>()) continue;
        BrainAct(e, e.Get<BrainComponent>(), dt);
    }
}

}   // namespace ember
