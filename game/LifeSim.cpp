// Life simulation (The Sims style), built from the 3.3 building blocks:
//   the needs are Stats on the character, furniture and people are Interactables, and the engine runs each action
//   (time, stat changes, pose, cost). These behaviours only add walking there and choosing what to do.
//   Sim (player)    - click the floor to walk, click anything with Interactions for a menu; Shift+click queues.
//                     Camera: Q / E turn, wheel zooms, WASD moves it, right drag looks, Space follows the sim.
//   Sim (resident)  - lives on their own: picks the action that best fills its lowest stats (free will), chats with others.
// Walking uses a grid path finder built from the colliders around, so sims go through doors and around furniture.
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <queue>

using namespace ember;
using namespace ember::game;

namespace {

// --------------------------------------------------------------------------- path finding on a grid
struct NavGrid {
    static constexpr int N = 192;
    static constexpr float kCell = 0.25f;
    glm::vec3 origin{0.0f};
    std::vector<uint8_t> blocked;

    void Build(Scene& w, const glm::vec3& centre, float feetY, Entity self, float radius) {
        origin = centre - glm::vec3(N * kCell * 0.5f, 0.0f, N * kCell * 0.5f);
        blocked.assign(N * N, 0);
        auto& reg = w.Registry();
        for (auto [h, tf, bc] : reg.view<TransformComponent, BoxColliderComponent>().each()) {
            if (bc.isTrigger || h == self.Handle()) continue;
            Entity e(h, &w);
            if (!e.Get<TagComponent>().active) continue;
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
            int x0 = std::max(0, (int)((c.x - ext.x - radius - origin.x) / kCell)), x1 = std::min(N - 1, (int)((c.x + ext.x + radius - origin.x) / kCell));
            int z0 = std::max(0, (int)((c.z - ext.z - radius - origin.z) / kCell)), z1 = std::min(N - 1, (int)((c.z + ext.z + radius - origin.z) / kCell));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    glm::vec3 p = origin + glm::vec3((x + 0.5f) * kCell, 0.0f, (z + 0.5f) * kCell);
                    p.y = c.y;
                    glm::vec3 l = iq * (p - c);
                    if (std::abs(l.x) <= half.x + radius && std::abs(l.z) <= half.z + radius) blocked[z * N + x] = 1;
                }
        }
    }
    bool Cell(const glm::vec3& p, int& x, int& z) const {
        x = (int)std::floor((p.x - origin.x) / kCell);
        z = (int)std::floor((p.z - origin.z) / kCell);
        return x >= 0 && z >= 0 && x < N && z < N;
    }
    bool Free(int x, int z) const { return x >= 0 && z >= 0 && x < N && z < N && !blocked[z * N + x]; }
    glm::vec3 Centre(int x, int z, float y) const { return origin + glm::vec3((x + 0.5f) * kCell, y, (z + 0.5f) * kCell); }
    // nearest free cell to (x, z)
    bool NearestFree(int& x, int& z, int maxRing = 12) const {
        if (Free(x, z)) return true;
        for (int r = 1; r <= maxRing; ++r)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                    if (Free(x + dx, z + dz)) { x += dx; z += dz; return true; }
                }
        return false;
    }
    bool LineFree(int ax, int az, int bx, int bz) const {
        int n = std::max(std::abs(bx - ax), std::abs(bz - az)) * 2 + 1;
        for (int i = 0; i <= n; ++i) {
            float t = (float)i / n;
            if (!Free((int)std::round(ax + (bx - ax) * t), (int)std::round(az + (bz - az) * t))) return false;
        }
        return true;
    }
    bool FindPath(const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& out) const {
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
        // string pulling: keep only the corners
        size_t i = 0;
        while (i + 1 < cells.size()) {
            size_t j = cells.size() - 1;
            while (j > i + 1 && !LineFree(cells[i] % N, cells[i] / N, cells[j] % N, cells[j] / N)) --j;
            out.push_back(Centre(cells[j] % N, cells[j] / N, from.y));
            i = j;
        }
        if (!out.empty() && found == goal) out.back() = glm::vec3(to.x, from.y, to.z);
        return true;
    }
};


