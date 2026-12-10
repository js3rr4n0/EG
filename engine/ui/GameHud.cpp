#include "ember/ui/GameHud.h"
#include "ember/Scene.h"
#include "ember/Script.h"
#include "ember/Window.h"

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

namespace ember::ui {

static const ImU32 kGold = IM_COL32(240, 205, 130, 255);
static const ImU32 kWhite = IM_COL32(240, 240, 240, 240);

static void Text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const char* t, bool shadow = true) {
    if (shadow) dl->AddText(f, size, {p.x + 1.5f, p.y + 1.5f}, IM_COL32(0, 0, 0, (col >> 24) * 160 / 255), t);
    dl->AddText(f, size, p, col, t);
}
static ImVec2 Measure(ImFont* f, float size, const char* t) { return f->CalcTextSizeA(size, FLT_MAX, 0.0f, t); }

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
            dl->AddText(ctx.text, 20.0f, {x - ts.x * 0.5f, center.y - 14}, col, n);
        } else dl->AddLine({x, center.y + 6}, {x, center.y + 12}, col, 1.5f);
    }
    dl->AddTriangleFilled({center.x - 6, center.y + 22}, {center.x + 6, center.y + 22}, {center.x, center.y + 14}, IM_COL32(255, 190, 90, 230));
}

