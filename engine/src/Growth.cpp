// Growth stages and forms (Growth.h).
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Window.h"

#include <algorithm>
#include <cmath>

namespace ember {

int KeyFromName(std::string k);   // Gameplay.cpp

// ================================================================== growth ===
const GrowthDef* Scene::FindGrowth(const std::string& name) const {
    for (auto& g : growthDefs) if (g.name == name) return &g;
    return nullptr;
}

const GrowthDef* Scene::GrowthForSeed(const std::string& seedItem) const {
    for (auto& g : growthDefs) if (!g.seed.empty() && g.seed == seedItem) return &g;
    return nullptr;
}

bool Scene::IsRipe(Entity e) const {
    if (!e.Valid()) return false;
    auto* g = e.TryGet<GrowthComponent>();
    const GrowthDef* d = g ? FindGrowth(g->kind) : nullptr;
    return d && !d->stages.empty() && g->stage >= (int)d->stages.size() - 1;
}

void Scene::ShowGrowthStage(Entity e, GrowthComponent& g) {
    const GrowthDef* d = FindGrowth(g.kind);
    if (!d || d->stages.empty()) return;
    g.stage = std::clamp(g.stage, 0, (int)d->stages.size() - 1);
    if (g.shown == g.stage) return;
    auto& tf = e.Transform();
    if (g.baseScale == glm::vec3(0.0f)) g.baseScale = tf.scale;
    const GrowthStage& st = d->stages[g.stage];
    if (!st.mesh.empty() || st.tint) {
        auto& mr = e.GetOrAdd<MeshRendererComponent>();
        if (!st.mesh.empty()) mr.mesh = st.mesh;
        if (st.tint) mr.color = st.color;
    }
    tf.scale = g.baseScale * st.scale;
    g.shown = g.stage;
}

void Scene::SetGrowthStage(Entity e, int stage) {
    if (!e.Valid()) return;
    auto* g = e.TryGet<GrowthComponent>();
    if (!g) return;
    int before = g->stage;
    g->stage = stage;
    g->progress = 0.0f;
    g->shown = -1;
    ShowGrowthStage(e, *g);
    if (g->stage > before) NotifyRules(e, RuleTrigger::Grows, {}, IsRipe(e) ? "ripe" : std::to_string(g->stage + 1));
}

void Scene::GrowAll(float days) {
    bool rain = environment.weather == 2 || environment.weather == 3;
    std::string season = calendar.enabled ? SeasonName() : "";
    std::vector<std::pair<entt::entity, int>> grew;
    for (auto [h, g, tag] : m_registry.view<GrowthComponent, TagComponent>().each()) {
        const GrowthDef* d = FindGrowth(g.kind);
        if (!tag.active || !d || d->byTime || d->stages.empty()) continue;
        bool inSeason = d->seasons.empty() || season.empty() || std::find(d->seasons.begin(), d->seasons.end(), season) != d->seasons.end();
        bool water = !d->needsWater || g.watered || rain;
        if (inSeason && water && g.stage < (int)d->stages.size() - 1) {
            g.progress += days;
            int before = g.stage;
            while (g.progress >= std::max(d->perStage, 0.01f) && g.stage < (int)d->stages.size() - 1) { g.progress -= std::max(d->perStage, 0.01f); ++g.stage; }
            if (g.stage > before) grew.push_back({h, g.stage});
        }
        g.watered = false;
    }
    for (auto& [h, stage] : grew) {
        if (!m_registry.valid(h)) continue;
        Entity e(h, this);
        ShowGrowthStage(e, e.Get<GrowthComponent>());
        NotifyRules(e, RuleTrigger::Grows, {}, IsRipe(e) ? "ripe" : std::to_string(stage + 1));
    }
}

void Scene::Water(Entity plant) {
    if (!plant.Valid()) return;
    if (auto* g = plant.TryGet<GrowthComponent>()) g->watered = true;
}

bool Scene::Harvest(Entity plant, Entity by) {
    if (!plant.Valid()) return false;
    auto* g = plant.TryGet<GrowthComponent>();
    const GrowthDef* d = g ? FindGrowth(g->kind) : nullptr;
    if (!d) return false;
    bool player = by.Valid() && by.Get<TagComponent>().tag == "Player";
    if (!IsRipe(plant)) {
        if (player) ShowMessage("Not ready yet", 1.2f);
        return false;
    }
    if (!d->harvest.empty() && d->harvestCount > 0) {
        if (by.Valid()) GiveItemTo(by, d->harvest, d->harvestCount);
        if (player) ShowMessage("+" + std::to_string(d->harvestCount) + " " + GT(d->harvest), 1.5f);
    }
    SpawnEffect("Falling Leaves", plant.Transform().position + glm::vec3(0, 0.4f, 0), 0.35f);
    if (d->regrowTo >= 0) {
        g->stage = std::min(d->regrowTo, (int)d->stages.size() - 1);
        g->progress = 0.0f;
        g->shown = -1;
        ShowGrowthStage(plant, *g);
    } else {
        DestroyEntity(plant);
    }
    return true;
}

// =================================================================== forms ===
int Scene::FindForm(Entity e, const std::string& name) const {
    if (!e.Valid()) return -1;
    auto* f = e.TryGet<FormsComponent>();
    if (!f) return -1;
    for (size_t i = 0; i < f->forms.size(); ++i) if (f->forms[i].name == name) return (int)i;
    return -1;
}

int Scene::FormOf(Entity e) const {
    if (!e.Valid()) return -1;
    auto* f = e.TryGet<FormsComponent>();
    return f ? f->current : -1;
}

float Scene::SpeedMultiplier(Entity e) const {
    if (!e.Valid()) return 1.0f;
    float m = 1.0f;
    auto* f = e.TryGet<FormsComponent>();
    if (f && f->current >= 0 && f->current < (int)f->forms.size()) m = f->forms[f->current].speed;
    // 3.8: status effects (slow, haste, stun) and worn equipment
    if (auto* st = e.TryGet<StatusComponent>())
        for (auto& a : st->list)
            if (const StatusDef* d = FindStatus(a.name)) m *= d->stun ? 0.0f : d->speed;
    if (auto* eq = e.TryGet<EquipmentComponent>())
        for (auto& [slot, item] : eq->slots)
            if (const ItemDef* d = FindItemDef(item)) m *= std::max(0.1f, 1.0f + d->speed);
    return m;
}

bool Scene::ChangeForm(Entity e, int form) { return ChangeFormImpl(e, form, false); }

bool Scene::ChangeFormImpl(Entity e, int form, bool quiet) {
    if (!e.Valid()) return false;
    auto* f = e.TryGet<FormsComponent>();
    if (!f) return false;
    if (form >= (int)f->forms.size()) return false;
    if (form == f->current) return false;
    bool player = e.Get<TagComponent>().tag == "Player";
    if (!quiet && form >= 0) {
        if (f->cooldown > 0.0f) return false;
        const FormDef& d = f->forms[form];
        if (!d.costStat.empty() && d.cost > 0.0f) {
            if (GetStat(e, d.costStat) < d.cost) { if (player) ShowMessage(std::string(GT("Not enough")) + " " + GT(d.costStat), 1.2f); return false; }
            ChangeStat(e, d.costStat, -d.cost);
        }
    }
    auto& tf = e.Transform();
    auto* mr = e.TryGet<MeshRendererComponent>();
    if (f->current < 0) {   // remember the normal self
        f->baseMesh = mr ? mr->mesh : "";
        f->baseColor = mr ? mr->color : glm::vec4(1.0f);
        f->baseScale = tf.scale;
        f->baseAbilities.clear();
        if (auto* ab = e.TryGet<AbilitiesComponent>()) f->baseAbilities = ab->list;
        f->saved = true;
    }
    // back to normal first, then into the new form
    if (f->saved) {
        if (mr) { mr->mesh = f->baseMesh; mr->color = f->baseColor; }
        tf.scale = f->baseScale;
        if (f->current >= 0 && f->forms[f->current].replaceAbilities) {
            auto& ab = e.GetOrAdd<AbilitiesComponent>();
            ab.list = f->baseAbilities;
            ab.cooldown.clear();
            ab.ammo.clear();
        }
    }
    f->current = form;
    std::string name;
    if (form >= 0) {
        const FormDef& d = f->forms[form];
        name = d.name;
        if (!d.mesh.empty() || d.tint) {
            auto& m = e.GetOrAdd<MeshRendererComponent>();
            if (!d.mesh.empty()) m.mesh = d.mesh;
            if (d.tint) m.color = d.color;
        }
        tf.scale = f->baseScale * d.scale;
        if (d.replaceAbilities) {
            auto& ab = e.GetOrAdd<AbilitiesComponent>();
            ab.list = d.abilities;
            ab.cooldown.clear();
            ab.ammo.clear();
        }
        f->timeLeft = d.duration;
        if (!quiet) {
            for (auto& sc : d.stats) ChangeStat(e, sc.stat, sc.amount);
            if (!d.sound.empty()) Audio::Play(d.sound, 0.7f);
        }
    }
    if (!quiet) {
        f->cooldown = form >= 0 ? f->forms[form].cooldown : 0.5f;
        std::string fx = form >= 0 ? f->forms[form].effect : "Sparks";
        if (!fx.empty()) SpawnEffect(fx, tf.position + glm::vec3(0, 1.0f, 0), 0.6f);
        if (player) ShowMessage(form >= 0 ? GT(name) + "!" : GT(std::string("Back to normal")), 1.2f);
        NotifyRules(e, RuleTrigger::ChangesForm, {}, name);
    }
    return true;
}

// ============================================================= every frame ===
void Scene::UpdateChanges(float dt) {
    // growth by time (seconds)
    std::vector<std::pair<entt::entity, int>> grew;
    for (auto [h, g, tag] : m_registry.view<GrowthComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        Entity e(h, this);
        const GrowthDef* d = FindGrowth(g.kind);
        if (!d || d->stages.empty()) continue;
        if (d->byTime && g.stage < (int)d->stages.size() - 1 && (!d->needsWater || g.watered)) {
            std::string season = calendar.enabled ? SeasonName() : "";
            bool inSeason = d->seasons.empty() || season.empty() || std::find(d->seasons.begin(), d->seasons.end(), season) != d->seasons.end();
            if (inSeason) {
                g.progress += dt;
                if (g.progress >= std::max(d->perStage, 0.05f)) { g.progress = 0.0f; ++g.stage; grew.push_back({h, g.stage}); }
            }
        }
        if (g.shown != g.stage) ShowGrowthStage(e, g);
    }
    for (auto& [h, stage] : grew)
        if (m_registry.valid(h)) NotifyRules({h, this}, RuleTrigger::Grows, {}, IsRipe({h, this}) ? "ripe" : std::to_string(stage + 1));
    // forms that run out
    std::vector<entt::entity> back;
    for (auto [h, f] : m_registry.view<FormsComponent>().each()) {
        f.cooldown -= dt;
        if (f.current >= 0 && f.current < (int)f.forms.size() && f.forms[f.current].duration > 0.0f && (f.timeLeft -= dt) <= 0.0f) back.push_back(h);
    }
    for (auto h : back) if (m_registry.valid(h)) ChangeForm({h, this}, -1);
    // the player's form keys
    Entity p = Player();
    if (!p) return;
    auto* f = p.TryGet<FormsComponent>();
    if (!f || !f->playerKeys) return;
    if (InDialog() || game.result != 0 || game.choice.open || game.battle.active || game.actionProgress >= 0.0f) return;
    for (size_t i = 0; i < f->forms.size(); ++i) {
        if (f->forms[i].key.empty() || !Input::KeyPressed(KeyFromName(f->forms[i].key))) continue;
        ChangeForm(p, f->current == (int)i ? -1 : (int)i);
        break;
    }
}

}   // namespace ember
