// Animation tester: drive the selected character with W A S D right in the editor (no need to press Play),
// watch idle -> walk -> run blend, see it from first person, third person, the side or the front, and get told when
// a clip does not loop cleanly or when the feet would slide at the speed you chose.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <glm/gtc/quaternion.hpp>
#include <cmath>

namespace editor {

// How far the bones jump between the last and the first frame (cm), and how fast the clip walks by itself (m/s).
static void AnalyseClip(Model* m, int clip, float scale, float& loopJumpCm, float& naturalSpeed) {
    loopJumpCm = 0.0f;
    naturalSpeed = 0.0f;
    if (!m || clip < 0 || clip >= (int)m->clips.size()) return;
    float dur = m->clips[clip].duration;
    if (dur <= 0.0f) return;
    Pose a, b;
    m->Sample(clip, 0.0f, false, a);
    m->Sample(clip, dur, false, b);
    int root = m->rootMotionNode;
    if (root >= 0) {   // root motion over one cycle tells the speed the steps were made for
        glm::vec3 d = b.t[root] - a.t[root];
        naturalSpeed = glm::length(glm::vec2(d.x, d.z)) * scale / dur;
        b.t[root].x = a.t[root].x;   // compare the pose without the travel
        b.t[root].z = a.t[root].z;
    }
    std::vector<glm::mat4> ga, gb;
    m->NodeGlobals(a, ga);
    m->NodeGlobals(b, gb);
    float worst = 0.0f;
    for (size_t i = 0; i < ga.size() && i < gb.size(); ++i) worst = std::max(worst, glm::length(glm::vec3(ga[i][3]) - glm::vec3(gb[i][3])));
    loopJumpCm = worst * scale * 100.0f;
}

void Editor::StartTestDrive(Entity e) {
    if (!e) return;
    m_td = TestDrive();
    m_td.active = true;
    m_td.id = e.ID();
    m_td.startPos = e.Transform().position;
    m_td.startRot = e.Transform().rotation;
    m_td.yaw = e.Transform().rotation.y;
    m_td.camYaw = m_td.yaw;
    if (auto* an = e.TryGet<AnimatorComponent>()) m_td.startClip = an->clip;
    m_td.savedCam = m_camera;
    m_previewAnimation = true;
    if (Model* m = e.Has<MeshRendererComponent>() ? Assets::GetModel(e.Get<MeshRendererComponent>().mesh) : nullptr) {
        auto pick = [&](std::initializer_list<const char*> names, std::string& out) {
            for (const char* n : names) if (m->FindClip(n) >= 0) { out = m->clips[m->FindClip(n)].name; return; }
        };
        pick({"Idle", "idle", "Stand"}, m_td.idle);
        pick({"Walk", "walk"}, m_td.walk);
        pick({"Run", "run", "Jog", "Sprint"}, m_td.run);
    }
}

void Editor::StopTestDrive() {
    if (!m_td.active) return;
    if (Entity e = m_scene->FindByID(m_td.id)) {
        e.Transform().position = m_td.startPos;
        e.Transform().rotation = m_td.startRot;
        if (auto* an = e.TryGet<AnimatorComponent>()) { an->clip = m_td.startClip; an->speed = 1.0f; an->loop = true; }
    }
    m_camera = m_td.savedCam;
    m_td.active = false;
}

void Editor::UpdateTestDrive(float dt) {
    if (!m_td.active) return;
    Entity e = m_scene->FindByID(m_td.id);
    if (!e || m_state != State::Edit) { m_td.active = false; return; }
    auto& t = e.Transform();
    auto* an = e.TryGet<AnimatorComponent>();
    bool keys = m_viewportHovered || m_viewportFocused;
    bool fwd = keys && (ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow));
    bool back = keys && (ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow));
    bool left = keys && (ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow));
    bool right = keys && (ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow));
    bool run = keys && ImGui::GetIO().KeyShift;
    float want = fwd ? (run ? m_td.runSpeed : m_td.walkSpeed) : back ? -m_td.walkSpeed * 0.6f : 0.0f;
    if (m_td.forceSpeed >= 0.0f && !fwd && !back) want = m_td.forceSpeed;
    m_td.speed += (want - m_td.speed) * (1.0f - std::exp(-dt * 4.0f));
    if (left) m_td.yaw += 120.0f * dt;
    if (right) m_td.yaw -= 120.0f * dt;
    float sp = std::abs(m_td.speed);
    // which clip, and how fast it plays so the feet match the ground speed
    if (an) {
        std::string clip;
        float rate = 1.0f;
        float mid = (m_td.walkSpeed + m_td.runSpeed) * 0.5f;
        if (sp < 0.12f || m_td.walk.empty()) clip = m_td.idle;
        else if (sp < mid || m_td.run.empty()) { clip = m_td.walk; rate = m_td.matchFeet ? sp / std::max(m_td.walkSpeed, 0.1f) : 1.0f; }
        else { clip = m_td.run; rate = m_td.matchFeet ? sp / std::max(m_td.runSpeed, 0.1f) : 1.0f; }
        if (!clip.empty()) { an->clip = clip; an->loop = true; an->speed = std::max(0.05f, rate) * m_td.playback; an->playing = true; }
        m_td.current = clip;
    }
    glm::vec3 forward(-std::sin(glm::radians(m_td.yaw)), 0.0f, -std::cos(glm::radians(m_td.yaw)));
    if (m_td.moveForReal) t.position += forward * m_td.speed * dt;
    float g;
    if (m_td.moveForReal && m_scene->TerrainHeight(t.position.x, t.position.z, g)) t.position.y = g;
    t.rotation.y = m_td.yaw;
    m_td.distance += sp * dt;
    // camera
    float scaleY = std::abs(t.scale.y);
    float head = 1.65f * scaleY;
    if (Model* m = e.Has<MeshRendererComponent>() ? Assets::GetModel(e.Get<MeshRendererComponent>().mesh) : nullptr)
        head = std::max(0.3f, m->boundsMax.y * 0.92f) * scaleY;
    m_td.camYaw += (m_td.yaw - m_td.camYaw) * (1.0f - std::exp(-dt * 3.0f));
    float viewYaw = m_td.camYaw + (m_td.view == 2 ? 90.0f : m_td.view == 3 ? 180.0f : 0.0f) + m_td.orbit;
    glm::vec3 vf(-std::sin(glm::radians(viewYaw)), 0.0f, -std::cos(glm::radians(viewYaw)));
    glm::vec3 focus = t.position + glm::vec3(0.0f, head * 0.6f, 0.0f);
    if (m_td.view == 0) {   // first person: from the eyes
        m_camera.position = t.position + glm::vec3(0.0f, head * 0.97f, 0.0f) + forward * 0.15f * scaleY;
        m_camera.yaw = -m_td.yaw;
        m_camera.pitch = -8.0f;
    } else {
        float dist = m_td.zoom * std::max(scaleY, 0.3f);
        m_camera.position = focus - vf * dist + glm::vec3(0.0f, dist * 0.25f, 0.0f);
        glm::vec3 d = glm::normalize(focus - m_camera.position);
        m_camera.yaw = glm::degrees(std::atan2(d.x, -d.z));
        m_camera.pitch = glm::degrees(std::asin(glm::clamp(d.y, -1.0f, 1.0f)));
    }
    if (m_viewportHovered && ImGui::GetIO().MouseWheel != 0.0f) m_td.zoom = glm::clamp(m_td.zoom * (1.0f - ImGui::GetIO().MouseWheel * 0.1f), 1.0f, 20.0f);
    if (m_viewportHovered && ImGui::IsMouseDown(ImGuiMouseButton_Right)) m_td.orbit += ImGui::GetIO().MouseDelta.x * 0.3f;
}

