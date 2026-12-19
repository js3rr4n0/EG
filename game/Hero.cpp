// The open-world hero: walk, run, jump, swim, climb, glide, fight (combos, block, dodge), shoot a bow,
// cast spells, drive and ride. Classes (Adventurer, Warrior, Archer, Mage, Rogue) set stats and gear.
#include "Movement.h"

using namespace ember;
using namespace ember::game;

namespace {
using ClassStats = Scene::CharacterClass;

struct Gear {
    Entity e;
    std::string model;
    void Set(Scene& w, const std::string& m) {
        if (m == model && e.Valid()) return;
        if (e.Valid()) w.DestroyEntity(e);
        e = {};
        model = m;
        if (m.empty()) return;
        e = w.CreateEntity("__Gear " + m);
        e.Get<TagComponent>().tag = "__internal";
        e.Add<MeshRendererComponent>().mesh = m;
    }
    void Hide(bool hide) { if (e.Valid()) e.Get<TagComponent>().active = !hide; }
    void Follow(Scene& w, Entity owner, const char* bone, const glm::mat4& offset) {
        if (!e.Valid()) return;
        glm::mat4 b;
        if (!w.BoneWorld(owner, bone, b)) b = owner.Transform().Matrix() * glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.0f, 0));
        SetFromMatrix(e.Transform(), b * offset);
    }
};
glm::mat4 Off(glm::vec3 t, glm::vec3 rDeg, float s = 1.0f) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), t);
    m = m * glm::toMat4(glm::quat(glm::radians(rDeg)));
    return glm::scale(m, glm::vec3(s));
}
} // namespace

// ============================================================ third person ===
class ThirdPersonCharacter : public Script {
public:
    MoveState m;
    CameraRig rig;
    float facing = 0.0f, strikeTimer = 0.0f;
    bool struck = false;
    Entity strikeTarget;
    // abilities
    int cls = -1;
    float stamina = 100.0f, mana = 0.0f, exhausted = 0.0f;
    bool gliding = false, climbing = false, blocking = false, aiming = false;
    float attackTimer = 0.0f, attackLen = 0.5f, comboWindow = 0.0f, dodgeTimer = 0.0f, castTimer = 0.0f, shotCooldown = 0.0f;
    int combo = 0;
    bool hitDone = false;
    glm::vec3 climbNormal{0.0f}, dodgeDir{0.0f};
    Gear gearR, gearL, glider;

    void OnCreate() override {
        facing = Transform().rotation.y;
        rig.distance = P("cameraDistance");
        rig.pitch = -12.0f;
        ApplyClass(PI("class"));
    }
    void OnDestroy() override {
        Scene& w = World();
        for (Gear* g : {&gearR, &gearL, &glider}) if (g->e.Valid()) w.DestroyEntity(g->e);
    }
    void ApplyClass(int c) {
        Scene& w = World();
        c = glm::clamp(c, 0, (int)w.Classes().size() - 1);
        cls = c;
        const ClassStats& k = w.Classes()[c];
        auto& h = entity.GetOrAdd<HealthComponent>();
        h.maxHp = h.hp = k.hp;
        stamina = k.stamina;
        mana = k.mana;
        gearR.Set(w, PB("showGear") ? k.weaponRight : "");
        gearL.Set(w, PB("showGear") ? k.weaponLeft : "");
    }
    const ClassStats& Stats() {
        const auto& list = World().Classes();
        return list[glm::clamp(cls, 0, (int)list.size() - 1)];
    }

