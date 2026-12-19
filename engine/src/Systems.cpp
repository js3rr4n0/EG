// Stats, items, inventories, shops, interactions and the calendar (Systems.h). Behaviours, rules and the story all use
// these, so any game can combine them: a farm with battles, a shooter with hunger, a shop in a platformer...
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Window.h"
#include "ember/Script.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace ember {

namespace {

// 4.0: behaviours on the object hear about interactions (Lua scripts' interact())
void TellScriptsInteracted(Scene& w, Entity object, Entity user, const std::string& action) {
    if (!object.Valid()) return;
    auto* sc = object.TryGet<ScriptComponent>();
    if (!sc) return;
    for (size_t i = 0; i < sc->slots.size(); ++i) {
        if (sc->slots[i].instance) sc->slots[i].instance->OnInteract(user, action);
        if (!object.Valid() || !(sc = object.TryGet<ScriptComponent>())) return;
    }
    (void)w;
}

bool IsPlayerEntity(Entity e) { return e.Valid() && e.Get<TagComponent>().tag == "Player"; }

StatValue* FindStatIn(Entity e, const std::string& name) {
    if (!e.Valid()) return nullptr;
    auto* sc = e.TryGet<StatsComponent>();
    if (!sc) return nullptr;
    for (auto& s : sc->stats) if (s.name == name) return &s;
    return nullptr;
}

std::string Plural(const std::string& item, int n) { return n > 1 ? item + " x" + std::to_string(n) : item; }

glm::vec3 YawFwd(float yawDeg) { float r = glm::radians(yawDeg); return {-std::sin(r), 0.0f, -std::cos(r)}; }

void PlayClip(Entity e, const std::string& clip) {
    if (auto* an = e.TryGet<AnimatorComponent>()) { an->clip = clip.empty() ? "Idle" : clip; an->loop = true; an->speed = 1.0f; an->playing = true; }
}

std::string DescribeStats(const std::vector<StatChange>& v) {
    std::string s;
    for (auto& c : v)
        if (std::abs(c.amount) > 1e-3f) s += (s.empty() ? "" : "  ") + std::string(c.amount > 0 ? "+" : "-") + c.stat;
    return s;
}

}   // namespace

// ================================================================== stats ===
bool Scene::HasStat(Entity e, const std::string& stat) const {
    if (!e.Valid()) return false;
    if (FindStatIn(e, stat)) return true;
    if (stat == "Health" && e.TryGet<HealthComponent>()) return true;
    if (stat == "Money" && (IsPlayerEntity(e) || e.TryGet<InventoryComponent>())) return true;
    return false;
}

float Scene::GetStat(Entity e, const std::string& stat, float fallback) const {
    if (!e.Valid()) return fallback;
    if (auto* s = FindStatIn(e, stat)) return s->value;
    if (stat == "Health") if (auto* h = e.TryGet<HealthComponent>()) return h->hp;
    if (stat == "Money") return (float)Money(e);
    return fallback;
}

float Scene::StatMax(Entity e, const std::string& stat) const {
    if (auto* s = FindStatIn(e, stat)) return s->max;
    if (stat == "Health" && e.Valid()) if (auto* h = e.TryGet<HealthComponent>()) return h->maxHp;
    return 100.0f;
}

void Scene::ChangeStat(Entity e, const std::string& stat, float amount) {
    if (!e.Valid() || amount == 0.0f) return;
    if (auto* s = FindStatIn(e, stat)) { s->value = glm::clamp(s->value + amount, s->min, s->max); return; }
    if (stat == "Health") {
        if (auto* h = e.TryGet<HealthComponent>()) {
            if (h->dead) return;
            h->hp = std::min(h->maxHp, h->hp + amount);
            if (h->hp <= 0.0f) { h->hp = 0.01f; h->invulnerable = 0.0f; Damage(e, 1.0f); }   // let the usual death happen
        }
        return;
    }
    if (stat == "Money") AddMoney(e, (int)std::lround(amount));
}

void Scene::SetStat(Entity e, const std::string& stat, float value) {
    if (auto* s = FindStatIn(e, stat)) { s->value = glm::clamp(value, s->min, s->max); return; }
    ChangeStat(e, stat, value - GetStat(e, stat));
}

