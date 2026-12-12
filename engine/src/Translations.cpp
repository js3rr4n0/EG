// A game's own texts in other languages (3.6): Scene::translations, UseLanguage, PlayerTexts.
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Combat.h"
#include "ember/Growth.h"
#include "ember/Story.h"
#include "ember/Systems.h"

#include <set>

namespace ember {

void Scene::UseLanguage(const std::string& lang) {
    SetGameLanguage(lang);
    auto it = translations.find(GameLanguage());
    SetGameTexts(it == translations.end() || it->second.empty() ? nullptr : &it->second);
}

std::vector<std::string> Scene::PlayerTexts() {
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::string& t) {
        if (t.empty() || t.find_first_not_of(" \t\n0123456789.,:+-%/") == std::string::npos) return;
        if (t.front() == '{' && t.back() == '}' && t.find('}') == t.size() - 1) return;   // only a placeholder: {form}
        if (seen.insert(t).second) out.push_back(t);
    };
    // menus and the HUD
    add(name);
    add(menus.title); add(menus.subtitle);
    for (auto& b : menus.titleButtons) add(b.label);
    for (auto& b : menus.pauseButtons) add(b.label);
    for (auto& e : hud.elements) if (e.type == 0 || e.type == 1) add(e.text);
    add(hud.scoreLabel);
    add(hudTitle); add(hudObjective);
    for (auto& s : calendar.seasons) add(s);
    // items and growth
    for (auto& d : itemDefs) { add(d.name); add(d.description); add(d.category); }
    for (auto& g : growthDefs) { add(g.name); add(g.seed); add(g.harvest); }
    // story
    for (auto& d : dialogues) {
        add(d.speakerName);
        for (auto& l : d.lines) {
            if (!l.speaker.empty() && l.speaker[0] != '@') add(l.speaker);
            add(l.text);
            for (auto& c : l.choices) add(c.text);
            for (auto& a : l.actions) if (a.type == StoryActionType::ShowMessage) add(a.arg);
        }
    }
    for (auto& q : quests) { add(q.title); add(q.description); for (auto& s : q.steps) add(s); }
    // what objects show: names of people, shops, actions, abilities, forms, stats, rule messages
    for (auto [h, tag] : m_registry.view<TagComponent>().each()) {
        Entity e{h, this};
        if (auto* sc = e.TryGet<ScriptComponent>())
            for (auto& slot : sc->slots) {
                for (const char* k : {"name", "message", "text", "title", "prompt"}) {
                    auto it = slot.params.text.find(k);
                    if (it != slot.params.text.end()) add(it->second);
                }
            }
        if (auto* sh = e.TryGet<ShopComponent>()) add(sh->name);
        if (auto* ic = e.TryGet<InteractableComponent>()) { add(ic->name); for (auto& a : ic->actions) add(a.name); }
        if (auto* ab = e.TryGet<AbilitiesComponent>()) for (auto& a : ab->list) add(a.name);
        if (auto* f = e.TryGet<FormsComponent>()) for (auto& d : f->forms) add(d.name);
        if (auto* st = e.TryGet<StatsComponent>()) for (auto& v : st->stats) add(v.name);
        if (auto* r = e.TryGet<RulesComponent>())
            for (auto& rule : r->rules) {
                if (rule.trigger == RuleTrigger::PlayerInteracts) add(rule.arg);
                for (auto& st : rule.steps)
                    if (st.action == RuleAction::ShowMessage || st.action == RuleAction::Checkpoint || st.action == RuleAction::SetObjective) add(st.text);
            }
    }
    return out;
}

}   // namespace ember