// how much an action helps someone right now: emptier stats count more (squared), far away counts less
float Score(Scene& w, Entity me, const InteractionDef& d, float dist) {
    float s = 0.0f;
    for (auto& c : d.stats) {
        if (!w.HasStat(me, c.stat)) continue;
        float mx = std::max(w.StatMax(me, c.stat), 1.0f), v = w.GetStat(me, c.stat);
        float need = 1.0f - v / mx;
        if (c.amount > 0.0f) s += std::min(c.amount, mx - v) / mx * (need * need * 3.0f + 0.1f);
        else s += c.amount / mx * 0.15f;
    }
    return s / (1.0f + dist * 0.04f);
}

}   // namespace

class SimBase : public Script {
public:
    struct Job {
        Entity target;          // something with Interactions (or nothing: just walk)
        int action = -1;
        glm::vec3 spot{0.0f};
    };
    std::vector<Job> queue;
    std::vector<glm::vec3> path;
    size_t pathIdx = 0;
    bool walking = false, acting = false;
    float stuck = 0.0f, idle = 0.0f, facing = 0.0f;
    glm::vec3 lastPos{0.0f};

    virtual bool IsPlayerSim() const { return false; }
    std::string Name() { return entity.Get<TagComponent>().name; }

    void Start() {
        facing = Transform().rotation.y;
        auto& st = entity.GetOrAdd<StatsComponent>();
        if (st.stats.empty()) {   // the six needs of a life sim, if the maker gave none
            const char* names[] = {"Hunger", "Energy", "Fun", "Social", "Hygiene", "Bladder"};
            const float rate[] = {-0.385f, -0.24f, -0.42f, -0.3f, -0.21f, -0.4f};
            const glm::vec3 col[] = {{0.95f, 0.65f, 0.3f}, {0.45f, 0.7f, 1.0f}, {0.95f, 0.5f, 0.85f}, {0.5f, 0.9f, 0.5f}, {0.4f, 0.85f, 0.9f}, {0.95f, 0.88f, 0.4f}};
            for (int i = 0; i < 6; ++i) st.stats.push_back({names[i], 60.0f + 35.0f * std::fmod(std::abs(std::sin(i * 12.9898f + Transform().position.x)) * 43758.5f, 1.0f),
                                                            0.0f, 100.0f, rate[i], col[i]});
            st.showMood = IsPlayerSim();
        }
    }

    bool Busy() { return walking || acting || !queue.empty() || World().Doing(entity); }

    void Cancel() {
        Scene& w = World();
        w.StopInteraction(entity, false);
        walking = acting = false;
        path.clear();
        queue.clear();
    }

    void Enqueue(const Job& j, bool append) {
        if (IsPlayerSim())   // your orders win over someone chatting with you
            if (Entity u = World().UserOf(entity); u.Valid()) World().StopInteraction(u, false);
        if (!append) Cancel();
        queue.push_back(j);
        if (queue.size() == 1 && !walking && !acting && !World().Doing(entity)) Begin(World());
    }

    bool PlanPath(Scene& w, const glm::vec3& to) {
        NavGrid g;
        glm::vec3 from = Transform().position;
        g.Build(w, (from + to) * 0.5f, from.y, entity, 0.28f);
        if (!g.FindPath(from, to, path)) return false;
        pathIdx = 0;
        return true;
    }

    void Say(Scene& w, const std::string& text) { if (IsPlayerSim()) w.ShowMessage(text, 2.0f); }

