#include "ember/ui/GameHud.h"
#include "ember/Scene.h"
#include "ember/Assets.h"
#include "ember/GameText.h"
#include "ember/Script.h"
#include "ember/Window.h"
#include "ember/Core.h"
#include <filesystem>
#include <map>
#include <memory>
#include <glad/gl.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_opengl3.h>

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <cctype>
#include <glm/glm.hpp>

namespace ember { int KeyFromName(std::string k); }   // engine/src/Gameplay.cpp
namespace ember::ui {

static const ImU32 kGold = IM_COL32(240, 205, 130, 255);
static const ImU32 kWhite = IM_COL32(240, 240, 240, 240);

// Every text the HUD draws or measures goes through GT (the game's language, GameText.h).
static void Text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const char* t, bool shadow = true) {
    t = GT(t);
    if (shadow) dl->AddText(f, size, {p.x + 1.5f, p.y + 1.5f}, IM_COL32(0, 0, 0, (col >> 24) * 160 / 255), t);
    dl->AddText(f, size, p, col, t);
}
static ImVec2 Measure(ImFont* f, float size, const char* t) { return f->CalcTextSizeA(size, FLT_MAX, 0.0f, GT(t)); }
static void AddT(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const char* t, const char* = nullptr, float wrap = 0.0f) {
    dl->AddText(f, size, p, col, GT(t), nullptr, wrap);
}

static float CameraYaw(Scene& s) {
    if (Entity c = s.ActiveCinematic()) return 0.0f;
    Entity cam = s.PrimaryCamera();
    return cam ? cam.Transform().rotation.y : 0.0f;
}

// Map marker for an entity: colour and size, or false when it should not appear.
static bool MarkerFor(Entity e, ImU32& col, float& r, int& shape) {
    auto& tag = e.Get<TagComponent>();
    if (!tag.active) return false;
    auto* sc = e.TryGet<ScriptComponent>();
    shape = 0;
    if (tag.tag == "Enemy") { col = IM_COL32(235, 70, 60, 255); r = 4.0f; return true; }
    if (tag.tag == "Vehicle") { col = IM_COL32(110, 170, 255, 255); r = 4.5f; shape = 1; return true; }
    if (tag.tag == "Marker" || tag.tag == "Objective") { col = IM_COL32(255, 220, 90, 255); r = 6.0f; shape = 2; return true; }
    if (sc) {
        if (sc->Has("Goal")) { col = IM_COL32(255, 220, 90, 255); r = 6.5f; shape = 2; return true; }
        if (sc->Has("NPC")) { col = IM_COL32(255, 235, 120, 255); r = 4.5f; shape = 3; return true; }
        if (sc->Has("Checkpoint")) { col = IM_COL32(120, 230, 140, 255); r = 4.0f; return true; }
        if (sc->Has("Collectible") || sc->Has("KeyItem")) { col = IM_COL32(255, 200, 70, 230); r = 2.5f; return true; }
        if (sc->Has("Mount")) { col = IM_COL32(200, 160, 110, 255); r = 4.5f; shape = 1; return true; }
    }
    return false;
}

static void DrawShape(ImDrawList* dl, ImVec2 p, float r, ImU32 col, int shape) {
    if (shape == 1) dl->AddRectFilled({p.x - r, p.y - r * 0.7f}, {p.x + r, p.y + r * 0.7f}, col, 2.0f);
    else if (shape == 2) {   // star-ish diamond
        dl->AddQuadFilled({p.x, p.y - r * 1.3f}, {p.x + r, p.y}, {p.x, p.y + r * 1.3f}, {p.x - r, p.y}, col);
        dl->AddQuad({p.x, p.y - r * 1.3f}, {p.x + r, p.y}, {p.x, p.y + r * 1.3f}, {p.x - r, p.y}, IM_COL32(60, 40, 0, 255), 1.5f);
    } else if (shape == 3) { dl->AddCircleFilled(p, r, col); dl->AddText({p.x - 2, p.y - 7}, IM_COL32(40, 30, 0, 255), "!"); }
    else { dl->AddCircleFilled(p, r, col); dl->AddCircle(p, r, IM_COL32(0, 0, 0, 160), 0, 1.2f); }
}

static void PlayerArrow(ImDrawList* dl, ImVec2 c, float angle, float s) {
    auto rot = [&](float x, float y) { float cs = std::cos(angle), sn = std::sin(angle); return ImVec2(c.x + x * cs - y * sn, c.y + x * sn + y * cs); };
    dl->AddTriangleFilled(rot(0, -s * 1.3f), rot(s, s), rot(-s, s), IM_COL32(255, 255, 255, 255));
    dl->AddTriangle(rot(0, -s * 1.3f), rot(s, s), rot(-s, s), IM_COL32(0, 0, 0, 200), 1.5f);
}

static void Minimap(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 center, float radius, Entity player) {
    uint32_t tex = ctx.map.Texture();
    dl->AddCircleFilled(center, radius + 4, IM_COL32(0, 0, 0, 150), 64);
    float yaw = glm::radians(CameraYaw(s));
    glm::vec3 pp = player.Transform().position;
    float worldR = 110.0f;   // metres shown from centre to edge
    if (tex) {
        // textured fan, rotated so the camera's forward points up
        const int n = 64;
        dl->PushTexture(ImTextureRef((ImTextureID)(intptr_t)tex));
        dl->PrimReserve(n * 3, n + 1);
        ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
        auto uvOf = [&](float sx, float sy) {
            // screen offset (right, down) -> world offset
            float wx = (sx * std::cos(yaw) + sy * std::sin(yaw)) * worldR;
            float wz = (-sx * std::sin(yaw) + sy * std::cos(yaw)) * worldR;
            glm::vec2 uv;
            ctx.map.ToMap(pp + glm::vec3(wx, 0, wz), uv);
            return ImVec2(uv.x, uv.y);
        };
        dl->PrimWriteVtx(center, uvOf(0, 0), IM_COL32(255, 255, 255, 235));
        for (int i = 0; i < n; ++i) {
            float a = i / (float)n * 6.2831853f;
            float sx = std::cos(a), sy = std::sin(a);
            dl->PrimWriteVtx({center.x + sx * radius, center.y + sy * radius}, uvOf(sx, sy), IM_COL32(255, 255, 255, 235));
        }
        for (int i = 0; i < n; ++i) {
            dl->PrimWriteIdx(base);
            dl->PrimWriteIdx((ImDrawIdx)(base + 1 + i));
            dl->PrimWriteIdx((ImDrawIdx)(base + 1 + (i + 1) % n));
        }
        dl->PopTexture();
    }
    dl->AddCircle(center, radius + 1, IM_COL32(240, 205, 130, 200), 64, 2.5f);
    // markers
    for (auto [h, tag] : s.Registry().view<TagComponent>().each()) {
        Entity e(h, &s);
        if (e == player) continue;
        ImU32 col; float r; int shape;
        if (!MarkerFor(e, col, r, shape)) continue;
        glm::vec3 d = e.Transform().position - pp;
        float sx = (d.x * std::cos(yaw) - d.z * std::sin(yaw)) / worldR;
        float sy = (d.x * std::sin(yaw) + d.z * std::cos(yaw)) / worldR;
        float len = std::sqrt(sx * sx + sy * sy);
        if (len > 1.0f) {
            if (shape != 2) continue;           // objectives stick to the edge
            sx /= len; sy /= len;
        }
        DrawShape(dl, {center.x + sx * radius * 0.94f, center.y + sy * radius * 0.94f}, r, col, shape);
    }
    float facing = glm::radians(player.Transform().rotation.y) - yaw;
    PlayerArrow(dl, center, -facing, 6.5f);
    Text(dl, ctx.text, 15.0f, {center.x - 5, center.y - radius - 2}, kGold, "N", true);
}

static void FullMap(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 origin, ImVec2 size, Entity player) {
    dl->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y}, IM_COL32(0, 0, 0, 190));
    float side = std::min(size.x, size.y) * 0.86f;
    ImVec2 a(origin.x + (size.x - side) * 0.5f, origin.y + (size.y - side) * 0.5f + 10), b(a.x + side, a.y + side);
    uint32_t tex = ctx.map.Texture();
    if (tex) dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)tex), a, b);
    dl->AddRect(a, b, kGold, 4.0f, 0, 2.0f);
    Text(dl, ctx.title, 28.0f, {a.x, a.y - 40}, kGold, "MAP");
    Text(dl, ctx.text, 16.0f, {b.x - 230, a.y - 30}, kWhite, "M / Esc  close");
    auto toScreen = [&](glm::vec3 p, ImVec2& out) {
        glm::vec2 uv;
        bool in = ctx.map.ToMap(p, uv);
        out = {a.x + uv.x * side, a.y + uv.y * side};
        return in;
    };
    for (auto [h, tag] : s.Registry().view<TagComponent>().each()) {
        Entity e(h, &s);
        if (e == player) continue;
        ImU32 col; float r; int shape;
        if (!MarkerFor(e, col, r, shape)) continue;
        ImVec2 p;
        if (toScreen(e.Transform().position, p)) DrawShape(dl, p, r * 1.3f, col, shape);
    }
    ImVec2 pp;
    if (player && toScreen(player.Transform().position, pp)) PlayerArrow(dl, pp, -glm::radians(player.Transform().rotation.y), 9.0f);
    // legend
    float ly = b.y + 8;
    struct L { ImU32 c; int s; const char* t; } leg[] = {{IM_COL32(255, 220, 90, 255), 2, "Goal / objective"}, {IM_COL32(255, 235, 120, 255), 3, "Person"},
                                                        {IM_COL32(110, 170, 255, 255), 1, "Vehicle"}, {IM_COL32(235, 70, 60, 255), 0, "Enemy"},
                                                        {IM_COL32(120, 230, 140, 255), 0, "Checkpoint"}};
    float lx = a.x;
    for (auto& l : leg) {
        if (ly + 20 > origin.y + size.y) break;
        DrawShape(dl, {lx + 8, ly + 10}, 6, l.c, l.s);
        Text(dl, ctx.text, 15.0f, {lx + 20, ly + 1}, kWhite, l.t);
        lx += Measure(ctx.text, 15.0f, l.t).x + 50;
    }
}

static void Compass(ImDrawList* dl, HudContext& ctx, float heading, ImVec2 center, float width) {
    const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    float pxPerDeg = width / 180.0f;
    dl->AddLine({center.x - width * 0.5f, center.y + 12}, {center.x + width * 0.5f, center.y + 12}, IM_COL32(255, 255, 255, 120), 1.5f);
    for (int b = 0; b < 360; b += 15) {
        float d = (float)b - heading;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        if (std::abs(d) > 90) continue;
        float x = center.x + d * pxPerDeg;
        float fade = 1.0f - std::abs(d) / 90.0f;
        ImU32 col = IM_COL32(255, 255, 255, (int)(230 * fade));
        if (b % 45 == 0) {
            const char* n = names[b / 45];
            ImVec2 ts = Measure(ctx.text, 20.0f, n);
            AddT(dl, ctx.text, 20.0f, {x - ts.x * 0.5f, center.y - 14}, col, n);
        } else dl->AddLine({x, center.y + 6}, {x, center.y + 12}, col, 1.5f);
    }
    dl->AddTriangleFilled({center.x - 6, center.y + 22}, {center.x + 6, center.y + 22}, {center.x, center.y + 14}, IM_COL32(255, 190, 90, 230));
}


// Wraps text into lines that fit the width (by words).
static std::vector<std::string> Wrap(ImFont* f, float size, const std::string& original, float width) {
    std::string text = GT(original);
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && Measure(f, size, tryLine.c_str()).x > width) { out.push_back(line); line = word; }
        else line = tryLine;
        word.clear();
    };
    for (char c : text) {
        if (c == '\n') { flush(); out.push_back(line); line.clear(); }
        else if (c == ' ') flush();
        else word += c;
    }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}

static const ImU32 kTalkAccent = IM_COL32(120, 220, 205, 255);

// Conversation: name box, the line typing in, numbered answers (the chosen one lit up).
static void DrawConversation(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H, bool interactive) {
    Scene::TalkView t = s.Talk();
    if (!t.active) return;
    float in = std::min(1.0f, t.age * 6.0f);
    // cinematic shade at the bottom, thin bars top and bottom
    dl->AddRectFilledMultiColor({o.x, o.y + H * 0.45f}, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 215),
                                IM_COL32(0, 0, 0, 215));
    float bar = H * 0.045f;
    dl->AddRectFilled(o, {o.x + W, o.y + bar}, IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled({o.x, o.y + H - bar * 0.6f}, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 255));
    float scale = std::max(0.75f, std::min(1.25f, H / 900.0f));
    float x0 = o.x + W * 0.09f, width = std::min(W * 0.56f, 980.0f * scale);
    float lineSize = 23.0f * scale, choiceSize = 21.0f * scale, nameSize = 22.0f * scale;
    std::vector<std::string> lines = Wrap(ctx.text, lineSize, t.text, width);
    float choiceH = 40.0f * scale;
    float blockH = nameSize + 22.0f * scale + lines.size() * lineSize * 1.3f + (t.choices.empty() ? 0.0f : 18.0f * scale + t.choices.size() * choiceH);
    float y = o.y + H - bar * 0.6f - 34.0f * scale - blockH;
    // name box
    std::string name = t.speaker;
    for (auto& ch : name) ch = (char)std::toupper((unsigned char)ch);
    ImVec2 ns = Measure(ctx.title, nameSize, name.c_str());
    ImU32 accent = t.playerSpeaks ? kGold : kTalkAccent;
    if (!name.empty()) {
        ImVec2 a(x0 - 2, y), b(x0 + ns.x + 30 * scale, y + ns.y + 12 * scale);
        dl->AddRectFilled(a, b, IM_COL32(8, 14, 16, (int)(220 * in)), 3.0f);
        dl->AddRect(a, b, (accent & 0x00FFFFFF) | ((ImU32)(255 * in) << 24), 3.0f, 0, 2.0f);
        dl->AddRectFilled({a.x, a.y}, {a.x + 5 * scale, b.y}, accent);
        Text(dl, ctx.title, nameSize, {x0 + 15 * scale, y + 6 * scale}, accent, name.c_str());
        y = b.y + 12.0f * scale;
    }
    // the line, typing in
    size_t shown = (size_t)std::max(0.0f, t.age * 45.0f);
    size_t used = 0;
    for (auto& l : lines) {
        if (used >= shown) break;
        std::string part = l.substr(0, std::min(l.size(), shown - used));
        used += l.size() + 1;
        Text(dl, ctx.text, lineSize, {x0, y}, IM_COL32(245, 245, 240, 255), part.c_str());
        y += lineSize * 1.3f;
    }
    y = std::max(y, y);
    bool typing = shown < t.text.size();
    // answers
    if (!t.choices.empty()) {
        y += 18.0f * scale - lineSize * 1.3f * 0 ;
        ImVec2 mouse = ImGui::GetIO().MousePos;
        bool mouseMoved = ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f;
        for (size_t i = 0; i < t.choices.size(); ++i) {
            float rowY = y + i * choiceH;
            ImVec2 a(x0 - 10 * scale, rowY), b(x0 + width, rowY + choiceH - 6 * scale);
            bool sel = (int)i == t.selected;
            int alpha = typing ? 110 : 255;
            if (interactive && !typing && mouseMoved && !Input::CursorLocked() && mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y)
                s.SelectChoice((int)i);
            if (sel) {
                dl->AddRectFilledMultiColor(a, b, IM_COL32(120, 220, 205, alpha * 230 / 255), IM_COL32(120, 220, 205, alpha * 40 / 255),
                                            IM_COL32(120, 220, 205, alpha * 40 / 255), IM_COL32(120, 220, 205, alpha * 230 / 255));
            }
            char num[8];
            std::snprintf(num, sizeof(num), "%d", (int)i + 1);
            ImVec2 bc(a.x + 24 * scale, (a.y + b.y) * 0.5f);
            float r = 13.0f * scale;
            dl->AddRectFilled({bc.x - r, bc.y - r}, {bc.x + r, bc.y + r}, sel ? IM_COL32(10, 24, 24, alpha) : IM_COL32(0, 0, 0, alpha * 140 / 255), 3.0f);
            dl->AddRect({bc.x - r, bc.y - r}, {bc.x + r, bc.y + r}, sel ? IM_COL32(10, 24, 24, alpha) : IM_COL32(200, 230, 225, alpha * 200 / 255), 3.0f, 0, 1.5f);
            ImVec2 nsz = Measure(ctx.title, 18.0f * scale, num);
            AddT(dl, ctx.title, 18.0f * scale, {bc.x - nsz.x * 0.5f, bc.y - nsz.y * 0.5f}, sel ? IM_COL32(120, 220, 205, alpha) : IM_COL32(230, 240, 238, alpha), num);
            std::string txt = t.choices[i];
            ImVec2 ts = Measure(ctx.text, choiceSize, txt.c_str());
            if (sel) AddT(dl, ctx.text, choiceSize, {bc.x + 26 * scale, bc.y - ts.y * 0.5f}, IM_COL32(8, 18, 18, alpha), txt.c_str());
            else Text(dl, ctx.text, choiceSize, {bc.x + 26 * scale, bc.y - ts.y * 0.5f}, IM_COL32(225, 232, 230, alpha * 235 / 255), txt.c_str());
        }
        y += t.choices.size() * choiceH;
    }
    // what to press
    const char* hint = typing ? "E  skip" : !t.choices.empty() ? "1-9 / W S  choose      E  answer" : t.last ? "E  close" : "E  continue";
    ImVec2 hs = Measure(ctx.text, 16.0f * scale, hint);
    Text(dl, ctx.text, 16.0f * scale, {o.x + W - hs.x - W * 0.06f, o.y + H - bar * 0.6f - 28.0f * scale}, IM_COL32(220, 230, 228, 200), hint);
}

