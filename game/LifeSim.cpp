// Life simulation (The Sims style).
//   Sim (player)    - the person you control. Click the floor to walk there, click furniture or a person to see what you can do.
//                     Shift+click queues actions. Needs go down with time; the HUD shows them and the mood.
//                     Camera: Q / E turn, wheel zooms, WASD moves it, right mouse drag looks around, Space follows the sim again.
//   Sim (resident)  - other people of the house: same needs, they look after themselves (free will) and come to chat.
//   Sim object      - furniture with actions: fridge (eat), stove (cook), bed (sleep), shower, toilet, TV, computer (work)...
//                     Pick a kind, or write your own actions.
//   Walls (objects tagged "Wall") are cut away when they stand between the camera and the sim.
// Walking uses a grid path finder built from the colliders around, so sims go through doors and around furniture.
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <sstream>

using namespace ember;
using namespace ember::game;

namespace {

enum NeedId { kHunger, kEnergy, kFun, kSocial, kHygiene, kBladder, kNeeds };
const char* kNeedNames[kNeeds] = {"Hunger", "Energy", "Fun", "Social", "Hygiene", "Bladder"};
const char* kNeedLow[kNeeds] = {"hungry", "tired", "bored", "lonely", "dirty", "needs the bathroom"};
const glm::vec3 kNeedColor[kNeeds] = {{0.95f, 0.65f, 0.3f}, {0.45f, 0.7f, 1.0f}, {0.95f, 0.5f, 0.85f},
                                      {0.5f, 0.9f, 0.5f},   {0.4f, 0.85f, 0.9f}, {0.95f, 0.88f, 0.4f}};
const float kDecay[kNeeds] = {1.0f / 260, 1.0f / 420, 1.0f / 240, 1.0f / 330, 1.0f / 480, 1.0f / 250};   // per second

int NeedIndex(std::string n) {
    for (auto& c : n) c = (char)std::tolower((unsigned char)c);
    for (int i = 0; i < kNeeds; ++i) {
        std::string k = kNeedNames[i];
        for (auto& c : k) c = (char)std::tolower((unsigned char)c);
        if (n == k) return i;
    }
    return -1;
}

struct SimAction {
    std::string name;
    float gain[kNeeds] = {0, 0, 0, 0, 0, 0};
    float seconds = 5.0f;
    int money = 0;          // + earns, - costs
    bool lie = false;       // lies down on the object (beds)
    bool sleep = false;     // the player sleeps until morning
    bool social = false;    // with another sim
    std::string effect;     // particles while doing it
    std::string anim = "Idle";
};

SimAction Act(const char* name, std::initializer_list<std::pair<int, float>> g, float secs, int money = 0, const char* anim = "Idle") {
    SimAction a;
    a.name = name;
    for (auto& [i, v] : g) a.gain[i] = v;
    a.seconds = secs;
    a.money = money;
    a.anim = anim;
    return a;
}

const char* kKinds = "Fridge|Stove|Bed|Sofa|Chair|TV|Shower|Toilet|Computer|Bookshelf|Plant|Sink|Exercise|Custom only";

std::vector<SimAction> Preset(int kind) {
    std::vector<SimAction> v;
    switch (kind) {
    case 0:   // fridge
        v.push_back(Act("Grab a snack", {{kHunger, 0.3f}}, 4.0f, -3));
        v.push_back(Act("Have a quick meal", {{kHunger, 0.65f}}, 8.0f, -8));
        break;
    case 1: {   // stove
        SimAction a = Act("Cook dinner", {{kHunger, 1.0f}, {kFun, 0.1f}}, 12.0f, -12, "Cast");
        a.effect = "Smoke";
        v.push_back(a);
        SimAction b = Act("Make breakfast", {{kHunger, 0.6f}}, 7.0f, -5, "Cast");
        b.effect = "Smoke";
        v.push_back(b);
        break;
    }
    case 2: {   // bed
        SimAction s = Act("Sleep", {{kEnergy, 1.0f}}, 10.0f);
        s.lie = s.sleep = true;
        v.push_back(s);
        SimAction n = Act("Take a nap", {{kEnergy, 0.35f}}, 6.0f);
        n.lie = true;
        v.push_back(n);
        break;
    }
    case 3:   // sofa
        v.push_back(Act("Sit and relax", {{kEnergy, 0.15f}, {kFun, 0.2f}}, 6.0f));
        { SimAction n = Act("Nap on the sofa", {{kEnergy, 0.3f}}, 8.0f); n.lie = true; v.push_back(n); }
        break;
    case 4: v.push_back(Act("Sit down", {{kEnergy, 0.08f}}, 4.0f)); break;
    case 5:
        v.push_back(Act("Watch TV", {{kFun, 0.55f}, {kEnergy, -0.05f}}, 8.0f));
        v.push_back(Act("Watch the news", {{kFun, 0.25f}, {kSocial, 0.05f}}, 6.0f));
        break;
    case 6: { SimAction a = Act("Take a shower", {{kHygiene, 1.0f}}, 7.0f); a.effect = "Splash"; v.push_back(a); break; }
    case 7: v.push_back(Act("Use the toilet", {{kBladder, 1.0f}}, 4.0f)); break;
    case 8:
        v.push_back(Act("Play games", {{kFun, 0.5f}, {kEnergy, -0.05f}}, 8.0f));
        v.push_back(Act("Work from home", {{kFun, -0.15f}, {kEnergy, -0.12f}}, 10.0f, 60, "Strike"));
        v.push_back(Act("Chat online", {{kSocial, 0.35f}, {kFun, 0.1f}}, 6.0f));
        break;
    case 9: v.push_back(Act("Read a book", {{kFun, 0.35f}}, 8.0f)); break;
    case 10: v.push_back(Act("Water the plant", {{kFun, 0.05f}}, 2.5f, 0, "Cast")); break;
    case 11: v.push_back(Act("Wash your hands", {{kHygiene, 0.3f}}, 3.0f)); break;
    case 12: v.push_back(Act("Work out", {{kEnergy, -0.25f}, {kFun, 0.15f}, {kHygiene, -0.2f}}, 8.0f, 0, "Attack1")); break;
    default: break;
    }
    return v;
}

// "Play the piano:Fun+0.6,Social+0.1:8:-5" separated by |   (name : needs : seconds : money)
std::vector<SimAction> ParseActions(const std::string& text) {
    std::vector<SimAction> out;
    std::stringstream all(text);
    std::string one;
    while (std::getline(all, one, '|')) {
        std::vector<std::string> f;
        std::stringstream ss(one);
        std::string x;
        while (std::getline(ss, x, ':')) f.push_back(x);
        if (f.empty() || f[0].empty()) continue;
        SimAction a;
        a.name = f[0];
        if (f.size() > 1) {
            std::stringstream ns(f[1]);
            std::string g;
            while (std::getline(ns, g, ',')) {
                size_t p = g.find_first_of("+-");
                if (p == std::string::npos) continue;
                int i = NeedIndex(g.substr(0, p));
                if (i >= 0) a.gain[i] = (float)std::atof(g.c_str() + p);
            }
        }
        if (f.size() > 2) a.seconds = std::max(0.5f, (float)std::atof(f[2].c_str()));
        if (f.size() > 3) a.money = std::atoi(f[3].c_str());
        out.push_back(a);
    }
    return out;
}

std::string Describe(const SimAction& a) {
    std::string s;
    for (int i = 0; i < kNeeds; ++i)
        if (a.gain[i] > 0.01f) s += (s.empty() ? "+" : "  +") + std::string(kNeedNames[i]);
    if (a.money > 0) s += "  +$" + std::to_string(a.money);
    if (a.money < 0) s += "  $" + std::to_string(-a.money);
    return s;
}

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

}   // namespace

