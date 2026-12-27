// Text written on an object (a letter, a label, the back of a photo...) in the language of the game.
//
// The model brings an empty layer for each text (a part called "..._Texto_..."). This behaviour draws the words on
// it with a font, so nothing is baked in the textures: the words go through GT(), the same table as the rest of the
// game (Game data > Translations), and are drawn again when the player changes the language.
//
// Where each layer is written (size, margins, ruled lines) comes from models/<folder>/ranuras.json.
#include "Common.h"

#include "ember/Assets.h"
#include "ember/GameText.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_truetype.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <stb_image.h>
#include <stb_image_write.h>

using namespace ember;
using namespace ember::game;

namespace {

struct Font {
    std::vector<uint8_t> bytes;
    stbtt_fontinfo info{};
    bool ok = false;
};

Font* GetFont(const std::string& path) {
    static std::map<std::string, std::unique_ptr<Font>> cache;
    auto& f = cache[path];
    if (!f) {
        f = std::make_unique<Font>();
        std::ifstream in(std::filesystem::u8path(AssetPath(path)), std::ios::binary);
        f->bytes.assign(std::istreambuf_iterator<char>(in), {});
        if (f->bytes.size() > 16) {
            int off = stbtt_GetFontOffsetForIndex(f->bytes.data(), 0);
            f->ok = off >= 0 && stbtt_InitFont(&f->info, f->bytes.data(), off);
        }
        if (!f->ok) EMBER_WARN("TextOnObject: could not load the font '%s'", path.c_str());
    }
    return f->ok ? f.get() : nullptr;
}

std::vector<int> Codepoints(const std::string& s) {   // UTF-8
    std::vector<int> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        int cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        // "\n" typed in a one-line box of the editor
        if (cp == '\\' && i + 1 < s.size() && s[i + 1] == 'n') { cp = '\n'; n = 2; }
        out.push_back(cp);
        i += n;
    }
    return out;
}

bool StaysWithPrevious(int cp) {   // no line starts with these
    for (int c : {0x3001, 0x3002, 0xFF0C, 0xFF01, 0xFF1F, 0x300D, 0x300F, 0xFF09, 0x30FC, 0x2019, 0x201D}) if (c == cp) return true;
    return false;
}

bool BreaksAnywhere(int cp) { return cp >= 0x2E80 && cp < 0xFF00; }   // Chinese and Japanese: no spaces between words

struct Slot {
    std::vector<std::string> parts;   // layers that share this text (a letter folded in three)
    int w = 1024, h = 256, x0 = 0, y0 = 0;
    float line = 0.0f, size = 100.0f;  // line > 0: paragraph on ruled lines, otherwise centred
};

struct Page {
    int w, h;
    std::vector<uint8_t> a;
    std::vector<Font*> fonts;   // the first one that has the letter draws it
    Page(int w_, int h_) : w(w_), h(h_), a((size_t)w_ * h_, 0) {}