// "NEW QUEST" / "QUEST COMPLETE" banners.
static void DrawStoryToasts(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H) {
    if (s.game.storyToasts.empty()) return;
    auto& t = s.game.storyToasts.front();
    float a = std::min(1.0f, t.time * 3.0f) * std::min(1.0f, std::max(0.0f, (4.5f - t.time) * 1.5f));
    float slide = (1.0f - std::min(1.0f, t.time * 4.0f)) * 30.0f;
    float cx = o.x + W * 0.5f, y = o.y + H * 0.16f - slide;
    std::vector<std::string> body = Wrap(ctx.title, 30.0f, t.text, W * 0.6f);
    ImVec2 hs = Measure(ctx.text, 17.0f, t.head.c_str());
    float bw = hs.x;
    for (auto& l : body) bw = std::max(bw, Measure(ctx.title, 30.0f, l.c_str()).x);
    float bh = 34.0f + body.size() * 36.0f;
    dl->AddRectFilledMultiColor({cx - bw * 0.5f - 70, y - 12}, {cx, y + bh}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, (int)(170 * a)),
                                IM_COL32(0, 0, 0, (int)(170 * a)), IM_COL32(0, 0, 0, 0));
    dl->AddRectFilledMultiColor({cx, y - 12}, {cx + bw * 0.5f + 70, y + bh}, IM_COL32(0, 0, 0, (int)(170 * a)), IM_COL32(0, 0, 0, 0),
                                IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, (int)(170 * a)));
    ImU32 gold = IM_COL32(240, 205, 130, (int)(255 * a));
    dl->AddLine({cx - bw * 0.5f - 20, y - 12}, {cx + bw * 0.5f + 20, y - 12}, gold, 1.5f);
    dl->AddLine({cx - bw * 0.5f - 20, y + bh}, {cx + bw * 0.5f + 20, y + bh}, gold, 1.5f);
    Text(dl, ctx.text, 17.0f, {cx - hs.x * 0.5f, y}, gold, t.head.c_str());
    float ly = y + 26;
    for (auto& l : body) {
        ImVec2 ls = Measure(ctx.title, 30.0f, l.c_str());
        Text(dl, ctx.title, 30.0f, {cx - ls.x * 0.5f, ly}, IM_COL32(255, 255, 255, (int)(255 * a)), l.c_str());
        ly += 36.0f;
    }
}

// Quest log (J): active quests with their steps, then the finished ones.
static void DrawJournal(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H) {
    dl->AddRectFilled(o, {o.x + W, o.y + H}, IM_COL32(4, 8, 10, 215));
    float x = o.x + W * 0.12f, y = o.y + H * 0.1f, colW = W * 0.76f;
    Text(dl, ctx.title, 44.0f, {x, y}, kGold, "QUESTS");
    const char* close = "J  close";
    ImVec2 cs = Measure(ctx.text, 18.0f, close);
    Text(dl, ctx.text, 18.0f, {x + colW - cs.x, y + 16}, IM_COL32(220, 220, 220, 200), close);
    y += 70;
    dl->AddLine({x, y - 10}, {x + colW, y - 10}, IM_COL32(240, 205, 130, 120), 1.0f);
    auto& g = s.game;
    bool any = false;
    for (int pass = 0; pass < 3; ++pass) {   // tracked, other active, done / failed
        for (auto& q : s.quests) {
            int st = s.QuestStatus(q.id);
            bool tracked = q.id == g.trackedQuest;
            if (pass == 0 && !(st == 1 && tracked)) continue;
            if (pass == 1 && !(st == 1 && !tracked)) continue;
            if (pass == 2 && !(st == 2 || st == 3)) continue;
            any = true;
            if (y > o.y + H - 80) break;
            ImU32 tc = st == 1 ? IM_COL32(255, 255, 255, 255) : IM_COL32(150, 150, 150, 220);
            std::string title = (q.mainStory ? "*  " : "") + (q.title.empty() ? q.id : q.title) + (st == 2 ? "   (done)" : st == 3 ? "   (failed)" : "");
            Text(dl, ctx.title, 28.0f, {x, y}, tracked && st == 1 ? kGold : tc, title.c_str());
            y += 36;
            if (st == 1) {
                for (auto& l : Wrap(ctx.text, 18.0f, q.description, colW)) { Text(dl, ctx.text, 18.0f, {x, y}, IM_COL32(200, 205, 210, 230), l.c_str()); y += 24; }
                int cur = s.QuestStep(q.id);
                for (int i = 0; i < (int)q.steps.size() && i <= cur; ++i) {
                    bool done = i < cur;
                    ImVec2 b(x + 14, y + 11);
                    dl->AddRect({b.x - 7, b.y - 7}, {b.x + 7, b.y + 7}, done ? IM_COL32(120, 220, 140, 255) : IM_COL32(230, 230, 230, 255), 2.0f, 0, 1.5f);
                    if (done) dl->AddLine({b.x - 4, b.y}, {b.x + 4, b.y - 4}, IM_COL32(120, 220, 140, 255), 2.0f);
                    Text(dl, ctx.text, 20.0f, {x + 32, y}, done ? IM_COL32(150, 160, 150, 220) : kWhite, q.steps[i].c_str());
                    y += 28;
                }
            }
            y += 18;
        }
    }
    if (!any) Text(dl, ctx.text, 21.0f, {x, y}, IM_COL32(200, 200, 200, 200), "No quests yet. Talk to people.");
}


// A list of choices in the middle of the screen (shops, actions on an object).
static void DrawChoiceMenu(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H, bool interactive) {
    auto& c = s.game.choice;
    float sc = std::max(0.75f, std::min(1.3f, H / 900.0f));
    float rowH = 40 * sc, mw = std::min(W * 0.8f, 520 * sc);
    float x0 = o.x + W * 0.5f - mw * 0.5f, h = 60 * sc + c.options.size() * rowH + 40 * sc;
    float y0 = o.y + std::max(20.0f, H * 0.5f - h * 0.5f);
    dl->AddRectFilled({x0 - 16, y0}, {x0 + mw + 16, y0 + h}, IM_COL32(10, 12, 18, 235), 10.0f);
    dl->AddRect({x0 - 16, y0}, {x0 + mw + 16, y0 + h}, IM_COL32(240, 205, 130, 180), 10.0f, 0, 1.5f);
    Text(dl, ctx.title, 26 * sc, {x0, y0 + 12 * sc}, kGold, c.title.c_str());
    float ry = y0 + 54 * sc;
    c.hover = -1;
    ImVec2 m = ImGui::GetIO().MousePos;
    for (size_t i = 0; i < c.options.size(); ++i) {
        ImVec2 a(x0 - 6, ry + i * rowH), b(x0 + mw + 6, ry + (i + 1) * rowH - 4);
        bool sel = (int)i == c.selected, ok = c.ok[i];
        if (interactive && !Input::CursorLocked() && m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y) {
            if (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f) c.hover = (int)i;
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) c.clicked = (int)i;
        }
        if (sel) dl->AddRectFilledMultiColor(a, b, IM_COL32(240, 205, 130, 200), IM_COL32(240, 205, 130, 30), IM_COL32(240, 205, 130, 30),
                                             IM_COL32(240, 205, 130, 200));
        char num[8];
        std::snprintf(num, sizeof(num), "%d", (int)i + 1);
        AddT(dl, ctx.text, 15 * sc, {a.x + 8, a.y + 11 * sc}, sel ? IM_COL32(30, 20, 5, 255) : IM_COL32(170, 170, 170, 200), num);
        ImU32 tc = !ok ? IM_COL32(120, 120, 120, 220) : sel ? IM_COL32(25, 18, 5, 255) : kWhite;
        AddT(dl, ctx.title, 21 * sc, {a.x + 32 * sc, a.y + 7 * sc}, tc, c.options[i].c_str());
        if (!c.details[i].empty()) {
            ImVec2 ds = Measure(ctx.text, 16 * sc, c.details[i].c_str());
            AddT(dl, ctx.text, 16 * sc, {b.x - ds.x - 10, a.y + 10 * sc}, sel ? IM_COL32(40, 30, 10, 255) : IM_COL32(200, 205, 215, 230), c.details[i].c_str());
        }
    }
    std::string hint = c.footer.empty() ? "W S / 1-9 choose    E pick    Q close" : c.footer;
    Text(dl, ctx.text, 15 * sc, {x0, y0 + h - 28 * sc}, IM_COL32(200, 200, 200, 200), hint.c_str());
}