HudAction GameHud(Scene& s, HudContext& ctx, ImVec2 o, ImVec2 size, float dt, bool interactive) {
    HudAction action = HudAction::None;
    if (!ctx.text) ctx.text = ImGui::GetFont();
    if (!ctx.title) ctx.title = ctx.text;
    ctx.elapsed += dt;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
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
            std::string items = "Items: ";
            for (size_t i = 0; i < g.items.size(); ++i) items += (i ? ", " : "") + g.items[i];
            Text(dl, ctx.text, 17.0f, {p.x + 54, p.y + 64}, IM_COL32(200, 220, 255, 230), items.c_str());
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
        else std::snprintf(buf, sizeof(buf), "%s  %d", hud.scoreLabel.c_str(), g.score);
        ImVec2 ts = Measure(ctx.title, 28.0f, buf);
        float x = o.x + W - ts.x - 36;
        if (g.collectiblesTotal > 0) {
            ImVec2 c(x - 18, ty + 15);
            dl->AddCircleFilled(c, 10, IM_COL32(240, 190, 60, 255));
            dl->AddCircle(c, 10, IM_COL32(120, 80, 10, 255), 0, 2.0f);
            if (g.score != 0) {
                char sc[48];
                std::snprintf(sc, sizeof(sc), "%s %d", hud.scoreLabel.c_str(), g.score);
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
            ImVec2 p(o.x + 40, o.y + H - 64);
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
        std::snprintf(buf, sizeof(buf), "AMMO  %d", g.ammo);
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
    // centre message
    if (g.messageTime > 0.0f && !g.message.empty()) {
        float a = std::min(1.0f, g.messageTime * 2.0f);
        ImVec2 ts = Measure(ctx.title, 30.0f, g.message.c_str());
        ImVec2 p(o.x + (W - ts.x) * 0.5f, o.y + H * 0.28f);
        dl->AddRectFilled({p.x - 30, p.y - 12}, {p.x + ts.x + 30, p.y + ts.y + 12}, IM_COL32(0, 0, 0, (int)(130 * a)), 8.0f);
        Text(dl, ctx.title, 30.0f, p, IM_COL32(255, 235, 190, (int)(255 * a)), g.message.c_str());
    }
    // dialogue
    if (s.InDialog() && g.dialogIndex < (int)g.dialogLines.size()) {
        float bw = std::min(900.0f, W * 0.8f), bh = 130;
        ImVec2 a(o.x + (W - bw) * 0.5f, o.y + H - bh - 40), b(a.x + bw, a.y + bh);
        dl->AddRectFilled(a, b, IM_COL32(10, 12, 10, 225), 10.0f);
        dl->AddRect(a, b, kGold, 10.0f, 0, 2.0f);
        Text(dl, ctx.title, 24.0f, {a.x + 24, a.y + 14}, kGold, g.dialogName.c_str());
        const std::string& line = g.dialogLines[g.dialogIndex];
        dl->AddText(ctx.text, 21.0f, {a.x + 24, a.y + 52}, kWhite, line.c_str(), nullptr, bw - 48);
        const char* more = g.dialogIndex + 1 < (int)g.dialogLines.size() ? "E  continue" : "E  close";
        ImVec2 ms = Measure(ctx.text, 16.0f, more);
        Text(dl, ctx.text, 16.0f, {b.x - ms.x - 20, b.y - 28}, IM_COL32(220, 200, 150, 220), more);
    }
    // help line for the first seconds
    if (ctx.showHelp && ctx.elapsed < 10.0f && g.result == 0) {
        int a = (int)(200 * std::min(1.0f, (10.0f - ctx.elapsed) / 2.0f));
        const char* help = is3D ? "WASD move  |  Shift run  |  Space jump  |  E interact  |  F drive / ride  |  M map  |  Esc menu"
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
            dl->AddText(ctx.text, 15.0f, {a.x + 14, a.y + 146}, IM_COL32(210, 210, 200, 230), c.description.c_str(), nullptr, cw - 28);
            // stat bars
            struct Bar { const char* l; float v, max; ImU32 col; } bars[4] = {
                {"Health", c.hp, 200.0f, IM_COL32(220, 70, 60, 255)}, {"Stamina", c.stamina, 200.0f, IM_COL32(230, 190, 60, 255)},
                {"Mana", c.mana, 200.0f, IM_COL32(80, 140, 255, 255)}, {"Attack", c.damage, 50.0f, IM_COL32(230, 230, 230, 255)}};
            for (int k = 0; k < 4; ++k) {
                float by = a.y + ch - 92 + k * 20;
                dl->AddText(ctx.text, 13.0f, {a.x + 14, by - 2}, IM_COL32(190, 190, 180, 220), bars[k].l);
                float bx = a.x + 76, bw = cw - 90;
                dl->AddRectFilled({bx, by + 3}, {bx + bw, by + 11}, IM_COL32(60, 60, 60, 200), 3.0f);
                dl->AddRectFilled({bx, by + 3}, {bx + bw * std::min(1.0f, bars[k].v / bars[k].max), by + 11}, bars[k].col, 3.0f);
            }
            if (interactive && hover && ImGui::IsMouseClicked(0)) { g.chosenClass = i; g.choosingClass = false; }
        }
        for (int i = 0; i < n; ++i)
            if (interactive && ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i))) { g.chosenClass = i; g.choosingClass = false; }
        char hintBuf[64];
        std::snprintf(hintBuf, sizeof(hintBuf), "Click a class or press 1-%d", n);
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
        std::snprintf(stats, sizeof(stats), "Time %02d:%02d   %s %d", t / 60, t % 60, hud.scoreLabel.c_str(), g.score);
        ImVec2 ss = Measure(ctx.text, 18.0f, stats);
        Text(dl, ctx.text, 18.0f, {o.x + (W - ss.x) * 0.5f, o.y + H * 0.33f + 124}, IM_COL32(200, 200, 200, 230), stats);
        if (interactive) {
            ImGui::SetNextWindowPos({o.x + W * 0.5f, o.y + H * 0.33f + 190}, ImGuiCond_Always, {0.5f, 0.0f});
            ImGui::SetNextWindowBgAlpha(0.0f);
            ImGui::Begin("##result", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
            if (ImGui::Button("Play again  (R)", {220, 44}) || ImGui::IsKeyPressed(ImGuiKey_R)) action = HudAction::Restart;
            ImGui::SameLine();
            if (ImGui::Button("Quit", {140, 44})) action = HudAction::Quit;
            ImGui::End();
        }
    }
    dl->PopClipRect();
    return action;
}

} // namespace ember::ui
