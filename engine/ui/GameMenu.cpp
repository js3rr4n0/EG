#include "ember/ui/GameMenu.h"
#include "ember/Scene.h"
#include "ember/GameText.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace ember::ui {

static ImU32 Col(const glm::vec4& c, float a = 1.0f) {
    return IM_COL32((int)(glm::clamp(c.r, 0.0f, 1.0f) * 255), (int)(glm::clamp(c.g, 0.0f, 1.0f) * 255), (int)(glm::clamp(c.b, 0.0f, 1.0f) * 255),
                    (int)(glm::clamp(c.a * a, 0.0f, 1.0f) * 255));
}

int GameMenu(const Scene& scene, bool title, MenuState& st, ImFont* text, ImFont* titleFont, ImVec2 o, ImVec2 size, float dt, bool interactive,
             ImDrawList* target) {
    const auto& m = scene.menus;
    const auto& buttons = title ? m.titleButtons : m.pauseButtons;
    if (!text) text = ImGui::GetFont();
    if (!titleFont) titleFont = text;
    st.time += dt;
    ImDrawList* dl = target ? target : ImGui::GetForegroundDrawList();
    dl->PushClipRect(o, {o.x + size.x, o.y + size.y}, true);
    float W = size.x, H = size.y;
    float sc = std::max(0.35f, std::min(1.4f, H / 900.0f));
    float fade = std::min(1.0f, st.time * 3.0f);
    // darken the world, a little more where the buttons are
    dl->AddRectFilled(o, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, (int)(255 * m.dim * fade)));
    if (m.layout == 1 || m.layout == 2)
        dl->AddRectFilledMultiColor(o, {o.x + W * 0.55f, o.y + H}, IM_COL32(0, 0, 0, (int)(150 * fade)), IM_COL32(0, 0, 0, 0),
                                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, (int)(150 * fade)));
    if (m.layout == 3)
        dl->AddRectFilledMultiColor({o.x + W * 0.45f, o.y}, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, (int)(150 * fade)),
                                    IM_COL32(0, 0, 0, (int)(150 * fade)), IM_COL32(0, 0, 0, 0));
    std::string head = GT(title ? (m.title.empty() ? scene.name : m.title) : m.pauseTitle);
    std::string sub = GT(title ? m.subtitle : std::string());
    float tsz = (title ? m.titleSize : m.titleSize * 0.6f) * sc;
    ImVec2 hs = titleFont->CalcTextSizeA(tsz, FLT_MAX, 0.0f, head.c_str());
    float bsz = 26.0f * sc, bh = 52.0f * sc, bw = 320.0f * sc;
    float blockH = hs.y + (sub.empty() ? 0.0f : 40.0f * sc) + 40.0f * sc + buttons.size() * bh;
    float x, y;
    bool centred = m.layout == 0;
    switch (m.layout) {
        case 1: x = o.x + W * 0.08f; y = o.y + (H - blockH) * 0.5f; break;
        case 2: x = o.x + W * 0.07f; y = o.y + H - blockH - H * 0.1f; break;
        case 3: x = o.x + W * 0.92f - std::max(bw, hs.x); y = o.y + (H - blockH) * 0.5f; break;
        default: x = o.x + W * 0.5f; y = o.y + (H - blockH) * 0.45f; break;
    }
    auto textAt = [&](ImFont* f, float s, float px, float py, ImU32 c, const std::string& t, bool centre) {
        ImVec2 ts = f->CalcTextSizeA(s, FLT_MAX, 0.0f, t.c_str());
        float tx = centre ? px - ts.x * 0.5f : px;
        dl->AddText(f, s, {tx + 2 * sc, py + 2 * sc}, IM_COL32(0, 0, 0, (int)(150 * fade)), t.c_str());
        dl->AddText(f, s, {tx, py}, c, t.c_str());
        return ts;
    };
    textAt(titleFont, tsz, x, y, Col(m.accent, fade), head, centred);
    y += hs.y + 8 * sc;
    if (!sub.empty()) { textAt(text, 24.0f * sc, x, y, Col(m.textColor, 0.85f * fade), sub, centred); y += 40.0f * sc; }
    y += 32.0f * sc;
    // buttons: keyboard (up / down / enter), mouse hover + click
    int chosen = -1;
    int n = (int)buttons.size();
    if (n > 0) st.selected = glm::clamp(st.selected, 0, n - 1);
    if (interactive && n > 0) {
        // keyboard or gamepad (d-pad / left stick, A)
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_S) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown)) st.selected = (st.selected + 1) % n;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp)) st.selected = (st.selected + n - 1) % n;
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter) || ImGui::IsKeyPressed(ImGuiKey_Space) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown)) chosen = st.selected;
    }
    ImVec2 mouse = ImGui::GetIO().MousePos;
    for (int i = 0; i < n; ++i) {
        std::string label = GT(buttons[i].label);   // "Resume", "Save"... in the game's language
        ImVec2 ls = text->CalcTextSizeA(bsz, FLT_MAX, 0.0f, label.c_str());
        float w = std::max(bw, ls.x + 60 * sc);
        float bx = centred ? x - w * 0.5f : (m.layout == 3 ? x + std::max(bw, hs.x) - w : x);
        ImVec2 a(bx, y + i * bh), b(bx + w, y + i * bh + bh - 10 * sc);
        bool hover = interactive && mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
        if (hover && (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f)) st.selected = i;
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) chosen = i;
        bool sel = i == st.selected;
        float pulse = sel ? 0.75f + 0.25f * std::sin(st.time * 4.0f) : 0.0f;
        ImU32 accent = Col(m.accent, fade), dark = IM_COL32(0, 0, 0, (int)(140 * fade));
        switch (m.buttonStyle) {
            case 1:   // boxes
                dl->AddRectFilled(a, b, sel ? Col(m.accent, 0.9f * fade) : dark, 4.0f * sc);
                dl->AddRect(a, b, sel ? accent : Col(m.textColor, 0.35f * fade), 4.0f * sc, 0, 1.5f);
                break;
            case 2:   // underline
                if (sel) dl->AddRectFilled({a.x, b.y - 3 * sc}, {a.x + (b.x - a.x) * (0.4f + 0.6f * pulse), b.y}, accent);
                break;
            case 3:   // pills
                dl->AddRectFilled(a, b, sel ? Col(m.accent, 0.9f * fade) : dark, (b.y - a.y) * 0.5f);
                break;
            default:   // plain text with a marker
                if (sel) dl->AddTriangleFilled({a.x - 18 * sc, (a.y + b.y) * 0.5f - 7 * sc}, {a.x - 18 * sc, (a.y + b.y) * 0.5f + 7 * sc},
                                               {a.x - 6 * sc, (a.y + b.y) * 0.5f}, accent);
                break;
        }
        bool onFill = sel && (m.buttonStyle == 1 || m.buttonStyle == 3);
        ImU32 tc = onFill ? IM_COL32(20, 16, 10, (int)(255 * fade)) : sel ? accent : Col(m.textColor, 0.9f * fade);
        float tx = (m.buttonStyle == 0 || m.buttonStyle == 2) && !centred ? a.x : (a.x + b.x) * 0.5f - ls.x * 0.5f;
        dl->AddText(text, bsz, {tx, (a.y + b.y) * 0.5f - ls.y * 0.5f}, tc, label.c_str());
    }
    dl->PopClipRect();
    return chosen;
}

} // namespace ember::ui