// ------------------------------------------------------------------ the bag (3.8) ---
// Items in a grid, what is worn, the player's stats and status effects, and what the selected thing does.
static std::string Signed(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%s%g", v >= 0.0f ? "+" : "", std::round(v * 10.0f) / 10.0f);
    return b;
}
static std::string ChangesText(const std::vector<StatChange>& v) {
    std::string s;
    for (auto& c : v) if (std::abs(c.amount) > 1e-3f) s += (s.empty() ? "" : "   ") + Signed(c.amount) + " " + GT(c.stat);
    return s;
}
static void ItemIcon(ImDrawList* dl, HudContext& ctx, const ItemDef* d, const std::string& name, ImVec2 a, ImVec2 b, float sc) {
    float pad = 7 * sc;
    if (d && !d->icon.empty())
        if (auto tex = Assets::GetTexture(d->icon)) {
            dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)tex->Id()), {a.x + pad, a.y + pad}, {b.x - pad, b.y - pad});
            return;
        }
    glm::vec3 c = d ? d->color : glm::vec3(0.7f);
    ImVec2 m((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    float r = (b.x - a.x) * 0.3f;
    dl->AddCircleFilled(m, r, IM_COL32((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255), 235), 24);
    dl->AddCircle(m, r, IM_COL32(255, 255, 255, 90), 24, 1.5f);
    std::string letter = GT(name).substr(0, 1);
    ImVec2 ls = Measure(ctx.title, 24 * sc, letter.c_str());
    dl->AddText(ctx.title, 24 * sc, {m.x - ls.x * 0.5f, m.y - ls.y * 0.5f}, IM_COL32(20, 20, 25, 230), letter.c_str());
}

static void DrawBag(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H, bool interactive) {
    auto& b = s.game.bag;
    Entity player = s.Player();
    float sc = std::max(0.7f, std::min(1.25f, H / 900.0f));
    auto items = s.BagItems();
    bool equip = s.BagHasEquipment();
    const auto& slotNames = EquipSlotNames();
    const int cols = 6;
    int cells = std::max(24, ((int)items.size() + cols - 1) / cols * cols);
    float cell = 72 * sc, gap = 8 * sc;
    float gridW = cols * cell + (cols - 1) * gap, leftW = equip ? 270 * sc : 0.0f, infoW = 300 * sc;
    float pw = std::min(W - 20.0f, leftW + gridW + infoW + 4 * 26 * sc), ph = std::min(H - 20.0f, 640 * sc);
    ImVec2 p0(o.x + (W - pw) * 0.5f, o.y + (H - ph) * 0.5f), p1(p0.x + pw, p0.y + ph);
    dl->AddRectFilled(o, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 120));
    dl->AddRectFilled(p0, p1, IM_COL32(12, 14, 20, 240), 12.0f);
    dl->AddRect(p0, p1, IM_COL32(240, 205, 130, 170), 12.0f, 0, 1.5f);
    Text(dl, ctx.title, 30 * sc, {p0.x + 26 * sc, p0.y + 16 * sc}, kGold, "Bag");
    {   // money
        std::string m = std::to_string(s.Money(player)) + (s.hud.scoreLabel.empty() ? "" : " " + GT(s.hud.scoreLabel));
        ImVec2 ms = Measure(ctx.title, 22 * sc, m.c_str());
        dl->AddText(ctx.title, 22 * sc, {p1.x - ms.x - 26 * sc, p0.y + 22 * sc}, IM_COL32(255, 220, 120, 255), m.c_str());
    }
    ImVec2 m = ImGui::GetIO().MousePos;
    bool moved = ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f;
    bool mouse = interactive && !Input::CursorLocked();
    b.hover = -1000;
    auto pick = [&](int id, ImVec2 a, ImVec2 z) {
        if (!mouse || m.x < a.x || m.x > z.x || m.y < a.y || m.y > z.y) return;
        if (moved) b.hover = id;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { b.clicked = id; b.doubleClicked = false; }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { b.clicked = id; b.doubleClicked = true; }
    };
    float top = p0.y + 66 * sc;
    float x = p0.x + 26 * sc;
    // ---- what is worn, stats, status effects
    if (equip) {
        Text(dl, ctx.text, 15 * sc, {x, top - 4 * sc}, IM_COL32(190, 195, 210, 220), "Equipment");
        float rowH = 34 * sc;
        for (int k = 0; k < (int)slotNames.size(); ++k) {
            ImVec2 a(x, top + 18 * sc + k * rowH), z(x + leftW - 20 * sc, a.y + rowH - 4 * sc);
            bool sel = b.selected == -1 - k;
            std::string worn = s.EquippedIn(player, slotNames[k]);
            dl->AddRectFilled(a, z, sel ? IM_COL32(240, 205, 130, 200) : IM_COL32(255, 255, 255, 14), 6.0f);
            AddT(dl, ctx.text, 14 * sc, {a.x + 8 * sc, a.y + 8 * sc}, sel ? IM_COL32(40, 30, 10, 255) : IM_COL32(170, 175, 190, 220), slotNames[k]);
            std::string shown = worn.empty() ? std::string("-") : GT(worn);
            dl->AddText(ctx.title, 17 * sc, {a.x + 86 * sc, a.y + 6 * sc}, sel ? IM_COL32(25, 18, 5, 255) : (worn.empty() ? IM_COL32(110, 110, 120, 200) : kWhite),
                        shown.c_str());
            pick(-1 - k, a, z);
        }
        float sy = top + 26 * sc + slotNames.size() * rowH;
        auto line = [&](const std::string& t, ImU32 col) { dl->AddText(ctx.text, 15 * sc, {x, sy}, col, t.c_str()); sy += 21 * sc; };
        if (auto* h = player ? player.TryGet<HealthComponent>() : nullptr)
            line(std::string(GT("Health")) + "  " + std::to_string((int)std::ceil(h->hp)) + " / " + std::to_string((int)h->maxHp), IM_COL32(255, 140, 130, 240));
        if (auto* st = player ? player.TryGet<StatsComponent>() : nullptr)
            for (auto& v : st->stats)
                if (v.hud) line(GT(v.name) + "  " + std::to_string((int)v.value) + " / " + std::to_string((int)v.max),
                                IM_COL32((int)(v.color.r * 255), (int)(v.color.g * 255), (int)(v.color.b * 255), 240));
        float dmg = s.EquipDamage(player), arm = s.EquipArmor(player);
        if (dmg != 0.0f) line(std::string(GT("Damage")) + "  " + Signed(dmg), IM_COL32(255, 200, 150, 230));
        if (arm != 0.0f) line(std::string(GT("Armor")) + "  " + Signed(arm), IM_COL32(180, 210, 255, 230));
        if (auto* sc2 = player ? player.TryGet<StatusComponent>() : nullptr)
            for (auto& a : sc2->list)
                if (const StatusDef* d = s.FindStatus(a.name))
                    line(GT(a.name) + "  " + std::to_string((int)std::ceil(a.timeLeft)) + "s",
                         IM_COL32((int)(d->color.r * 255), (int)(d->color.g * 255), (int)(d->color.b * 255), 240));
        x += leftW;
    }
    // ---- the grid
    for (int i = 0; i < cells; ++i) {
        int c = i % cols, r = i / cols;
        ImVec2 a(x + c * (cell + gap), top + 18 * sc + r * (cell + gap)), z(a.x + cell, a.y + cell);
        if (z.y > p1.y - 50 * sc) break;
        bool sel = b.selected == i;
        dl->AddRectFilled(a, z, IM_COL32(255, 255, 255, sel ? 40 : 14), 8.0f);
        dl->AddRect(a, z, sel ? kGold : IM_COL32(255, 255, 255, 40), 8.0f, 0, sel ? 2.5f : 1.0f);
        if (i < (int)items.size()) {
            const ItemDef* d = s.FindItemDef(items[i]);
            ItemIcon(dl, ctx, d, items[i], a, z, sc);
            int n = s.CountItem(items[i]);
            if (n > 1) {
                std::string t = "x" + std::to_string(n);
                ImVec2 ts = Measure(ctx.text, 14 * sc, t.c_str());
                dl->AddText(ctx.text, 14 * sc, {z.x - ts.x - 6 * sc, z.y - ts.y - 4 * sc}, kWhite, t.c_str());
            }
            if (d && !d->slot.empty()) dl->AddCircleFilled({a.x + 9 * sc, a.y + 9 * sc}, 3.5f * sc, IM_COL32(180, 210, 255, 230));   // can be worn
        }
        pick(i, a, z);
    }
    x += gridW + 26 * sc;
    // ---- what the selected thing is
    std::string name;
    bool worn = false;
    if (b.selected >= 0 && b.selected < (int)items.size()) name = items[b.selected];
    else if (b.selected < 0 && -1 - b.selected < (int)slotNames.size()) { name = s.EquippedIn(player, slotNames[-1 - b.selected]); worn = true; }
    float iy = top + 14 * sc, wrapW = p1.x - x - 24 * sc;
    if (!name.empty()) {
        const ItemDef* d = s.FindItemDef(name);
        std::string title = GT(name);
        dl->AddText(ctx.title, 24 * sc, {x, iy}, kGold, title.c_str(), nullptr, wrapW);
        iy += Measure(ctx.title, 24 * sc, title.c_str()).y + 6 * sc;
        auto para = [&](const std::string& t, ImU32 col, float size) {
            if (t.empty()) return;
            dl->AddText(ctx.text, size * sc, {x, iy}, col, t.c_str(), nullptr, wrapW);
            iy += ctx.text->CalcTextSizeA(size * sc, FLT_MAX, wrapW, t.c_str()).y + 8 * sc;
        };
        if (d) {
            std::string kind = !d->slot.empty() ? GT(d->slot) : GT(d->category);
            para(kind, IM_COL32(170, 180, 200, 220), 15);
            para(GT(d->description), IM_COL32(225, 225, 230, 235), 16);
            if (d->usable && !d->stats.empty()) para(std::string(GT("Use:")) + "  " + ChangesText(d->stats), IM_COL32(150, 240, 160, 240), 16);
            if (!d->slot.empty()) {
                std::string w = ChangesText(d->bonuses);
                if (d->damage) w += (w.empty() ? "" : "   ") + Signed(d->damage) + " " + GT("Damage");
                if (d->armor) w += (w.empty() ? "" : "   ") + Signed(d->armor) + " " + GT("Armor");
                if (d->speed) w += (w.empty() ? "" : "   ") + Signed(d->speed * 100.0f) + "% " + GT("Speed");
                for (auto& a : d->abilities) w += (w.empty() ? "" : "   ") + GT(a.name) + (a.key.empty() ? "" : " (" + GT(a.key) + ")");
                if (!d->status.empty()) w += (w.empty() ? "" : "   ") + std::string(GT("Immune to")) + " " + GT(d->status);
                if (!w.empty()) para(std::string(GT("Worn:")) + "  " + w, IM_COL32(170, 210, 255, 240), 16);
            }
            if (d->price > 0) para(std::string(GT("Worth")) + " " + std::to_string(d->price), IM_COL32(255, 220, 120, 220), 15);
            const char* act = worn ? "E  take off" : !d->slot.empty() ? "E  wear" : d->usable ? "E  use" : nullptr;
            if (act) {
                ImVec2 as = Measure(ctx.title, 18 * sc, act);
                ImVec2 a(x, iy + 6 * sc);
                dl->AddRectFilled(a, {a.x + as.x + 24 * sc, a.y + as.y + 12 * sc}, IM_COL32(240, 205, 130, 220), 6.0f);
                Text(dl, ctx.title, 18 * sc, {a.x + 12 * sc, a.y + 6 * sc}, IM_COL32(30, 22, 8, 255), act);
            }
        }
    } else Text(dl, ctx.text, 16 * sc, {x, iy}, IM_COL32(150, 150, 160, 200), items.empty() ? "Your bag is empty" : "Pick something to see what it does");
    if (b.messageTime > 0.0f && !b.message.empty()) {
        ImVec2 ms = Measure(ctx.title, 20 * sc, b.message.c_str());
        ImVec2 a(p0.x + pw * 0.5f - ms.x * 0.5f, p1.y - 82 * sc);
        dl->AddRectFilled({a.x - 14, a.y - 6}, {a.x + ms.x + 14, a.y + ms.y + 6}, IM_COL32(120, 30, 30, 220), 8.0f);
        dl->AddText(ctx.title, 20 * sc, a, kWhite, b.message.c_str());
    }
    Text(dl, ctx.text, 15 * sc, {p0.x + 26 * sc, p1.y - 34 * sc}, IM_COL32(200, 200, 200, 200),
         "WASD / arrows choose    E use / wear    double-click    Q / I close");
}

// Farming / life sim: day and season, need bars, the tool bar and the progress of what you are doing.
// Stats of a player who also has a health bar (action games) go under it as thin bars; life sims get the needs panel.
static bool StatsUnderHealth(Scene& s) {
    Entity p = s.Player();
    return s.game.mood.empty() && s.hud.health && p && p.Has<HealthComponent>();
}
static float HealthBarY(Scene& s, float H) {   // room for the thin bars under it (two fit below the usual spot)
    int rows = (s.game.staminaMax > 0.0f) + (s.game.manaMax > 0.0f) + (StatsUnderHealth(s) ? (int)s.game.needs.size() : 0);
    return H - 64 - 13.0f * std::max(0, rows - 1);
}

static void DrawLifeHud(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H) {
    auto& g = s.game;
    float sc = std::max(0.75f, std::min(1.3f, H / 900.0f));
    if (!g.season.empty()) {   // calendar: "Spring 3   08:30"
        float t = s.environment.timeOfDay;
        char buf[64];
        int day = s.calendar.enabled ? s.DayOfSeason() : (g.day - 1) % 28 + 1;
        std::snprintf(buf, sizeof(buf), "%s %d    %02d:%02d", GT(g.season.c_str()), day, (int)t % 24, (int)((t - std::floor(t)) * 60.0f));
        ImVec2 ts = Measure(ctx.title, 24 * sc, buf);
        ImVec2 a(o.x + W - ts.x - 60 * sc, o.y + 96 * sc);
        dl->AddRectFilled({a.x - 14, a.y - 6}, {a.x + ts.x + 14, a.y + ts.y + 6}, IM_COL32(10, 12, 18, 190), 8.0f);
        Text(dl, ctx.title, 24 * sc, a, IM_COL32(255, 235, 190, 255), buf);
    }
    if (!g.needs.empty() && !StatsUnderHealth(s)) {
        float x0 = o.x + 30 * sc, bw = 150 * sc, rowH = 30 * sc;
        int n = (int)g.needs.size();
        float y0 = o.y + H - n * rowH - 60 * sc;
        dl->AddRectFilled({x0 - 14, y0 - 46 * sc}, {x0 + 110 * sc + bw + 14, o.y + H - 24 * sc}, IM_COL32(10, 12, 18, 200), 10.0f);
        std::string mood = g.mood.empty() ? "Needs" : g.mood;
        Text(dl, ctx.title, 22 * sc, {x0, y0 - 40 * sc}, kGold, mood.c_str());
        for (int i = 0; i < n; ++i) {
            auto& nb = g.needs[i];
            float y = y0 + i * rowH;
            Text(dl, ctx.text, 17 * sc, {x0, y}, kWhite, nb.name.c_str());
            float v = glm::clamp(nb.value, 0.0f, 1.0f);
            ImU32 col = v < 0.25f ? IM_COL32(230, 70, 60, 255) : IM_COL32((int)(nb.color.r * 255), (int)(nb.color.g * 255), (int)(nb.color.b * 255), 255);
            ImVec2 a(x0 + 100 * sc, y + 4 * sc);
            dl->AddRectFilled(a, {a.x + bw, a.y + 14 * sc}, IM_COL32(0, 0, 0, 200), 4.0f);
            dl->AddRectFilled(a, {a.x + bw * v, a.y + 14 * sc}, col, 4.0f);
        }
    }
    if (!g.toolbar.empty()) {
        float slot = 64 * sc, gap = 6 * sc;
        int n = (int)g.toolbar.size();
        float x0 = o.x + W * 0.5f - (n * slot + (n - 1) * gap) * 0.5f, y0 = o.y + H - slot - 52 * sc;
        for (int i = 0; i < n; ++i) {
            ImVec2 a(x0 + i * (slot + gap), y0), b(a.x + slot, a.y + slot);
            bool sel = i == g.toolSelected;
            dl->AddRectFilled(a, b, sel ? IM_COL32(240, 205, 130, 220) : IM_COL32(20, 22, 30, 210), 6.0f);
            dl->AddRect(a, b, sel ? IM_COL32(255, 240, 200, 255) : IM_COL32(150, 150, 160, 150), 6.0f, 0, sel ? 2.5f : 1.0f);
            char num[4];
            std::snprintf(num, sizeof(num), "%d", i + 1);
            AddT(dl, ctx.text, 13 * sc, {a.x + 5, a.y + 3}, sel ? IM_COL32(40, 30, 10, 255) : IM_COL32(200, 200, 200, 200), num);
            // the label wraps into the slot
            std::string label = g.toolbar[i];
            float fs = 14 * sc;
            std::vector<std::string> lines = Wrap(ctx.text, fs, label, slot - 8);
            float ty = (a.y + b.y) * 0.5f - lines.size() * fs * 0.6f + 4;
            for (auto& l : lines) {
                ImVec2 ls = Measure(ctx.text, fs, l.c_str());
                AddT(dl, ctx.text, fs, {(a.x + b.x) * 0.5f - ls.x * 0.5f, ty}, sel ? IM_COL32(25, 18, 5, 255) : kWhite, l.c_str());
                ty += fs * 1.15f;
            }
        }
    }
    if (g.actionProgress >= 0.0f) {
        float bw = 320 * sc;
        ImVec2 a(o.x + W * 0.5f - bw * 0.5f, o.y + H * 0.62f);
        ImVec2 ls = Measure(ctx.title, 22 * sc, g.actionLabel.c_str());
        Text(dl, ctx.title, 22 * sc, {o.x + W * 0.5f - ls.x * 0.5f, a.y - 32 * sc}, kWhite, g.actionLabel.c_str());
        dl->AddRectFilled({a.x - 3, a.y - 3}, {a.x + bw + 3, a.y + 16 * sc + 3}, IM_COL32(0, 0, 0, 200), 6.0f);
        dl->AddRectFilled(a, {a.x + bw * glm::clamp(g.actionProgress, 0.0f, 1.0f), a.y + 16 * sc}, IM_COL32(120, 210, 130, 255), 5.0f);
        Entity p = s.Player();
        if (p && s.Doing(p) && !g.clickToMove) {   // something the player started with E: C stops it
            const char* hint = "C   stop";
            ImVec2 hs = Measure(ctx.text, 15 * sc, hint);
            Text(dl, ctx.text, 15 * sc, {o.x + W * 0.5f - hs.x * 0.5f, a.y + 24 * sc}, IM_COL32(220, 220, 220, 200), hint);
        }
    }
}

