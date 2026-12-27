// Player characters for every genre + drivable vehicles. Each one also drives the main camera.
#include "Common.h"

using namespace ember;
using namespace ember::game;

#include "Movement.h"

// ============================================================ first person ===
class FirstPersonCharacter : public Script {
public:
    MoveState m;
    float yaw = 0.0f, pitch = 0.0f, bob = 0.0f;
    float low = 0.0f;          // 0 standing .. 1 crouched
    bool crouch = false;
    void OnCreate() override { yaw = Transform().rotation.y; }
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        Scene& w = World();
        auto& tf = Transform();
        bool blocked = Blocked(w);
        if (!blocked && Input::CursorLocked()) {
            glm::vec2 d = Input::MouseDelta();
            float s = P("mouseSensitivity");
            yaw -= d.x * s;
            pitch = glm::clamp(pitch - d.y * s, -88.0f, 88.0f);
        }
        if (w.game.lookSet) { yaw = w.game.look.x; pitch = w.game.look.y; w.game.lookSet = false; }   // a script turned the head
        if (PB("canCrouch")) {
            bool key = !blocked && (Input::KeyDown(Key::LeftControl) || Input::KeyDown('C'));
            bool tap = !blocked && (Input::KeyPressed(Key::LeftControl) || Input::KeyPressed('C'));
            if (PB("crouchToggle")) { if (tap) crouch = !crouch; } else crouch = key;
            low += ((crouch ? 1.0f : 0.0f) - low) * std::min(1.0f, 9.0f * dt);
            w.game.crouched = crouch;
        }
        float level;
        UpdateWaterAndLanding(w, entity, *rb, m, dt, PB("canSwim"), level);
        glm::vec3 fwd = YawForward(yaw), right = glm::cross(fwd, glm::vec3(0, 1, 0));
        glm::vec3 move = blocked ? glm::vec3(0.0f) : fwd * Input::AxisVertical() + right * Input::AxisHorizontal();
        bool running = !blocked && !crouch && Input::KeyDown(Key::LeftShift);
        float target = 0.0f;
        if (glm::length(move) > 0.01f) {
            move = glm::normalize(move);
            target = (running ? P("runSpeed") : P("walkSpeed") * (1.0f - 0.55f * low)) * World().SpeedMultiplier(entity);
        }
        float accel = rb->grounded || m.swimming ? 14.0f : 3.0f;
        glm::vec3 hv(rb->velocity.x, 0, rb->velocity.z);
        hv += (move * target - hv) * std::min(1.0f, accel * dt);
        rb->velocity.x = hv.x;
        rb->velocity.z = hv.z;
        tf.rotation = {0.0f, yaw, 0.0f};
        m.coyote = rb->grounded ? 0.12f : m.coyote - dt;
        m.jumpBuffer = (!blocked && Input::KeyPressed(Key::Space)) ? 0.15f : m.jumpBuffer - dt;
        if (m.swimming) {
            rb->velocity.y = (level - 1.5f - tf.position.y) * 4.0f;
            if (!blocked && Input::KeyDown(Key::Space)) rb->velocity.y = 2.5f;
        } else if (m.jumpBuffer > 0.0f && (m.coyote > 0.0f || m.jumpsUsed + 1 < PI("jumps"))) {
            rb->velocity.y = std::sqrt(2.0f * std::abs(w.gravity.y) * P("jumpHeight"));
            m.jumpBuffer = 0.0f; m.coyote = 0.0f; m.jumpsUsed++;
            Audio::Play("sounds/jump.wav", 0.25f);
        }
        if (!blocked && rb->grounded) TryEnterVehicle(w, entity);
        if (!entity.Get<TagComponent>().active) return;
        // camera at eye height with a little head bob
        float sp = glm::length(hv);
        if (rb->grounded && sp > 0.5f) bob += dt * sp * 1.9f;
        float bobAmt = PB("headBob") ? 0.035f * std::min(sp / 4.0f, 1.0f) : 0.0f;
        if (Entity cam = w.game.scriptCamera ? Entity() : OwnCamera(w)) {
            float eye = glm::mix(P("eyeHeight"), P("crouchHeight"), low);
            cam.Transform().position = tf.position + glm::vec3(0, eye + std::sin(bob * 2.0f) * bobAmt, 0) + right * std::cos(bob) * bobAmt;
            cam.Transform().rotation = {pitch, yaw, 0.0f};
        }
    }
};
EMBER_BEHAVIOUR(FirstPersonCharacter,
    BehaviourInfo("First-person character", "Players",
                  "Seen through the player's eyes: mouse to look, WASD to move, Shift to sprint, Space to jump, F to drive. "
                  "Add a Weapon behaviour to shoot.", "eye")
        .Float("walkSpeed", "Walk speed", 4.0f, 0.5f, 12.0f)
        .Float("runSpeed", "Sprint speed", 7.0f, 1.0f, 20.0f)
        .Float("jumpHeight", "Jump height", 1.1f, 0.0f, 6.0f)
        .Int("jumps", "Jumps in the air", 1, 1, 4)
        .Float("eyeHeight", "Eye height", 1.65f, 0.3f, 3.0f)
        .Float("mouseSensitivity", "Mouse sensitivity", 0.1f, 0.02f, 0.5f)
        .Bool("headBob", "Head bob", true)
        .Bool("canCrouch", "Can crouch (Ctrl or C)", false)
        .Bool("crouchToggle", "Press once to crouch", false)
        .Float("crouchHeight", "Eye height when crouched", 0.95f, 0.2f, 2.0f)
        .Bool("canSwim", "Can swim", true)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Player";
            SetupCharacter(e);
            e.GetOrAdd<HealthComponent>();
        }))