    void Begin(Scene& w) {
        while (!queue.empty()) {
            Job& j = queue.front();
            if (j.target.Valid()) {
                std::string why;
                if (!w.CanInteract(entity, j.target, j.action, &why)) { if (!why.empty()) Say(w, why); queue.erase(queue.begin()); continue; }
                j.spot = w.InteractionSpot(j.target);
                if (auto* ic = j.target.TryGet<InteractableComponent>(); ic && ic->holdsUser) {   // people: stand next to them, on my side
                    glm::vec3 d = Transform().position - j.target.Transform().position;
                    d.y = 0.0f;
                    j.spot = j.target.Transform().position + (glm::length(d) > 0.01f ? glm::normalize(d) : glm::vec3(0, 0, 1)) * 0.95f;
                }
            }
            if (!PlanPath(w, j.spot)) { Say(w, "Can't get there"); queue.erase(queue.begin()); continue; }
            walking = true;
            stuck = 0.0f;
            lastPos = Transform().position;
            return;
        }
    }

    // walk the path; at the end start the action (the engine runs it), then the next job
    void Live(Scene& w, float dt) {
        auto& tf = Transform();
        auto* rb = TryGet<RigidBodyComponent>();
        if (w.Doing(entity)) { idle = 0.0f; return; }
        if (Entity u = w.UserOf(entity); u.Valid()) {   // someone is talking to me: stand still
            if (rb) { rb->velocity.x = rb->velocity.z = 0.0f; }
            PlayAnim(entity, {"Cast", "Idle"}, 0.7f);
            return;
        }
        if (walking && !queue.empty()) {
            Job& j = queue.front();
            glm::vec3 goal = pathIdx < path.size() ? path[pathIdx] : j.spot;
            glm::vec3 d = goal - tf.position;
            d.y = 0.0f;
            float dist = glm::length(d);
            if (dist < (pathIdx + 1 < path.size() ? 0.35f : 0.18f)) {
                if (pathIdx + 1 < path.size()) { ++pathIdx; return; }
                walking = false;
                if (rb) { rb->velocity.x = rb->velocity.z = 0.0f; }
                Job done = j;
                queue.erase(queue.begin());
                if (done.target.Valid() && w.StartInteraction(entity, done.target, done.action)) acting = true;   // the engine runs it
                else Begin(w);
                return;
            }
            glm::vec3 dir = d / dist;
            float v = P("walkSpeed") * (w.GetStat(entity, "Energy", 100.0f) < 15.0f ? 0.6f : 1.0f) * std::min(1.0f, dist * 2.0f + 0.3f);
            if (rb) { rb->velocity.x = dir.x * v; rb->velocity.z = dir.z * v; }
            facing += Wrap180(YawOf(dir) - facing) * Damp(10.0f, dt);
            tf.rotation = {0.0f, facing, 0.0f};
            PlayAnim(entity, {"Walk", "Run"}, v / 1.6f);
            stuck = glm::length(tf.position - lastPos) < 0.3f * dt ? stuck + dt : 0.0f;
            lastPos = tf.position;
            if (stuck > 1.2f) {   // something in the way (another sim): try again, then give up
                stuck = 0.0f;
                if (!PlanPath(w, j.spot)) { Say(w, "Can't get there"); queue.erase(queue.begin()); walking = false; Begin(w); }
            }
            return;
        }
        // the action ended: on to the next job
        if (acting) {
            acting = false;
            facing = tf.rotation.y;
            Begin(w);
            return;
        }
        if (rb) { rb->velocity.x *= 0.5f; rb->velocity.z *= 0.5f; }
        PlayAnim(entity, {"Idle"});
        tf.rotation = {0.0f, facing, 0.0f};
        idle += dt;
        // accidents when a need runs out
        if (w.HasStat(entity, "Bladder") && w.GetStat(entity, "Bladder") <= 0.0f) {
            w.SetStat(entity, "Bladder", 100.0f);
            w.SetStat(entity, "Hygiene", 0.0f);
            w.ChangeStat(entity, "Fun", -30.0f);
            Say(w, "Oops... an accident. A shower would be nice.");
        }
    }