// Combat (3.4): damage numbers over the world, the lock-on marker, the ability bar and the level with its experience.
static void DrawCombatHud(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H) {
    auto& g = s.game;
    float sc = std::max(0.75f, std::min(1.3f, H / 900.0f));
    auto proj = [&](const glm::vec3& p, ImVec2& out) {
        glm::vec2 q;
        if (!s.WorldToScreen(p, W, H, q)) return false;
        out = {o.x + q.x, o.y + q.y};
        return true;
    };
    for (auto& pop : g.popups) {
        ImVec2 p;
        if (!proj(pop.pos, p)) continue;
        float a = std::min(1.0f, (1.3f - pop.time) * 2.5f);
        bool word = pop.text.find_first_of("0123456789") == std::string::npos || pop.text.find("XP") != std::string::npos;
        float size = (word ? 22.0f : 28.0f) * sc * (1.0f + 0.35f * std::max(0.0f, 1.0f - pop.time * 7.0f));
        ImVec2 ts = Measure(ctx.title, size, pop.text.c_str());
        ImU32 c = IM_COL32((int)(pop.color.r * 255), (int)(pop.color.g * 255), (int)(pop.color.b * 255), (int)(255 * a));
        for (int k = 0; k < 4; ++k)
            AddT(dl, ctx.title, size, {p.x - ts.x * 0.5f + (k % 2 ? 1.5f : -1.5f), p.y - ts.y + (k < 2 ? 1.5f : -1.5f)}, IM_COL32(0, 0, 0, (int)(190 * a)),
                        pop.text.c_str());
        AddT(dl, ctx.title, size, {p.x - ts.x * 0.5f, p.y - ts.y}, c, pop.text.c_str());
    }
    for (auto [h, b, tf] : s.Registry().view<BrainComponent, TransformComponent>().each()) {   // brains: their state (testing)
        if (!b.showState || b.current < 0 || b.current >= (int)b.states.size()) continue;
        ImVec2 p;
        if (!proj(tf.position + glm::vec3(0, 2.3f * std::max(0.5f, std::abs(tf.scale.y)), 0), p)) continue;
        const char* name = b.states[b.current].name.c_str();
        ImVec2 ns = Measure(ctx.text, 15 * sc, name);
        dl->AddRectFilled({p.x - ns.x * 0.5f - 6, p.y - 2}, {p.x + ns.x * 0.5f + 6, p.y + ns.y + 2}, IM_COL32(20, 30, 40, 190), 4.0f);
        Text(dl, ctx.text, 15 * sc, {p.x - ns.x * 0.5f, p.y}, IM_COL32(150, 230, 255, 255), name, false);
    }
    Entity player = s.Player();
    if (Entity t = s.LockTarget()) {   // four corners turning around the target, its health under them
        ImVec2 p;
        auto& tf = t.Transform();
        float up = t.Has<AnimatorComponent>() ? 1.0f : 0.5f * std::abs(tf.scale.y);
        if (proj(tf.position + glm::vec3(0, up, 0), p)) {
            float r = 26 * sc, spin = ctx.elapsed * 1.6f, l = 9 * sc;
            ImU32 col = IM_COL32(255, 120, 80, 235);
            for (int i = 0; i < 4; ++i) {
                float ang = spin + i * 1.5708f;
                ImVec2 c(p.x + std::cos(ang) * r, p.y + std::sin(ang) * r);
                ImVec2 d1(std::cos(ang + 2.36f) * l, std::sin(ang + 2.36f) * l), d2(std::cos(ang - 2.36f) * l, std::sin(ang - 2.36f) * l);
                dl->AddLine(c, {c.x + d1.x, c.y + d1.y}, col, 3.0f);
                dl->AddLine(c, {c.x + d2.x, c.y + d2.y}, col, 3.0f);
            }
            dl->AddCircleFilled(p, 3.0f * sc, col);
            if (auto* h = t.TryGet<HealthComponent>(); h && h->maxHp > 0.0f) {
                float bw = 90 * sc, k = glm::clamp(h->hp / h->maxHp, 0.0f, 1.0f);
                ImVec2 a(p.x - bw * 0.5f, p.y + r + 10 * sc);
                dl->AddRectFilled({a.x - 2, a.y - 2}, {a.x + bw + 2, a.y + 8 * sc}, IM_COL32(0, 0, 0, 170), 3.0f);
                dl->AddRectFilled(a, {a.x + bw * k, a.y + 6 * sc}, IM_COL32(230, 80, 60, 240), 3.0f);
                std::string nm = t.Name();
                ImVec2 ns = Measure(ctx.text, 15 * sc, nm.c_str());
                Text(dl, ctx.text, 15 * sc, {p.x - ns.x * 0.5f, a.y + 9 * sc}, kWhite, nm.c_str());
            }
        }
    }
    if (!player) return;
    float formLift = 0.0f;
    if (auto* st = player.TryGet<StatusComponent>(); st && !st->list.empty()) {   // status effects (3.8): pills with seconds left
        float y = o.y + HealthBarY(s, H) - (player.Has<ProgressionComponent>() ? 66 : 36), x = o.x + 40;
        for (auto& a : st->list) {
            const StatusDef* d = s.FindStatus(a.name);
            if (!d) continue;
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%s  %.0f", GT(a.name.c_str()), std::ceil(std::max(0.0f, a.timeLeft)));
            ImVec2 ts = Measure(ctx.text, 16.0f, buf);
            ImU32 c = IM_COL32((int)(d->color.r * 255), (int)(d->color.g * 255), (int)(d->color.b * 255), 255);
            dl->AddRectFilled({x - 8, y - 3}, {x + ts.x + 8, y + ts.y + 3}, IM_COL32(10, 12, 18, 200), 10.0f);
            dl->AddRect({x - 8, y - 3}, {x + ts.x + 8, y + ts.y + 3}, c, 10.0f, 0, 1.5f);
            dl->AddText(ctx.text, 16.0f, {x, y}, c, buf);
            x += ts.x + 24;
        }
        formLift = 30.0f;
    }
    if (auto* f = player.TryGet<FormsComponent>(); f && f->current >= 0 && f->current < (int)f->forms.size()) {   // the form it is in
        const FormDef& d = f->forms[f->current];
        char buf[96];
        if (d.duration > 0.0f) std::snprintf(buf, sizeof(buf), "%s   %.0fs", GT(d.name.c_str()), std::max(0.0f, f->timeLeft));
        else std::snprintf(buf, sizeof(buf), "%s", GT(d.name.c_str()));
        ImVec2 ts = Measure(ctx.text, 18.0f, buf);
        ImVec2 p(o.x + 40, o.y + HealthBarY(s, H) - (player.Has<ProgressionComponent>() ? 66 : 36) - formLift);
        dl->AddRectFilled({p.x - 8, p.y - 3}, {p.x + ts.x + 8, p.y + ts.y + 3}, IM_COL32(60, 30, 90, 200), 10.0f);
        Text(dl, ctx.text, 18.0f, p, IM_COL32(230, 200, 255, 255), buf);
    }
    // level and experience (above the health bar)
    if (auto* pr = player.TryGet<ProgressionComponent>()) {
        ImVec2 p(o.x + 40, o.y + HealthBarY(s, H) - 34);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%s %d", GT("Lv"), pr->level);
        Text(dl, ctx.title, 22.0f, {p.x, p.y - 6}, kGold, buf);
        float lx = p.x + Measure(ctx.title, 22.0f, buf).x + 12, bw = 300 - (lx - p.x);
        int need = s.XpToNext(player);
        float k = pr->level >= pr->maxLevel ? 1.0f : glm::clamp(pr->xp / (float)std::max(need, 1), 0.0f, 1.0f);
        dl->AddRectFilled({lx - 2, p.y + 6}, {lx + bw + 2, p.y + 16}, IM_COL32(0, 0, 0, 140), 3.0f);
        dl->AddRectFilled({lx, p.y + 8}, {lx + bw * k, p.y + 14}, IM_COL32(120, 190, 255, 235), 3.0f);
    }
    // the ability bar (bottom middle, above the farming tool bar if there is one)
    auto* c = player.TryGet<AbilitiesComponent>();
    if (!c) return;
    std::vector<int> shown;
    for (size_t i = 0; i < c->list.size(); ++i) if (c->list[i].realTime && !c->list[i].key.empty()) shown.push_back((int)i);
    if (shown.empty()) return;
    float slot = 60 * sc, gap = 8 * sc;
    int n = (int)shown.size();
    float left = o.x + 400.0f, right = o.x + W - 2.0f * std::min(110.0f, H * 0.14f) - 70.0f;   // after the health bar, before the minimap
    if (n * slot + (n - 1) * gap > right - left) slot = std::max(36.0f, (right - left - (n - 1) * gap) / n);
    float total = n * slot + (n - 1) * gap;
    float x0 = o.x + W * 0.5f - total * 0.5f;
    if (x0 < left) x0 = std::max(o.x + W * 0.5f - total * 0.5f, std::min(left, right - total));
    float y0 = o.y + H - slot - (g.toolbar.empty() ? 62 : 136) * sc;
    for (int k = 0; k < n; ++k) {
        int i = shown[k];
        const AbilityDef& a = c->list[i];
        ImVec2 A(x0 + k * (slot + gap), y0), B(A.x + slot, A.y + slot);
        std::string why;
        bool ready = s.CanUseAbility(player, i, &why);
        bool locked = (a.minLevel > 1 && s.LevelOf(player) < a.minLevel) || (!a.needsFlag.empty() && !s.Flag(a.needsFlag));
        dl->AddRectFilled(A, B, IM_COL32(16, 18, 26, 215), 7.0f);
        glm::vec3 col = a.damage < 0.0f ? glm::vec3(0.45f, 0.95f, 0.55f) : a.color;
        ImU32 ring = locked ? IM_COL32(110, 110, 120, 160) : IM_COL32((int)(col.r * 255), (int)(col.g * 255), (int)(col.b * 255), 230);
        dl->AddRect(A, B, ring, 7.0f, 0, ready ? 2.5f : 1.2f);
        // name in the middle (wraps)
        float fs = 13.5f * sc;
        auto lines = Wrap(ctx.text, fs, a.name, slot - 8);
        float ty = (A.y + B.y) * 0.5f - lines.size() * fs * 0.6f + 2;
        for (auto& l : lines) {
            ImVec2 ls = Measure(ctx.text, fs, l.c_str());
            AddT(dl, ctx.text, fs, {(A.x + B.x) * 0.5f - ls.x * 0.5f, ty}, locked ? IM_COL32(140, 140, 150, 200) : kWhite, l.c_str());
            ty += fs * 1.1f;
        }
        // key at the top left
        std::string key = a.key == "Mouse Left" ? "LMB" : a.key == "Mouse Right" ? "RMB" : a.key == "Mouse Middle" ? "MMB" : a.key;
        AddT(dl, ctx.text, 12.5f * sc, {A.x + 5, A.y + 3}, kGold, key.c_str());
        // cooldown: a dark curtain that slides down
        float cd = s.AbilityCooldown(player, i);
        if (cd > 0.0f && a.cooldown > 0.0f) {
            float k2 = glm::clamp(cd / a.cooldown, 0.0f, 1.0f);
            dl->AddRectFilled({A.x + 1, B.y - (slot - 2) * k2 - 1}, {B.x - 1, B.y - 1}, IM_COL32(0, 0, 0, 150), 6.0f);
        }
        // locked / cost / ammo at the bottom
        char buf[48] = "";
        if (locked && a.minLevel > 1) std::snprintf(buf, sizeof(buf), "%s %d", GT("Lv"), a.minLevel);
        else if (a.ammo > 0 && i < (int)c->ammo.size()) std::snprintf(buf, sizeof(buf), "%d", c->ammo[i]);
        else if (!a.costStat.empty() && a.cost > 0.0f) std::snprintf(buf, sizeof(buf), "%d", (int)a.cost);
        if (buf[0]) {
            ImVec2 bs = Measure(ctx.text, 12.5f * sc, buf);
            ImU32 bc = !locked && !ready && cd <= 0.0f ? IM_COL32(255, 110, 90, 255) : a.costStat == "Mana" ? IM_COL32(130, 180, 255, 255) : IM_COL32(220, 220, 220, 220);
            AddT(dl, ctx.text, 12.5f * sc, {B.x - bs.x - 5, B.y - bs.y - 3}, bc, buf);
        }
        if (locked) dl->AddRectFilled(A, B, IM_COL32(0, 0, 0, 90), 7.0f);
    }
}

// ------------------------------------------------------------ HUD designer (3.5) ---
ImFont* GameFont(const std::string& path, ImFont* fallback) {
    if (path.empty()) return fallback;
    static std::map<std::string, ImFont*> loaded;
    auto it = loaded.find(path);
    if (it != loaded.end()) return it->second ? it->second : fallback;
    std::string full = AssetPath(path);
    ImFont* f = nullptr;
    if (std::filesystem::exists(full)) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        f = ImGui::GetIO().Fonts->AddFontFromFileTTF(full.c_str(), 18.0f, &cfg);   // sizes are dynamic (ImGui 1.92+)
    }
    loaded[path] = f;
    return f ? f : fallback;
}

std::string FillHudText(Scene& s, const std::string& text) {
    std::string out;
    Entity p = s.Player();
    auto num = [](float v) { char b[32]; std::snprintf(b, sizeof(b), "%d", (int)std::round(v)); return std::string(b); };
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '{') { out += text[i]; continue; }
        size_t e = text.find('}', i);
        if (e == std::string::npos) { out += text.substr(i); break; }
        std::string key = text.substr(i + 1, e - i - 1), arg;
        size_t colon = key.find(':');
        if (colon != std::string::npos) { arg = key.substr(colon + 1); key = key.substr(0, colon); }
        if (key == "score") out += num((float)s.game.score);
        else if (key == "money") out += num((float)(p ? s.Money(p) : s.game.score));
        else if (key == "level") out += num((float)(p ? s.LevelOf(p) : 1));
        else if (key == "xp") out += p && p.Has<ProgressionComponent>() ? num((float)p.Get<ProgressionComponent>().xp) + " / " + num((float)s.XpToNext(p)) : "";
        else if (key == "day") out += num((float)(s.calendar.enabled ? s.DayOfSeason() : s.game.day));
        else if (key == "season") out += s.calendar.enabled ? GT(s.SeasonName()) : "";
        else if (key == "time") {
            float t = s.environment.timeOfDay;
            char b[16];
            std::snprintf(b, sizeof(b), "%02d:%02d", (int)t % 24, (int)((t - std::floor(t)) * 60.0f));
            out += b;
        } else if (key == "stat") out += p ? num(s.GetStat(p, arg)) : "";
        else if (key == "max") out += p ? num(s.StatMax(p, arg)) : "";
        else if (key == "item") out += num((float)(p ? s.CountItem(p, arg) : 0));
        else if (key == "flag") out += num((float)s.Flag(arg));
        else if (key == "form") { int f = p ? s.FormOf(p) : -1; out += f >= 0 ? GT(p.Get<FormsComponent>().forms[f].name) : ""; }
        else if (key == "state") out += p ? s.BrainStateName(p) : "";
        else if (key == "lives") out += num((float)s.game.lives);
        else out += "{" + text.substr(i + 1, e - i - 1) + "}";
        i = e;
    }
    return out;
}