void Editor::DrawAnimationTester(Entity e, Model* model) {
    ImGui::SeparatorText(T("Test drive"));
    if (!m_td.active) {
        ImGui::TextWrapped("%s", T("Drive this character with W A S D (Shift runs) without pressing Play: watch how idle, walk and run blend, "
                                   "whether a clip loops cleanly and whether the feet slide."));
        ImGui::BeginDisabled(m_state != State::Edit);
        if (ImGui::Button((std::string(ICON_PLAY "  ") + T("Start the test drive")).c_str(), {-1, 34})) StartTestDrive(e);
        ImGui::EndDisabled();
        return;
    }
    if (ImGui::Button((std::string(ICON_STOP "  ") + T("Stop (puts it back)")).c_str(), {-1, 30})) { StopTestDrive(); return; }
    ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.7f, 1.0f), T("W / S  forward / back   A / D  turn   Shift  run   right mouse  orbit   wheel  zoom"));
    const char* views[] = {T("First person"), T("Third person"), T("Side"), T("Front")};
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        bool on = m_td.view == i;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button(views[i])) { m_td.view = i; m_td.orbit = 0.0f; }
        if (on) ImGui::PopStyleColor();
    }
    auto clipCombo = [&](const char* label, std::string& v) {
        if (ImGui::BeginCombo(label, v.empty() ? T("(none)") : v.c_str())) {
            if (ImGui::Selectable(T("(none)"), v.empty())) v.clear();
            for (auto& c : model->clips) if (ImGui::Selectable(c.name.c_str(), c.name == v)) v = c.name;
            ImGui::EndCombo();
        }
    };
    ImGui::PushItemWidth(170.0f);
    clipCombo(T("Standing"), m_td.idle);
    ImGui::SameLine();
    clipCombo(T("Walking"), m_td.walk);
    ImGui::SameLine();
    clipCombo(T("Running"), m_td.run);
    ImGui::SliderFloat(T("Walk speed"), &m_td.walkSpeed, 0.3f, 4.0f, "%.1f m/s");
    ImGui::SameLine();
    ImGui::SliderFloat(T("Run speed"), &m_td.runSpeed, 1.0f, 12.0f, "%.1f m/s");
    ImGui::SliderFloat(T("Playback"), &m_td.playback, 0.1f, 2.0f, "x%.2f");
    ImGui::SameLine();
    bool hold = m_td.forceSpeed >= 0.0f;
    if (ImGui::Checkbox(T("Hold a speed"), &hold)) m_td.forceSpeed = hold ? m_td.walkSpeed : -1.0f;
    if (hold) { ImGui::SameLine(); ImGui::SliderFloat("##hold", &m_td.forceSpeed, 0.0f, m_td.runSpeed * 1.2f, "%.1f m/s"); }
    ImGui::PopItemWidth();
    ImGui::Checkbox(T("Move for real"), &m_td.moveForReal);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Off: walks on the spot, like on a treadmill."));
    ImGui::SameLine();
    ImGui::Checkbox(T("Feet follow the speed"), &m_td.matchFeet);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Plays walk / run faster or slower to match the speed, so the feet do not slide."));
    ImGui::Text("%s: %.1f m/s   %s: %s   %s: %.0f m", T("Speed"), std::abs(m_td.speed), T("Clip"), m_td.current.c_str(), T("Walked"), m_td.distance);
    // checks for the clips in use
    float scale = std::abs(e.Transform().scale.y);
    auto report = [&](const std::string& name, float wantSpeed) {
        if (name.empty()) return;
        int c = model->FindClip(name);
        float jump, natural;
        AnalyseClip(model, c, scale, jump, natural);
        ImGui::BulletText("%s", name.c_str());
        ImGui::SameLine();
        if (jump < 2.5f) ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.55f, 1.0f), "%s  %s", ICON_CHECK, T("loops cleanly"));
        else ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), T("%s  jumps %.0f cm at the loop: raise \"Blend time\" or fix the last frame in Blender"),
                                ICON_TRIANGLE_EXCLAMATION, jump);
        if (wantSpeed > 0.0f && natural > 0.05f) {
            float ratio = wantSpeed / natural;
            ImGui::SameLine();
            if (std::abs(ratio - 1.0f) < 0.15f || m_td.matchFeet) ImGui::TextDisabled(T("steps fit %.1f m/s"), natural);
            else {
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), T("made for %.1f m/s: the feet slide"), natural);
                ImGui::SameLine();
                if (ImGui::SmallButton((std::string(T("Use")) + "##" + name).c_str())) {
                    if (name == m_td.walk) m_td.walkSpeed = natural; else m_td.runSpeed = natural;
                }
            }
        }
    };
    report(m_td.idle, 0.0f);
    report(m_td.walk, m_td.walkSpeed);
    report(m_td.run, m_td.runSpeed);
}

} // namespace editor