// ================================================================== items ===
const ItemDef* Scene::FindItemDef(const std::string& name) const {
    for (auto& d : itemDefs) if (d.name == name) return &d;
    return nullptr;
}

int Scene::CountItem(const std::string& item) const { return (int)std::count(game.items.begin(), game.items.end(), item); }

int Scene::CountItem(Entity holder, const std::string& item) const {
    if (!holder.Valid() || IsPlayerEntity(holder)) return CountItem(item);
    if (auto* inv = holder.TryGet<InventoryComponent>())
        for (auto& s : inv->items) if (s.item == item) return s.count;
    return 0;
}

void Scene::GiveItemTo(Entity holder, const std::string& item, int count) {
    if (item.empty() || count <= 0) return;
    if (!holder.Valid() || IsPlayerEntity(holder)) { for (int i = 0; i < count; ++i) GiveItem(item); return; }
    auto& inv = holder.GetOrAdd<InventoryComponent>();
    for (auto& s : inv.items) if (s.item == item) { s.count += count; return; }
    inv.items.push_back({item, count});
}

bool Scene::TakeItemFrom(Entity holder, const std::string& item, int count) {
    if (CountItem(holder, item) < count) return false;
    if (!holder.Valid() || IsPlayerEntity(holder)) { for (int i = 0; i < count; ++i) TakeItem(item); return true; }
    auto& inv = holder.Get<InventoryComponent>();
    for (size_t i = 0; i < inv.items.size(); ++i)
        if (inv.items[i].item == item) {
            inv.items[i].count -= count;
            if (inv.items[i].count <= 0) inv.items.erase(inv.items.begin() + i);
            return true;
        }
    return false;
}

int Scene::Money(Entity holder) const {
    if (!holder.Valid() || IsPlayerEntity(holder)) return game.score;
    if (auto* inv = holder.TryGet<InventoryComponent>()) return inv->money;
    return 0;
}

void Scene::AddMoney(Entity holder, int amount) {
    if (!holder.Valid() || IsPlayerEntity(holder)) { AddScore(amount); return; }
    holder.GetOrAdd<InventoryComponent>().money += amount;
}

bool Scene::UseItem(Entity user, const std::string& item) {
    const ItemDef* d = FindItemDef(item);
    bool player = !user.Valid() || IsPlayerEntity(user);
    if (!d || !d->usable) { if (player) ShowMessage(GT(item) + " " + GT("can't be used"), 2.0f); return false; }
    if (CountItem(user, item) == 0) return false;
    for (auto& c : d->stats) ChangeStat(user, c.stat, c.amount);
    if (d->consumed) TakeItemFrom(user, item);
    std::vector<RuleStep> steps = d->onUse;
    RunSteps(user, user, steps);
    NotifyAllRules(RuleTrigger::ItemUsed, item, user);
    if (player) { ShowMessage(std::string(GT("Used:")) + " " + GT(item), 1.5f); Audio::Play("sounds/coin.wav", 0.3f); }
    return true;
}

void Scene::OpenInventory() { OpenBag(); }   // 3.8: the inventory screen (it was a list in the choice menu)