void DrawHudElements(Scene& s, ImDrawList* dl, ImFont* text, ImFont* title, ImVec2 o, ImVec2 size, int selected,
                     std::vector<std::pair<ImVec2, ImVec2>>* rects) {
    if (rects) rects->assign(s.hud.elements.size(), {ImVec2(0, 0), ImVec2(0, 0)});
    if (!text) text = ImGui::GetFont();
    if (!title) title = text;
    float k = std::min(size.x / 1600.0f, size.y / 900.0f);   // designed at 1600 x 900
    k = std::max(k, 0.3f);
    auto col = [](const glm::vec4& c) {
        return IM_COL32((int)(glm::clamp(c.r, 0.0f, 1.0f) * 255), (int)(glm::clamp(c.g, 0.0f, 1.0f) * 255), (int)(glm::clamp(c.b, 0.0f, 1.0f) * 255),
                        (int)(glm::clamp(c.a, 0.0f, 1.0f) * 255));
    };
    for (size_t i = 0; i < s.hud.elements.size(); ++i) {
        auto& el = s.hud.elements[i];
        if (!el.showIf.empty() && !s.Flag(el.showIf) && (int)i != selected) continue;
        std::string label = el.type == 0 || el.type == 1 ? FillHudText(s, GT(el.text)) : "";
        if (el.type == 0 && label.find_first_not_of(' ') == std::string::npos && (int)i != selected) continue;   // nothing to show ({form} when normal)
        ImVec2 sz(el.size.x * k, el.size.y * k);
        if (el.type == 0) sz = Measure(el.fontSize > 30 ? title : text, el.fontSize * k, label.c_str());
        int ax = el.anchor % 3, ay = el.anchor / 3;
        float x = ax == 0 ? el.offset.x * k : ax == 1 ? size.x * 0.5f - sz.x * 0.5f + el.offset.x * k : size.x - sz.x - el.offset.x * k;
        float y = ay == 0 ? el.offset.y * k : ay == 1 ? size.y * 0.5f - sz.y * 0.5f + el.offset.y * k : size.y - sz.y - el.offset.y * k;
        ImVec2 a(o.x + x, o.y + y), b(a.x + sz.x, a.y + sz.y);
        if (rects) (*rects)[i] = {a, b};
        switch (el.type) {
            case 0:
                if (el.back.a > 0.01f) dl->AddRectFilled({a.x - 10 * k, a.y - 4 * k}, {b.x + 10 * k, b.y + 4 * k}, col(el.back), 6.0f * k);
                Text(dl, el.fontSize > 30 ? title : text, el.fontSize * k, a, col(el.color), label.c_str());
                break;
            case 1: {   // a bar for a stat
                Entity who = s.Player();
                std::string stat = el.stat;
                if (size_t sl = stat.find('/'); sl != std::string::npos) { who = s.FindByName(stat.substr(0, sl)); stat = stat.substr(sl + 1); }
                float v = who ? s.GetStat(who, stat) : 0.0f, mx = who ? std::max(s.StatMax(who, stat), 0.001f) : 1.0f;
                float f = glm::clamp(v / mx, 0.0f, 1.0f);
                dl->AddRectFilled(a, b, col(el.back), sz.y * 0.3f);
                dl->AddRectFilled({a.x + 2, a.y + 2}, {a.x + 2 + (sz.x - 4) * f, b.y - 2}, col(el.color), sz.y * 0.3f);
                if (!label.empty()) Text(dl, text, std::min(el.fontSize, el.size.y * 0.9f) * k, {a.x + 8 * k, a.y + (sz.y - std::min(el.fontSize, el.size.y * 0.9f) * k) * 0.5f},
                                         IM_COL32(255, 255, 255, 240), label.c_str());
                break;
            }
            case 2: {
                auto tex = el.image.empty() ? nullptr : Assets::GetTexture(el.image);
                if (tex) dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)tex->Id()), a, b, {0, 0}, {1, 1}, col(el.color));
                else dl->AddRect(a, b, IM_COL32(255, 255, 255, 90), 4.0f);
                break;
            }
            default:
                dl->AddRectFilled(a, b, col(el.back), 8.0f * k);
                dl->AddRect(a, b, col(el.color), 8.0f * k, 0, 2.0f);
                break;
        }
        if ((int)i == selected) dl->AddRect({a.x - 4, a.y - 4}, {b.x + 4, b.y + 4}, IM_COL32(80, 200, 255, 255), 4.0f, 0, 2.0f);
    }
}

// Turn-based battle: turn order, the party's HP / MP, enemy bars over their heads, the command menu, damage numbers.
static void DrawBattleHud(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H, bool interactive) {
    auto& b = s.game.battle;
    float sc = std::max(0.75f, std::min(1.3f, H / 900.0f));
    auto proj = [&](const glm::vec3& p, ImVec2& out) {
        glm::vec2 q;
        if (!s.WorldToScreen(p, W, H, q)) return false;
        out = {o.x + q.x, o.y + q.y};
        return true;
    };
    dl->AddRectFilledMultiColor({o.x, o.y + H * 0.62f}, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 190),
                                IM_COL32(0, 0, 0, 190));
    // log line
    if (!b.log.empty()) {
        ImVec2 ls = Measure(ctx.text, 21 * sc, b.log.c_str());
        ImVec2 a(o.x + W * 0.5f - ls.x * 0.5f - 22, o.y + 22 * sc), c(o.x + W * 0.5f + ls.x * 0.5f + 22, o.y + 22 * sc + ls.y + 14);
        dl->AddRectFilled(a, c, IM_COL32(8, 10, 14, 200), 18.0f);
        dl->AddRect(a, c, IM_COL32(240, 205, 130, 150), 18.0f, 0, 1.5f);
        Text(dl, ctx.text, 21 * sc, {a.x + 22, a.y + 7}, kWhite, b.log.c_str());
    }
    // turn order
    if (!b.order.empty()) {
        float x = o.x + 24 * sc, y = o.y + 24 * sc;
        Text(dl, ctx.text, 15 * sc, {x, y + 4}, IM_COL32(220, 220, 220, 200), "NEXT");
        x += 50 * sc;
        for (size_t i = 0; i < b.order.size() && i < 7; ++i) {
            bool party = false;
            for (auto& u : b.units) if (u.name == b.order[i]) party = u.party;
            ImVec2 ts = Measure(ctx.text, 15 * sc, b.order[i].c_str());
            ImU32 col = party ? IM_COL32(60, 110, 200, 220) : IM_COL32(180, 50, 50, 220);
            dl->AddRectFilled({x, y}, {x + ts.x + 16, y + ts.y + 8}, col, 4.0f);
            AddT(dl, ctx.text, 15 * sc, {x + 8, y + 4}, kWhite, b.order[i].c_str());
            x += ts.x + 22;
        }
    }
    // enemies: name + bar over the head; target arrows; damage numbers
    float bounce = std::sin(ctx.elapsed * 8.0f) * 5.0f;
    for (auto& u : b.units) {
        ImVec2 p;
        if (!proj(u.head, p)) continue;
        if (!u.party && u.alive) {
            float bw = 90 * sc;
            ImVec2 ns = Measure(ctx.text, 15 * sc, u.name.c_str());
            Text(dl, ctx.text, 15 * sc, {p.x - ns.x * 0.5f, p.y - 30 * sc}, kWhite, u.name.c_str());
            dl->AddRectFilled({p.x - bw * 0.5f - 2, p.y - 10 * sc - 2}, {p.x + bw * 0.5f + 2, p.y - 3 * sc + 2}, IM_COL32(0, 0, 0, 180), 2.0f);
            dl->AddRectFilled({p.x - bw * 0.5f, p.y - 10 * sc}, {p.x - bw * 0.5f + bw * glm::clamp(u.hp / u.maxHp, 0.0f, 1.0f), p.y - 3 * sc},
                              IM_COL32(220, 70, 60, 255), 2.0f);
        }
        if (u.targeted) {
            float ty = p.y - 44 * sc + bounce;
            dl->AddTriangleFilled({p.x - 12 * sc, ty - 14 * sc}, {p.x + 12 * sc, ty - 14 * sc}, {p.x, ty + 4 * sc}, IM_COL32(255, 215, 90, 255));
            dl->AddTriangle({p.x - 12 * sc, ty - 14 * sc}, {p.x + 12 * sc, ty - 14 * sc}, {p.x, ty + 4 * sc}, IM_COL32(60, 30, 0, 255), 2.0f);
        }
    }
    for (auto& pop : b.popups) {
        ImVec2 p;
        if (!proj(pop.pos, p)) continue;
        float a = std::min(1.0f, (1.6f - pop.time) * 2.0f);
        float size = (pop.text.size() > 6 ? 26.0f : 34.0f) * sc * (1.0f + 0.4f * std::max(0.0f, 1.0f - pop.time * 6.0f));
        ImVec2 ts = Measure(ctx.title, size, pop.text.c_str());
        ImU32 c = IM_COL32((int)(pop.color.r * 255), (int)(pop.color.g * 255), (int)(pop.color.b * 255), (int)(255 * a));
        for (int k = 0; k < 4; ++k)
            AddT(dl, ctx.title, size, {p.x - ts.x * 0.5f + (k % 2 ? 2.0f : -2.0f), p.y - ts.y + (k < 2 ? 2.0f : -2.0f)}, IM_COL32(0, 0, 0, (int)(200 * a)),
                        pop.text.c_str());
        AddT(dl, ctx.title, size, {p.x - ts.x * 0.5f, p.y - ts.y}, c, pop.text.c_str());
    }
    // the party (bottom right)
    {
        float pw = 430 * sc, rowH = 58 * sc;
        int n = 0;
        for (auto& u : b.units) n += u.party;
        float x0 = o.x + W - pw - 30 * sc, y0 = o.y + H - n * rowH - 30 * sc;
        dl->AddRectFilled({x0 - 14, y0 - 12}, {x0 + pw + 14, o.y + H - 18 * sc}, IM_COL32(8, 12, 22, 215), 8.0f);
        dl->AddRect({x0 - 14, y0 - 12}, {x0 + pw + 14, o.y + H - 18 * sc}, IM_COL32(150, 180, 230, 120), 8.0f, 0, 1.5f);
        int r = 0;
        for (auto& u : b.units) {
            if (!u.party) continue;
            float y = y0 + r++ * rowH;
            if (u.acting) dl->AddRectFilled({x0 - 8, y - 4}, {x0 + pw + 8, y + rowH - 8}, IM_COL32(240, 205, 130, 50), 6.0f);
            char lv[32];
            std::snprintf(lv, sizeof(lv), "%s %d%s", GT("Lv"), u.level, u.defending ? (std::string("  ") + GT("DEF")).c_str() : "");
            Text(dl, ctx.title, 21 * sc, {x0, y}, !u.alive ? IM_COL32(170, 80, 70, 255) : u.acting ? kGold : kWhite, u.name.c_str());
            Text(dl, ctx.text, 15 * sc, {x0, y + 26 * sc}, IM_COL32(200, 210, 230, 220), lv);
            auto bar = [&](float bx, float v, float m, ImU32 c1, ImU32 c2, const char* label) {
                float bw = 130 * sc;
                dl->AddRectFilled({bx, y + 26 * sc}, {bx + bw, y + 34 * sc}, IM_COL32(0, 0, 0, 200), 2.0f);
                dl->AddRectFilledMultiColor({bx, y + 26 * sc}, {bx + bw * glm::clamp(v / std::max(m, 1.0f), 0.0f, 1.0f), y + 34 * sc}, c1, c2, c2, c1);
                char t[48];
                std::snprintf(t, sizeof(t), "%s %d/%d", GT(label), (int)v, (int)m);
                Text(dl, ctx.text, 15 * sc, {bx, y + 4 * sc}, IM_COL32(235, 240, 245, 255), t);
            };
            bar(x0 + 120 * sc, u.hp, u.maxHp, IM_COL32(90, 220, 110, 255), IM_COL32(180, 240, 120, 255), "HP");
            bar(x0 + 275 * sc, u.mp, u.maxMp, IM_COL32(70, 130, 240, 255), IM_COL32(140, 200, 255, 255), "MP");
        }
    }
    // command menu (bottom left)
    b.hover = -1;
    if (b.menuOpen && !b.options.empty()) {
        float mw = 360 * sc, rowH = 40 * sc;
        float x0 = o.x + 40 * sc, y0 = o.y + H - b.options.size() * rowH - 70 * sc;
        dl->AddRectFilled({x0 - 16, y0 - 50 * sc}, {x0 + mw + 16, o.y + H - 24 * sc}, IM_COL32(8, 12, 22, 225), 8.0f);
        dl->AddRect({x0 - 16, y0 - 50 * sc}, {x0 + mw + 16, o.y + H - 24 * sc}, IM_COL32(240, 205, 130, 170), 8.0f, 0, 1.5f);
        Text(dl, ctx.title, 24 * sc, {x0, y0 - 42 * sc}, kGold, b.title.c_str());
        ImVec2 m = ImGui::GetIO().MousePos;
        for (size_t i = 0; i < b.options.size(); ++i) {
            ImVec2 a(x0 - 6, y0 + i * rowH), c(x0 + mw + 6, y0 + (i + 1) * rowH - 4);
            bool ok = b.optionOk[i], sel = (int)i == b.selected;
            if (interactive && !Input::CursorLocked() && m.x >= a.x && m.x <= c.x && m.y >= a.y && m.y <= c.y) {
                if (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f) b.hover = (int)i;
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) b.clicked = (int)i;
            }
            if (sel) dl->AddRectFilledMultiColor(a, c, IM_COL32(240, 205, 130, 200), IM_COL32(240, 205, 130, 30), IM_COL32(240, 205, 130, 30),
                                                 IM_COL32(240, 205, 130, 200));
            char num[8];
            std::snprintf(num, sizeof(num), "%d", (int)i + 1);
            AddT(dl, ctx.text, 15 * sc, {a.x + 8, a.y + 11 * sc}, sel ? IM_COL32(30, 20, 5, 255) : IM_COL32(170, 170, 170, 200), num);
            ImU32 tc = !ok ? IM_COL32(120, 120, 120, 200) : sel ? IM_COL32(25, 18, 5, 255) : kWhite;
            AddT(dl, ctx.title, 22 * sc, {a.x + 32 * sc, a.y + 6 * sc}, tc, b.options[i].c_str());
            if (i < b.details.size() && !b.details[i].empty()) {
                ImVec2 ds = Measure(ctx.text, 15 * sc, b.details[i].c_str());
                AddT(dl, ctx.text, 15 * sc, {c.x - ds.x - 10, a.y + 11 * sc}, sel ? IM_COL32(40, 30, 10, 255) : IM_COL32(190, 200, 210, 220), b.details[i].c_str());
            }
        }
        const char* hint = "W S / 1-9 choose    E confirm    Q back";
        Text(dl, ctx.text, 15 * sc, {x0, o.y + H - 50 * sc}, IM_COL32(200, 200, 200, 200), hint);
    }
    // banner
    if (!b.banner.empty()) {
        float pop = 1.0f + 0.4f * std::max(0.0f, 1.0f - b.bannerTime * 5.0f);
        float size = 92 * sc * pop;
        ImVec2 bs = Measure(ctx.title, size, b.banner.c_str());
        ImVec2 p(o.x + W * 0.5f - bs.x * 0.5f, o.y + H * 0.3f - bs.y * 0.5f);
        dl->AddRectFilledMultiColor({o.x, p.y - 10}, {o.x + W * 0.5f, p.y + bs.y + 60 * sc}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 160),
                                    IM_COL32(0, 0, 0, 160), IM_COL32(0, 0, 0, 0));
        dl->AddRectFilledMultiColor({o.x + W * 0.5f, p.y - 10}, {o.x + W, p.y + bs.y + 60 * sc}, IM_COL32(0, 0, 0, 160), IM_COL32(0, 0, 0, 0),
                                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 160));
        ImU32 c = b.banner == "DEFEAT" ? IM_COL32(230, 80, 70, 255) : IM_COL32(255, 220, 120, 255);
        Text(dl, ctx.title, size, p, c, b.banner.c_str());
        if (!b.rewards.empty() && b.banner == "VICTORY") {
            ImVec2 rs = Measure(ctx.text, 22 * sc, b.rewards.c_str());
            Text(dl, ctx.text, 22 * sc, {o.x + W * 0.5f - rs.x * 0.5f, p.y + bs.y + 12 * sc}, kWhite, b.rewards.c_str());
        }
    }
}