    // free will: the action that helps most right now, on furniture or people, or nothing
    bool ChooseSomething(Scene& w, float threshold) {
        auto* st = TryGet<StatsComponent>();
        if (!st) return false;
        float lowest = 1.0f;
        for (auto& s : st->stats) lowest = std::min(lowest, (s.value - s.min) / std::max(s.max - s.min, 1.0f));
        if (lowest > threshold) return false;
        glm::vec3 me = Transform().position;
        float best = 0.02f;
        Job pick;
        bool found = false;
        for (auto [h, ic, tag] : w.Registry().view<InteractableComponent, TagComponent>().each()) {
            if (!tag.active || h == entity.Handle()) continue;
            Entity e(h, &w);
            if (w.Doing(e)) continue;   // busy people
            if (auto* sb = FindBehaviour<SimBase>(e, "SimResident"); sb && sb->walking) continue;
            float dist = glm::length(e.Transform().position - me);
            for (int i = 0; i < (int)ic.actions.size(); ++i) {
                const auto& d = ic.actions[i];
                if (IsPlayerSim() ? d.aiOnly : d.playerOnly) continue;
                if (!w.CanInteract(entity, e, i)) continue;
                if (IsPlayerSim() && d.cost > w.game.score) continue;
                float s = Score(w, entity, d, dist);
                if (s > best) { best = s; pick = Job{e, i}; found = true; }
            }
        }
        if (!found) return false;
        Enqueue(pick, false);
        return true;
    }
};

class SimResident : public SimBase {
public:
    void OnCreate() override { Start(); }
    void OnUpdate(float dt) override {
        Scene& w = World();
        Live(w, dt);
        if (!Busy() && !w.UserOf(entity).Valid() && idle > P("think")) {
            idle = 0.0f;
            if (!ChooseSomething(w, 0.75f)) {   // nothing to do: stroll a little
                glm::vec3 p = Transform().position;
                float a = std::fmod(w.game.time * 2.3f + p.x, 6.283f);
                Job j;
                j.spot = p + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 2.0f;
                Enqueue(j, false);
            }
        }
    }
    void OnDestroy() override { Cancel(); }
};
EMBER_BEHAVIOUR(SimResident,
    BehaviourInfo("Sim (resident)", "Life sim",
                  "Someone who lives here on their own: walks to things with Interactions and picks what best fills its lowest Stats "
                  "(free will). Give it Interactions (preset Person) so others can chat with it.", "users")
        .Float("walkSpeed", "Walk speed", 1.7f, 0.5f, 5.0f)
        .Float("think", "Thinks every", 1.5f, 0.2f, 10.0f, "Seconds")
        .Setup([](Entity e) { SetupCharacter(e); }))

class SimPlayer : public SimBase {
public:
    float camYaw = 45.0f, camYawGoal = 45.0f, camPitch = -48.0f, camDist = 14.0f, panTimer = 0.0f;
    glm::vec3 focus{0.0f};
    bool camInit = false;
    Entity marker;
    float markerTime = 0.0f;
    bool IsPlayerSim() const override { return true; }

    void OnCreate() override {
        Start();
        Scene& w = World();
        if (w.game.score == 0) w.game.score = PI("money");
        camYaw = camYawGoal = P("cameraYaw");
        marker = w.CreateEntity("__sim_marker");
        marker.Get<TagComponent>().tag = "__internal";
        auto& mr = marker.Add<MeshRendererComponent>();
        mr.mesh = "Cylinder";
        mr.color = glm::vec4(0.4f, 1.0f, 0.5f, 1.0f);
        mr.emissive = glm::vec3(0.4f, 1.2f, 0.5f);
        mr.castShadows = false;
        mr.unlit = true;
        marker.Transform().scale = glm::vec3(0.0f);
    }
    void OnDestroy() override {
        Cancel();
        Scene& w = World();
        if (marker) w.DestroyEntity(marker);
        w.game.freeMouse = false;
        w.game.clickToMove = false;
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        w.game.freeMouse = true;
        w.game.clickToMove = true;
        Live(w, dt);
        UpdateCamera(w, dt);
        HandleMouse(w);
        if (PB("freeWill") && !Busy() && idle > P("freeWillDelay")) { idle = 0.0f; ChooseSomething(w, 0.35f); }
        markerTime -= dt;
        float s = markerTime > 0.0f ? markerTime / 0.6f : 0.0f;
        marker.Transform().scale = glm::vec3(0.5f * (1.4f - s * 0.6f), 0.015f, 0.5f * (1.4f - s * 0.6f)) * (s > 0.0f ? 1.0f : 0.0f);
    }