void Scene::OpenShop(Entity shop) {
    if (!shop.Valid()) return;
    auto* sc = shop.TryGet<ShopComponent>();
    if (!sc) return;
    Entity player = Player();
    struct Entry { bool buy; std::string item; int price; int count; };
    std::vector<Entry> entries;
    std::vector<std::string> options, details;
    std::vector<bool> ok;
    std::string money = hud.scoreLabel.empty() ? "" : " " + GT(hud.scoreLabel);
    for (auto& item : sc->sells) {
        const ItemDef* d = FindItemDef(item);
        int price = d ? d->price : 10;
        bool inStock = !sc->limitedStock || CountItem(shop, item) > 0;
        entries.push_back({true, item, price, 1});
        options.push_back(std::string(GT("Buy")) + " " + GT(item) +
                          (sc->limitedStock ? " (" + std::to_string(CountItem(shop, item)) + " " + GT("left") + ")" : ""));
        details.push_back(std::to_string(price) + money + "   (" + GT("you have") + " " + std::to_string(CountItem(item)) + ")");
        ok.push_back(inStock && game.score >= price);
    }
    std::vector<std::string> mine;
    for (auto& it : game.items) if (std::find(mine.begin(), mine.end(), it) == mine.end()) mine.push_back(it);
    for (auto& item : mine) {
        const ItemDef* d = FindItemDef(item);
        bool buys = sc->buysEverything ? (d && d->price > 0) : std::find(sc->buys.begin(), sc->buys.end(), item) != sc->buys.end();
        if (!buys) continue;
        int price = std::max(1, (int)std::lround((d ? d->price : 10) * sc->sellPercent / 100.0f));
        int n = CountItem(item);
        entries.push_back({false, item, price, n});
        options.push_back(std::string(GT("Sell")) + " " + Plural(GT(item), n));
        details.push_back("+" + std::to_string(price * n) + money);
        ok.push_back(true);
    }
    if (entries.empty()) { ShowMessage(GT(sc->name) + " " + GT("has nothing to trade"), 2.0f); return; }
    OpenChoiceMenu(GT(sc->name) + "   -   " + std::to_string(game.score) + money, options, [this, shop, entries](int i) mutable {
        if (i < 0 || i >= (int)entries.size() || !shop.Valid()) return;
        auto* s = shop.TryGet<ShopComponent>();
        if (!s) return;
        const Entry& e = entries[i];
        Entity p = Player();
        if (e.buy) {
            if (game.score < e.price) return;
            if (s->limitedStock && !TakeItemFrom(shop, e.item)) return;
            AddMoney(p, -e.price);
            GiveItem(e.item);
        } else {
            int n = CountItem(e.item);
            TakeItemFrom(p, e.item, n);
            AddMoney(p, e.price * n);
            if (s->limitedStock) GiveItemTo(shop, e.item, n);
            ShowMessage(std::string(GT("Sold for")) + " " + std::to_string(e.price * n), 1.5f);
        }
        Audio::Play("sounds/coin.wav", 0.6f);
        OpenShop(shop);
    }, details, ok, true);
    game.choice.footer = "Click or 1-9 to buy / sell    Q close";
    (void)player;
}

// ============================================================ interactions ===
std::string Scene::InteractableName(Entity object) const {
    if (!object.Valid()) return "";
    if (auto* ic = object.TryGet<InteractableComponent>(); ic && !ic->name.empty()) return ic->name;
    return object.Get<TagComponent>().name;
}

glm::vec3 Scene::InteractionSpot(Entity object) const {
    if (!object.Valid()) return glm::vec3(0.0f);
    auto& tf = object.Transform();
    auto* ic = object.TryGet<InteractableComponent>();
    float depth = 0.5f;
    if (auto* bc = object.TryGet<BoxColliderComponent>()) depth = bc->halfExtents.z * std::abs(tf.scale.z) - bc->offset.z * tf.scale.z;
    return tf.position + YawFwd(tf.rotation.y) * (depth + (ic ? ic->spot : 0.45f));
}

const ActiveInteraction* Scene::Doing(Entity user) const {
    if (!user.Valid()) return nullptr;
    auto it = m_doing.find(user.Handle());
    return it == m_doing.end() ? nullptr : &it->second;
}

Entity Scene::UserOf(Entity object) const {
    for (auto& [h, a] : m_doing)
        if (a.object == object && m_registry.valid(h)) return Entity(h, const_cast<Scene*>(this));
    return {};
}