// Versus fight: health bars that drain toward the middle, the round timer, round wins, special meters and banners.
static void DrawFightHud(Scene& s, HudContext& ctx, ImDrawList* dl, ImVec2 o, float W, float H) {
    auto& f = s.game.fight;
    float sc = std::max(0.7f, std::min(1.4f, W / 1600.0f));
    float top = o.y + 26 * sc, barH = 26 * sc, mid = o.x + W * 0.5f, gap = 62 * sc, barW = std::min(W * 0.4f, 640.0f * sc);
    for (int i = 0; i < 2; ++i) {
        float dir = i == 0 ? -1.0f : 1.0f;   // P1 grows to the left of the timer, P2 to the right
        float inner = mid + dir * gap, outer = inner + dir * barW;
        ImVec2 a(std::min(inner, outer), top), b(std::max(inner, outer), top + barH);
        // frame
        dl->AddRectFilled({a.x - 4, a.y - 4}, {b.x + 4, b.y + 4}, IM_COL32(10, 10, 12, 220), 4.0f);
        // lost health (red, catches up) and health (yellow to green)
        auto fill = [&](float v, ImU32 c1, ImU32 c2) {
            float len = barW * glm::clamp(v, 0.0f, 1.0f);
            ImVec2 p0 = i == 0 ? ImVec2(inner - len, a.y) : ImVec2(inner, a.y);
            ImVec2 p1 = i == 0 ? ImVec2(inner, b.y) : ImVec2(inner + len, b.y);
            dl->AddRectFilledMultiColor(p0, p1, c1, c1, c2, c2);
        };
        fill(f.shownHealth[i], IM_COL32(230, 60, 40, 255), IM_COL32(150, 20, 15, 255));
        float h = f.health[i];
        ImU32 hc1 = h > 0.3f ? IM_COL32(255, 222, 80, 255) : IM_COL32(255, 120, 60, 255);
        ImU32 hc2 = h > 0.3f ? IM_COL32(220, 160, 30, 255) : IM_COL32(200, 60, 30, 255);
        fill(h, hc1, hc2);
        dl->AddRect({a.x - 1, a.y - 1}, {b.x + 1, b.y + 1}, IM_COL32(255, 240, 200, 200), 3.0f, 0, 2.0f);
        // name + round wins
        std::string name = f.names[i];
        for (auto& ch : name) ch = (char)std::toupper((unsigned char)ch);
        ImVec2 ns = Measure(ctx.title, 24 * sc, name.c_str());
        float nx = i == 0 ? a.x : b.x - ns.x;
        Text(dl, ctx.title, 24 * sc, {nx, b.y + 6 * sc}, IM_COL32(255, 245, 225, 255), name.c_str());
        for (int k = 0; k < f.roundsToWin; ++k) {
            float px = i == 0 ? inner - 12 * sc - k * 26 * sc : inner + 12 * sc + k * 26 * sc;
            ImVec2 c(px, b.y + 20 * sc);
            bool won = k < f.wins[i];
            dl->AddCircleFilled(c, 8 * sc, won ? IM_COL32(255, 210, 70, 255) : IM_COL32(0, 0, 0, 160));
            dl->AddCircle(c, 8 * sc, IM_COL32(255, 230, 170, 220), 0, 1.5f);
        }
        // special meter at the bottom
        float mw = std::min(W * 0.28f, 420.0f * sc), mh = 12 * sc, my = o.y + H - 40 * sc;
        float mx0 = i == 0 ? o.x + 40 * sc : o.x + W - 40 * sc - mw;
        dl->AddRectFilled({mx0 - 3, my - 3}, {mx0 + mw + 3, my + mh + 3}, IM_COL32(0, 0, 0, 170), 3.0f);
        float m = glm::clamp(f.meter[i], 0.0f, 1.0f);
        float len = mw * m;
        ImVec2 m0 = i == 0 ? ImVec2(mx0, my) : ImVec2(mx0 + mw - len, my), m1 = i == 0 ? ImVec2(mx0 + len, my + mh) : ImVec2(mx0 + mw, my + mh);
        dl->AddRectFilledMultiColor(m0, m1, IM_COL32(70, 140, 255, 255), IM_COL32(140, 220, 255, 255), IM_COL32(140, 220, 255, 255), IM_COL32(70, 140, 255, 255));
        for (int k = 1; k < 3; ++k) dl->AddLine({mx0 + mw * k / 3.0f, my}, {mx0 + mw * k / 3.0f, my + mh}, IM_COL32(0, 0, 0, 200), 2.0f);
        const char* lab = m >= 0.34f ? "SPECIAL READY" : "SPECIAL";
        ImVec2 ls = Measure(ctx.text, 15 * sc, lab);
        Text(dl, ctx.text, 15 * sc, {i == 0 ? mx0 : mx0 + mw - ls.x, my - 20 * sc}, m >= 0.34f ? IM_COL32(150, 220, 255, 255) : IM_COL32(200, 200, 200, 200), lab);
        // combo counter
        if (f.combo[i] >= 2 && f.comboTime[i] > 0.0f) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d %s", f.combo[i], GT("HITS"));
            float a2 = std::min(1.0f, f.comboTime[i] * 2.0f);
            ImVec2 cs = Measure(ctx.title, 40 * sc, buf);
            float cx = i == 0 ? o.x + 40 * sc : o.x + W - 40 * sc - cs.x;
            Text(dl, ctx.title, 40 * sc, {cx, o.y + H * 0.3f}, IM_COL32(255, 200, 60, (int)(255 * a2)), buf);
        }
    }
    // timer
    {
        char buf[16];
        if (f.timed) std::snprintf(buf, sizeof(buf), "%d", (int)std::ceil(f.timer)); else std::snprintf(buf, sizeof(buf), "--");
        ImVec2 c(mid, top + barH * 0.5f + 4 * sc);
        dl->AddRectFilled({c.x - gap + 8 * sc, top - 10 * sc}, {c.x + gap - 8 * sc, top + barH + 22 * sc}, IM_COL32(10, 10, 12, 220), 6.0f);
        dl->AddRect({c.x - gap + 8 * sc, top - 10 * sc}, {c.x + gap - 8 * sc, top + barH + 22 * sc}, IM_COL32(255, 230, 170, 200), 6.0f, 0, 2.0f);
        ImVec2 ts = Measure(ctx.title, 46 * sc, buf);
        ImU32 col = f.timed && f.timer < 10.0f ? IM_COL32(255, 90, 60, 255) : IM_COL32(255, 245, 225, 255);
        Text(dl, ctx.title, 46 * sc, {c.x - ts.x * 0.5f, c.y - ts.y * 0.5f}, col, buf);
    }
    // banner: ROUND 1 / FIGHT! / K.O.
    if (!f.banner.empty()) {
        float t = f.bannerTime;
        float pop = 1.0f + 0.5f * std::max(0.0f, 1.0f - t * 5.0f);
        float size = 96 * sc * pop;
        ImVec2 bs = Measure(ctx.title, size, f.banner.c_str());
        ImVec2 p(mid - bs.x * 0.5f, o.y + H * 0.36f - bs.y * 0.5f);
        int a = (int)(255 * std::min(1.0f, t * 6.0f));
        float bandY = p.y + bs.y * 0.5f, bandH = bs.y * 0.75f + (f.sub.empty() ? 0.0f : 30 * sc);
        dl->AddRectFilledMultiColor({o.x, bandY - bandH}, {mid, bandY + bandH}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, a * 150 / 255),
                                    IM_COL32(0, 0, 0, a * 150 / 255), IM_COL32(0, 0, 0, 0));
        dl->AddRectFilledMultiColor({mid, bandY - bandH}, {o.x + W, bandY + bandH}, IM_COL32(0, 0, 0, a * 150 / 255), IM_COL32(0, 0, 0, 0),
                                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, a * 150 / 255));
        for (int k = 0; k < 6; ++k) {   // thick dark outline
            float ox = std::cos(k * 1.047f) * 4 * sc, oy = std::sin(k * 1.047f) * 4 * sc;
            AddT(dl, ctx.title, size, {p.x + ox, p.y + oy}, IM_COL32(40, 8, 0, a), f.banner.c_str());
        }
        bool fight = f.banner == "FIGHT!";
        AddT(dl, ctx.title, size, p, fight ? IM_COL32(255, 220, 90, a) : IM_COL32(255, 120, 60, a), f.banner.c_str());
        if (!f.sub.empty()) {
            ImVec2 ss = Measure(ctx.title, 30 * sc, f.sub.c_str());
            Text(dl, ctx.title, 30 * sc, {mid - ss.x * 0.5f, p.y + bs.y + 4 * sc}, IM_COL32(255, 245, 225, a), f.sub.c_str());
        }
    }
    // controls for the first seconds
    if (ctx.showHelp && ctx.elapsed < 12.0f && !f.help.empty()) {
        int a = (int)(220 * std::min(1.0f, (12.0f - ctx.elapsed) / 2.0f));
        ImVec2 hs = Measure(ctx.text, 17 * sc, f.help.c_str());
        Text(dl, ctx.text, 17 * sc, {mid - hs.x * 0.5f, o.y + H - 74 * sc}, IM_COL32(255, 255, 255, a), f.help.c_str());
    }
}