// ============================================================ furniture ====
class SimObject : public Script {
public:
    Entity user;   // one sim at a time
    float fxTimer = 0.0f;
    std::vector<SimAction> Actions() {
        auto v = Preset(PI("kind"));
        for (auto& a : ParseActions(PS("actions"))) v.push_back(a);
        return v;
    }
    std::string Name() { return PS("name").empty() ? entity.Get<TagComponent>().name : PS("name"); }
    // where a sim stands to use it: in front (its -Z side), at the given distance
    glm::vec3 Spot() {
        auto& tf = Transform();
        glm::vec3 fwd = YawForward(tf.rotation.y);
        float depth = 0.5f;
        if (auto* bc = TryGet<BoxColliderComponent>()) depth = bc->halfExtents.z * std::abs(tf.scale.z) + bc->offset.z * -tf.scale.z;
        return tf.position + fwd * (depth + P("spot"));
    }
    bool Busy(Entity who) { return user && user != who && user.Valid(); }
};
EMBER_BEHAVIOUR(SimObject,
    BehaviourInfo("Sim object", "Life sim",
                  "Furniture sims can use: click it to see its actions (fridge: eat, bed: sleep, shower, TV, computer: work...). "
                  "Sims use the side it faces (-Z). Extra actions: Name:Need+amount:seconds:money, separated by |", "couch")
        .Choice("kind", "Kind", kKinds, 0)
        .Text("name", "Name shown", "", "Empty = the object's name")
        .Text("actions", "Extra actions", "", "e.g. Play the piano:Fun+0.6,Social+0.1:8:0")
        .Float("spot", "Use distance", 0.45f, 0.0f, 3.0f, "How far in front of it the sim stands"))