    Font* For(int cp) const {
        for (Font* f : fonts) if (stbtt_FindGlyphIndex(&f->info, cp)) return f;
        return fonts.empty() ? nullptr : fonts[0];
    }
    float Advance(int cp, float px) const {
        Font* f = For(cp);
        if (!f) return 0.0f;
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
        return adv * stbtt_ScaleForMappingEmToPixels(&f->info, px);
    }
    float Width(const std::vector<int>& l, float px) const { float s = 0; for (int c : l) s += Advance(c, px); return s; }
    void Draw(const std::vector<int>& l, float x, float y, float px) {
        for (int cp : l) {
            Font* f = For(cp);
            if (!f) return;
            float s = stbtt_ScaleForMappingEmToPixels(&f->info, px), fx = std::floor(x);
            int gw = 0, gh = 0, ox = 0, oy = 0;
            if (uint8_t* g = stbtt_GetCodepointBitmapSubpixel(&f->info, s, s, x - fx, 0.0f, cp, &gw, &gh, &ox, &oy)) {
                for (int j = 0; j < gh; ++j)
                    for (int i = 0; i < gw; ++i) {
                        int X = (int)fx + ox + i, Y = (int)std::lround(y) + oy + j;
                        if (X >= 0 && Y >= 0 && X < w && Y < h) { uint8_t& d = a[(size_t)Y * w + X]; d = std::max(d, g[j * gw + i]); }
                    }
                stbtt_FreeBitmap(g, nullptr);
            }
            x += Advance(cp, px);
        }
    }
    // Around a circle (ink stamps): on the top half reading outwards, on the bottom half reading inwards.
    void DrawArc(const std::vector<int>& l, float cx, float cy, float radius, float px, bool bottom) {
        float r = bottom ? radius + px * 0.72f : radius, step = px * 0.10f, total = Width(l, px) + step * (float)l.size();
        float angle = -total / r * 0.5f;
        for (int cp : l) {
            Font* f = For(cp);
            if (!f) return;
            float adv = Advance(cp, px) + step, mid = angle + adv / r * 0.5f;
            angle += adv / r;
            float s = stbtt_ScaleForMappingEmToPixels(&f->info, px);
            int gw = 0, gh = 0, ox = 0, oy = 0;
            uint8_t* g = stbtt_GetCodepointBitmap(&f->info, s, s, cp, &gw, &gh, &ox, &oy);
            if (!g) continue;
            float c = std::cos(bottom ? -mid : mid), n = std::sin(bottom ? -mid : mid);
            float bx = cx + std::sin(mid) * r, by = cy + (bottom ? std::cos(mid) * r : -std::cos(mid) * r);
            int reach = (int)(px * 1.6f);
            for (int y = std::max(0, (int)by - reach); y < std::min(h, (int)by + reach); ++y)
                for (int x = std::max(0, (int)bx - reach); x < std::min(w, (int)bx + reach); ++x) {
                    float dx = x - bx, dy = y - by, u = dx * c + dy * n + (adv - step) * 0.5f - ox, v = -dx * n + dy * c - oy;
                    int i = (int)std::floor(u), j = (int)std::floor(v);
                    if (i < 0 || j < 0 || i + 1 >= gw || j + 1 >= gh) continue;
                    float fu = u - i, fv = v - j;
                    float t = (g[j * gw + i] * (1 - fu) + g[j * gw + i + 1] * fu) * (1 - fv) + (g[(j + 1) * gw + i] * (1 - fu) + g[(j + 1) * gw + i + 1] * fu) * fv;
                    uint8_t& d = a[(size_t)y * w + x];
                    d = std::max(d, (uint8_t)t);
                }
            stbtt_FreeBitmap(g, nullptr);
        }
    }
};

std::vector<std::vector<int>> Wrap(const Page& p, const std::vector<int>& text, float px, float width) {
    std::vector<std::vector<int>> lines(1);
    size_t lastBreak = 0;   // in the current line
    for (int cp : text) {
        auto* l = &lines.back();
        if (cp == '\n') { lines.emplace_back(); lastBreak = 0; continue; }
        l->push_back(cp);
        if (width > 0 && l->size() > 1 && cp != ' ' && !StaysWithPrevious(cp) && p.Width(*l, px) > width) {
            size_t cut = lastBreak ? lastBreak : l->size() - 1;
            std::vector<int> rest(l->begin() + cut, l->end());
            l->resize(cut);
            lines.push_back(rest);
            lastBreak = 0;
        }
        if (cp == ' ' || BreaksAnywhere(cp)) lastBreak = lines.back().size();
    }
    return lines;
}

}   // namespace

class TextOnObject : public Script {
public:
    std::vector<Slot> slots;
    std::vector<Entity> layers;       // one per slot: the same model showing only its text layer
    std::vector<std::string> drawn;   // what is on each one now

    std::string stamp;                // a decal: the empty stamp it is written on

    void OnCreate() override {
        if (auto* dc = entity.TryGet<DecalComponent>()) { stamp = dc->texture; return; }
        auto* mr = entity.TryGet<MeshRendererComponent>();
        Model* model = mr ? Assets::GetModel(mr->mesh) : nullptr;
        if (!model) return;
        namespace fs = std::filesystem;
        std::string folder = fs::path(mr->mesh).parent_path().generic_string(), name = fs::path(mr->mesh).stem().string();
        std::ifstream in(fs::u8path(AssetPath(folder + "/ranuras.json")));
        auto root = nlohmann::json::parse(in, nullptr, false);
        if (root.is_discarded() || !root.contains(name)) { EMBER_WARN("TextOnObject: '%s' is not in %s/ranuras.json", name.c_str(), folder.c_str()); return; }
        for (auto& j : root[name]) {
            Slot s;
            s.parts = j.value("partes", std::vector<std::string>{});
            s.w = j.value("ancho", 1024); s.h = j.value("alto", 256);
            s.x0 = j.value("x", 0); s.y0 = j.value("y", 0);
            s.line = j.value("renglon", 0.0f); s.size = j.value("letra", 100.0f);
            slots.push_back(s);
        }
        MeshRendererComponent base = *mr;
        for (size_t i = 0; i < slots.size(); ++i) {
            Entity e = World().CreateEntity(entity.Name() + " (text " + std::to_string(i + 1) + ")");
            MeshRendererComponent m = base;
            m.useModelMaterials = false;
            m.hiddenParts.clear();
            for (auto& n : model->nodes)
                if (std::find(slots[i].parts.begin(), slots[i].parts.end(), n.name) == slots[i].parts.end()) m.hiddenParts.push_back(n.name);
            m.texture.clear(); m.normalMap.clear(); m.ormMap.clear();
            m.metallic = 0.0f; m.roughness = 0.8f; m.alphaCutoff = 0.16f;   // low: thin strokes must survive the smaller mip levels
            m.castShadows = false;
            e.Add<MeshRendererComponent>(m);
            layers.push_back(e);
        }
        drawn.assign(slots.size(), std::string());
        Follow();
    }