// ================================================================ top-down ===
class TopDownCharacter : public Script {
public:
    MoveState m;
    float facing = 0.0f;
    glm::vec3 camPos{0.0f};
    bool camInit = false;
    void OnCreate() override { facing = Transform().rotation.y; }
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        Scene& w = World();
        auto& tf = Transform();
        bool blocked = Blocked(w);
        float level;
        UpdateWaterAndLanding(w, entity, *rb, m, dt, true, level);
        // movement is relative to the screen (camera yaw)
        float camYaw = CameraRigged(w) && w.PrimaryCamera() ? w.PrimaryCamera().Transform().rotation.y : P("cameraYaw");
        glm::vec3 fwd = YawForward(camYaw), right = glm::cross(fwd, glm::vec3(0, 1, 0));
        glm::vec3 move = blocked ? glm::vec3(0.0f) : fwd * Input::AxisVertical() + right * Input::AxisHorizontal();
        bool running = !blocked && Input::KeyDown(Key::LeftShift);
        float target = 0.0f;
        if (glm::length(move) > 0.01f) { move = glm::normalize(move); target = (running ? P("runSpeed") : P("speed")) * World().SpeedMultiplier(entity); }
        m.speed += (target - m.speed) * std::min(1.0f, 12.0f * dt);
        glm::vec3 vel = glm::length(move) > 0.01f ? move * m.speed : YawForward(facing) * m.speed;
        rb->velocity.x = vel.x;
        rb->velocity.z = vel.z;
        // face the mouse (aiming) or the direction of travel
        Entity cam = w.PrimaryCamera();
        bool aimed = false;
        if (PB("faceMouse") && cam && !blocked) {
            glm::vec2 mp = Input::MousePosition();
            ImGuiLessAim(cam, mp, tf.position, aimed);
        }
        if (!aimed && glm::length(move) > 0.01f) facing += Wrap180(YawOf(move) - facing) * std::min(1.0f, 14.0f * dt);
        tf.rotation = {0.0f, facing, 0.0f};
        m.coyote = rb->grounded ? 0.12f : m.coyote - dt;
        if (!blocked && PB("canJump") && Input::KeyPressed(Key::Space) && m.coyote > 0.0f) {
            rb->velocity.y = std::sqrt(2.0f * std::abs(w.gravity.y) * 1.0f);
            m.coyote = 0.0f;
        }
        if (!blocked && rb->grounded) TryEnterVehicle(w, entity);
        if (!entity.Get<TagComponent>().active) return;
        if (m.speed > 3.5f) PlayAnim(entity, {"Run", "Walk"}, m.speed / std::max(P("runSpeed"), 0.1f));
        else if (m.speed > 0.4f) PlayAnim(entity, {"Walk", "Run"}, m.speed / std::max(P("speed"), 0.1f));
        else PlayAnim(entity, {"Idle", "Survey"});
        // camera: above and behind, looking down
        if (cam && !CameraRigged(w)) {
            float angle = glm::radians(P("cameraAngle"));
            float h = P("cameraHeight");
            glm::vec3 back = -YawForward(camYaw) * (h / std::tan(angle));
            glm::vec3 want = tf.position + glm::vec3(0, h, 0) + back;
            if (!camInit) { camPos = want; camInit = true; }
            camPos = glm::mix(camPos, want, Damp(8.0f, dt));
            cam.Transform().position = camPos;
            cam.Transform().rotation = {-P("cameraAngle"), camYaw, 0.0f};
        }
    }
    // Aim at the point under the mouse on the character's ground plane.
    void ImGuiLessAim(Entity cam, glm::vec2 mouse, const glm::vec3& pos, bool& aimed) {
        auto* cc = cam.TryGet<CameraComponent>();
        if (!cc) return;
        int w = 1, h = 1;
        if (!Input::WindowSize(w, h)) return;
        float aspect = (float)w / std::max(h, 1);
        glm::mat4 view = glm::inverse(glm::translate(glm::mat4(1.0f), cam.Transform().position) *
                                      glm::toMat4(glm::quat(glm::radians(cam.Transform().rotation))));
        glm::mat4 proj = cc->Projection(aspect);
        glm::vec2 ndc(mouse.x / w * 2.0f - 1.0f, 1.0f - mouse.y / h * 2.0f);
        glm::mat4 inv = glm::inverse(proj * view);
        glm::vec4 a = inv * glm::vec4(ndc, -1, 1), b = inv * glm::vec4(ndc, 1, 1);
        glm::vec3 o = glm::vec3(a) / a.w, d = glm::normalize(glm::vec3(b) / b.w - o);
        if (std::abs(d.y) < 1e-4f) return;
        float t = (pos.y + 1.0f - o.y) / d.y;
        if (t <= 0.0f) return;
        glm::vec3 hit = o + d * t;
        glm::vec3 to = hit - pos; to.y = 0.0f;
        if (glm::length(to) < 0.2f) return;
        facing = YawOf(to);
        aimed = true;
    }
};
EMBER_BEHAVIOUR(TopDownCharacter,
    BehaviourInfo("Top-down character", "Players",
                  "Seen from above (twin-stick / action RPG style): WASD moves, the character faces the mouse. "
                  "Add a Weapon to shoot where you point.", "arrows")
        .Float("speed", "Walk speed", 5.0f, 0.5f, 15.0f)
        .Float("runSpeed", "Run speed", 8.0f, 1.0f, 25.0f)
        .Bool("faceMouse", "Face the mouse", true)
        .Bool("canJump", "Can jump", false)
        .Float("cameraHeight", "Camera height", 14.0f, 3.0f, 60.0f)
        .Float("cameraAngle", "Camera angle", 58.0f, 25.0f, 89.0f, "90 = straight down")
        .Float("cameraYaw", "Camera direction", 0.0f, -180.0f, 180.0f)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Player";
            SetupCharacter(e);
            e.GetOrAdd<HealthComponent>();
        }))