// ============================================================ sims ==========
class SimBase : public Script {
public:
    float need[kNeeds] = {0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f};
    struct Job {
        Entity target;          // object or sim
        SimAction act;
        glm::vec3 spot{0.0f};
        bool walkOnly = false;
    };
    std::vector<Job> queue;
    std::vector<glm::vec3> path;
    size_t pathIdx = 0;
    bool walking = false, acting = false;
    float actTime = 0.0f, stuck = 0.0f, idle = 0.0f, fxTimer = 0.0f, facing = 0.0f;
    glm::vec3 lastPos{0.0f};
    BodyType savedBody = BodyType::Dynamic;
    bool lying = false;
    // held by another sim for a chat
    Entity heldBy;
    float held = 0.0f;
    float gainHeld[kNeeds] = {0, 0, 0, 0, 0, 0};

    virtual bool IsPlayerSim() const { return false; }
    std::string Name() { return entity.Get<TagComponent>().name; }

    void StartNeeds() {
        auto rnd = [&](int i) { return 0.55f + 0.4f * std::fmod(std::abs(std::sin((float)(i * 12.9898f + entity.Transform().position.x * 78.233f))) * 43758.5f, 1.0f); };
        for (int i = 0; i < kNeeds; ++i) need[i] = rnd(i);
        facing = Transform().rotation.y;
        if (auto* rb = TryGet<RigidBodyComponent>()) savedBody = rb->type;
    }

    bool Busy() const { return walking || acting || held > 0.0f || !queue.empty(); }

    // stop what the sim is doing: the whole queue, or only the current action
    void Cancel(bool frontOnly = false) {
        Scene& w = World();
        if (!queue.empty() && (walking || acting)) {
            if (acting) EndAction(w, false);
            else Release(queue.front());
        }
        walking = acting = false;
        path.clear();
        if (!frontOnly) queue.clear();
        else if (!queue.empty()) queue.erase(queue.begin());
    }

    // walk there and do it (front of the queue starts at once if idle)
    void Enqueue(const Job& j, bool append) {
        if (held > 0.0f) { held = 0.0f; heldBy = {}; }   // a new order wins over waiting for a chat
        if (!append) { Cancel(); queue.clear(); }
        queue.push_back(j);
        if (queue.size() == 1 && !walking && !acting) Begin(World());
    }