    bool Pick(Scene& w, Entity& e, glm::vec3& point) {
        int W = 1, H = 1;
        if (!Input::WindowSize(W, H)) return false;
        glm::vec2 m = Input::MousePosition();
        glm::vec3 o(0.0f), d(0.0f, 0.0f, -1.0f);
        w.ScreenRay(m.x, m.y, (float)W, (float)H, o, d);
        Scene::RayHit hit;
        if (!w.Raycast(o, d, 300.0f, hit, entity)) return false;
        point = hit.point;
        e = hit.entity.Valid() ? hit.entity : Entity{};
        return true;
    }

    // clicks: the floor walks there, anything with Interactions opens a menu (also while busy: it replaces what you do)
    void HandleMouse(Scene& w) {
        if (w.game.choice.open || w.InDialog() || w.game.result != 0 || (bool)w.ActiveCinematic()) return;
        glm::vec3 point(0.0f);
        Entity e;
        bool any = Pick(w, e, point);
        auto* ic = e.Valid() ? e.TryGet<InteractableComponent>() : nullptr;
        if (ic && !ic->actions.empty()) w.hudPrompt = "Click   " + w.InteractableName(e);
        if (!Input::MousePressed(Mouse::Left)) return;
        bool append = Input::KeyDown(Key::LeftShift);
        if (ic && !ic->actions.empty()) {
            std::vector<int> idx;
            std::vector<std::string> names, details;
            std::vector<bool> ok;
            for (int i = 0; i < (int)ic->actions.size(); ++i) {
                const auto& d = ic->actions[i];
                if (d.aiOnly) continue;
                idx.push_back(i);
                names.push_back(d.name);
                std::string det;
                for (auto& c : d.stats) if (c.amount > 0.0f) det += (det.empty() ? "+" : "  +") + c.stat;
                if (d.cost > 0) det += "  $" + std::to_string(d.cost);
                details.push_back(det);
                ok.push_back(w.CanInteract(entity, e, i) || w.UserOf(e) == entity);
            }
            std::string title = w.InteractableName(e);
            if (auto* sc = e.TryGet<StatsComponent>(); sc && FindBehaviour<SimBase>(e, "SimResident")) {   // a person: how they feel
                float sum = 0.0f;
                for (auto& s : sc->stats) sum += (s.value - s.min) / std::max(s.max - s.min, 1.0f);
                float m = sc->stats.empty() ? 1.0f : sum / sc->stats.size();
                title += m > 0.7f ? "   (happy)" : m > 0.45f ? "   (fine)" : "   (unhappy)";
            }
            w.OpenChoiceMenu(title, names, [this, e, idx, append](int k) {
                if (k < 0 || k >= (int)idx.size() || !e.Valid()) return;
                Enqueue(Job{e, idx[k]}, append);
            }, details, ok);
            w.game.choice.footer = "Click or 1-9 to choose    Shift+click: after the current action    Right click closes";
        } else if (any) {
            Job j;
            j.spot = point;
            Enqueue(j, append);
            marker.Transform().position = point + glm::vec3(0, 0.03f, 0);
            markerTime = 0.6f;
        }
    }