    // Melee hit: everything with health / breakable in an arc in front.
    void MeleeHit(float damage, float range) {
        Scene& w = World();
        auto& tf = Transform();
        glm::vec3 fwd = YawForward(facing), p = tf.position + glm::vec3(0, 1.0f, 0);
        std::vector<Entity> targets;
        for (auto [h, tfo, tag] : w.Registry().view<TransformComponent, TagComponent>().each()) {
            if (!tag.active || h == entity.Handle() || tag.tag == "__internal") continue;
            Entity e(h, &w);
            if (!e.Has<HealthComponent>() && !e.Has<DestructibleComponent>()) continue;
            if (e.Has<HealthComponent>() && !w.TeamOf(e).empty() && !w.Hostile(entity, e)) continue;   // friends and peaceful ones
            glm::vec3 d = tfo.position + glm::vec3(0, 0.8f, 0) - p;
            float dist = glm::length(glm::vec3(d.x, 0, d.z));
            float reach = range + 0.5f * std::max(std::abs(tfo.scale.x), std::abs(tfo.scale.z));
            if (dist > reach || std::abs(d.y) > 2.0f) continue;
            if (dist > 0.3f && glm::dot(glm::normalize(glm::vec3(d.x, 0, d.z)), fwd) < 0.3f) continue;
            targets.push_back(e);
        }
        bool hit = false;
        for (auto& e : targets) {
            if (!e.Valid()) continue;
            if (e.Has<HealthComponent>()) w.Hurt(e, damage, "Physical", entity, tf.position);
            else w.Break(e, p + fwd, 6.0f);
            if (!e.Valid()) { hit = true; continue; }
            w.SpawnEffect("Sparks", e.Transform().position + glm::vec3(0, 1.0f, 0), 0.35f);
            hit = true;
        }
        if (hit) { w.Shake(0.15f); Audio::Play("sounds/land.wav", 0.7f); }
    }
    void Shoot(bool fireball, float damage) {
        Scene& w = World();
        Entity cam = w.PrimaryCamera();
        glm::vec3 origin = Transform().position + glm::vec3(0, 1.45f, 0) + YawForward(facing) * 0.5f;
        glm::vec3 dir = YawForward(facing);
        if (cam) {
            glm::vec3 cpos = cam.Transform().position;
            glm::vec3 cdir = glm::quat(glm::radians(cam.Transform().rotation)) * glm::vec3(0, 0, -1);
            Scene::RayHit hit;
            glm::vec3 target = cpos + cdir * 120.0f;
            if (w.Raycast(cpos + cdir * 0.5f, cdir, 120.0f, hit, entity)) target = hit.point;
            dir = glm::normalize(target - origin);
        }
        Entity b = w.CreateEntity(fireball ? "Fireball" : "Arrow");
        b.Transform().position = origin;
        auto& mr = b.Add<MeshRendererComponent>();
        auto& rb = b.Add<RigidBodyComponent>();
        rb.buoyancy = 0.0f;
        b.Add<SphereColliderComponent>().isTrigger = true;
        auto& sl = b.Add<ScriptComponent>().Add("Projectile");
        sl.params.num["attacker"] = (float)(uint32_t)entity.Handle();   // teams and experience
        sl.params.text["damageType"] = fireball ? "Fire" : "Physical";
        if (fireball) {
            mr.mesh = "Sphere"; mr.color = {1.0f, 0.5f, 0.15f, 1.0f}; mr.emissive = {8.0f, 3.0f, 0.6f}; mr.unlit = true; mr.castShadows = false;
            b.Transform().scale = glm::vec3(0.32f);
            rb.gravityScale = 0.0f;
            rb.velocity = dir * 26.0f;
            sl.params.num["damage"] = damage;
            sl.params.num["explosion"] = 2.8f;
            sl.params.num["life"] = 4.0f;
            auto& em = b.Add<ParticleEmitterComponent>();
            ApplyParticlePreset(em, "Fire");
            em.rate = 70.0f; em.startSize = 0.35f; em.speed = 0.3f;
            auto& l = b.Add<PointLightComponent>();
            l.color = {1.0f, 0.55f, 0.2f}; l.intensity = 3.0f; l.range = 6.0f;
        } else {
            mr.mesh = "Cylinder"; mr.color = {0.5f, 0.35f, 0.2f, 1.0f}; mr.castShadows = false;
            b.Transform().scale = {0.04f, 0.8f, 0.04f};
            float yaw = YawOf(dir), pitch = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
            b.Transform().rotation = {pitch - 90.0f, yaw, 0.0f};
            rb.gravityScale = 0.35f;
            rb.velocity = dir * 48.0f;
            sl.params.num["damage"] = damage;
            sl.params.num["life"] = 4.0f;
        }
        Audio::Play("sounds/jump.wav", 0.4f);
    }

    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        auto& tf = Transform();
        Scene& w = World();
        // class picked on the selection screen
        if (w.game.chosenClass >= 0 && w.game.chosenClass != cls && PB("useClassScreen")) ApplyClass(w.game.chosenClass);
        const ClassStats& K = Stats();
        bool blocked = Blocked(w);
        Entity cam = w.PrimaryCamera();
        bool ownCamera = PB("controlCamera") && cam && !(cam.Has<ScriptComponent>() && cam.Get<ScriptComponent>().Has("OrbitCamera")) && !CameraRigged(w);
        float camYaw = cam ? cam.Transform().rotation.y : 0.0f;
        glm::vec3 fwd = YawForward(camYaw), right = glm::cross(fwd, glm::vec3(0, 1, 0));
        glm::vec3 move = blocked ? glm::vec3(0.0f) : fwd * Input::AxisVertical() + right * Input::AxisHorizontal();
        bool wantRun = !blocked && Input::KeyDown(Key::LeftShift) && exhausted <= 0.0f;
        bool locked = Input::CursorLocked();
        float level;
        UpdateWaterAndLanding(w, entity, *rb, m, dt, PB("canSwim"), level);
        auto* hp = TryGet<HealthComponent>();