    void OnUpdate(float) override {
        static const char* keys[] = {"text", "title", "message"};
        if (!stamp.empty()) { WriteStamp(); return; }
        for (size_t i = 0; i < slots.size() && i < 3; ++i) {
            std::string now = GT(PS(keys[i]));
            std::string key = GameLanguage() + "|" + now + "|" + std::to_string(PI("font")) + "|" + std::to_string(P("size"));
            if (key != drawn[i]) { drawn[i] = key; Write((int)i, now); }
        }
        Follow();
    }

    void OnDestroy() override { for (auto& e : layers) if (e) Destroy(e); }

private:
    void Follow() {   // where the object is, in the same moment of its animation
        auto* an = entity.TryGet<AnimatorComponent>();
        for (auto& e : layers) {
            if (!e) continue;
            auto& t = e.Transform();
            t.position = Transform().position; t.rotation = Transform().rotation; t.scale = Transform().scale;
            if (an) e.GetOrAdd<AnimatorComponent>() = *an;
            e.Get<TagComponent>().active = entity.Get<TagComponent>().active;
            e.Get<MeshRendererComponent>().color = PC("ink");
        }
    }

    void SetFonts(Page& p, int kind) {
        static const char* files[] = {"fonts/Caveat.ttf", "fonts/SpecialElite.ttf", "fonts/VT323.ttf", "fonts/Roboto.ttf"};
        for (std::string f : {std::string(files[kind]), std::string("fonts/Roboto.ttf"), PS("fallback")})
            if (!f.empty()) if (Font* q = GetFont(f)) p.fonts.push_back(q);
    }

    std::string SavePng(int i, int w, int h, const std::vector<uint8_t>& rgba) {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path dir = fs::temp_directory_path(ec) / "ember_text";
        fs::create_directories(dir, ec);
        std::string file = (dir / (std::to_string(entity.ID()) + "_" + std::to_string(i) + ".png")).string();
        if (!stbi_write_png(file.c_str(), w, h, 4, rgba.data(), w * 4)) { EMBER_WARN("TextOnObject: could not write '%s'", file.c_str()); return {}; }
        Assets::ReloadTexture(file);
        return file;
    }

    // Ink stamps: a decal with an empty frame. Text goes in the middle; on a round one, "Second text" goes around the
    // top and "Third text" around the bottom.
    void WriteStamp() {
        std::string mid = GT(PS("text")), top = GT(PS("title")), low = GT(PS("message"));
        std::string key = GameLanguage() + "|" + mid + "|" + top + "|" + low + "|" + std::to_string(P("size"));
        if (drawn.empty()) drawn.resize(1);
        if (key == drawn[0]) return;
        drawn[0] = key;
        int w = 0, h = 0, c = 0;
        stbi_set_flip_vertically_on_load(0);
        uint8_t* px = stbi_load(AssetPath(stamp).c_str(), &w, &h, &c, 4);
        if (!px) return;
        std::vector<uint8_t> rgba(px, px + (size_t)w * h * 4);
        stbi_image_free(px);
        Page p(w, h);
        SetFonts(p, 3);
        bool round = w < h * 1.5f;
        auto line = Codepoints(mid);
        float size = h * (round ? 0.15f : 0.52f) * P("size");
        size *= std::min(1.0f, w * (round ? 0.80f : 0.88f) / std::max(1.0f, p.Width(line, size)));
        p.Draw(line, (w - p.Width(line, size)) * 0.5f, h * 0.5f + size * 0.35f, size);
        if (round) {
            float r = h * 0.352f, s = h * 0.125f * P("size");
            for (int k = 0; k < 2; ++k) {
                auto t = Codepoints(k ? low : top);
                float fit = std::min(1.0f, r * 2.35f / std::max(1.0f, p.Width(t, s) + s * 0.1f * t.size()));
                p.DrawArc(t, w * 0.5f, h * 0.5f, r, s * fit, k == 1);
            }
        }
        uint32_t n = 7;
        for (size_t k = 0; k < p.a.size(); ++k) if (p.a[k]) {   // worn like the rest of the stamp
            n = n * 1664525u + 1013904223u;
            float wear = 0.80f + 0.20f * ((n >> 8) / 16777216.0f);
            uint8_t* d = &rgba[k * 4];
            d[0] = d[1] = d[2] = 255;
            d[3] = std::max(d[3], (uint8_t)(p.a[k] * wear));
        }
        std::string file = SavePng(0, w, h, rgba);
        if (!file.empty()) entity.Get<DecalComponent>().texture = file;
    }