    bool PlanPath(Scene& w, const glm::vec3& to) {
        NavGrid g;
        glm::vec3 from = Transform().position;
        g.Build(w, (from + to) * 0.5f, from.y, entity, 0.28f);
        if (!g.FindPath(from, to, path)) return false;
        pathIdx = 0;
        return true;
    }

    void Begin(Scene& w) {
        if (queue.empty()) return;
        Job& j = queue.front();
        if (j.target.Valid() && !j.walkOnly) {
            if (auto* o = FindBehaviour<SimObject>(j.target, "SimObject")) {
                if (o->Busy(entity)) { Say(w, o->Name() + " is in use"); queue.erase(queue.begin()); Begin(w); return; }
                o->user = entity;
                j.spot = o->Spot();
            } else if (auto* s = FindBehaviour<SimBase>(j.target, "SimResident"); s || FindBehaviour<SimBase>(j.target, "SimPlayer")) {
                SimBase* other = s ? s : FindBehaviour<SimBase>(j.target, "SimPlayer");
                glm::vec3 d = Transform().position - j.target.Transform().position;
                d.y = 0.0f;
                if (glm::length(d) < 0.01f) d = glm::vec3(0, 0, 1);
                j.spot = j.target.Transform().position + glm::normalize(d) * 0.95f;
                other->Hold(entity, 25.0f);
            }
        }
        if (!PlanPath(w, j.spot)) {
            Say(w, "Can't get there");
            Release(j);
            queue.erase(queue.begin());
            Begin(w);
            return;
        }
        walking = true;
        stuck = 0.0f;
        lastPos = Transform().position;
    }

    void Release(Job& j) {
        if (!j.target.Valid()) return;
        if (auto* o = FindBehaviour<SimObject>(j.target, "SimObject"); o && o->user == entity) o->user = {};
        SimBase* other = FindBehaviour<SimBase>(j.target, "SimResident");
        if (!other) other = FindBehaviour<SimBase>(j.target, "SimPlayer");
        if (other && other->heldBy == entity) other->held = 0.0f;
    }

    void Hold(Entity by, float seconds) {
        if (IsPlayerSim() && Busy()) return;
        Cancel();
        heldBy = by;
        held = seconds;
        for (auto& g : gainHeld) g = 0.0f;
    }

    void Say(Scene& w, const std::string& text) {
        if (IsPlayerSim()) w.ShowMessage(text, 2.0f);
    }

    void StartAction(Scene& w) {
        Job& j = queue.front();
        walking = false;
        acting = true;
        actTime = 0.0f;
        auto* rb = TryGet<RigidBodyComponent>();
        if (rb) rb->velocity = glm::vec3(0.0f, rb->velocity.y, 0.0f);
        if (j.act.money < 0 && w.game.score < -j.act.money && IsPlayerSim()) {
            Say(w, "Not enough money");
            acting = false;
            Release(j);
            queue.erase(queue.begin());
            Begin(w);
            return;
        }
        if (j.target.Valid()) {
            glm::vec3 d = j.target.Transform().position - Transform().position;
            d.y = 0.0f;
            if (glm::length(d) > 0.05f) facing = YawOf(d);
        }
        if (j.act.lie && j.target.Valid()) {   // lie down on the bed / sofa
            auto& ot = j.target.Transform();
            glm::quat q(glm::radians(ot.rotation));
            lying = true;
            if (rb) { savedBody = rb->type; rb->type = BodyType::Kinematic; rb->velocity = glm::vec3(0.0f); }
            Transform().position = ot.position + q * (glm::vec3(0.0f, 0.62f, -0.85f) * ot.scale);
            Transform().rotation = {-90.0f, ot.rotation.y + 180.0f, 0.0f};
        }
        if (j.target.Valid()) {   // the chat partner gets the same social gain
            SimBase* other = FindBehaviour<SimBase>(j.target, "SimResident");
            if (!other) other = FindBehaviour<SimBase>(j.target, "SimPlayer");
            if (other && other->heldBy == entity) {
                other->held = j.act.seconds;
                for (int i = 0; i < kNeeds; ++i) other->gainHeld[i] = j.act.gain[i] / j.act.seconds;
            }
        }
        PlayAnim(entity, {j.act.anim.c_str(), "Idle"}, 1.0f, true);
    }