        // ---- stamina / mana
        float staminaMax = K.stamina, manaMax = K.mana;
        // with a Stats component (3.3) the hero spends those instead: abilities, rules and items share them
        bool statStamina = w.HasStat(entity, "Stamina"), statMana = w.HasStat(entity, "Mana");
        if (statStamina) { stamina = w.GetStat(entity, "Stamina"); staminaMax = w.StatMax(entity, "Stamina"); }
        if (statMana) { mana = w.GetStat(entity, "Mana"); manaMax = w.StatMax(entity, "Mana"); }
        float stamina0 = stamina;
        bool sprinting = wantRun && glm::length(move) > 0.1f && rb->grounded;
        if (sprinting) stamina -= 9.0f * dt;
        else if (!climbing && attackTimer <= 0.0f && !statStamina) stamina += 22.0f * dt;
        stamina = glm::clamp(stamina, 0.0f, staminaMax);
        if (stamina <= 0.0f) exhausted = 1.5f;
        exhausted -= dt;
        if (!statMana) mana = std::min(manaMax, mana + 6.0f * dt);
        if (statStamina && stamina != stamina0) w.SetStat(entity, "Stamina", stamina);
        w.game.stamina = stamina; w.game.staminaMax = statStamina ? 0.0f : staminaMax;   // stats have their own bars
        w.game.mana = mana; w.game.manaMax = statMana ? 0.0f : manaMax;