bool Scene::CanInteract(Entity user, Entity object, int action, std::string* whyNot) const {
    auto fail = [&](const std::string& why) { if (whyNot) *whyNot = why; return false; };
    if (!object.Valid() || !object.Get<TagComponent>().active) return fail("");
    auto* ic = object.TryGet<InteractableComponent>();
    if (!ic || action < 0 || action >= (int)ic->actions.size()) return fail("");
    const InteractionDef& d = ic->actions[action];
    bool player = IsPlayerEntity(user);
    if (d.playerOnly && !player) return fail("");
    if (d.aiOnly && player) return fail("");
    if (user == object) return fail("");
    if (ic->oneAtATime) {
        Entity u = UserOf(object);
        if (u.Valid() && u != user) return fail(InteractableName(object) + " is busy");
    }
    for (auto& c : d.when) {
        bool ok;
        if (c.type == StoryConditionType::StatAbove) ok = GetStat(user, c.arg) > (float)c.value;   // the user's own stats
        else if (c.type == StoryConditionType::StatBelow) ok = GetStat(user, c.arg) < (float)c.value;
        else if (c.type == StoryConditionType::LevelAtLeast) ok = LevelOf(user) >= c.value;
        else ok = Check(c);
        if (!ok) return fail("Not now");
    }
    if (!d.needsItem.empty() && CountItem(user, d.needsItem) == 0) return fail(std::string(GT("You need:")) + " " + GT(d.needsItem));
    if (d.cost > 0 && (player || user.TryGet<InventoryComponent>()) && Money(user) < d.cost) return fail("Not enough money");
    return true;
}

bool Scene::StartInteraction(Entity user, Entity object, int action) {
    std::string why;
    bool player = IsPlayerEntity(user);
    if (!CanInteract(user, object, action, &why)) {
        if (player && !why.empty()) ShowMessage(why, 2.0f);
        return false;
    }
    StopInteraction(user, false);
    const InteractionDef d = object.Get<InteractableComponent>().actions[action];
    if (d.cost > 0 && (player || user.TryGet<InventoryComponent>())) AddMoney(user, -d.cost);
    if (!d.needsItem.empty() && d.takesItem) TakeItemFrom(user, d.needsItem);
    if (d.duration <= 0.0f) {   // at once
        for (auto& c : d.stats) ChangeStat(user, c.stat, c.amount);
        for (auto& c : d.objectStats) ChangeStat(object, c.stat, c.amount);
        std::vector<RuleStep> steps = d.effects;
        RunSteps(object, user, steps);
        NotifyRules(object, RuleTrigger::ActionDone, user, d.name);
        TellScriptsInteracted(*this, object, user, d.name);
        return true;
    }
    ActiveInteraction a;
    a.object = object;
    a.index = action;
    a.def = d;
    auto& tf = user.Transform();
    a.standPos = tf.position;
    a.standRot = tf.rotation;
    if (d.pose == 1) {   // lie down on it (feet at its -Z end, head at +Z)
        a.posed = true;
        if (auto* rb = user.TryGet<RigidBodyComponent>()) { a.savedBody = rb->type; rb->type = BodyType::Kinematic; rb->velocity = glm::vec3(0.0f); }
    }
    PlayClip(user, d.anim);
    m_doing[user.Handle()] = a;
    return true;
}

void Scene::StopInteraction(Entity user, bool finished) {
    if (!user.Valid()) return;
    auto it = m_doing.find(user.Handle());
    if (it == m_doing.end()) return;
    ActiveInteraction a = it->second;
    m_doing.erase(it);
    if (a.posed) {
        if (auto* rb = user.TryGet<RigidBodyComponent>()) { rb->type = a.savedBody; rb->velocity = glm::vec3(0.0f); }
        user.Transform().position = a.object.Valid() ? InteractionSpot(a.object) : a.standPos;
        user.Transform().rotation = {0.0f, a.standRot.y, 0.0f};
    }
    PlayClip(user, "Idle");
    if (IsPlayerEntity(user)) game.actionProgress = -1.0f;
    if (finished && a.object.Valid()) {
        std::vector<RuleStep> steps = a.def.effects;
        RunSteps(a.object, user, steps);
        NotifyRules(a.object, RuleTrigger::ActionDone, user, a.def.name);
        TellScriptsInteracted(*this, a.object, user, a.def.name);
    }
}