    void EndAction(Scene& w, bool finished) {
        if (queue.empty()) return;
        Job j = queue.front();
        if (lying) {
            lying = false;
            if (auto* rb = TryGet<RigidBodyComponent>()) rb->type = savedBody;
            Transform().position = j.spot;
            Transform().rotation = {0.0f, facing, 0.0f};
        }
        if (finished) {
            if (j.act.money != 0 && IsPlayerSim()) {
                int m = j.act.money;
                if (m > 0) m = (int)std::round(m * (0.6f + 0.8f * Mood01()));   // happy sims work better
                w.AddScore(m);
                if (m > 0) w.ShowMessage("+$" + std::to_string(m), 1.5f);
            }
            if (j.act.sleep && IsPlayerSim()) NextDay(w, false);
        }
        Release(j);
    }

    float Mood01() const {
        float s = 0.0f, lo = 1.0f;
        for (float v : need) { s += v; lo = std::min(lo, v); }
        return glm::clamp(s / kNeeds * 0.7f + lo * 0.3f, 0.0f, 1.0f);
    }
    std::string MoodText() const {
        float m = Mood01();
        std::string t = m > 0.75f ? "Very happy" : m > 0.55f ? "Happy" : m > 0.38f ? "Fine" : m > 0.22f ? "Uncomfortable" : "Miserable";
        int low = (int)(std::min_element(need, need + kNeeds) - need);
        if (need[low] < 0.3f) t += std::string("  -  ") + kNeedLow[low];
        return t;
    }

    // free will: the most useful thing to do now (objects and chats), or nothing
    bool ChooseSomething(Scene& w, float threshold) {
        int low = (int)(std::min_element(need, need + kNeeds) - need);
        if (need[low] > threshold) return false;
        glm::vec3 me = Transform().position;
        float best = 0.02f;
        Job pick;
        bool found = false;
        auto score = [&](const SimAction& a, float dist) {
            float s = 0.0f;
            for (int i = 0; i < kNeeds; ++i) {
                float g = std::min(a.gain[i], 1.0f - need[i]);
                float urgency = (1.0f - need[i]) * (1.0f - need[i]) * 3.0f + 0.1f;
                s += g * urgency;
            }
            return s / (1.0f + dist * 0.04f);
        };
        for (auto [h, sc] : w.Registry().view<ScriptComponent>().each()) {
            Entity e(h, &w);
            if (!e.Get<TagComponent>().active) continue;
            if (sc.Has("SimObject")) {
                auto* o = FindBehaviour<SimObject>(e, "SimObject");
                if (!o || o->Busy(entity)) continue;
                float dist = glm::length(e.Transform().position - me);
                for (auto& a : o->Actions()) {
                    if (a.money < 0 && IsPlayerSim() && w.game.score < -a.money) continue;
                    if (a.sleep && need[kEnergy] > 0.35f) continue;
                    if (a.money > 0 && Mood01() < 0.3f) continue;
                    float s = score(a, dist);
                    if (s > best) { best = s; pick = Job{e, a}; found = true; }
                }
            } else if ((sc.Has("SimResident") || sc.Has("SimPlayer")) && e != entity && need[kSocial] < 0.6f) {
                auto* other = FindBehaviour<SimBase>(e, sc.Has("SimResident") ? "SimResident" : "SimPlayer");
                if (!other || other->Busy() || other->lying) continue;
                SimAction chat = Act("Chat", {{kSocial, 0.45f}, {kFun, 0.1f}}, 6.0f);
                chat.social = true;
                float s = score(chat, glm::length(e.Transform().position - me));
                if (s > best) { best = s; pick = Job{e, chat}; found = true; }
            }
        }
        if (!found) return false;
        Enqueue(pick, false);
        return true;
    }