    void Write(int i, const std::string& text) {
        const Slot& s = slots[i];
        auto& mr = layers[i].Get<MeshRendererComponent>();
        Page p(s.w, s.h);
        static const float fit[] = {1.10f, 0.82f, 1.05f};
        int kind = std::clamp(PI("font"), 0, 2);
        SetFonts(p, kind);
        std::vector<int> cps = Codepoints(text);
        float px = s.size * fit[kind] * P("size");
        if (s.line > 0.0f) {   // on the ruled lines; a language that needs more room gets smaller letters
            float line = s.line, width = (float)(s.w - s.x0) - s.w * 0.02f;
            auto lines = Wrap(p, cps, px, width);
            for (int k = 0; k < 12 && s.y0 + line * (lines.size() - 1) > s.h * 0.97f; ++k) { px *= 0.93f; line *= 0.93f; lines = Wrap(p, cps, px, width); }
            for (size_t l = 0; l < lines.size(); ++l) p.Draw(lines[l], (float)s.x0, s.y0 + line * l, px);
        } else {               // centred, as big as it fits
            auto lines = Wrap(p, cps, px, 0.0f);
            float widest = 1.0f;
            for (auto& l : lines) widest = std::max(widest, p.Width(l, px));
            px *= std::min({1.0f, s.w * 0.96f / widest, s.h * 0.92f / (lines.size() * px * 1.1f)});
            for (size_t l = 0; l < lines.size(); ++l)
                p.Draw(lines[l], (s.w - p.Width(lines[l], px)) * 0.5f, s.h * 0.5f + ((float)l - (lines.size() - 1) * 0.5f) * px * 1.1f + px * 0.32f, px);
        }
        if (s.line > 0.0f) {   // long texts are read from farther away: strokes one pixel thicker
            std::vector<uint8_t> src = p.a;
            for (int y = 1; y + 1 < s.h; ++y)
                for (int x = 1; x + 1 < s.w; ++x) {
                    size_t k = (size_t)y * s.w + x;
                    p.a[k] = std::max({src[k], src[k - 1], src[k + 1], src[k - s.w], src[k + s.w]});
                }
        }
        std::vector<uint8_t> rgba(p.a.size() * 4, 255);
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x) rgba[((size_t)y * s.w + x) * 4 + 3] = p.a[(size_t)(FLIP ? s.h - 1 - y : y) * s.w + x];
        std::string file = SavePng(i, s.w, s.h, rgba);
        if (!file.empty()) mr.texture = file;
    }

    static constexpr bool FLIP = true;   // textures load upside down, the models' UVs start at the top
};

EMBER_BEHAVIOUR(TextOnObject,
    BehaviourInfo("Text written on it", "Story",
                  "Writes on a letter, a label, a photo or an ink stamp (a decal with an empty frame) in the language of the game. Type the text here (it can be a short key, "
                  "like letter.01) and its translations in Game data > Translations.", "book")
        .Text("text", "Text", "", "First place to write on this object. \\n starts a new line")
        .Text("title", "Second text", "", "Only for objects with two places to write (diary, photo, tape), or around the top of a round stamp")
        .Text("message", "Third text", "", "Around the bottom of a round stamp")
        .Choice("font", "Writing", "By hand|Typewriter|Screen", 0)
        .Float("size", "Letter size", 1.0f, 0.4f, 2.0f)
        .Color("ink", "Ink", {0.03f, 0.04f, 0.10f, 1.0f})
        .Text("fallback", "Font for other alphabets", "fonts/NotoSansCJK_PACKMARE.otf", "Used for letters the font does not have (Chinese, Japanese...)"))