void Scene::OfferInteractions(Entity user, Entity object) {
    auto* ic = object.Valid() ? object.TryGet<InteractableComponent>() : nullptr;
    if (!ic) return;
    std::vector<int> idx;
    std::vector<std::string> options, details;
    std::vector<bool> ok;
    for (int i = 0; i < (int)ic->actions.size(); ++i) {
        const auto& d = ic->actions[i];
        if (d.aiOnly) continue;
        idx.push_back(i);
        options.push_back(d.name);
        std::string det = DescribeStats(d.stats);
        if (d.cost > 0) det += (det.empty() ? "" : "  ") + std::to_string(d.cost) + (hud.scoreLabel.empty() ? "" : " " + hud.scoreLabel);
        if (d.duration > 0.0f) det += (det.empty() ? "" : "  ") + std::to_string((int)std::lround(d.duration)) + " s";
        details.push_back(det);
        ok.push_back(CanInteract(user, object, i));
    }
    if (idx.empty()) return;
    if (idx.size() == 1) { StartInteraction(user, object, idx[0]); return; }
    OpenChoiceMenu(InteractableName(object), options, [this, user, object, idx](int k) {
        if (k >= 0 && k < (int)idx.size()) StartInteraction(user, object, idx[k]);
    }, details, ok);
}

void Scene::UpdateInteractions(float dt) {
    std::vector<entt::entity> users;
    for (auto& [h, a] : m_doing) users.push_back(h);
    for (auto h : users) {
        auto it = m_doing.find(h);
        if (it == m_doing.end()) continue;
        if (!m_registry.valid(h)) { m_doing.erase(it); continue; }
        Entity user(h, this);
        ActiveInteraction& a = it->second;
        if (!a.object.Valid()) { StopInteraction(user, false); continue; }
        a.time += dt;
        float k = dt / std::max(a.def.duration, 0.05f);
        for (auto& c : a.def.stats) ChangeStat(user, c.stat, c.amount * k);
        for (auto& c : a.def.objectStats) ChangeStat(a.object, c.stat, c.amount * k);
        auto& tf = user.Transform();
        auto& ot = a.object.Transform();
        if (auto* rb = user.TryGet<RigidBodyComponent>()) { rb->velocity.x = 0.0f; rb->velocity.z = 0.0f; }
        if (a.posed) {
            glm::quat q(glm::radians(ot.rotation));
            tf.position = ot.position + q * (glm::vec3(0.0f, 0.62f, -0.85f) * ot.scale);
            tf.rotation = {-90.0f, ot.rotation.y + 180.0f, 0.0f};
        } else {
            glm::vec3 d = ot.position - tf.position;
            d.y = 0.0f;
            if (glm::length(d) > 0.05f) tf.rotation = {0.0f, glm::degrees(std::atan2(-d.x, -d.z)), 0.0f};
        }
        if (auto* oc = a.object.TryGet<InteractableComponent>(); oc && oc->holdsUser) {   // a person faces whoever talks to them
            glm::vec3 d = tf.position - ot.position;
            d.y = 0.0f;
            if (glm::length(d) > 0.05f) ot.rotation.y = glm::degrees(std::atan2(-d.x, -d.z));
            if (auto* rb = a.object.TryGet<RigidBodyComponent>()) { rb->velocity.x = 0.0f; rb->velocity.z = 0.0f; }
        }
        a.particleTimer -= dt;
        if ((!a.def.particles.empty() || !a.def.sound.empty()) && a.particleTimer <= 0.0f) {
            a.particleTimer = 0.7f;
            if (!a.def.particles.empty())
                SpawnEffect(a.def.particles, ot.position + glm::vec3(0.0f, a.def.particles == "Splash" ? 0.15f : 1.0f, 0.0f), 0.35f);
            if (!a.def.sound.empty()) {
                std::string list = a.def.sound, pick = list;
                if (list.find(';') != std::string::npos) {
                    std::vector<std::string> v;
                    for (size_t s = 0, e; s <= list.size(); s = e + 1) {
                        e = list.find(';', s);
                        if (e == std::string::npos) e = list.size();
                        std::string f = list.substr(s, e - s);
                        while (!f.empty() && f.front() == ' ') f.erase(f.begin());
                        if (!f.empty()) v.push_back(f);
                    }
                    if (!v.empty()) pick = v[std::rand() % v.size()];
                }
                Audio::PlayAt(pick, ot.position, 0.8f, 30.0f, 0.92f + 0.16f * (float)(std::rand() % 100) / 100.0f);
            }
        }
        if (IsPlayerEntity(user)) {
            game.actionProgress = glm::clamp(a.time / std::max(a.def.duration, 0.05f), 0.0f, 1.0f);
            game.actionLabel = a.def.name;
        }
        if (a.time >= a.def.duration) StopInteraction(user, true);
    }
}