    // needs, walking, doing - shared by the player and the residents
    void Live(Scene& w, float dt) {
        auto& tf = Transform();
        auto* rb = TryGet<RigidBodyComponent>();
        float speed = P("needSpeed");
        // needs go down (the ones being filled right now do not)
        for (int i = 0; i < kNeeds; ++i) {
            float gainNow = 0.0f;
            if (acting && !queue.empty()) gainNow = queue.front().act.gain[i] / std::max(queue.front().act.seconds, 0.1f);
            if (held > 0.0f) gainNow += gainHeld[i];
            need[i] = glm::clamp(need[i] + gainNow * dt - (gainNow > 0.0f ? 0.0f : kDecay[i] * speed * dt), 0.0f, 1.0f);
        }
        // empty needs
        if (need[kBladder] <= 0.0f) {
            need[kBladder] = 1.0f;
            need[kHygiene] = 0.0f;
            need[kFun] = std::max(0.0f, need[kFun] - 0.3f);
            Say(w, "Oops... an accident. A shower would be nice.");
        }
        if (need[kEnergy] <= 0.0f && !acting) {
            Cancel();
            SimAction s = Act("Fell asleep", {{kEnergy, 0.5f}}, 8.0f);
            queue.push_back(Job{{}, s, tf.position, false});
            Say(w, Name() + " fell asleep on the spot");
            StartAction(w);
        }
        if (held > 0.0f) {   // talking with someone
            held -= dt;
            if (heldBy.Valid()) {
                glm::vec3 d = heldBy.Transform().position - tf.position;
                d.y = 0.0f;
                if (glm::length(d) > 0.05f) facing += Wrap180(YawOf(d) - facing) * Damp(8.0f, dt);
            }
            if (rb && !lying) { rb->velocity.x = rb->velocity.z = 0.0f; }
            bool talking = false;
            for (float g : gainHeld) talking |= g > 0.0f;
            PlayAnim(entity, {talking ? "Cast" : "Idle", "Idle"}, 0.7f);
            tf.rotation = {0.0f, facing, 0.0f};
            if (held <= 0.0f) { heldBy = {}; for (auto& g : gainHeld) g = 0.0f; }
            return;
        }
        if (walking && !queue.empty()) {
            glm::vec3 goal = pathIdx < path.size() ? path[pathIdx] : queue.front().spot;
            glm::vec3 d = goal - tf.position;
            d.y = 0.0f;
            float dist = glm::length(d);
            if (dist < (pathIdx + 1 < path.size() ? 0.35f : 0.15f)) {
                if (pathIdx + 1 < path.size()) ++pathIdx;
                else if (queue.front().walkOnly) { walking = false; queue.erase(queue.begin()); Begin(w); }
                else StartAction(w);
            } else {
                glm::vec3 dir = d / dist;
                float v = P("walkSpeed") * (need[kEnergy] < 0.15f ? 0.6f : 1.0f) * std::min(1.0f, dist * 2.0f + 0.3f);
                if (rb) { rb->velocity.x = dir.x * v; rb->velocity.z = dir.z * v; }
                facing += Wrap180(YawOf(dir) - facing) * Damp(10.0f, dt);
                PlayAnim(entity, {"Walk", "Run"}, v / 1.6f);
                stuck = glm::length(tf.position - lastPos) < 0.3f * dt ? stuck + dt : 0.0f;
                lastPos = tf.position;
                if (stuck > 1.2f) {   // something in the way (another sim): try again, then give up
                    stuck = 0.0f;
                    Job j = queue.front();
                    if (!PlanPath(w, j.spot)) { Say(w, "Can't get there"); Cancel(true); Begin(w); }
                }
            }
        } else if (acting && !queue.empty()) {
            Job& j = queue.front();
            actTime += dt;
            if (rb && !lying) { rb->velocity.x = rb->velocity.z = 0.0f; }
            fxTimer -= dt;
            if (!j.act.effect.empty() && fxTimer <= 0.0f && j.target.Valid()) {
                fxTimer = 0.7f;
                auto& ot = j.target.Transform();
                glm::vec3 at = ot.position + glm::vec3(0, j.act.effect == "Splash" ? 1.9f : 1.0f, 0);
                w.SpawnEffect(j.act.effect, at, 0.35f);
            }
            if (actTime >= j.act.seconds) {
                EndAction(w, true);
                acting = false;
                queue.erase(queue.begin());
                idle = 0.0f;
                Begin(w);
            }
        } else {
            if (rb) { rb->velocity.x *= 0.5f; rb->velocity.z *= 0.5f; }
            PlayAnim(entity, {"Idle"});
            idle += dt;
        }
        if (!lying) tf.rotation = {0.0f, facing, 0.0f};
    }