    void UpdateCamera(Scene& w, float dt) {
        Entity cam = w.PrimaryCamera();
        if (!cam) return;
        auto& tf = Transform();
        if (!camInit) { focus = tf.position; camDist = P("cameraDistance"); camInit = true; }
        bool menu = w.game.choice.open || w.InDialog();
        if (!menu) {
            if (Input::KeyPressed(Key::Q)) camYawGoal += 45.0f;
            if (Input::KeyPressed(Key::E)) camYawGoal -= 45.0f;
            camDist = glm::clamp(camDist - Input::ScrollDelta() * 1.2f, 4.0f, 45.0f);
            if (Input::MouseDown(Mouse::Right) || Input::MouseDown(Mouse::Middle)) {
                glm::vec2 d = Input::MouseDelta();
                camYawGoal -= d.x * 0.25f;
                camPitch = glm::clamp(camPitch - d.y * 0.2f, -85.0f, -15.0f);
            }
            glm::vec3 fwd = YawForward(camYaw), right(-fwd.z, 0.0f, fwd.x);
            glm::vec3 pan(0.0f);
            if (Input::KeyDown(Key::W) || Input::KeyDown(Key::Up)) pan += fwd;
            if (Input::KeyDown(Key::S) || Input::KeyDown(Key::Down)) pan -= fwd;
            if (Input::KeyDown(Key::D) || Input::KeyDown(Key::Right)) pan += right;
            if (Input::KeyDown(Key::A) || Input::KeyDown(Key::Left)) pan -= right;
            if (glm::length(pan) > 0.01f) { focus += glm::normalize(pan) * camDist * 0.8f * dt; panTimer = 1.0f; }
            if (Input::KeyPressed(Key::Space)) panTimer = 0.0f;
        }
        if (panTimer <= 0.0f) focus = glm::mix(focus, tf.position + glm::vec3(0, 0.9f, 0), Damp(4.0f, dt));
        camYaw += (camYawGoal - camYaw) * Damp(8.0f, dt);
        glm::quat q(glm::radians(glm::vec3(camPitch, camYaw, 0.0f)));
        glm::vec3 pos = focus + q * glm::vec3(0.0f, 0.0f, camDist);
        cam.Transform().position = pos;
        cam.Transform().rotation = {camPitch, camYaw, 0.0f};
        // cut-away walls: the ones between the camera and the sim go down to a low strip
        int mode = PI("walls");
        glm::vec2 toCam = glm::vec2(pos.x - focus.x, pos.z - focus.z);
        if (glm::length(toCam) > 0.01f) toCam = glm::normalize(toCam);
        for (auto [h, tag, mr] : w.Registry().view<TagComponent, MeshRendererComponent>().each()) {
            if (tag.tag != "Wall") continue;
            Entity e(h, &w);
            auto& wt = e.Transform();
            float base = wt.position.y - std::abs(wt.scale.y) * 0.5f;
            bool down = mode == 1;
            if (mode == 0) {
                glm::vec2 c(wt.position.x - focus.x, wt.position.z - focus.z);
                float along = glm::dot(c, toCam);
                down = along > 0.3f && glm::length(c) < P("cutRadius");
            }
            mr.cutAbove = down ? base + 0.35f : 1e9f;
        }
    }
};
EMBER_BEHAVIOUR(SimPlayer,
    BehaviourInfo("Sim (player)", "Life sim",
                  "Point and click like The Sims: click the floor to walk, click anything with Interactions to see what to do (the "
                  "sim walks there and does it). Its Stats are its needs. Q / E turn the camera, wheel zooms, WASD moves it, Space "
                  "follows the sim.", "house")
        .Float("walkSpeed", "Walk speed", 1.8f, 0.5f, 5.0f)
        .Int("money", "Starting money", 500, 0, 100000)
        .Bool("freeWill", "Free will", true, "Does things alone when you leave the sim idle and a need is low")
        .Float("freeWillDelay", "Free will after", 6.0f, 1.0f, 60.0f, "Seconds idle")
        .Float("cameraDistance", "Camera distance", 13.0f, 4.0f, 45.0f)
        .Float("cameraYaw", "Camera direction", 30.0f, -180.0f, 180.0f, "0 = looking north")
        .Choice("walls", "Walls", "Cut away|Always down|Always up", 0)
        .Float("cutRadius", "Cut-away radius", 14.0f, 2.0f, 60.0f, "Walls this close to the sim, on the camera side, go down")
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Player";
            SetupCharacter(e);
        }))