void Scene::PlayerInteractionInput() {
    Entity player = Player();
    if (!player) return;
    bool busy = InDialog() || game.result != 0 || game.choice.open || game.bag.open || game.battle.active || game.choosingClass;
    if (const ActiveInteraction* a = Doing(player)) {   // C stops what you are doing
        if (!busy && (Input::KeyPressed(Key::C) || Input::KeyPressed(Key::Backspace))) StopInteraction(player, false);
        (void)a;
        return;
    }
    if (busy || game.actionProgress >= 0.0f) return;
    if (Input::KeyPressed(Key::I)) { OpenBag(); return; }
    if (game.clickToMove) return;   // that controller walks to what you click and starts it itself
    glm::vec3 pp = player.Transform().position;
    Entity best;
    float bestD = 1e9f;
    for (auto [h, ic, tag] : m_registry.view<InteractableComponent, TagComponent>().each()) {
        if (!tag.active || h == player.Handle() || ic.actions.empty()) continue;
        bool any = false;
        for (auto& d : ic.actions) any |= !d.aiOnly;
        if (!any) continue;
        float d = glm::distance(pp, m_registry.get<TransformComponent>(h).position);
        if (d <= ic.range && d < bestD) { bestD = d; best = Entity(h, this); }
    }
    if (!best) return;
    if (hudPrompt.empty()) hudPrompt = "E   " + InteractableName(best);
    if (Input::KeyPressed(Key::E)) OfferInteractions(player, best);
}

// ================================================================ calendar ===
std::string Scene::SeasonName() const {
    if (calendar.seasons.empty()) return "";
    int per = std::max(1, calendar.daysPerSeason);
    return calendar.seasons[((std::max(game.day, 1) - 1) / per) % calendar.seasons.size()];
}

int Scene::DayOfSeason() const { return (std::max(game.day, 1) - 1) % std::max(1, calendar.daysPerSeason) + 1; }

void Scene::NewDay() {
    game.day += 1;
    if (calendar.enabled) game.season = SeasonName();
    GrowAll(1.0f);
    NotifyAllRules(RuleTrigger::NewDay, DayOfSeason() == 1 ? SeasonName() : std::string());
}

void Scene::SleepUntil(float hour, bool passedOut) {
    hour = std::fmod(std::max(hour, 0.0f), 24.0f);
    if (environment.timeOfDay >= hour || !environment.dayNight) NewDay();   // after midnight the day has already changed
    environment.timeOfDay = hour;
    m_lastHour = hour;
    Entity p = Player();
    if (p && HasStat(p, "Energy")) SetStat(p, "Energy", StatMax(p, "Energy"));
    if (passedOut && calendar.passOutCost > 0) AddMoney(p, -std::min(calendar.passOutCost, std::max(Money(p), 0)));
    std::string when = calendar.enabled ? "  " + GT(SeasonName()) + " " + std::to_string(DayOfSeason()) : "";
    ShowMessage(std::string(passedOut ? GT("You passed out...") + std::string(" ") : "") + GT("Good morning!") + when, 3.0f);
}

void Scene::SkipTime(float hours) {
    float t = environment.timeOfDay + std::max(hours, 0.0f);
    while (t >= 24.0f) { t -= 24.0f; NewDay(); }
    environment.timeOfDay = t;
    m_lastHour = t;
}

void Scene::NotifyAllRules(RuleTrigger trigger, const std::string& arg, Entity other) {
    std::vector<entt::entity> ruled;
    for (auto [h, rc] : m_registry.view<RulesComponent>().each())
        for (auto& r : rc.rules) if (r.trigger == trigger) { ruled.push_back(h); break; }
    for (auto h : ruled) if (m_registry.valid(h)) NotifyRules(Entity(h, this), trigger, other, arg);
}