    // the progress of what the sim is doing, for the HUD
    void Report(Scene& w) {
        auto& g = w.game;
        g.needs.resize(kNeeds);
        for (int i = 0; i < kNeeds; ++i) g.needs[i] = {kNeedNames[i], need[i], kNeedColor[i]};
        g.mood = MoodText();
        if (acting && !queue.empty()) {
            g.actionProgress = glm::clamp(actTime / std::max(queue.front().act.seconds, 0.1f), 0.0f, 1.0f);
            g.actionLabel = queue.front().act.name + (queue.size() > 1 ? "   (+" + std::to_string(queue.size() - 1) + " next)" : "");
        } else {
            g.actionProgress = -1.0f;
        }
    }
};

class SimResident : public SimBase {
public:
    void OnCreate() override { StartNeeds(); }
    void OnUpdate(float dt) override {
        Scene& w = World();
        Live(w, dt);
        if (!Busy() && held <= 0.0f && idle > P("think")) {
            idle = 0.0f;
            if (!ChooseSomething(w, 0.75f)) {   // nothing to do: stroll a little
                glm::vec3 p = Transform().position;
                float a = std::fmod(w.game.time * 2.3f + p.x, 6.283f);
                Job j;
                j.walkOnly = true;
                j.spot = p + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 2.0f;
                Enqueue(j, false);
            }
        }
    }
    void OnDestroy() override { Cancel(); }
};
EMBER_BEHAVIOUR(SimResident,
    BehaviourInfo("Sim (resident)", "Life sim",
                  "Someone who lives here: has needs (hunger, energy, fun, social, hygiene, bladder) and looks after them on their own "
                  "with the Sim objects around. Comes to chat with you when lonely. Click them to talk.", "users")
        .Float("walkSpeed", "Walk speed", 1.7f, 0.5f, 5.0f)
        .Float("needSpeed", "Needs speed", 1.0f, 0.1f, 10.0f, "How fast needs go down")
        .Float("think", "Thinks every", 1.5f, 0.2f, 10.0f, "Seconds")
        .Setup([](Entity e) { SetupCharacter(e); }))

class SimPlayer : public SimBase {
public:
    float camYaw = 45.0f, camYawGoal = 45.0f, camPitch = -48.0f, camDist = 14.0f, lastTime = -1.0f, panTimer = 0.0f;
    glm::vec3 focus{0.0f};
    bool camInit = false;
    Entity marker;
    float markerTime = 0.0f;
    std::vector<Entity> walls;
    bool IsPlayerSim() const override { return true; }

    void OnCreate() override {
        StartNeeds();
        for (auto& n : need) n = std::max(n, 0.7f);
        Scene& w = World();
        if (w.game.score == 0) w.game.score = PI("money");
        if (w.game.season.empty()) w.game.season = "Spring";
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
        w.game.needs.clear();
        w.game.mood.clear();
        w.game.actionProgress = -1.0f;
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        w.game.freeMouse = true;
        TrackMidnight(w, lastTime);
        Live(w, dt);
        Report(w);
        UpdateCamera(w, dt);
        HandleMouse(w);
        if (PB("freeWill") && !Busy() && idle > P("freeWillDelay")) { idle = 0.0f; ChooseSomething(w, 0.35f); }
        // click marker
        markerTime -= dt;
        float s = markerTime > 0.0f ? markerTime / 0.6f : 0.0f;
        marker.Transform().scale = glm::vec3(0.5f * (1.4f - s * 0.6f), 0.015f, 0.5f * (1.4f - s * 0.6f)) * (s > 0.0f ? 1.0f : 0.0f);
    }