        // ---- climbing
        if (PB("canClimb") && !climbing && !m.swimming && !blocked && Input::AxisVertical() > 0.5f) {
            glm::vec3 look = YawForward(facing);
            Scene::RayHit hit;
            bool wall = w.Raycast(tf.position + glm::vec3(0, 1.1f, 0), look, 0.75f, hit, entity) && !hit.terrain &&
                        std::abs(hit.normal.y) < 0.4f && hit.entity.Valid() &&
                        !(hit.entity.Has<RigidBodyComponent>() && hit.entity.Get<RigidBodyComponent>().type == BodyType::Dynamic);
            bool start = wall && ((!rb->grounded && m.airTime > 0.15f) || Input::KeyPressed(Key::Space));
            if (start && stamina > 10.0f) { climbing = true; climbNormal = hit.normal; gliding = false; m.jumpBuffer = 0.0f; }
        }
        if (climbing) {
            facing = YawOf(-climbNormal);
            tf.rotation = {0.0f, facing, 0.0f};
            glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), climbNormal));
            float up = blocked ? 0.0f : Input::AxisVertical(), sx = blocked ? 0.0f : Input::AxisHorizontal();
            rb->gravityScale = 0.0f;
            rb->velocity = glm::vec3(0, up * 2.2f, 0) + side * sx * 1.6f - climbNormal * 0.6f;
            stamina -= 7.0f * dt * (std::abs(up) + std::abs(sx) > 0.1f ? 1.0f : 0.4f);
            Scene::RayHit hit;
            bool still = w.Raycast(tf.position + glm::vec3(0, 1.1f, 0), -climbNormal, 0.9f, hit, entity) && !hit.terrain;
            bool topFree = !w.Raycast(tf.position + glm::vec3(0, 1.95f, 0), -climbNormal, 0.9f, hit, entity);
            if (still && topFree && up > 0.1f) {   // vault over the top
                climbing = false; rb->gravityScale = 1.0f;
                rb->velocity = glm::vec3(0, 6.5f, 0) - climbNormal * 3.0f;
            } else if (!still || stamina <= 0.0f || (!blocked && Input::KeyPressed(Key::Space)) || rb->grounded && up < -0.1f) {
                climbing = false; rb->gravityScale = 1.0f;
                if (!blocked && Input::KeyPressed(Key::Space) && still) rb->velocity = climbNormal * 4.0f + glm::vec3(0, 5.0f, 0);
            }
            PlayAnim(entity, {"Climb", "Jump"}, (std::abs(up) + std::abs(sx)) > 0.1f ? 1.0f : 0.0f);
            if (ownCamera) rig.Orbit(w, cam, entity, P("cameraHeight"), dt, P("mouseSensitivity"), 1.5f, 14.0f);
            UpdateGear(w);
            return;
        }
        rb->gravityScale = 1.0f;

        // ---- gliding
        if (PB("canGlide") && !rb->grounded && !m.swimming && !blocked && m.airTime > 0.25f && rb->velocity.y < -1.0f && Input::KeyPressed(Key::Space))
            gliding = !gliding;
        if (gliding && (rb->grounded || m.swimming)) gliding = false;

        // ---- dodge roll (C)
        dodgeTimer -= dt;
        if (!blocked && Input::KeyPressed(Key::C) && rb->grounded && dodgeTimer < -0.3f && stamina > 15.0f && attackTimer <= 0.0f) {
            dodgeTimer = 0.55f;
            stamina -= K.dodgeCost;
            dodgeDir = glm::length(move) > 0.1f ? glm::normalize(move) : YawForward(facing);
            facing = YawOf(dodgeDir);
            if (hp) hp->invulnerable = std::max(hp->invulnerable, 0.45f);
        }

        // ---- attacks / blocking / bow / spells
        bool hasWeapon = TryGet<ScriptComponent>() && Get<ScriptComponent>().Has("Weapon");
        float abilityBusy = 0.0f;
        if (auto* ab = TryGet<AbilitiesComponent>()) {   // abilities on the mouse buttons take the place of the class's attacks
            for (auto& a : ab->list) hasWeapon |= a.realTime && (a.key == "Mouse Left" || a.key == "Mouse Right");
            abilityBusy = ab->busy;
            if (abilityBusy > 0.0f) facing = tf.rotation.y;   // turned toward what it aimed at
        }
        attackTimer -= dt; comboWindow -= dt; castTimer -= dt; shotCooldown -= dt;
        blocking = false; aiming = false;
        if (!blocked && !hasWeapon && PB("canFight") && rb->grounded && dodgeTimer <= 0.0f && !gliding) {
            bool lmb = locked && Input::MousePressed(Mouse::Left);
            bool rmbHeld = locked && Input::MouseDown(Mouse::Right);
            if (K.attack == 1) {                                // bow: hold right to aim, left to shoot
                aiming = rmbHeld;
                if (lmb && shotCooldown <= 0.0f) { Shoot(false, K.spellDamage); shotCooldown = 0.55f / std::max(K.attackSpeed, 0.1f); castTimer = 0.3f; }
            } else if (K.attack == 2) {                         // magic: fireballs
                if (lmb && shotCooldown <= 0.0f && mana >= K.spellCost) {
                    Shoot(true, K.spellDamage); mana -= K.spellCost; shotCooldown = 0.6f / std::max(K.attackSpeed, 0.1f); castTimer = 0.6f;
                } else if (lmb && mana < K.spellCost) w.ShowMessage("Not enough mana", 1.0f);
            } else {                                            // melee
                blocking = rmbHeld && K.canBlock && attackTimer <= 0.0f;
                if (lmb && attackTimer <= 0.0f && stamina > 8.0f) {
                    combo = comboWindow > 0.0f ? (combo + 1) % 3 : 0;
                    attackLen = (combo == 2 ? 0.7f : 0.5f) / K.attackSpeed;
                    attackTimer = attackLen;
                    comboWindow = attackLen + 0.45f;
                    hitDone = false;
                    stamina -= 10.0f;
                    m.speed *= 0.3f;
                }
            }
        }
        if (!blocked && K.healSpell && Input::KeyPressed(Key::Q) && mana >= K.healCost && hp && hp->hp < hp->maxHp) {
            mana -= K.healCost; w.Damage(entity, -K.healCost); castTimer = 0.6f;
            w.SpawnEffect("Sparks", tf.position + glm::vec3(0, 1, 0), 1.0f);
        }
        if (attackTimer > 0.0f && !hitDone && attackTimer < attackLen * 0.45f) {
            hitDone = true;
            float dmg = K.damage * (combo == 2 ? 1.8f : 1.0f);
            MeleeHit(dmg, !K.weaponRight.empty() ? 2.4f : 1.7f);
        }
        if (hp) hp->damageScale = blocking ? 0.2f : 1.0f;
        if (statMana && mana != w.GetStat(entity, "Mana")) w.SetStat(entity, "Mana", mana);       // class spells spent some
        if (statStamina && stamina != w.GetStat(entity, "Stamina")) w.SetStat(entity, "Stamina", stamina);

        // ---- movement
        float target = 0.0f;
        float speedMul = K.speed * World().SpeedMultiplier(entity) * (blocking || aiming ? 0.45f : 1.0f) * (attackTimer > 0.0f ? 0.25f : 1.0f);
        bool running = wantRun && !blocking && !aiming;
        if (dodgeTimer > 0.0f) {
            m.speed = 7.5f;
            glm::vec3 v = dodgeDir * 7.5f;
            rb->velocity.x = v.x; rb->velocity.z = v.z;
        } else {
            if (glm::length(move) > 0.01f && strikeTimer <= 0.0f) {
                move = glm::normalize(move);
                target = (m.swimming ? P("swimSpeed") * (running ? 1.5f : 1.0f) : running ? P("runSpeed") : P("walkSpeed")) * speedMul;
                if (gliding) target = 9.0f;
                float want = YawOf(move);
                float turn = rb->grounded || m.swimming ? 12.0f : gliding ? 2.5f : 5.0f;
                if (!aiming) facing += Wrap180(want - facing) * std::min(1.0f, turn * dt);
            } else if (gliding) target = 7.0f;
            if (aiming || (castTimer > 0.0f && K.attack != 0)) facing += Wrap180(camYaw - facing) * std::min(1.0f, 15.0f * dt);
            float accel = rb->grounded || m.swimming ? 10.0f : gliding ? 1.5f : 2.5f;
            m.speed += (target - m.speed) * std::min(1.0f, accel * dt);
            glm::vec3 dir = YawForward(facing);
            rb->velocity.x = dir.x * m.speed;
            rb->velocity.z = dir.z * m.speed;
        }
        if (gliding) {
            rb->velocity.y = std::max(rb->velocity.y, -2.2f);
            Environment env = w.EffectiveEnvironment();   // updrafts would go here; the wind drifts the glider
            rb->velocity.x += env.windDirection.x * env.windStrength * 0.6f * dt;
            rb->velocity.z += env.windDirection.y * env.windStrength * 0.6f * dt;
        }
        tf.rotation = {0.0f, facing, 0.0f};

        // ---- jumping (jumps in the air from class / param)
        int jumps = std::max(PI("jumps"), K.jumps);
        m.coyote = rb->grounded ? 0.12f : m.coyote - dt;
        m.jumpBuffer = (!blocked && Input::KeyPressed(Key::Space) && !gliding) ? 0.15f : m.jumpBuffer - dt;
        if (m.swimming) {
            rb->velocity.y = (level - 1.4f - tf.position.y) * 4.0f;
            if (!blocked && Input::KeyDown(Key::Space)) rb->velocity.y = 2.0f;
        } else if (m.jumpBuffer > 0.0f && (m.coyote > 0.0f || m.jumpsUsed + 1 < jumps) && attackTimer <= 0.0f && !gliding) {
            rb->velocity.y = std::sqrt(2.0f * std::abs(w.gravity.y) * P("jumpHeight"));
            m.jumpBuffer = 0.0f; m.coyote = 0.0f; m.jumpsUsed++;
            m.airTime = 0.01f;
            Audio::Play("sounds/jump.wav", 0.3f);
        }

        if (!blocked && rb->grounded) TryEnterVehicle(w, entity);
        if (!entity.Get<TagComponent>().active) { UpdateGear(w); return; }   // got into a vehicle

        Entity breakable = (PB("canBreak") && rb->grounded && !blocked && attackTimer <= 0.0f) ? FindBreakable(w, entity, facing) : Entity();
        if (breakable && strikeTimer <= 0.0f && w.hudPrompt.empty()) w.hudPrompt = "E   Break";
        if (breakable && strikeTimer <= 0.0f && Input::KeyPressed(Key::E)) { strikeTimer = 0.7f; struck = false; strikeTarget = breakable; m.speed = 0; }
        if (strikeTimer > 0.0f) {
            strikeTimer -= dt;
            if (!struck && strikeTimer < 0.35f) {
                struck = true;
                if (strikeTarget.Valid()) w.Break(strikeTarget, tf.position + glm::vec3(0, 1.1f, 0), 7.0f);
            }
        }

        // ---- animation
        static const char* atk[3] = {"Attack1", "Attack2", "Attack3"};
        if (dodgeTimer > 0.0f) PlayAnim(entity, {"Dodge", "Jump"}, 1.0f, false);
        else if (abilityBusy > 0.0f) {}   // the ability plays its own animation
        else if (w.Doing(entity)) {}      // so does what it is doing (digging, sitting...)
        else if (strikeTimer > 0.0f) PlayAnim(entity, {PS("animStrike").c_str(), "Attack", "Punch"}, 1.0f, false);
        else if (attackTimer > 0.0f) PlayAnim(entity, {atk[combo], "Strike", "Attack"}, Stats().attackSpeed, false);
        else if (castTimer > 0.0f && K.attack != 1) PlayAnim(entity, {"Cast", "Strike"}, 1.0f, false);
        else if ((aiming || castTimer > 0.0f) && K.attack == 1) PlayAnim(entity, {"Bow", "Idle"});
        else if (blocking) PlayAnim(entity, {"Block", "Idle"});
        else if (gliding) PlayAnim(entity, {"Glide", "Fall"});
        else if (m.swimming) PlayAnim(entity, {PS("animSwim").c_str(), PS("animWalk").c_str()});
        else if (m.airTime > 0.35f && rb->velocity.y < -1.0f) PlayAnim(entity, {PS("animFall").c_str(), PS("animJump").c_str()});
        else if (m.airTime > 0.1f) PlayAnim(entity, {PS("animJump").c_str(), PS("animIdle").c_str()}, 1.0f, false);
        else if (m.landTimer > 0.0f && m.speed < 1.0f) PlayAnim(entity, {PS("animLand").c_str(), PS("animIdle").c_str()}, 1.0f, false);
        else if (m.speed > (P("walkSpeed") + P("runSpeed")) * 0.5f) PlayAnim(entity, {PS("animRun").c_str(), PS("animWalk").c_str()}, m.speed / std::max(P("runSpeed"), 0.1f));
        else if (m.speed > 0.4f) PlayAnim(entity, {PS("animWalk").c_str(), PS("animRun").c_str()}, m.speed / std::max(P("walkSpeed"), 0.1f));
        else PlayAnim(entity, {PS("animIdle").c_str(), "Idle", "Survey"});

        if (ownCamera) {
            float dist = aiming ? 2.2f : P("cameraDistance");
            if (aiming) rig.distance += (dist - rig.distance) * std::min(1.0f, 8.0f * dt);
            rig.Orbit(w, cam, entity, P("cameraHeight"), dt, P("mouseSensitivity"), 1.5f, 14.0f, aiming ? 0.7f : 0.45f);
        }
        w.game.crosshair = K.attack != 0 && locked ? "cross" : (hasWeapon ? w.game.crosshair : "");
        UpdateGear(w);
    }
    void UpdateGear(Scene& w) {
        bool hide = !entity.Get<TagComponent>().active;
        gearR.Hide(hide); gearL.Hide(hide);
        if (!glider.e.Valid() && gliding) glider.Set(w, "Glider");
        glider.Hide(!gliding || hide);
        if (gliding) glider.Follow(w, entity, "Chest", Off({0, 0.45f, 0}, {0, 0, 0}));
        const ClassStats& K = Stats();
        if (K.attack == 1) gearL.Follow(w, entity, "Hand.L", Off({0, -0.08f, 0}, {0, 90, 0}));
        else gearL.Follow(w, entity, "LowerArm.L", Off({0.1f, -0.12f, 0}, {0, 90, 0}, 0.8f));
        bool upright = K.attack == 2;   // staffs point up, blades point forward
        gearR.Follow(w, entity, "Hand.R", Off({0, -0.08f, 0}, upright ? glm::vec3(0, 0, 0) : glm::vec3(180, 0, 0), upright ? 0.9f : 1.0f));
    }
};
EMBER_BEHAVIOUR(ThirdPersonCharacter,
    BehaviourInfo("Hero (third person)", "Players",
                  "An open-world hero who can do everything: walk, run (Shift), jump (Space), swim, climb walls (W into a "
                  "wall + Space), glide (Space while falling), fight (left click combos, right click block, C dodge), "
                  "break things (E), drive cars and ride horses (F). Pick a class for stats and gear.", "person")
        .Class("class", "Class", 0, "Edit the classes (stats, attacks, weapons) in Game settings > Classes")
        .Bool("useClassScreen", "Class from the 'Choose your class' screen", true)
        .Bool("showGear", "Show weapons in hands", true)
        .Float("walkSpeed", "Walk speed", 2.4f, 0.5f, 10.0f, "Metres per second")
        .Float("runSpeed", "Run speed", 5.8f, 1.0f, 20.0f, "Metres per second while holding Shift")
        .Float("jumpHeight", "Jump height", 1.15f, 0.0f, 6.0f, "Metres")
        .Int("jumps", "Jumps in the air", 1, 1, 4, "2 = double jump")
        .Float("swimSpeed", "Swim speed", 2.0f, 0.5f, 8.0f)
        .Bool("canSwim", "Can swim", true)
        .Bool("canClimb", "Can climb", true)
        .Bool("canGlide", "Can glide", true)
        .Bool("canFight", "Can fight", true)
        .Bool("canBreak", "Can break walls (E)", true)
        .Bool("controlCamera", "Controls the camera", true, "Orbit camera with the mouse, wheel to zoom")
        .Float("cameraDistance", "Camera distance", 4.2f, 1.5f, 14.0f)
        .Float("cameraHeight", "Camera height", 1.55f, 0.5f, 4.0f)
        .Float("mouseSensitivity", "Mouse sensitivity", 0.12f, 0.02f, 0.5f)
        .Text("animIdle", "Idle animation", "Idle", kAnimTip)
        .Text("animWalk", "Walk animation", "Walk", kAnimTip)
        .Text("animRun", "Run animation", "Run", kAnimTip)
        .Text("animJump", "Jump animation", "Jump", kAnimTip)
        .Text("animFall", "Fall animation", "Fall", kAnimTip)
        .Text("animLand", "Land animation", "Land", kAnimTip)
        .Text("animSwim", "Swim animation", "Swim", kAnimTip)
        .Text("animStrike", "Break animation", "Strike", kAnimTip)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Player";
            SetupCharacter(e);
            e.GetOrAdd<HealthComponent>().onDeath = 0;
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))