// ================================================================ per frame ===
void Scene::UpdateSystems(float dt) {
    // stats rise and fall; the ones an action is filling right now stay put
    for (auto [h, sc, tag] : m_registry.view<StatsComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        const ActiveInteraction* doing = nullptr;
        if (auto it = m_doing.find(h); it != m_doing.end()) doing = &it->second;
        Entity e(h, this);
        for (size_t i = 0; i < sc.stats.size(); ++i) {
            StatValue& s = sc.stats[i];
            bool filling = false;
            if (doing) for (auto& c : doing->def.stats) filling |= c.stat == s.name && c.amount > 0.0f;
            if (!filling) s.value = glm::clamp(s.value + s.perSecond * dt, s.min, s.max);
            bool empty = s.value <= s.min + 1e-4f, full = s.value >= s.max - 1e-4f;
            if (empty && !s.wasEmpty) {
                std::string name = s.name;
                s.wasEmpty = true;
                NotifyRules(e, RuleTrigger::StatEmpty, {}, name);
                if (!m_registry.valid(h) || !m_registry.all_of<StatsComponent>(h) || i >= m_registry.get<StatsComponent>(h).stats.size()) break;
            } else if (!empty) s.wasEmpty = false;
            sc.stats[i].wasFull = full;
        }
    }
    // the player's stats on the HUD
    if (Entity p = Player()) {
        if (auto* sc = p.TryGet<StatsComponent>()) {
            game.needs.clear();
            float sum = 0.0f, low = 1.0f;
            std::string lowName;
            int n = 0;
            for (auto& s : sc->stats) {
                if (!s.hud) continue;
                float v = (s.value - s.min) / std::max(s.max - s.min, 1e-3f);
                game.needs.push_back({s.name, v, s.color});
                sum += v;
                ++n;
                if (v < low) { low = v; lowName = s.name; }
            }
            if (sc->showMood && n > 0) {
                float m = glm::clamp(sum / n * 0.7f + low * 0.3f, 0.0f, 1.0f);
                game.mood = m > 0.75f ? "Very happy" : m > 0.55f ? "Happy" : m > 0.38f ? "Fine" : m > 0.22f ? "Uncomfortable" : "Miserable";
                if (low < 0.3f) game.mood += "  -  low " + lowName;
            } else game.mood.clear();
        }
    }
    // rules: a stat drops below a value, the clock reaches an hour (collected first: running them may change the lists)
    float now = environment.timeOfDay;
    struct Due { Entity self, other; std::vector<RuleStep> steps; };
    std::vector<Due> due;
    for (auto [h, rc] : m_registry.view<RulesComponent>().each()) {
        Entity e(h, this);
        for (auto& r : rc.rules) {
            if (r.trigger == RuleTrigger::StatBelow) {
                Entity who = HasStat(e, r.arg) ? e : Player();
                bool below = GetStat(who, r.arg, 1e9f) < r.value;
                if (below && !r.inside && !(r.once && r.fired)) { r.fired++; due.push_back({e, who, r.steps}); }
                r.inside = below;
            } else if (r.trigger == RuleTrigger::TimeReaches && m_lastHour >= 0.0f && environment.dayNight) {
                bool crossed = m_lastHour <= now ? (m_lastHour < r.value && r.value <= now) : (r.value > m_lastHour || r.value <= now);
                if (crossed && !(r.once && r.fired)) { r.fired++; due.push_back({e, Player(), r.steps}); }
            }
        }
    }
    for (auto& d : due) if (d.self.Valid()) RunSteps(d.self, d.other, d.steps);
    // the calendar: midnight starts a new day, staying up too late knocks the player out
    if (m_lastHour >= 0.0f && environment.dayNight) {
        if (m_lastHour > 20.0f && now < 4.0f) NewDay();
        float po = calendar.passOutHour;
        if (calendar.enabled && po >= 0.0f && m_lastHour < po && now >= po && now < calendar.wakeUpHour && Player()) {
            if (Entity p = Player()) StopInteraction(p, false);
            SleepUntil(calendar.wakeUpHour, true);
            now = environment.timeOfDay;
        }
    }
    if (calendar.enabled) game.season = SeasonName();
    m_lastHour = now;
    UpdateInteractions(dt);
    PlayerInteractionInput();
}

}   // namespace ember