    // what is under the mouse pointer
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

    // clicks: the floor walks there, furniture and people open a menu of things to do (also while busy: it replaces it)
    void HandleMouse(Scene& w) {
        if (w.game.choice.open || w.InDialog() || w.game.result != 0 || (bool)w.ActiveCinematic()) return;
        glm::vec3 point(0.0f);
        Entity e;
        bool any = Pick(w, e, point);
        bool obj = e.Valid() && e.TryGet<ScriptComponent>() && e.Get<ScriptComponent>().Has("SimObject");
        bool sim = e.Valid() && e.TryGet<ScriptComponent>() && e.Get<ScriptComponent>().Has("SimResident");
        if (obj) w.hudPrompt = "Click   " + FindBehaviour<SimObject>(e, "SimObject")->Name();
        else if (sim) w.hudPrompt = "Click   " + e.Get<TagComponent>().name;
        if (!Input::MousePressed(Mouse::Left)) return;
        bool append = Input::KeyDown(Key::LeftShift);
        if (obj) {
            auto* o = FindBehaviour<SimObject>(e, "SimObject");
            auto acts = o->Actions();
            std::vector<std::string> names, details;
            std::vector<bool> ok;
            for (auto& a : acts) {
                names.push_back(a.name);
                details.push_back(Describe(a));
                ok.push_back(a.money >= 0 || w.game.score >= -a.money);
            }
            w.OpenChoiceMenu(o->Name(), names, [this, e, acts, append](int i) {
                if (i < 0 || !e.Valid()) return;
                Enqueue(Job{e, acts[i]}, append);
            }, details, ok);
            w.game.choice.footer = "Click or 1-9 to choose    Shift+click: do it after the current action    Right click closes";
        } else if (sim) {
            std::vector<SimAction> acts;
            SimAction chat = Act("Chat", {{kSocial, 0.45f}, {kFun, 0.1f}}, 6.0f);
            SimAction joke = Act("Tell a joke", {{kFun, 0.35f}, {kSocial, 0.25f}}, 5.0f);
            SimAction hug = Act("Hug", {{kSocial, 0.35f}}, 3.0f);
            SimAction deep = Act("Talk about life", {{kSocial, 0.6f}, {kEnergy, -0.05f}}, 9.0f);
            for (auto* a : {&chat, &joke, &hug, &deep}) { a->social = true; a->anim = "Cast"; acts.push_back(*a); }
            std::vector<std::string> names, details;
            for (auto& a : acts) { names.push_back(a.name); details.push_back(Describe(a)); }
            auto* other = FindBehaviour<SimBase>(e, "SimResident");
            std::string title = e.Get<TagComponent>().name + (other ? "   (" + other->MoodText() + ")" : "");
            w.OpenChoiceMenu(title, names, [this, e, acts, append](int i) {
                if (i < 0 || !e.Valid()) return;
                Enqueue(Job{e, acts[i]}, append);
            }, details);
            w.game.choice.footer = "Click or 1-9 to choose    Right click closes";
        } else if (any) {
            Job j;
            j.walkOnly = true;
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
                  "Life sim like The Sims: click the floor to walk, click furniture (Sim objects) or people for what to do. Needs "
                  "go down with time; keep your sim happy. Q / E turn the camera, wheel zooms, WASD moves it, Space follows the sim.",
                  "house")
        .Float("walkSpeed", "Walk speed", 1.8f, 0.5f, 5.0f)
        .Float("needSpeed", "Needs speed", 1.0f, 0.1f, 10.0f, "How fast needs go down")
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