class ThirdPersonController : public ThirdPersonCharacter {};
EMBER_BEHAVIOUR(ThirdPersonController, BehaviourInfo(*ScriptRegistry::Info("ThirdPersonCharacter")).Hidden())
class PlayerController3D : public ThirdPersonCharacter {};
EMBER_BEHAVIOUR(PlayerController3D, BehaviourInfo(*ScriptRegistry::Info("ThirdPersonCharacter")).Hidden())

// =================================================================== mount ===
// Horses (or any animal): F to get on, W to go (Shift to gallop), A/D to turn, Space to jump, F to get off.
class Mount : public Driveable {
public:
    Entity rider;
    std::string savedTag;
    float speed = 0.0f, yaw = 0.0f;
    CameraRig rig;
    void OnCreate() override { yaw = Transform().rotation.y; }
    void Enter(Entity d) override {
        rider = d;
        occupied = true;
        if (auto* sc = d.TryGet<ScriptComponent>()) for (auto& sl : sc->slots) if (sl.type == "ThirdPersonCharacter" || sl.type == "ThirdPersonController") sl.enabled = false;
        if (auto* rb = d.TryGet<RigidBodyComponent>()) { rb->type = BodyType::Kinematic; rb->velocity = glm::vec3(0.0f); }
        if (auto* bc = d.TryGet<BoxColliderComponent>()) { riderTrigger = bc->isTrigger; bc->isTrigger = true; }   // do not push the horse
        savedTag = entity.Get<TagComponent>().tag;
        d.Get<TagComponent>().tag = "Rider";
        entity.Get<TagComponent>().tag = "Player";
        rig = CameraRig();
        rig.distance = P("cameraDistance");
        Audio::Play("sounds/land.wav", 0.5f);
    }
    void Exit() {
        if (rider.Valid()) {
            glm::vec3 side = glm::cross(YawForward(yaw), glm::vec3(0, 1, 0));
            glm::vec3 out = Transform().position - side * 1.4f + glm::vec3(0, 0.3f, 0);
            float g;
            if (World().TerrainHeight(out.x, out.z, g)) out.y = std::max(out.y, g + 0.05f);
            rider.Transform().position = out;
            rider.Transform().rotation = {0.0f, yaw, 0.0f};
            if (auto* rb = rider.TryGet<RigidBodyComponent>()) { rb->type = BodyType::Dynamic; rb->velocity = glm::vec3(0.0f); }
            if (auto* bc = rider.TryGet<BoxColliderComponent>()) bc->isTrigger = riderTrigger;
            if (auto* sc = rider.TryGet<ScriptComponent>()) for (auto& sl : sc->slots) sl.enabled = true;
            rider.Get<TagComponent>().tag = "Player";
        }
        entity.Get<TagComponent>().tag = savedTag.empty() ? "Mount" : savedTag;
        rider = {};
        occupied = false;
    }
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        Scene& w = World();
        auto& tf = Transform();
        bool riding = occupied && rider.Valid();
        bool blocked = Blocked(w) || !riding;
        float throttle = blocked ? 0.0f : Input::AxisVertical();
        float turn = blocked ? 0.0f : -Input::AxisHorizontal();
        bool gallop = !blocked && Input::KeyDown(Key::LeftShift);
        float target = throttle > 0.1f ? (gallop ? P("gallopSpeed") : P("trotSpeed")) : throttle < -0.1f ? -1.2f : 0.0f;
        speed += (target - speed) * std::min(1.0f, (target > speed ? 1.6f : 3.0f) * dt);
        yaw += turn * P("turnSpeed") * dt * (0.4f + 0.6f * std::min(std::abs(speed) / 6.0f, 1.0f));
        glm::vec3 fwd = YawForward(yaw);
        rb->velocity.x = fwd.x * speed;
        rb->velocity.z = fwd.z * speed;
        if (!blocked && rb->grounded && Input::KeyPressed(Key::Space)) {
            rb->velocity.y = std::sqrt(2.0f * std::abs(w.gravity.y) * P("jumpHeight"));
            jumpTimer = 0.9f;
        }
        jumpTimer -= dt;
        tf.rotation = {0.0f, yaw, 0.0f};
        if (jumpTimer > 0.0f) PlayAnim(entity, {"Jump"}, 1.0f, false);
        else if (std::abs(speed) > P("trotSpeed") * 1.15f) PlayAnim(entity, {"Run", "Gallop", "Walk"}, std::abs(speed) / std::max(P("gallopSpeed"), 0.1f) * 1.1f);
        else if (std::abs(speed) > 0.3f) PlayAnim(entity, {"Walk", "Run"}, std::abs(speed) / std::max(P("trotSpeed"), 0.1f) * 1.6f);
        else PlayAnim(entity, {"Idle", "Survey"});
        if (riding) {
            glm::mat4 saddle;
            if (!w.BoneWorld(entity, "Body", saddle)) saddle = tf.Matrix() * glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.2f, 0));
            glm::vec3 seat = glm::vec3(saddle * glm::vec4(PV("seat"), 1.0f));
            rider.Transform().position = seat;
            rider.Transform().rotation = {0.0f, yaw, 0.0f};
            PlayAnim(rider, {"Ride", "Idle"}, 1.0f);
            for (const char* t : {"ThirdPersonCharacter", "ThirdPersonController"})
                if (auto* hero = FindBehaviour<ThirdPersonCharacter>(rider, t)) hero->UpdateGear(w);
            if (!Blocked(w) && Input::KeyPressed(Key::F) && std::abs(speed) < 3.0f) { Exit(); return; }
            if (std::abs(speed) < 3.0f && !Blocked(w)) w.hudPrompt = "F   Get off";
            if (Entity cam = OwnCamera(w)) rig.Chase(w, cam, entity, yaw, P("cameraHeight"), P("cameraDistance"), dt);
        }
    }
    float jumpTimer = 0.0f;
    bool riderTrigger = false;
    void OnDestroy() override { if (occupied) Exit(); }
};
EMBER_BEHAVIOUR(Mount,
    BehaviourInfo("Mount (horse)", "Vehicles",
                  "A horse or any animal the player can ride: F to get on, W to walk/trot, Shift to gallop, A/D to turn, "
                  "Space to jump, F to get off.", "horse")
        .Float("trotSpeed", "Trot speed", 6.5f, 1.0f, 20.0f)
        .Float("gallopSpeed", "Gallop speed", 14.0f, 2.0f, 40.0f)
        .Float("turnSpeed", "Turning", 110.0f, 20.0f, 300.0f)
        .Float("jumpHeight", "Jump height", 1.6f, 0.0f, 6.0f)
        .Vec3("seat", "Saddle position", {0.0f, -0.1f, 0.0f}, "Where the rider sits, relative to the body bone")
        .Float("cameraDistance", "Camera distance", 6.5f, 2.0f, 20.0f)
        .Float("cameraHeight", "Camera height", 2.2f, 0.5f, 6.0f)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Mount";
            auto& rb = e.GetOrAdd<RigidBodyComponent>();
            rb.type = BodyType::Dynamic; rb.mass = 8.0f; rb.friction = 0.0f; rb.freezeRotation = true; rb.stepHeight = 0.6f;
            auto& bc = e.GetOrAdd<BoxColliderComponent>();
            bc.halfExtents = {0.4f, 0.8f, 1.1f};
            bc.offset = {0, 0.85f, 0};
            if (e.Has<MeshRendererComponent>()) e.GetOrAdd<AnimatorComponent>();
        }))