// What scripts draw (GuiPainter): a screen 1080 units tall scaled to the window.
namespace {
class ScriptPainter : public GuiPainter {
public:
    ScriptPainter(ImDrawList* d, HudContext& c, ImVec2 origin, ImVec2 size) : dl(d), ctx(c), o(origin), k(size.y / 1080.0f), w(size.x / k) {}
    ImDrawList* dl; HudContext& ctx; ImVec2 o; float k, w;
    static ImU32 C(const glm::vec4& c) {
        auto b = [](float v) { return (int)(glm::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        return IM_COL32(b(c.r), b(c.g), b(c.b), b(c.a));
    }
    ImVec2 P(float x, float y) const { return {o.x + x * k, o.y + y * k}; }
    // --- canvases: the same drawing, on a picture for a screen or a label in the world
    ImDrawList* screenList = nullptr; ImVec2 screenO; float screenK = 1.0f, screenW = 0.0f;
    std::unique_ptr<ImDrawList> canvas; std::string canvasName; int cw = 0, ch = 0; glm::vec4 canvasClear{0.0f};
    void BeginCanvas(const std::string& name, int pw, int ph, const glm::vec4& clear) override {
        if (canvas) EndCanvas();
        screenList = dl; screenO = o; screenK = k; screenW = w;
        canvas = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());
        canvas->_ResetForNewFrame();
        canvas->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;
        canvas->PushTexture(ImGui::GetIO().Fonts->TexRef);
        canvas->PushClipRect({0, 0}, {(float)pw, (float)ph});
        canvasName = name; cw = pw; ch = ph; canvasClear = clear;
        dl = canvas.get(); o = {0, 0}; k = 1.0f; w = (float)pw;
    }
    void EndCanvas() override {
        if (!canvas) return;
        std::string key = "canvas:" + canvasName;
        auto tex = Assets::GetTexture(key);
        static std::map<std::string, glm::ivec2> sizes;
        if (!tex || sizes[key] != glm::ivec2(cw, ch)) {
            std::vector<uint8_t> blank((size_t)cw * ch * 4, 0);
            tex = std::make_shared<Texture>(cw, ch, blank.data());
            Assets::SetTexture(key, tex);
            sizes[key] = {cw, ch};
        }
        canvas->PopClipRect(); canvas->PopTexture();
        ImDrawData dd;
        dd.Valid = true;
        dd.DisplaySize = {(float)cw, (float)ch};
        dd.FramebufferScale = {1, 1};
        dd.Textures = &ImGui::GetPlatformIO().Textures;
        dd.CmdLists.push_back(canvas.get()); dd.CmdListsCount = 1;
        dd.TotalVtxCount = canvas->VtxBuffer.Size; dd.TotalIdxCount = canvas->IdxBuffer.Size;
        static GLuint fbo = 0;
        if (!fbo) glGenFramebuffers(1, &fbo);
        GLint was = 0, view[4];
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &was); glGetIntegerv(GL_VIEWPORT, view);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex->Id(), 0);
        glViewport(0, 0, cw, ch);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(canvasClear.r, canvasClear.g, canvasClear.b, canvasClear.a);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(&dd);
        glBindFramebuffer(GL_FRAMEBUFFER, was); glViewport(view[0], view[1], view[2], view[3]);
        glBindTexture(GL_TEXTURE_2D, tex->Id()); glGenerateMipmap(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 0);
        canvas.reset();
        dl = screenList; o = screenO; k = screenK; w = screenW;
    }
    ~ScriptPainter() override { EndCanvas(); }
    ImFont* Font(const std::string& f) const { return f.empty() ? ctx.text : f == "title" ? ctx.title : GameFont(f, ctx.text); }
    float Width() const override { return w; }
    void Rect(float x, float y, float rw, float h, const glm::vec4& c, float round, float border) override {
        if (border > 0.0f) dl->AddRect(P(x, y), P(x + rw, y + h), C(c), round * k, 0, std::max(1.0f, border * k));
        else dl->AddRectFilled(P(x, y), P(x + rw, y + h), C(c), round * k);
    }
    void Gradient(float x, float y, float rw, float h, const glm::vec4& t, const glm::vec4& b) override {
        dl->AddRectFilledMultiColor(P(x, y), P(x + rw, y + h), C(t), C(t), C(b), C(b));
    }
    void Line(float x0, float y0, float x1, float y1, const glm::vec4& c, float thick) override {
        if (canvas) {   // on a picture the line is a filled strip
            glm::vec2 d(x1 - x0, y1 - y0); float l = glm::length(d); if (l < 1e-4f) return;
            glm::vec2 n = glm::vec2(-d.y, d.x) / l * std::max(1.0f, thick) * 0.5f;
            dl->AddQuadFilled({x0 + n.x, y0 + n.y}, {x1 + n.x, y1 + n.y}, {x1 - n.x, y1 - n.y}, {x0 - n.x, y0 - n.y}, C(c));
            return;
        }
        dl->AddLine(P(x0, y0), P(x1, y1), C(c), std::max(1.0f, thick * k));
    }
    void Circle(float x, float y, float r, const glm::vec4& c, float border) override {
        if (canvas && border > 0.0f) {
            for (int i = 0; i < 64; ++i) { float a = i * 0.0981748f, b = (i + 1.05f) * 0.0981748f; Line(x + std::cos(a) * r, y + std::sin(a) * r, x + std::cos(b) * r, y + std::sin(b) * r, c, border); }
            return;
        }
        if (border > 0.0f) dl->AddCircle(P(x, y), r * k, C(c), 0, std::max(1.0f, border * k));
        else dl->AddCircleFilled(P(x, y), r * k, C(c));
    }
    static constexpr float kLine = 1.3f;   // from one line of a paragraph to the next
    std::vector<std::pair<const char*, const char*>> Lines(float size, const std::string& text, const std::string& font, float wrap) const {
        std::vector<std::pair<const char*, const char*>> out;
        ImFont* f = Font(font);
        const char* p = text.c_str(), *end = p + text.size();
        while (p < end) {
            const char* nl = std::find(p, end, '\n');
            const char* stop = wrap > 0.0f ? std::min(nl, f->CalcWordWrapPosition(size * k, p, nl, wrap * k)) : nl;
            if (stop == p && nl != p) stop = p + 1;
            out.push_back({p, stop});
            p = stop;
            if (p < end && *p == '\n') ++p; else while (p < end && *p == ' ') ++p;
        }
        return out;
    }
    glm::vec2 Measure(float size, const std::string& text, const std::string& font, float wrap) override {
        auto l = Lines(size, text, font, wrap);
        float widest = 0.0f;
        for (auto& [from, to] : l) widest = std::max(widest, Font(font)->CalcTextSizeA(size * k, FLT_MAX, 0.0f, from, to).x);
        return {widest / k, size * (1.0f + kLine * (std::max<size_t>(l.size(), 1) - 1))};
    }
    float Text(float x, float y, float size, const std::string& text, const glm::vec4& c, const std::string& font, int align, float wrap) override {
        auto l = Lines(size, text, font, wrap);
        ImFont* f = Font(font);
        for (size_t i = 0; i < l.size(); ++i) {   // every line finds its own middle or right edge
            float lw = align ? f->CalcTextSizeA(size * k, FLT_MAX, 0.0f, l[i].first, l[i].second).x / k : 0.0f;
            if (l[i].first != l[i].second) dl->AddText(f, size * k, P(align == 1 ? x - lw * 0.5f : align == 2 ? x - lw : x, y + i * size * kLine), C(c), l[i].first, l[i].second);
        }
        return size * (1.0f + kLine * (std::max<size_t>(l.size(), 1) - 1));
    }
    void Image(const std::string& file, float x, float y, float iw, float h, const glm::vec4& tint, float degrees) override {
        auto tex = Assets::GetTexture(file);
        if (!tex) return;
        float a = glm::radians(degrees), ca = std::cos(a), sa = std::sin(a);
        ImVec2 m = P(x + iw * 0.5f, y + h * 0.5f);
        auto at = [&](float dx, float dy) { dx *= iw * 0.5f * k; dy *= h * 0.5f * k; return ImVec2(m.x + dx * ca - dy * sa, m.y + dx * sa + dy * ca); };
        dl->AddImageQuad((ImTextureID)(intptr_t)tex->Id(), at(-1, -1), at(1, -1), at(1, 1), at(-1, 1), {0, 1}, {1, 1}, {1, 0}, {0, 0}, C(tint));
    }
    glm::vec2 Mouse() const override { ImVec2 p = ImGui::GetIO().MousePos; return {(p.x - o.x) / k, (p.y - o.y) / k}; }
    void Touch(const std::string& key, float x, float y, float tw, float h, bool toggle) override {
        int code = key == "Mouse1" ? -2 : key == "Mouse2" ? -3 : KeyFromName(key);
        if (code == -1 || !Input::TouchDevice()) return;
        ImVec2 a = P(x, y), b = P(x + tw, y + h);
        Input::TouchZone(code, {a.x, a.y}, {b.x, b.y}, toggle);
    }
    bool Clicked(int button) const override { return ImGui::IsMouseClicked(button) || Input::MousePressed(button); }
    std::string Typed() const override {
        std::string out;
        for (ImWchar c : ImGui::GetIO().InputQueueCharacters) {
            if (c < 32 || c == 127) continue;
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        }
        return out;
    }
    bool Tapped(const std::string& key) const override {
        static const std::map<std::string, ImGuiKey> keys{{"Enter", ImGuiKey_Enter}, {"Backspace", ImGuiKey_Backspace}, {"Escape", ImGuiKey_Escape},
            {"Up", ImGuiKey_UpArrow}, {"Down", ImGuiKey_DownArrow}, {"Left", ImGuiKey_LeftArrow}, {"Right", ImGuiKey_RightArrow}, {"Tab", ImGuiKey_Tab},
            {"PageUp", ImGuiKey_PageUp}, {"PageDown", ImGuiKey_PageDown}, {"Space", ImGuiKey_Space}};
        auto it = keys.find(key);
        return it != keys.end() && (ImGui::IsKeyPressed(it->second, true) || (Input::TouchDevice() && Input::KeyPressed(KeyFromName(key))));
    }
};
}   // namespace