// ============================================================== platformer ===
class PlatformerCharacter : public Script {
public:
    MoveState m;
    float facing = 1.0f;
    glm::vec3 camPos{0.0f};
    bool camInit = false;
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        Scene& w = World();
        auto& tf = Transform();
        bool blocked = Blocked(w);
        float x = blocked ? 0.0f : Input::AxisHorizontal();
        bool running = !blocked && Input::KeyDown(Key::LeftShift);
        float target = x * (running ? P("runSpeed") : P("speed")) * World().SpeedMultiplier(entity);
        float accel = rb->grounded ? 18.0f : 9.0f * P("airControl");
        rb->velocity.x += (target - rb->velocity.x) * std::min(1.0f, accel * dt);
        if (x != 0.0f) facing = x > 0.0f ? 1.0f : -1.0f;
        if (auto* sr = TryGet<SpriteRendererComponent>()) sr->flipX = facing < 0.0f;
        else tf.rotation.y += (Wrap180((facing > 0 ? -90.0f : 90.0f) - tf.rotation.y)) * std::min(1.0f, 15.0f * dt);
        if (rb->grounded) m.jumpsUsed = 0;
        m.coyote = rb->grounded ? 0.1f : m.coyote - dt;
        bool jumpKey = !blocked && (Input::KeyPressed(Key::Space) || Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up));
        m.jumpBuffer = jumpKey ? 0.15f : m.jumpBuffer - dt;
        if (m.jumpBuffer > 0.0f && (m.coyote > 0.0f || m.jumpsUsed + 1 < PI("jumps"))) {
            if (m.coyote <= 0.0f) m.jumpsUsed++;
            rb->velocity.y = std::sqrt(2.0f * std::abs(w.gravity.y) * rb->gravityScale * P("jumpHeight"));
            m.jumpBuffer = 0.0f; m.coyote = 0.0f;
            Audio::Play("sounds/jump.wav", 0.45f);
        }
        bool held = Input::KeyDown(Key::Space) || Input::KeyDown(Key::W) || Input::KeyDown(Key::Up);
        if (!rb->grounded && !held && rb->velocity.y > 0.0f) rb->velocity.y *= std::pow(0.0015f, dt);   // variable jump height
        if (!rb->grounded) PlayAnim(entity, {"Jump", "Fall", "Idle"});
        else if (std::abs(rb->velocity.x) > 0.5f) PlayAnim(entity, {std::abs(rb->velocity.x) > P("speed") * 1.1f ? "Run" : "Walk", "Walk"});
        else PlayAnim(entity, {"Idle"});
        if (Entity cam = OwnCamera(w); cam && PB("controlCamera")) {
            auto* cc = cam.TryGet<CameraComponent>();
            glm::vec3 want = tf.position + glm::vec3(facing * P("lookAhead"), P("cameraHeight"), 0.0f);
            want.z = cc && cc->orthographic ? cam.Transform().position.z : tf.position.z + P("cameraDistance");
            if (!camInit) { camPos = want; camInit = true; }
            camPos.x += (want.x - camPos.x) * Damp(6.0f, dt);
            camPos.y += (want.y - camPos.y) * Damp(4.0f, dt);
            camPos.z = want.z;
            cam.Transform().position = camPos;
            if (!(cc && cc->orthographic)) cam.Transform().rotation = {-6.0f, 0.0f, 0.0f};
        }
    }
};
EMBER_BEHAVIOUR(PlatformerCharacter,
    BehaviourInfo("Platformer character", "Players",
                  "Side-scrolling movement for 2D or 2.5D platformers: A/D to move, Space/W to jump (hold for higher), "
                  "double jump optional. The camera follows from the side.", "jump")
        .Float("speed", "Speed", 7.0f, 1.0f, 20.0f)
        .Float("runSpeed", "Run speed", 11.0f, 1.0f, 30.0f)
        .Float("jumpHeight", "Jump height", 3.2f, 0.5f, 12.0f)
        .Int("jumps", "Jumps (2 = double jump)", 2, 1, 4)
        .Float("airControl", "Air control", 0.8f, 0.0f, 1.0f)
        .Bool("controlCamera", "Controls the camera", true)
        .Float("cameraHeight", "Camera height", 1.5f, -5.0f, 10.0f)
        .Float("cameraDistance", "Camera distance (3D)", 14.0f, 3.0f, 60.0f)
        .Float("lookAhead", "Look ahead", 2.0f, 0.0f, 8.0f)
        .Setup([](Entity e) {
            e.Get<TagComponent>().tag = "Player";
            auto& rb = e.GetOrAdd<RigidBodyComponent>();
            rb.type = BodyType::Dynamic; rb.lockZ = true; rb.friction = 0.0f; rb.freezeRotation = true;
            if (!e.Has<BoxColliderComponent>()) e.Add<BoxColliderComponent>();
            e.GetOrAdd<HealthComponent>();
        }))

