// Versus fighting (2.5D, like Street Fighter or Mortal Kombat): 3D characters on a 2D line, seen from the side.
//   Fighter     - one per character: walking, jumping, punches, kicks, blocking, a special move, hits and K.O.
//   FightMatch  - the referee: rounds, timer, the side camera, "ROUND 1 / FIGHT! / K.O." and who wins.
#include "Common.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

using namespace ember;
using namespace ember::game;

namespace {

float ClipLength(Entity e, const char* name) {
    auto* mr = e.TryGet<MeshRendererComponent>();
    Model* m = mr ? Assets::GetModel(mr->mesh) : nullptr;
    if (!m) return 0.0f;
    auto* an = e.TryGet<AnimatorComponent>();
    int c = an ? m->FindClip(name, an->clipMap) : m->FindClip(name);
    return c >= 0 ? m->clips[c].duration : 0.0f;
}

// Plays a one-shot move so that it lasts `seconds`, restarting it if the same move is repeated.
void Move(Entity e, std::initializer_list<const char*> names, float seconds) {
    auto* an = e.TryGet<AnimatorComponent>();
    if (!an) return;
    for (const char* n : names) {
        float len = ClipLength(e, n);
        if (len <= 0.0f) continue;
        bool same = an->clip == n;
        an->clip = n;
        an->loop = false;
        an->speed = len / std::max(seconds, 0.05f);
        an->blendTime = 0.06f;
        if (same) an->time = 0.0f;
        return;
    }
}
void Loop(Entity e, std::initializer_list<const char*> names, float speed = 1.0f) {
    auto* an = e.TryGet<AnimatorComponent>();
    if (an) an->blendTime = 0.12f;
    PlayAnim(e, names, speed, true);
}

}   // namespace

class Fighter : public Script {
public:
    enum State { Free, Attack, HitStun, BlockStun, KO, Win, Frozen };
    enum Kind { Punch, Kick, Special, Uppercut };
    State state = Free;
    Kind kind = Punch;
    float stateTime = 0.0f, stateLen = 0.0f;
    float hp = 100.0f, maxHp = 100.0f, meter = 0.0f;
    glm::vec3 vel{0.0f};
    bool grounded = true, blocking = false, hitDone = false;
    float facing = 1.0f;                 // +1 looks toward +X
    float koAngle = 0.0f, flinch = 0.0f;
    Entity opponent;
    // CPU brain
    float thinkTimer = 0.0f, cpuMove = 0.0f;
    bool cpuBlock = false;
    uint32_t rng = 1;
    // fireball
    Entity ball;
    float ballDir = 1.0f, ballLife = 0.0f;
    int lastAttackSeen = -1;
    int attackCount = 0;                 // increments with every attack (the CPU reacts to it)