HudAction GameHud(Scene& s, HudContext& ctx, ImVec2 o, ImVec2 size, float dt, bool interactive) {
    HudAction action = HudAction::None;
    if (!ctx.text) ctx.text = ImGui::GetFont();
    if (!ctx.title) ctx.title = ctx.text;
    ctx.elapsed += dt;
    ImDrawList* dl = ctx.behindWindows ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    dl->PushClipRect(o, {o.x + size.x, o.y + size.y}, true);
    auto& g = s.game;
    auto& hud = s.hud;
    Entity player = s.Player();
    bool cinematic = (bool)s.ActiveCinematic();
    float W = size.x, H = size.y;
    bool is3D = true;
    if (Entity cam = s.PrimaryCamera()) if (auto* cc = cam.TryGet<CameraComponent>()) is3D = !cc->orthographic;
    if (player && hud.minimap && is3D) ctx.map.Update(s, player.Transform().position);
    if (cinematic) { dl->PopClipRect(); return action; }
    if (!ctx.behindWindows || s.game.scriptMenus) {
        ScriptPainter painter(dl, ctx, o, size);
        s.DrawGui(painter);
    }
    if (g.choice.open) {   // a menu of choices on top of everything
        DrawChoiceMenu(s, ctx, dl, o, W, H, interactive);
        DrawLifeHud(s, ctx, dl, o, W, H);
        dl->PopClipRect();
        return action;
    }
    if (g.bag.open) {      // the inventory screen (3.8)
        DrawBag(s, ctx, dl, o, W, H, interactive);
        dl->PopClipRect();
        return action;
    }
    if (g.battle.active) {   // turn-based battles get the whole screen
        DrawBattleHud(s, ctx, dl, o, W, H, interactive);
        DrawStoryToasts(s, ctx, dl, o, W, H);
        dl->PopClipRect();
        return action;
    }
    if (s.InDialog()) {   // conversations get the whole screen
        DrawConversation(s, ctx, dl, o, W, H, interactive);
        DrawStoryToasts(s, ctx, dl, o, W, H);
        dl->PopClipRect();
        return action;
    }
    if (ctx.journalOpen) {
        DrawJournal(s, ctx, dl, o, W, H);
        dl->PopClipRect();
        return action;
    }

    if (g.fight.active) DrawFightHud(s, ctx, dl, o, W, H);
    // damage flash / low health pulse
    if (g.damageFlash > 0.0f) {
        int a = (int)(150 * std::min(1.0f, g.damageFlash));
        dl->AddRectFilledMultiColor(o, {o.x + W, o.y + H * 0.25f}, IM_COL32(170, 0, 0, a), IM_COL32(170, 0, 0, a), IM_COL32(170, 0, 0, 0), IM_COL32(170, 0, 0, 0));
        dl->AddRectFilledMultiColor({o.x, o.y + H * 0.75f}, {o.x + W, o.y + H}, IM_COL32(170, 0, 0, 0), IM_COL32(170, 0, 0, 0), IM_COL32(170, 0, 0, a), IM_COL32(170, 0, 0, a));
    }
    // title + objective (+ items)
    if (!s.hudTitle.empty() || !s.hudObjective.empty()) {
        ImVec2 p(o.x + 40, o.y + 70);
        dl->AddRectFilledMultiColor({o.x, p.y - 18}, {o.x + 560, p.y + 66 + (g.items.empty() ? 0 : 24)}, IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 0),
                                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 150));
        ImVec2 d(p.x + 12, p.y + 14);
        dl->AddQuad({d.x, d.y - 12}, {d.x + 12, d.y}, {d.x, d.y + 12}, {d.x - 12, d.y}, kGold, 2.0f);
        dl->AddQuadFilled({d.x, d.y - 5}, {d.x + 5, d.y}, {d.x, d.y + 5}, {d.x - 5, d.y}, kGold);
        if (!s.hudTitle.empty()) Text(dl, ctx.title, 30.0f, {p.x + 36, p.y - 2}, kGold, s.hudTitle.c_str());
        if (!s.hudObjective.empty()) {
            dl->AddCircleFilled({p.x + 42, p.y + 48}, 3.0f, kWhite);
            Text(dl, ctx.text, 21.0f, {p.x + 54, p.y + 36}, kWhite, s.hudObjective.c_str());
        }
        if (!g.items.empty()) {
            std::string items = GT("Items: ");   // grouped: "Turnip x5, Potion x2"
            std::vector<std::pair<std::string, int>> counts;
            for (auto& it : g.items) {
                bool found = false;
                for (auto& c : counts) if (c.first == it) { ++c.second; found = true; }
                if (!found) counts.push_back({it, 1});
            }
            for (size_t i = 0; i < counts.size(); ++i)
                items += (i ? ", " : "") + GT(counts[i].first) + (counts[i].second > 1 ? " x" + std::to_string(counts[i].second) : "");
            Text(dl, ctx.text, 17.0f, {p.x + 54, p.y + 64}, IM_COL32(200, 220, 255, 230), items.c_str());
        }
    }
    // tracked quest
    if (!g.trackedQuest.empty() && s.QuestStatus(g.trackedQuest) == 1) {
        if (const Quest* q = s.FindQuest(g.trackedQuest)) {
            float qy = o.y + ((!s.hudTitle.empty() || !s.hudObjective.empty()) ? 70.0f + 66.0f + (g.items.empty() ? 0 : 24) + 16.0f : 70.0f);
            ImVec2 p(o.x + 40, qy);
            int step = s.QuestStep(q->id);
            std::string stepText = step < (int)q->steps.size() ? q->steps[step] : "";
            float pulse = std::max(0.0f, 1.0f - (g.time - g.questState[q->id].changed) / 2.0f);
            dl->AddRectFilledMultiColor({o.x, p.y - 8}, {o.x + 480, p.y + 56}, IM_COL32(0, 0, 0, 130), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                        IM_COL32(0, 0, 0, 130));
            dl->AddRectFilled({p.x, p.y}, {p.x + 3, p.y + 46}, IM_COL32(240, 205, 130, (int)(160 + 95 * pulse)));
            Text(dl, ctx.title, 22.0f, {p.x + 14, p.y - 2}, kGold, (q->title.empty() ? q->id : q->title).c_str());
            if (!stepText.empty()) Text(dl, ctx.text, 18.0f, {p.x + 14, p.y + 24}, IM_COL32(235, 235, 235, 235), stepText.c_str());
        }
    }
    // compass
    if (hud.compass && is3D) {
        float heading = std::fmod(-CameraYaw(s) + 3600.0f, 360.0f);
        Compass(dl, ctx, heading, {o.x + W * 0.5f, o.y + 36.0f}, std::min(700.0f, W * 0.45f));
    }
    // score / collectibles / timer (top right)
    float ty = o.y + (hud.compass && is3D ? 70.0f : 24.0f);
    if (hud.score && (g.score != 0 || g.collectiblesTotal > 0)) {
        char buf[96];
        if (g.collectiblesTotal > 0) std::snprintf(buf, sizeof(buf), "%d / %d", g.collectiblesTaken, g.collectiblesTotal);
        else std::snprintf(buf, sizeof(buf), "%s  %d", GT(hud.scoreLabel.c_str()), g.score);
        ImVec2 ts = Measure(ctx.title, 28.0f, buf);
        float x = o.x + W - ts.x - 36;
        if (g.collectiblesTotal > 0) {
            ImVec2 c(x - 18, ty + 15);
            dl->AddCircleFilled(c, 10, IM_COL32(240, 190, 60, 255));
            dl->AddCircle(c, 10, IM_COL32(120, 80, 10, 255), 0, 2.0f);
            if (g.score != 0) {
                char sc[48];
                std::snprintf(sc, sizeof(sc), "%s %d", GT(hud.scoreLabel.c_str()), g.score);
                ImVec2 ss = Measure(ctx.text, 18.0f, sc);
                Text(dl, ctx.text, 18.0f, {o.x + W - ss.x - 36, ty + 36}, kWhite, sc);
            }
        }
        Text(dl, ctx.title, 28.0f, {x, ty}, kGold, buf);
        ty += g.score != 0 && g.collectiblesTotal > 0 ? 64 : 40;
    }
    if (hud.timer) {
        char buf[32];
        int t = (int)g.time;
        std::snprintf(buf, sizeof(buf), "%02d:%02d", t / 60, t % 60);
        ImVec2 ts = Measure(ctx.title, 26.0f, buf);
        Text(dl, ctx.title, 26.0f, {o.x + W - ts.x - 36, ty}, kWhite, buf);
    }
    // health (bottom left)
    if (player && hud.health) {
        if (auto* h = player.TryGet<HealthComponent>()) {
            float k = h->maxHp > 0 ? h->hp / h->maxHp : 0.0f;
            ImVec2 p(o.x + 40, o.y + HealthBarY(s, H));
            float wbar = 300;
            dl->AddRectFilled({p.x - 4, p.y - 4}, {p.x + wbar + 4, p.y + 22}, IM_COL32(0, 0, 0, 140), 5.0f);
            ImU32 col = k > 0.5f ? IM_COL32(110, 210, 110, 235) : k > 0.25f ? IM_COL32(235, 190, 70, 235) : IM_COL32(230, 70, 60, 235);
            if (k < 0.25f && std::fmod(ctx.elapsed, 0.8f) < 0.4f) col = IM_COL32(255, 110, 90, 255);
            dl->AddRectFilled(p, {p.x + wbar * k, p.y + 18}, col, 4.0f);
            for (int i = 1; i < 10; ++i) dl->AddLine({p.x + wbar * i / 10.0f, p.y}, {p.x + wbar * i / 10.0f, p.y + 18}, IM_COL32(0, 0, 0, 90));
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d", (int)std::ceil(h->hp));
            Text(dl, ctx.text, 18.0f, {p.x + wbar + 12, p.y - 1}, kWhite, buf);
            if (g.godMode) Text(dl, ctx.text, 15.0f, {p.x, p.y - 22}, IM_COL32(150, 220, 255, 255), "INVINCIBLE (test)");
            // stamina + mana under the health bar
            float by = p.y + 26;
            if (g.staminaMax > 0.0f) {
                float k2 = glm::clamp(g.stamina / g.staminaMax, 0.0f, 1.0f);
                dl->AddRectFilled({p.x - 2, by - 2}, {p.x + wbar * 0.8f + 2, by + 8}, IM_COL32(0, 0, 0, 120), 3.0f);
                dl->AddRectFilled({p.x, by}, {p.x + wbar * 0.8f * k2, by + 6}, IM_COL32(235, 215, 120, 220), 3.0f);
                by += 12;
            }
            if (g.manaMax > 0.0f) {
                float k3 = glm::clamp(g.mana / g.manaMax, 0.0f, 1.0f);
                dl->AddRectFilled({p.x - 2, by - 2}, {p.x + wbar * 0.8f + 2, by + 8}, IM_COL32(0, 0, 0, 120), 3.0f);
                dl->AddRectFilled({p.x, by}, {p.x + wbar * 0.8f * k3, by + 6}, IM_COL32(90, 150, 255, 230), 3.0f);
                by += 12;
            }
            if (StatsUnderHealth(s))   // the player's stats (Stats component): mana, stamina, thirst...
                for (auto& nb : g.needs) {
                    float v = glm::clamp(nb.value, 0.0f, 1.0f);
                    dl->AddRectFilled({p.x - 2, by - 2}, {p.x + wbar * 0.8f + 2, by + 8}, IM_COL32(0, 0, 0, 120), 3.0f);
                    dl->AddRectFilled({p.x, by}, {p.x + wbar * 0.8f * v, by + 6},
                                      IM_COL32((int)(nb.color.r * 255), (int)(nb.color.g * 255), (int)(nb.color.b * 255), 235), 3.0f);
                    Text(dl, ctx.text, 13.0f, {p.x + wbar * 0.8f + 8, by - 5}, IM_COL32(230, 230, 230, 220), nb.name.c_str());
                    by += 14;
                }
        }
    }
    // minimap + speedometer + ammo (bottom right)
    float mapR = std::min(110.0f, H * 0.14f);
    ImVec2 mapC(o.x + W - mapR - 34, o.y + H - mapR - 34);
    bool showMap = player && hud.minimap && is3D && ctx.map.Texture();
    if (showMap) Minimap(s, ctx, dl, mapC, mapR, player);
    float infoY = showMap ? mapC.y - mapR - 40 : o.y + H - 60;
    if (player) {
        auto* sc = player.TryGet<ScriptComponent>();
        auto* rb = player.TryGet<RigidBodyComponent>();
        if (sc && (sc->Has("Vehicle") || sc->Has("Mount")) && rb) {
            float kmh = glm::length(glm::vec2(rb->velocity.x, rb->velocity.z)) * 3.6f;
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d", (int)kmh);
            ImVec2 ts = Measure(ctx.title, 40.0f, buf);
            float x = o.x + W - ts.x - 80;
            Text(dl, ctx.title, 40.0f, {x, infoY - 10}, kWhite, buf);
            Text(dl, ctx.text, 16.0f, {x + ts.x + 6, infoY + 12}, IM_COL32(220, 220, 220, 220), sc->Has("Mount") ? "km/h" : "km/h");
            infoY -= 48;
        }
    }
    if (g.ammo >= 0) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%s  %d", GT("AMMO"), g.ammo);
        ImVec2 ts = Measure(ctx.title, 24.0f, buf);
        Text(dl, ctx.title, 24.0f, {o.x + W - ts.x - 36, infoY}, g.ammo > 0 ? kWhite : IM_COL32(255, 110, 90, 255), buf);
    }
    // crosshair
    if (hud.crosshair && !g.crosshair.empty() && !s.InDialog() && g.result == 0) {
        ImVec2 c(o.x + W * 0.5f, o.y + H * 0.5f);
        ImU32 col = IM_COL32(255, 255, 255, 220);
        float gap = 5, len = 9;
        dl->AddLine({c.x - gap - len, c.y}, {c.x - gap, c.y}, col, 2.0f);
        dl->AddLine({c.x + gap, c.y}, {c.x + gap + len, c.y}, col, 2.0f);
        dl->AddLine({c.x, c.y - gap - len}, {c.x, c.y - gap}, col, 2.0f);
        dl->AddLine({c.x, c.y + gap}, {c.x, c.y + gap + len}, col, 2.0f);
        dl->AddCircleFilled(c, 1.5f, col);
    }
    // interaction prompt
    if (!s.hudPrompt.empty() && !s.InDialog() && g.result == 0) {
        const char* txt = s.hudPrompt.c_str();
        ImVec2 ts = Measure(ctx.text, 22.0f, txt);
        ImVec2 c(o.x + W * 0.5f, o.y + H * 0.68f);
        dl->AddRectFilled({c.x - ts.x * 0.5f - 18, c.y - 8}, {c.x + ts.x * 0.5f + 18, c.y + ts.y + 8}, IM_COL32(0, 0, 0, 150), 6.0f);
        // first word is the key: draw it as a keycap
        std::string sTxt = txt;
        size_t sp = sTxt.find("   ");
        if (sp != std::string::npos && sp <= 2) {
            std::string key = sTxt.substr(0, sp), rest = sTxt.substr(sp + 3);
            ImVec2 ks = Measure(ctx.text, 22.0f, key.c_str()), rs = Measure(ctx.text, 22.0f, rest.c_str());
            float total = ks.x + 18 + 12 + rs.x;
            float x = c.x - total * 0.5f;
            dl->AddRect({x, c.y - 3}, {x + ks.x + 18, c.y + ks.y + 3}, kGold, 4.0f, 0, 2.0f);
            Text(dl, ctx.text, 22.0f, {x + 9, c.y}, kGold, key.c_str(), false);
            Text(dl, ctx.text, 22.0f, {x + ks.x + 30, c.y}, IM_COL32(245, 225, 175, 255), rest.c_str());
        } else Text(dl, ctx.text, 22.0f, {c.x - ts.x * 0.5f, c.y}, IM_COL32(245, 225, 175, 255), txt);
    }
    // centre message (not under a menu: it would cover the menu's title)
    if (g.messageTime > 0.0f && !g.message.empty() && !ctx.behindWindows) {
        float a = std::min(1.0f, g.messageTime * 2.0f);
        float fs = std::max(20.0f, std::min(30.0f, H / 30.0f));
        auto lines = Wrap(ctx.title, fs, g.message, W * 0.8f);   // long messages wrap on small windows
        float lh = fs * 1.2f, bw = 0.0f;
        for (auto& l : lines) bw = std::max(bw, Measure(ctx.title, fs, l.c_str()).x);
        float y = o.y + H * 0.28f;
        dl->AddRectFilled({o.x + (W - bw) * 0.5f - 30, y - 12}, {o.x + (W + bw) * 0.5f + 30, y + lines.size() * lh + 8}, IM_COL32(0, 0, 0, (int)(130 * a)), 8.0f);
        for (auto& l : lines) {
            ImVec2 ts = Measure(ctx.title, fs, l.c_str());
            Text(dl, ctx.title, fs, {o.x + (W - ts.x) * 0.5f, y}, IM_COL32(255, 235, 190, (int)(255 * a)), l.c_str());
            y += lh;
        }
    }
    DrawLifeHud(s, ctx, dl, o, W, H);
    DrawCombatHud(s, ctx, dl, o, W, H);
    DrawHudElements(s, dl, ctx.text, ctx.title, o, {W, H});
    DrawStoryToasts(s, ctx, dl, o, W, H);
    // help line for the first seconds
    if (ctx.showHelp && !g.scriptMenus && ctx.elapsed < 10.0f && g.result == 0 && !g.fight.active) {
        int a = (int)(200 * std::min(1.0f, (10.0f - ctx.elapsed) / 2.0f));
        bool fighter = player && player.Has<AbilitiesComponent>() && player.Get<AbilitiesComponent>().playerKeys;
        const char* help = g.clickToMove ? "Click: walk / use  |  Shift+click: queue  |  Q E turn  |  Wheel zoom  |  WASD camera  |  Esc menu"
                         : fighter && is3D ? (s.combat.lockOn ? "WASD move  |  Click and keys on the bar: abilities  |  Tab lock on  |  E interact  |  Esc menu"
                                                              : "WASD move  |  Click and keys on the bar: abilities  |  E interact  |  Esc menu")
                         : !g.toolbar.empty() ? "WASD move  |  1-9 tools  |  Click or F: use  |  E interact  |  Esc menu"
                         : is3D ? (s.quests.empty() ? "WASD move  |  Shift run  |  Space jump  |  E interact  |  F drive / ride  |  M map  |  Esc menu"
                                                    : "WASD move  |  Shift run  |  Space jump  |  E interact  |  F drive / ride  |  M map  |  J quests  |  Esc menu")
                                : "A / D move  |  Space jump  |  Esc menu";
        ImVec2 ts = Measure(ctx.text, 17.0f, help);
        Text(dl, ctx.text, 17.0f, {o.x + (W - ts.x) * 0.5f, o.y + H - 34}, IM_COL32(255, 255, 255, a), help);
    }
    // full map
    if (ctx.mapOpen && player) FullMap(s, ctx, dl, o, size, player);
    // "Choose your class"
    if (g.choosingClass) {
        dl->AddRectFilled(o, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 185));
        const char* head = "CHOOSE YOUR CLASS";
        ImVec2 hs = Measure(ctx.title, 44.0f, head);
        Text(dl, ctx.title, 44.0f, {o.x + (W - hs.x) * 0.5f, o.y + H * 0.16f}, kGold, head);
        const auto& cls = s.Classes();
        int n = std::min((int)cls.size(), 9);
        float cw = std::min(220.0f, (W - 120) / std::max(n, 1) - 16), ch = 300;
        float total = cw * n + 16 * (n - 1);
        float x0 = o.x + (W - total) * 0.5f, y0 = o.y + H * 0.27f;
        ImVec2 mouse = ImGui::GetIO().MousePos;
        for (int i = 0; i < n; ++i) {
            const Scene::CharacterClass& c = cls[i];
            ImU32 col = ImGui::ColorConvertFloat4ToU32({c.color.r, c.color.g, c.color.b, 1.0f});
            ImVec2 a(x0 + i * (cw + 16), y0), b(a.x + cw, a.y + ch);
            bool hover = mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
            dl->AddRectFilled(a, b, hover ? IM_COL32(40, 36, 28, 245) : IM_COL32(22, 22, 20, 235), 10.0f);
            dl->AddRect(a, b, hover ? kGold : IM_COL32(120, 110, 90, 200), 10.0f, 0, hover ? 3.0f : 1.5f);
            dl->AddCircleFilled({a.x + cw * 0.5f, a.y + 62}, 34, col);
            char num[4];
            std::snprintf(num, sizeof(num), "%d", i + 1);
            ImVec2 ns = Measure(ctx.title, 34.0f, num);
            Text(dl, ctx.title, 34.0f, {a.x + (cw - ns.x) * 0.5f, a.y + 44}, IM_COL32(20, 20, 20, 255), num, false);
            ImVec2 ts = Measure(ctx.title, 26.0f, c.name.c_str());
            Text(dl, ctx.title, 26.0f, {a.x + (cw - ts.x) * 0.5f, a.y + 110}, kWhite, c.name.c_str());
            AddT(dl, ctx.text, 15.0f, {a.x + 14, a.y + 146}, IM_COL32(210, 210, 200, 230), c.description.c_str(), nullptr, cw - 28);
            // stat bars
            struct Bar { const char* l; float v, max; ImU32 col; } bars[4] = {
                {"Health", c.hp, 200.0f, IM_COL32(220, 70, 60, 255)}, {"Stamina", c.stamina, 200.0f, IM_COL32(230, 190, 60, 255)},
                {"Mana", c.mana, 200.0f, IM_COL32(80, 140, 255, 255)}, {"Attack", c.damage, 50.0f, IM_COL32(230, 230, 230, 255)}};
            for (int k = 0; k < 4; ++k) {
                float by = a.y + ch - 92 + k * 20;
                AddT(dl, ctx.text, 13.0f, {a.x + 14, by - 2}, IM_COL32(190, 190, 180, 220), bars[k].l);
                float bx = a.x + 76, bw = cw - 90;
                dl->AddRectFilled({bx, by + 3}, {bx + bw, by + 11}, IM_COL32(60, 60, 60, 200), 3.0f);
                dl->AddRectFilled({bx, by + 3}, {bx + bw * std::min(1.0f, bars[k].v / bars[k].max), by + 11}, bars[k].col, 3.0f);
            }
            if (interactive && hover && ImGui::IsMouseClicked(0)) { g.chosenClass = i; g.choosingClass = false; }
        }
        for (int i = 0; i < n; ++i)
            if (interactive && ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i))) { g.chosenClass = i; g.choosingClass = false; }
        char hintBuf[64];
        std::snprintf(hintBuf, sizeof(hintBuf), "%s 1-%d", GT("Click a class or press"), n);
        const char* hint = hintBuf;
        ImVec2 hs2 = Measure(ctx.text, 18.0f, hint);
        Text(dl, ctx.text, 18.0f, {o.x + (W - hs2.x) * 0.5f, y0 + ch + 30}, IM_COL32(220, 220, 220, 220), hint);
    }
    // win / lose
    if (g.result != 0) {
        dl->AddRectFilled(o, {o.x + W, o.y + H}, IM_COL32(0, 0, 0, 170));
        const char* big = g.result == 1 ? "VICTORY" : "GAME OVER";
        ImU32 col = g.result == 1 ? kGold : IM_COL32(235, 90, 80, 255);
        ImVec2 ts = Measure(ctx.title, 72.0f, big);
        Text(dl, ctx.title, 72.0f, {o.x + (W - ts.x) * 0.5f, o.y + H * 0.33f}, col, big);
        ImVec2 rs = Measure(ctx.text, 24.0f, g.resultText.c_str());
        Text(dl, ctx.text, 24.0f, {o.x + (W - rs.x) * 0.5f, o.y + H * 0.33f + 86}, kWhite, g.resultText.c_str());
        char stats[96];
        int t = (int)g.time;
        std::snprintf(stats, sizeof(stats), "%s %02d:%02d   %s %d", GT("Time"), t / 60, t % 60, GT(hud.scoreLabel.c_str()), g.score);
        ImVec2 ss = Measure(ctx.text, 18.0f, stats);
        Text(dl, ctx.text, 18.0f, {o.x + (W - ss.x) * 0.5f, o.y + H * 0.33f + 124}, IM_COL32(200, 200, 200, 230), stats);
        if (interactive) {
            ImGui::SetNextWindowPos({o.x + W * 0.5f, o.y + H * 0.33f + 190}, ImGuiCond_Always, {0.5f, 0.0f});
            ImGui::SetNextWindowBgAlpha(0.0f);
            ImGui::Begin("##result", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
            if (ImGui::Button((std::string(GT("Play again")) + "  (R)").c_str(), {220, 44}) || ImGui::IsKeyPressed(ImGuiKey_R)) action = HudAction::Restart;
            ImGui::SameLine();
            if (ImGui::Button(GT("Quit"), {140, 44})) action = HudAction::Quit;
            ImGui::End();
        }
    }
    dl->PopClipRect();
    return action;
}

} // namespace ember::ui