// ================================================================= vehicle ===
// Arcade car: W/S throttle & brake/reverse, A/D steer, Space handbrake (drift), F to get out.
class Vehicle : public Driveable {
public:
    Entity driver;
    std::string savedTag;
    float speed = 0.0f, steer = 0.0f, yaw = 0.0f, tilt = 0.0f, engineTimer = 0.0f;
    CameraRig rig;
    glm::vec3 lastPos{0.0f};
    bool solo = false;   // the player is the car from the start (racing games)
    void OnCreate() override {
        yaw = Transform().rotation.y; lastPos = Transform().position;
        if (PB("playerStarts")) {
            solo = true; occupied = true;
            entity.Get<TagComponent>().tag = "Player";
            rig.distance = P("cameraDistance");
        }
    }
    void Enter(Entity d) override {
        driver = d;
        occupied = true;
        d.Get<TagComponent>().active = false;   // hide the character while driving
        auto& tag = entity.Get<TagComponent>();
        savedTag = tag.tag;
        tag.tag = "Player";                      // the car is now the player (camera, map, pickups...)
        rig = CameraRig();
        rig.distance = P("cameraDistance");
        Audio::Play("sounds/land.wav", 0.4f);
    }
    void Exit() {
        if (!driver.Valid()) { occupied = false; return; }
        glm::vec3 side = glm::cross(YawForward(yaw), glm::vec3(0, 1, 0));
        glm::vec3 out = Transform().position + side * -2.2f + glm::vec3(0, 0.5f, 0);
        float g;
        if (World().TerrainHeight(out.x, out.z, g)) out.y = std::max(out.y, g + 0.1f);
        driver.Transform().position = out;
        driver.Get<TagComponent>().active = true;
        if (auto* rb = driver.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
        entity.Get<TagComponent>().tag = savedTag.empty() ? "Vehicle" : savedTag;
        driver = {};
        occupied = false;
    }
    void OnUpdate(float dt) override {
        auto* rb = TryGet<RigidBodyComponent>();
        if (!rb) return;
        Scene& w = World();
        auto& tf = Transform();
        bool driving = occupied && (driver.Valid() || solo);
        bool blocked = Blocked(w) || !driving;
        float throttle = blocked ? 0.0f : Input::AxisVertical();
        float steerIn = blocked ? 0.0f : -Input::AxisHorizontal();
        bool handbrake = !blocked && Input::KeyDown(Key::Space);
        float maxSpeed = P("maxSpeed") / 3.6f;   // km/h -> m/s
        // throttle / brake / reverse
        if (throttle > 0.0f) speed += P("acceleration") * throttle * dt * (speed < 0.0f ? 2.5f : 1.0f);
        else if (throttle < 0.0f) speed += P("acceleration") * throttle * dt * (speed > 0.0f ? 2.5f : 0.6f);
        else speed -= speed * std::min(1.0f, 0.6f * dt);
        if (handbrake) speed -= speed * std::min(1.0f, 1.8f * dt);
        speed = glm::clamp(speed, -maxSpeed * 0.35f, maxSpeed);
        // steering scales with speed; drifts with the handbrake
        steer += (steerIn - steer) * std::min(1.0f, 6.0f * dt);
        float turnRate = P("steering") * steer * glm::clamp(std::abs(speed) / 6.0f, 0.0f, 1.0f) * (speed >= 0.0f ? 1.0f : -1.0f);
        if (handbrake) turnRate *= 1.6f;
        if (rb->grounded || !PB("needsGround")) yaw += turnRate * dt;
        glm::vec3 fwd = YawForward(yaw);
        glm::vec3 hv(rb->velocity.x, 0.0f, rb->velocity.z);
        float grip = handbrake ? 1.2f : P("grip");
        glm::vec3 wantV = fwd * speed;
        hv += (wantV - hv) * std::min(1.0f, grip * dt);
        if (rb->grounded || !PB("needsGround")) { rb->velocity.x = hv.x; rb->velocity.z = hv.z; }
        // cosmetic body roll
        tilt += (-steer * std::min(std::abs(speed) / maxSpeed, 1.0f) * 6.0f - tilt) * std::min(1.0f, 5.0f * dt);
        tf.rotation = {0.0f, yaw, tilt};
        // skid smoke when drifting fast
        glm::vec3 side = glm::cross(fwd, glm::vec3(0, 1, 0));
        if (std::abs(glm::dot(hv, side)) > 4.0f && rb->grounded) {
            engineTimer -= dt;
            if (engineTimer <= 0.0f) { w.SpawnEffect("Dust", tf.position - fwd * 1.5f, 0.6f); engineTimer = 0.08f; }
        }
        if (driving) {
            if (!solo && !Blocked(w) && Input::KeyPressed(Key::F) && std::abs(speed) < 4.0f) { Exit(); return; }
            if (!solo && std::abs(speed) < 4.0f && !Blocked(w)) w.hudPrompt = "F   Get out";
            if (Entity cam = OwnCamera(w)) rig.Chase(w, cam, entity, yaw, P("cameraHeight"), P("cameraDistance"), dt);
        }
        lastPos = tf.position;
    }
    void OnCollision(Entity other) override {
        float sp = std::abs(speed);
        if (sp < 6.0f) return;
        if (other.Has<HealthComponent>()) World().Damage(other, sp * P("impactDamage"), Transform().position);
        else if (other.Has<DestructibleComponent>()) World().Break(other, Transform().position, sp * 0.5f);
        if (!other.Has<RigidBodyComponent>() || other.Get<RigidBodyComponent>().type == BodyType::Static) {
            World().Shake(std::min(0.6f, sp * 0.03f));
            speed *= 0.35f;
        }
    }
    void OnDestroy() override { if (occupied) Exit(); }
};
EMBER_BEHAVIOUR(Vehicle,
    BehaviourInfo("Vehicle (car)", "Vehicles",
                  "A car anyone can drive: walk up to it and press F. W/S accelerate and brake, A/D steer, Space handbrake "
                  "(drift). Hitting things at speed breaks or hurts them.", "car")
        .Float("maxSpeed", "Top speed (km/h)", 140.0f, 10.0f, 400.0f)
        .Float("acceleration", "Acceleration", 9.0f, 1.0f, 40.0f)
        .Float("steering", "Steering", 75.0f, 10.0f, 200.0f, "Degrees per second at full lock")
        .Float("grip", "Grip", 6.0f, 0.5f, 20.0f, "Low = slides more")
        .Float("impactDamage", "Impact damage", 3.0f, 0.0f, 20.0f)
        .Bool("needsGround", "Needs ground to steer", true)
        .Bool("playerStarts", "Player starts driving it", false, "For racing games: no character, the car is the player")
        .Float("cameraDistance", "Camera distance", 7.5f, 3.0f, 20.0f)
        .Float("cameraHeight", "Camera height", 1.6f, 0.5f, 5.0f)
        .Setup([](Entity e) {
            if (e.Get<TagComponent>().tag.empty() || e.Get<TagComponent>().tag == "Player") e.Get<TagComponent>().tag = "Vehicle";
            auto& rb = e.GetOrAdd<RigidBodyComponent>();
            rb.type = BodyType::Dynamic; rb.mass = 12.0f; rb.friction = 0.1f; rb.freezeRotation = true; rb.stepHeight = 0.35f;
            rb.buoyancy = 0.6f;
            auto& bc = e.GetOrAdd<BoxColliderComponent>();
            bc.halfExtents = {0.95f, 0.55f, 2.1f};
            bc.offset = {0, 0.6f, 0};
        }))

// ============================================================== camera rig ===
// The view on its own (3.5): put it on the camera and pick how it looks at its target (the player by default). Any
// character or vehicle then only moves - and moves relative to this view - so a platformer can have a top-down view,
// a hero an isometric one, and so on.
class CameraView : public Script {
public:
    CameraRig rig;
    glm::vec3 pos{0.0f};
    float pitch = 0.0f, yawOffset = 0.0f;
    bool init = false;
    void OnUpdate(float dt) override {
        Scene& w = World();
        Entity target = PS("target").empty() ? w.Player() : w.FindByName(PS("target"));
        if (!target) return;
        auto& cam = Transform();
        glm::vec3 tp = target.Transform().position;
        float dist = P("distance"), height = P("height"), angle = P("angle"), yaw = P("yaw");
        int mode = PI("mode");
        if (mode == 0 || mode == 1) {   // behind / over the shoulder: orbit with the mouse, pulls in at walls
            rig.Orbit(w, entity, target, height, dt, P("mouseSensitivity"), 1.2f, std::max(dist * 2.0f, 4.0f), mode == 1 ? 0.75f : 0.0f);
            if (!init) { rig.distance = dist; init = true; }
            return;
        }
        if (mode == 5) {   // through the target's eyes
            if (!w.game.choice.open && !w.game.bag.open && !w.InDialog() && Input::CursorLocked()) pitch = glm::clamp(pitch - Input::MouseDelta().y * P("mouseSensitivity"), -80.0f, 80.0f);
            cam.position = tp + glm::vec3(0, height, 0);
            cam.rotation = {pitch, target.Transform().rotation.y, 0.0f};
            return;
        }
        glm::vec3 want;
        glm::vec3 rot;
        if (mode == 2 || mode == 3) {   // top-down / isometric: from above at an angle
            float a = glm::radians(std::clamp(angle, 5.0f, 89.0f));
            glm::vec3 back = -YawForward(yaw) * (dist * std::cos(a));
            want = tp + glm::vec3(0, height * 0.5f + dist * std::sin(a), 0) + back;
            rot = {-angle, yaw, 0.0f};
        } else if (mode == 4) {   // side view (2D games)
            want = tp + glm::vec3(0, height, dist);
            rot = {-angle * 0.2f, 0.0f, 0.0f};
        } else {   // fixed: stays where it is, turns to look at the target
            want = init ? pos : cam.position;
            glm::vec3 d = tp + glm::vec3(0, height * 0.5f, 0) - want;
            rot = {glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)))), YawOf(d), 0.0f};
        }
        if (!init) { pos = want; init = true; }
        pos = glm::mix(pos, want, Damp(P("follow"), dt));
        cam.position = pos;
        cam.rotation = rot;
    }
};
EMBER_BEHAVIOUR(CameraView,
    BehaviourInfo("Camera rig", "Cameras",
                  "Put it on the camera to choose the view yourself: behind, over the shoulder, top-down, isometric, side view, "
                  "through the eyes or fixed. Characters and vehicles then leave the camera alone and move relative to it.", "video")
        .Choice("mode", "View", "Behind (mouse orbits)|Over the shoulder|Top-down|Isometric|Side view (2D)|Through the eyes|Fixed (turns to look)", 0)
        .Text("target", "Target", "", "Empty = the player")
        .Float("distance", "Distance", 6.0f, 0.5f, 100.0f)
        .Float("height", "Height", 1.6f, 0.0f, 50.0f)
        .Float("angle", "Angle", 55.0f, 5.0f, 89.0f, "Top-down and isometric: how steeply it looks down")
        .Float("yaw", "Turn", 0.0f, -180.0f, 180.0f, "Top-down and isometric: which way is up on screen (isometric: 45)")
        .Float("follow", "Follow speed", 8.0f, 0.5f, 30.0f)
        .Float("mouseSensitivity", "Mouse sensitivity", 0.12f, 0.02f, 0.5f))

// ============================================================ legacy names ===
// Scenes made with 1.x / 2.x keep working; these are hidden from the picker.

class OrbitCamera : public Script {
public:
    CameraRig rig;
    void OnUpdate(float dt) override {
        Entity target = World().Player();
        if (!target) return;
        rig.Orbit(World(), entity, target, 1.55f, dt, 0.12f, 1.5f, 12.0f);
    }
};
EMBER_BEHAVIOUR(OrbitCamera, BehaviourInfo("Orbit camera", "Cameras", "Orbits around the player with the mouse.").Hidden())

class PlayerController2D : public PlatformerCharacter {};
EMBER_BEHAVIOUR(PlayerController2D, BehaviourInfo(*ScriptRegistry::Info("PlatformerCharacter")).Hidden())


// The 2.x demos put follow scripts on the camera; the new characters drive the camera themselves.
class CameraFollow : public Script {};
EMBER_BEHAVIOUR(CameraFollow, BehaviourInfo("Camera follow (legacy)", "Cameras", "Kept for old scenes.").Hidden())
class CameraFollow2D : public Script {};
EMBER_BEHAVIOUR(CameraFollow2D, BehaviourInfo("Camera follow 2D (legacy)", "Cameras", "Kept for old scenes.").Hidden())