    bool IsCpu() { return PI("control") == 1; }
    float Rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }

    void OnCreate() override {
        maxHp = hp = P("health");
        rng = (uint32_t)entity.ID() * 2654435761u + 7u;
        auto& t = Transform();
        t.position.z = 0.0f;
        Loop(entity, {"Idle"});
    }

    // ---- what the match calls
    void ResetForRound(float x, float face) {
        hp = maxHp;
        state = Frozen;
        stateTime = 0.0f;
        vel = glm::vec3(0.0f);
        koAngle = 0.0f;
        flinch = 0.0f;
        auto& t = Transform();
        t.position.x = x;
        t.position.z = 0.0f;
        facing = face;
        t.rotation = glm::vec3(0.0f, YawOf(glm::vec3(facing, 0, 0)) - facing * P("turnToCamera"), 0.0f);
        if (ball) { World().DestroyEntity(ball); ball = {}; }
        if (ragdoll) { World().StopRagdoll(entity); ragdoll = false; }
        Loop(entity, {"Idle"});
    }
    bool ragdoll = false;
    void Release() { if (state == Frozen) Enter(Free, 0.0f); }
    void Freeze() { if (state != KO) { state = Frozen; vel.x = 0.0f; } }
    void Celebrate() { if (state != KO) { state = Win; Move(entity, {"Cast", "Strike", "Idle"}, 1.2f); } }
    bool Down() const { return state == KO; }

    // Called by the opponent's attack. Returns true if it landed (not blocked).
    bool TakeHit(float damage, float push, bool low, Fighter* from, bool projectile) {
        (void)low;
        if (state == KO || state == Win) return false;
        Scene& w = World();
        glm::vec3 at = Transform().position + glm::vec3(-facing * 0.15f, 1.25f, 0.0f);
        if (blocking && grounded && state != Attack && state != HitStun) {
            hp -= damage * 0.1f;   // chip damage
            Enter(BlockStun, 0.22f);
            vel.x = -facing * push * 0.6f;
            w.SpawnEffect("Sparks", at, 0.35f);
            Audio::Play("sounds/land.wav", 0.5f);
            meter = std::min(1.0f, meter + 0.04f);
            return false;
        }
        hp -= damage;
        meter = std::min(1.0f, meter + 0.08f);
        if (from) from->meter = std::min(1.0f, from->meter + 0.1f);
        w.SpawnEffect("Sparks", at, projectile ? 0.9f : 0.6f);
        if (projectile) w.SpawnEffect("Fire", at, 0.4f);
        Audio::Play("sounds/crumble.wav", 0.35f + damage * 0.02f);
        w.Shake(std::min(0.6f, 0.15f + damage * 0.025f));
        flinch = 1.0f;
        if (hp <= 0.0f) {
            hp = 0.0f;
            Enter(KO, 0.0f);
            vel = glm::vec3(-facing * 4.0f, 4.5f, 0.0f);
            grounded = false;
            ragdoll = w.StartRagdoll(entity, glm::vec3(-facing * (projectile ? 6.0f : 4.5f), 3.0f, 0.0f));   // goes limp
            if (ragdoll) vel = glm::vec3(0.0f);
            else Loop(entity, {"Fall", "Idle"});
            return true;
        }
        Enter(HitStun, 0.3f + damage * 0.012f);
        vel.x = -facing * push;
        if (!grounded) vel.y = std::max(vel.y, 3.0f);   // juggled in the air
        Move(entity, {"Land", "Idle"}, 0.35f);
        return true;
    }

    void Enter(State s, float len) { state = s; stateTime = 0.0f; stateLen = len; hitDone = false; }

    void StartAttack(Kind k) {
        kind = k;
        ++attackCount;
        switch (k) {
            case Punch: Enter(Attack, 0.32f / P("speed")); Move(entity, {"Attack1", "Strike"}, stateLen); break;
            case Kick: Enter(Attack, 0.48f / P("speed")); Move(entity, {"Attack2", "Strike", "Attack1"}, stateLen); break;
            case Uppercut: Enter(Attack, 0.55f / P("speed")); Move(entity, {"Attack3", "Strike"}, stateLen); vel.y = 6.0f; grounded = false; break;
            case Special: Enter(Attack, 0.6f); Move(entity, {"Cast", "Attack1"}, stateLen); meter -= 0.34f; break;
        }
    }

    struct Pad { bool left, right, up, down, punch, kick, special, block; };
    Pad ReadPad() {
        Pad p{};
        int c = PI("control");
        if (c == 0) {
            p.left = Input::KeyDown(Key::A); p.right = Input::KeyDown(Key::D); p.up = Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Space);
            p.down = Input::KeyDown(Key::S); p.punch = Input::KeyPressed(Key::J) || Input::MousePressed(Mouse::Left);
            p.kick = Input::KeyPressed(Key::K) || Input::MousePressed(Mouse::Right); p.special = Input::KeyPressed(Key::I);
            p.block = Input::KeyDown(Key::L);
        } else if (c == 2) {
            p.left = Input::KeyDown(Key::Left); p.right = Input::KeyDown(Key::Right); p.up = Input::KeyPressed(Key::Up);
            p.down = Input::KeyDown(Key::Down); p.punch = Input::KeyPressed(Key::Comma); p.kick = Input::KeyPressed(Key::Period);
            p.special = Input::KeyPressed(Key::Slash); p.block = Input::KeyDown(Key::Apostrophe);
        } else {
            p = Think();
        }
        return p;
    }

    // The CPU: closes in, throws punches and kicks, blocks what it sees coming, uses the special from afar.
    Pad Think() {
        Pad p{};
        auto* o = OpponentScript();
        if (!o) return p;
        float level = glm::clamp(P("difficulty"), 1.0f, 3.0f);
        float dx = opponent.Transform().position.x - Transform().position.x;
        float dist = std::abs(dx);
        float toward = dx > 0 ? 1.0f : -1.0f;
        thinkTimer -= 1.0f / 60.0f;
        // see the attack coming
        if (o->attackCount != lastAttackSeen) {
            lastAttackSeen = o->attackCount;
            cpuBlock = (o->kind == Special || dist < 2.4f) && Rnd() < 0.25f + 0.22f * level;
        }
        if (o->state != Attack && !(o->ball)) cpuBlock = false;
        if (cpuBlock) { p.block = true; return p; }
        if (thinkTimer <= 0.0f) {
            thinkTimer = 0.35f - 0.07f * level + Rnd() * 0.25f;
            float r = Rnd();
            if (dist > 3.2f && meter >= 0.34f && r < 0.25f + 0.1f * level) p.special = true;
            else if (dist > 1.6f) cpuMove = toward * (r < 0.85f ? 1.0f : -1.0f);
            else if (r < 0.45f) p.punch = true;
            else if (r < 0.75f) p.kick = true;
            else if (r < 0.82f) p.up = true;
            else cpuMove = -toward;   // step back
            if (dist <= 1.6f && cpuMove == toward) cpuMove = 0.0f;
        }
        p.left = cpuMove < 0.0f;
        p.right = cpuMove > 0.0f;
        return p;
    }

    Fighter* OpponentScript() {
        if (!opponent || !opponent.Has<ScriptComponent>()) return nullptr;
        for (auto& sl : opponent.Get<ScriptComponent>().slots)
            if (sl.type == "Fighter" && sl.instance) return static_cast<Fighter*>(sl.instance);
        return nullptr;
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        auto& t = Transform();
        Fighter* o = OpponentScript();
        stateTime += dt;
        float gravity = 22.0f;
        // face the opponent whenever standing free
        if (o && (state == Free || state == BlockStun) && grounded) {
            float dx = opponent.Transform().position.x - t.position.x;
            if (std::abs(dx) > 0.05f) facing = dx > 0.0f ? 1.0f : -1.0f;
        }
        Pad pad = (state == Frozen || state == KO || state == Win || w.game.result != 0) ? Pad{} : ReadPad();
        float speed = P("speed");
        blocking = false;
        switch (state) {
            case Free: {
                bool back = (facing > 0 && pad.left) || (facing < 0 && pad.right);
                blocking = pad.block || (back && o && (o->state == Attack || o->ball));
                float move = (pad.right ? 1.0f : 0.0f) - (pad.left ? 1.0f : 0.0f);
                if (grounded) {
                    vel.x = blocking ? 0.0f : move * (back ? 2.6f : 3.4f) * speed;
                    if (pad.up && !blocking) { vel.y = 8.2f; grounded = false; Move(entity, {"Jump"}, 0.7f); }
                    else if (blocking) Loop(entity, {"Block", "Idle"});
                    else if (std::abs(vel.x) > 0.1f) Loop(entity, {"Walk", "Run"}, back ? 0.8f : 1.1f);
                    else Loop(entity, {"Idle"});
                }
                if (pad.special && meter >= 0.34f && grounded) StartAttack(Special);
                else if (pad.punch && pad.down && grounded) StartAttack(Uppercut);
                else if (pad.punch) StartAttack(Punch);
                else if (pad.kick) StartAttack(Kick);
                break;
            }
            case Attack: {
                if (grounded) vel.x *= std::exp(-dt * 10.0f);
                float active0 = kind == Special ? 0.45f : 0.35f, active1 = 0.65f;
                float f = stateTime / std::max(stateLen, 1e-3f);
                if (!hitDone && f >= active0) {
                    if (kind == Special) {
                        hitDone = true;
                        ThrowBall();
                    } else if (f <= active1 && o) {
                        float reach = kind == Kick ? 1.75f : kind == Uppercut ? 1.35f : 1.4f;
                        glm::vec3 d = opponent.Transform().position - t.position;
                        if (d.x * facing > -0.2f && std::abs(d.x) < reach * std::abs(t.scale.x) && std::abs(d.y) < 1.4f) {
                            hitDone = true;
                            float dmg = (kind == Kick ? 9.0f : kind == Uppercut ? 12.0f : 6.0f) * P("power");
                            if (o->TakeHit(dmg, kind == Kick ? 3.5f : 2.2f, false, this, false)) {
                                if (kind == Uppercut) o->vel.y = 7.5f, o->grounded = false;
                                w.timeScale = 0.2f;   // hit stop: the world freezes for a blink
                                hitStop = 0.06f;
                                auto& f2 = w.game.fight;
                                int me = PI("control") == 0 ? 0 : 1;
                                if (f2.comboTime[me] > 0.0f) ++f2.combo[me]; else f2.combo[me] = 1;
                                f2.comboTime[me] = 1.2f;
                            }
                        }
                    }
                }
                if (stateTime >= stateLen) Enter(Free, 0.0f);
                break;
            }
            case HitStun: case BlockStun:
                vel.x *= std::exp(-dt * 6.0f);
                if (state == BlockStun) Loop(entity, {"Block", "Idle"});
                if (stateTime >= stateLen && grounded) Enter(Free, 0.0f);
                break;
            case KO:
                if (!ragdoll) koAngle = std::min(88.0f, koAngle + dt * 260.0f);
                if (grounded) vel.x *= std::exp(-dt * 5.0f);
                break;
            case Win: case Frozen:
                vel.x = 0.0f;
                if (state == Frozen && grounded) Loop(entity, {"Idle"});
                break;
        }
        // hit stop recovery (slow-motion for a few frames after a hit)
        if (hitStop > 0.0f) {
            hitStop -= dt / std::max(w.timeScale, 0.05f);
            if (hitStop <= 0.0f && w.timeScale < 1.0f && w.game.fight.banner.empty()) w.timeScale = 1.0f;
        }
        // move
        if (!grounded) vel.y -= gravity * dt;
        t.position += vel * dt;
        float floorY = P("floor");
        if (t.position.y <= floorY) {
            if (!grounded && state != KO) { Loop(entity, {"Idle"}); Audio::Play("sounds/land.wav", 0.25f); }
            t.position.y = floorY;
            vel.y = 0.0f;
            grounded = true;
        }
        float half = P("stage") * 0.5f;
        t.position.x = glm::clamp(t.position.x, -half, half);
        t.position.z = 0.0f;
        // bodies do not overlap
        if (o) {
            float dx = opponent.Transform().position.x - t.position.x;
            float minD = 0.75f;
            if (std::abs(dx) < minD && std::abs(opponent.Transform().position.y - t.position.y) < 1.5f && state != KO && !o->Down()) {
                float push = (minD - std::abs(dx)) * 0.5f * (dx >= 0.0f ? -1.0f : 1.0f);
                t.position.x = glm::clamp(t.position.x + push, -half, half);
            }
        }
        // pose: face, flinch back when hit, fall flat when K.O.
        flinch = std::max(0.0f, flinch - dt * 5.0f);
        // turned a little toward the camera (three-quarter view, like most fighting games)
        t.rotation = glm::vec3(koAngle + flinch * 14.0f, YawOf(glm::vec3(facing, 0.0f, 0.0f)) - facing * P("turnToCamera"), 0.0f);
        UpdateBall(dt);
    }
    float hitStop = 0.0f;

    void ThrowBall() {
        Scene& w = World();
        if (ball) w.DestroyEntity(ball);
        ball = w.CreateEntity("__fireball");
        ball.Get<TagComponent>().tag = "__internal";
        auto& bt = ball.Transform();
        bt.position = Transform().position + glm::vec3(facing * 0.7f, 1.25f, 0.0f);
        bt.scale = glm::vec3(0.35f);
        auto& mr = ball.Add<MeshRendererComponent>();
        mr.mesh = "Sphere";
        glm::vec4 c = PC("specialColor");
        mr.color = c;
        mr.emissive = glm::vec3(c) * 6.0f;
        mr.castShadows = false;
        auto& pl = ball.Add<PointLightComponent>();
        pl.color = glm::vec3(c);
        pl.intensity = 4.0f;
        pl.range = 6.0f;
        auto& pe = ball.Add<ParticleEmitterComponent>();
        ApplyParticlePreset(pe, "Fire");
        pe.rate = 60.0f;
        pe.startSize = 0.35f;
        pe.endSize = 0.05f;
        pe.lifetime = 0.35f;
        pe.startColor = glm::vec4(glm::mix(glm::vec3(c), glm::vec3(1.0f), 0.4f), 0.9f);
        ballDir = facing;
        ballLife = 2.5f;
        Audio::Play("sounds/fire.wav", 0.5f);
    }
    void UpdateBall(float dt) {
        if (!ball) return;
        Scene& w = World();
        ballLife -= dt;
        auto& bt = ball.Transform();
        bt.position.x += ballDir * 9.0f * dt;
        bt.position.y += std::sin(ballLife * 20.0f) * 0.004f;
        Fighter* o = OpponentScript();
        bool gone = ballLife <= 0.0f || std::abs(bt.position.x) > P("stage") * 0.5f + 1.0f;
        if (o && !gone) {
            glm::vec3 d = opponent.Transform().position + glm::vec3(0, 1.1f, 0) - bt.position;
            if (std::abs(d.x) < 0.55f && std::abs(d.y) < 1.1f && !o->Down()) {
                o->TakeHit(14.0f * P("power"), 3.0f, false, this, true);
                gone = true;
            }
            // two fireballs cancel out
            if (!gone && o->ball && std::abs(o->ball.Transform().position.x - bt.position.x) < 0.5f) {
                w.SpawnEffect("Sparks", bt.position, 0.8f);
                w.DestroyEntity(o->ball);
                o->ball = {};
                gone = true;
            }
        }
        if (gone) { w.DestroyEntity(ball); ball = {}; }
    }
    void OnDestroy() override { if (ball) World().DestroyEntity(ball); }
};
EMBER_BEHAVIOUR(Fighter,
    BehaviourInfo("Fighter", "Characters",
                  "A versus fighter seen from the side (Street Fighter / Mortal Kombat style). Player 1: A D move, W jump, J punch, "
                  "K kick, S+J uppercut, L block (or hold back), I special. Player 2: arrows, comma, period, slash. Needs a Fight match "
                  "object in the level.", "fist-raised")
        .Choice("control", "Who controls it", "Player 1 (keyboard)|Computer|Player 2 (keyboard)", 0)
        .Text("name", "Fighter name", "Kaito")
        .Float("health", "Health", 100.0f, 20.0f, 400.0f)
        .Float("speed", "Speed", 1.0f, 0.5f, 2.0f)
        .Float("power", "Power", 1.0f, 0.3f, 3.0f)
        .Float("difficulty", "Computer skill", 2.0f, 1.0f, 3.0f, "Only when the computer controls it")
        .Color("specialColor", "Special move colour", {0.3f, 0.6f, 1.0f, 1.0f})
        .Float("stage", "Stage width", 14.0f, 6.0f, 40.0f, "Metres the fighters can move along")
        .Float("floor", "Floor height", 0.0f, -50.0f, 50.0f)
        .Float("turnToCamera", "Turn toward the camera", 15.0f, 0.0f, 60.0f, "Degrees: shows more of the face than a flat side view")
        .Setup([](Entity e) {
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))

// ---------------------------------------------------------------- the match
class FightMatch : public Script {
public:
    Entity f[2];
    Fighter* s[2] = {nullptr, nullptr};
    int phase = 0;          // 0 intro, 1 fight, 2 round over, 3 match over
    float phaseTime = 0.0f;
    float shown[2] = {1.0f, 1.0f};
    float camX = 0.0f, camDist = 6.0f;
    bool found = false;

    static Fighter* FighterOf(Entity e) {
        if (!e || !e.Has<ScriptComponent>()) return nullptr;
        for (auto& sl : e.Get<ScriptComponent>().slots)
            if (sl.type == "Fighter" && sl.instance) return static_cast<Fighter*>(sl.instance);
        return nullptr;
    }

    bool Find() {
        Scene& w = World();
        int n = 0;
        Entity list[2];
        for (auto [h, sc] : w.Registry().view<ScriptComponent>().each()) {
            if (n >= 2) break;
            if (sc.Has("Fighter")) list[n++] = Entity(h, &w);
        }
        if (n < 2) return false;
        // player 1 on the left
        for (int i = 0; i < 2; ++i) {
            f[i] = list[i];
            s[i] = FighterOf(list[i]);
            if (!s[i]) return false;
        }
        if (s[1]->PI("control") == 0 && s[0]->PI("control") != 0) { std::swap(f[0], f[1]); std::swap(s[0], s[1]); }
        s[0]->opponent = f[1];
        s[1]->opponent = f[0];
        return true;
    }

    void StartRound() {
        auto& g = World().game.fight;
        float gap = P("startGap") * 0.5f;
        s[0]->ResetForRound(-gap, 1.0f);
        s[1]->ResetForRound(gap, -1.0f);
        g.timer = P("roundTime");
        g.banner = "ROUND " + std::to_string(g.round);
        g.sub = g.wins[0] == g.roundsToWin - 1 && g.wins[1] == g.roundsToWin - 1 ? "FINAL ROUND" : "";
        g.bannerTime = 0.0f;
        phase = 0;
        phaseTime = 0.0f;
        shown[0] = shown[1] = 1.0f;
        World().timeScale = 1.0f;
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        auto& g = w.game.fight;
        if (!found) {
            found = Find();
            if (!found) return;
            g = Scene::GameState::FightHud();
            g.active = true;
            g.roundsToWin = PI("roundsToWin");
            g.timed = P("roundTime") > 0.0f;
            for (int i = 0; i < 2; ++i) g.names[i] = s[i]->PS("name");
            bool versus = s[1]->PI("control") == 2;
            g.help = versus ? "P1: A D  W  J K  L  I        P2: arrows  , .  '  /"
                            : "A D move   W jump   J punch   K kick   S+J uppercut   L block   I special";
            StartRound();
        }
        float realDt = dt / std::max(w.timeScale, 0.05f);
        phaseTime += realDt;
        g.bannerTime += realDt;
        for (int i = 0; i < 2; ++i) {
            g.health[i] = s[i]->hp / std::max(s[i]->maxHp, 1.0f);
            shown[i] = shown[i] > g.health[i] ? std::max(g.health[i], shown[i] - realDt * (phaseTime > 0.4f ? 0.35f : 0.0f)) : g.health[i];
            g.shownHealth[i] = shown[i];
            g.meter[i] = s[i]->meter;
            g.comboTime[i] = std::max(0.0f, g.comboTime[i] - realDt);
            if (g.comboTime[i] <= 0.0f) g.combo[i] = 0;
        }
        switch (phase) {
            case 0:   // ROUND n ... FIGHT!
                if (phaseTime > 1.5f && g.banner != "FIGHT!") { g.banner = "FIGHT!"; g.sub.clear(); g.bannerTime = 0.0f; Audio::Play("sounds/thunder.wav", 0.3f); }
                if (phaseTime > 2.3f) { phase = 1; phaseTime = 0.0f; g.banner.clear(); s[0]->Release(); s[1]->Release(); }
                break;
            case 1: {
                if (g.timed) g.timer = std::max(0.0f, g.timer - realDt);
                bool ko0 = s[0]->Down(), ko1 = s[1]->Down();
                bool timeUp = g.timed && g.timer <= 0.0f;
                if (ko0 || ko1 || timeUp) {
                    int winner = ko0 && ko1 ? -1 : ko1 ? 0 : ko0 ? 1 : (s[0]->hp > s[1]->hp ? 0 : s[1]->hp > s[0]->hp ? 1 : -1);
                    if (winner >= 0) ++g.wins[winner];
                    g.banner = timeUp && !ko0 && !ko1 ? "TIME" : winner < 0 ? "DOUBLE K.O." : "K.O.";
                    g.sub = winner >= 0 ? g.names[winner] + " wins the round" : "Draw";
                    g.bannerTime = 0.0f;
                    w.timeScale = 0.3f;   // slow motion on the knockout
                    for (int i = 0; i < 2; ++i) if (i != winner) s[i]->Freeze();
                    phase = 2;
                    phaseTime = 0.0f;
                    roundWinner = winner;
                }
                break;
            }
            case 2:
                if (phaseTime > 1.3f) w.timeScale = 1.0f;
                if (phaseTime > 1.5f && roundWinner >= 0 && s[roundWinner]->state != Fighter::Win) s[roundWinner]->Celebrate();
                if (phaseTime > 3.6f) {
                    int champ = g.wins[0] >= g.roundsToWin ? 0 : g.wins[1] >= g.roundsToWin ? 1 : -1;
                    if (champ >= 0) {
                        phase = 3;
                        phaseTime = 0.0f;
                        g.banner = g.names[champ] + " WINS";
                        g.sub = s[champ]->PI("control") == 1 ? "Better luck next time" : "Perfect fighting";
                        g.bannerTime = 0.0f;
                        s[champ]->Celebrate();
                    } else {
                        ++g.round;
                        StartRound();
                    }
                }
                break;
            case 3:
                if (phaseTime > 3.0f && w.game.result == 0) {
                    int champ = g.wins[0] >= g.roundsToWin ? 0 : 1;
                    bool humanWon = s[champ]->PI("control") != 1;
                    bool versus = s[0]->PI("control") != 1 && s[1]->PI("control") != 1;
                    if (humanWon || versus) w.Win(g.names[champ] + " wins the match!");
                    else w.Lose(g.names[champ] + " wins the match");
                }
                break;
        }
        UpdateCamera(realDt);
    }
    int roundWinner = -1;

    // Side camera: follows the middle of the two fighters and pulls back when they separate.
    void UpdateCamera(float dt) {
        Entity cam = World().PrimaryCamera();
        if (!cam || !found) return;
        glm::vec3 a = f[0].Transform().position, b = f[1].Transform().position;
        float mid = (a.x + b.x) * 0.5f, sep = std::abs(a.x - b.x);
        float half = s[0]->P("stage") * 0.5f;
        float wantDist = glm::clamp(3.6f + sep * 0.62f, P("cameraNear"), P("cameraFar"));
        float viewHalf = wantDist * 0.42f;
        float wantX = glm::clamp(mid, -half + viewHalf, half - viewHalf);
        float k = 1.0f - std::exp(-dt * 4.0f);
        camX += (wantX - camX) * k;
        camDist += (wantDist - camDist) * k;
        float floorY = s[0]->P("floor");
        float height = P("cameraHeight");
        auto& t = cam.Transform();
        t.position = glm::vec3(camX, floorY + height + camDist * 0.06f, camDist);
        t.rotation = glm::vec3(-glm::degrees(std::atan2(height - 1.0f + camDist * 0.06f, camDist)) * 0.8f, 0.0f, 0.0f);
    }
};
EMBER_BEHAVIOUR(FightMatch,
    BehaviourInfo("Fight match", "Game rules",
                  "Runs a versus fight between the two Fighters in the level: rounds, timer, side camera (2.5D), "
                  "\"ROUND 1 / FIGHT! / K.O.\" and the winner.", "trophy")
        .Int("roundsToWin", "Rounds to win", 2, 1, 5)
        .Float("roundTime", "Round time", 60.0f, 0.0f, 300.0f, "Seconds, 0 = no timer")
        .Float("startGap", "Distance at the start", 3.6f, 1.5f, 10.0f)
        .Float("cameraHeight", "Camera height", 1.35f, 0.3f, 6.0f)
        .Float("cameraNear", "Camera closest", 4.8f, 2.0f, 20.0f)
        .Float("cameraFar", "Camera farthest", 9.5f, 3.0f, 40.0f))
