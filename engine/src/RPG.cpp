// RPG systems (3.8): equipment, status effects, crafting and the inventory screen's logic. See RPG.h.
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/GameText.h"
#include "ember/Scene.h"
#include "ember/Window.h"

#include <algorithm>
#include <cmath>

namespace ember {

const std::vector<const char*>& EquipSlotNames() {
    static const std::vector<const char*> names{"Weapon", "Shield", "Head", "Body", "Hands", "Feet", "Neck", "Ring"};
    return names;
}

const std::vector<StatusDef>& StatusPresets() {
    static const std::vector<StatusDef> list = [] {
        std::vector<StatusDef> v;
        auto add = [&](const char* name, glm::vec3 col, float dur) -> StatusDef& {
            StatusDef d;
            d.name = name; d.color = col; d.duration = dur;
            v.push_back(d);
            return v.back();
        };
        { auto& d = add("Poison", {0.45f, 0.95f, 0.35f}, 8.0f); d.damagePerSecond = 3.0f; d.damageType = "Poison"; }
        { auto& d = add("Burning", {1.0f, 0.5f, 0.15f}, 4.0f); d.damagePerSecond = 6.0f; d.damageType = "Fire"; d.effect = "Fire"; }
        { auto& d = add("Bleeding", {0.9f, 0.15f, 0.15f}, 6.0f); d.damagePerSecond = 4.0f; d.damageType = "Physical"; }
        { auto& d = add("Regeneration", {0.55f, 1.0f, 0.6f}, 8.0f); d.damagePerSecond = -4.0f; }
        { auto& d = add("Slow", {0.4f, 0.55f, 1.0f}, 4.0f); d.speed = 0.5f; }
        { auto& d = add("Haste", {1.0f, 0.9f, 0.3f}, 6.0f); d.speed = 1.5f; }
        { auto& d = add("Stun", {1.0f, 1.0f, 0.55f}, 1.5f); d.stun = true; d.effect = "Sparks"; }
        { auto& d = add("Frozen", {0.6f, 0.9f, 1.0f}, 3.0f); d.stun = true; d.damageTaken = 1.25f; d.damageType = "Ice"; }
        { auto& d = add("Weakness", {0.65f, 0.4f, 0.85f}, 8.0f); d.damageDealt = 0.6f; }
        { auto& d = add("Strength", {1.0f, 0.4f, 0.25f}, 10.0f); d.damageDealt = 1.5f; }
        { auto& d = add("Shield", {0.35f, 0.9f, 1.0f}, 8.0f); d.damageTaken = 0.5f; }
        { auto& d = add("Mana flow", {0.4f, 0.6f, 1.0f}, 8.0f); d.perSecond = {{"Mana", 5.0f}}; }
        return v;
    }();
    return list;
}

// ================================================================== equipment ===
static void PutOn(Entity e, const ItemDef& d, float sign) {
    for (auto& b : d.bonuses) {
        float a = sign * b.amount;
        if (b.stat == "Health") {
            if (auto* h = e.TryGet<HealthComponent>()) {
                h->maxHp = std::max(1.0f, h->maxHp + a);
                h->equipBonus += a;
                h->hp = std::min(h->hp, h->maxHp);
            }
            continue;
        }
        if (auto* st = e.TryGet<StatsComponent>())
            for (auto& v : st->stats)
                if (v.name == b.stat) {
                    v.max += a;
                    v.bonus += a;
                    v.value = std::min(v.value, v.max);
                }
    }
    if (sign > 0.0f && !d.abilities.empty()) {
        auto& ab = e.GetOrAdd<AbilitiesComponent>();
        for (auto a : d.abilities) { a.fromItem = d.name; ab.list.push_back(a); }
    }
}

static void ApplyEquipment(Scene& s, Entity e) {
    auto* eq = e.TryGet<EquipmentComponent>();
    if (!eq) return;
    std::vector<std::string> want;
    for (auto& [slot, item] : eq->slots) if (!item.empty()) want.push_back(item);
    if (want == eq->applied) return;
    for (auto& it : eq->applied) if (const ItemDef* d = s.FindItemDef(it)) PutOn(e, *d, -1.0f);
    if (auto* ab = e.TryGet<AbilitiesComponent>()) {   // the abilities worn items gave
        for (size_t i = ab->list.size(); i-- > 0;)
            if (!ab->list[i].fromItem.empty()) {
                ab->list.erase(ab->list.begin() + i);
                if (i < ab->cooldown.size()) ab->cooldown.erase(ab->cooldown.begin() + i);
                if (i < ab->ammo.size()) ab->ammo.erase(ab->ammo.begin() + i);
            }
    }
    for (auto& it : want) if (const ItemDef* d = s.FindItemDef(it)) PutOn(e, *d, 1.0f);
    eq->applied = want;
    // what it looks like (4.0): parts of the wearer's own model, models held on a bone
    if (auto* mr = e.TryGet<MeshRendererComponent>()) {
        for (auto& d : s.itemDefs) {
            if (d.part.empty()) continue;
            bool worn = std::find(want.begin(), want.end(), d.name) != want.end();
            auto it = std::find(mr->hiddenParts.begin(), mr->hiddenParts.end(), d.part);
            if (worn && it != mr->hiddenParts.end()) mr->hiddenParts.erase(it);
            else if (!worn && it == mr->hiddenParts.end()) mr->hiddenParts.push_back(d.part);
        }
    }
    std::string me = e.Get<TagComponent>().name;
    std::vector<Entity> held;
    for (auto [h, at] : s.Registry().view<AttachComponent>().each())
        if (!at.fromItem.empty() && at.to == me) held.push_back(Entity(h, &s));
    for (Entity h : held) {
        std::string item = h.Get<AttachComponent>().fromItem;
        if (std::find(want.begin(), want.end(), item) == want.end()) s.DestroyEntity(h);
    }
    for (auto& it : want) {
        const ItemDef* d = s.FindItemDef(it);
        if (!d || d->model.empty()) continue;
        bool have = false;
        for (Entity h : held) have |= h.Valid() && h.Get<AttachComponent>().fromItem == it;
        if (have) continue;
        Entity h = s.CreateEntity(me + " - " + it);
        h.Get<TagComponent>().tag = "__held";
        h.Add<MeshRendererComponent>().mesh = d->model;
        auto& at = h.Add<AttachComponent>();
        at.to = me; at.bone = d->bone; at.offset = d->modelOffset; at.rotation = d->modelRotation; at.scale = d->modelScale; at.fromItem = it;
    }
}

bool Scene::Equip(Entity e, const std::string& item) {
    const ItemDef* d = FindItemDef(item);
    if (!e.Valid() || !d || d->slot.empty() || CountItem(e, item) <= 0) return false;
    auto& eq = e.GetOrAdd<EquipmentComponent>();
    std::string old = eq.slots.count(d->slot) ? eq.slots[d->slot] : std::string();
    if (!TakeItemFrom(e, item, 1)) return false;
    if (!old.empty()) GiveItemTo(e, old, 1);
    eq.slots[d->slot] = item;
    ApplyEquipment(*this, e);
    Audio::Play("sounds/coin.wav", 0.35f);
    return true;
}

bool Scene::Unequip(Entity e, const std::string& slot) {
    if (!e.Valid()) return false;
    auto* eq = e.TryGet<EquipmentComponent>();
    if (!eq) return false;
    auto it = eq->slots.find(slot);
    if (it == eq->slots.end() || it->second.empty()) return false;
    std::string item = it->second;
    eq->slots.erase(it);
    GiveItemTo(e, item, 1);
    ApplyEquipment(*this, e);
    Audio::Play("sounds/land.wav", 0.3f);
    return true;
}

std::string Scene::EquippedIn(Entity e, const std::string& slot) const {
    if (!e.Valid()) return "";
    auto* eq = e.TryGet<EquipmentComponent>();
    if (!eq) return "";
    auto it = eq->slots.find(slot);
    return it == eq->slots.end() ? "" : it->second;
}

float Scene::EquipDamage(Entity e) const {
    float sum = 0.0f;
    if (auto* eq = e.Valid() ? e.TryGet<EquipmentComponent>() : nullptr)
        for (auto& [slot, item] : eq->slots) if (const ItemDef* d = FindItemDef(item)) sum += d->damage;
    return sum;
}

float Scene::EquipArmor(Entity e) const {
    float sum = 0.0f;
    if (auto* eq = e.Valid() ? e.TryGet<EquipmentComponent>() : nullptr)
        for (auto& [slot, item] : eq->slots) if (const ItemDef* d = FindItemDef(item)) sum += d->armor;
    return sum;
}

// ============================================================= status effects ===
const StatusDef* Scene::FindStatus(const std::string& name) const {
    for (auto& d : statusDefs) if (d.name == name) return &d;
    for (auto& d : StatusPresets()) if (d.name == name) return &d;   // the presets work without being added
    return nullptr;
}

bool Scene::ApplyStatus(Entity e, const std::string& name, Entity source, float duration) {
    const StatusDef* d = FindStatus(name);
    if (!e.Valid() || !d) return false;
    if (auto* h = e.TryGet<HealthComponent>(); h && h->dead) return false;
    glm::vec3 head = e.Transform().position + glm::vec3(0, 2.1f, 0);
    if (auto* eq = e.TryGet<EquipmentComponent>())   // worn items that protect from it
        for (auto& [slot, item] : eq->slots)
            if (const ItemDef* id = FindItemDef(item); id && id->status == name) { Popup(head, GT("Immune"), {0.75f, 0.75f, 0.8f}); return false; }
    auto& sc = e.GetOrAdd<StatusComponent>();
    float t = duration > 0.0f ? duration : d->duration;
    for (auto& a : sc.list)
        if (a.name == name) {   // again: the time starts over
            a.timeLeft = std::max(a.timeLeft, t);
            if (source.Valid()) a.source = source.Handle();
            return true;
        }
    StatusComponent::Active a;
    a.name = name;
    a.timeLeft = t;
    a.tick = 1.0f;
    a.source = source.Valid() ? source.Handle() : entt::null;
    if (!d->effect.empty()) {
        Entity fx = SpawnEffect(d->effect, e.Transform().position + glm::vec3(0, 1.0f, 0), 0.45f);
        if (fx.Valid()) a.particles = fx.Handle();
    }
    sc.list.push_back(a);
    Popup(head, GT(name), d->color);
    return true;
}

void Scene::RemoveStatus(Entity e, const std::string& name) {
    if (!e.Valid()) return;
    auto* sc = e.TryGet<StatusComponent>();
    if (!sc) return;
    for (size_t i = sc->list.size(); i-- > 0;)
        if (name.empty() || sc->list[i].name == name) {
            if (m_registry.valid(sc->list[i].particles)) DestroyEntity(Entity(sc->list[i].particles, this));
            sc->list.erase(sc->list.begin() + i);
        }
}

bool Scene::HasStatus(Entity e, const std::string& name) const {
    if (!e.Valid()) return false;
    auto* sc = e.TryGet<StatusComponent>();
    if (!sc) return false;
    for (auto& a : sc->list) if (name.empty() || a.name == name) return true;
    return false;
}

bool Scene::Stunned(Entity e) const {
    if (!e.Valid()) return false;
    if (auto* sc = e.TryGet<StatusComponent>())
        for (auto& a : sc->list) if (const StatusDef* d = FindStatus(a.name); d && d->stun) return true;
    return false;
}

float Scene::DamageDealtMultiplier(Entity e) const {
    float m = 1.0f;
    if (auto* sc = e.Valid() ? e.TryGet<StatusComponent>() : nullptr)
        for (auto& a : sc->list) if (const StatusDef* d = FindStatus(a.name)) m *= d->damageDealt;
    return m;
}

float Scene::DamageTakenMultiplier(Entity e) const {
    float m = 1.0f;
    if (auto* sc = e.Valid() ? e.TryGet<StatusComponent>() : nullptr)
        for (auto& a : sc->list) if (const StatusDef* d = FindStatus(a.name)) m *= d->damageTaken;
    return m;
}

void Scene::UpdateRPG(float dt) {
    // worn items: put their bonuses on (again after loading a game or changing them)
    std::vector<entt::entity> wearers;
    for (auto [h, eq] : m_registry.view<EquipmentComponent>().each()) wearers.push_back(h);
    for (auto h : wearers) if (m_registry.valid(h)) ApplyEquipment(*this, Entity(h, this));
    // status effects tick
    std::vector<entt::entity> affected;
    for (auto [h, sc] : m_registry.view<StatusComponent>().each()) if (!sc.list.empty()) affected.push_back(h);
    for (auto h : affected) {
        if (!m_registry.valid(h)) continue;
        Entity e(h, this);
        auto* sc = e.TryGet<StatusComponent>();
        if (!sc) continue;
        if (auto* hp = e.TryGet<HealthComponent>(); hp && hp->dead) { RemoveStatus(e, ""); continue; }
        for (size_t i = 0; i < sc->list.size(); ++i) {
            auto a = sc->list[i];   // a copy: hurting can change the list
            const StatusDef* d = FindStatus(a.name);
            a.timeLeft -= dt;
            if (d) {
                for (auto& c : d->perSecond) ChangeStat(e, c.stat, c.amount * dt);
                a.tick -= dt;
                if (a.tick <= 0.0f) {
                    a.tick += 1.0f;
                    if (d->damagePerSecond != 0.0f) {
                        auto* hp = e.TryGet<HealthComponent>();
                        float inv = hp ? hp->invulnerable : 0.0f;
                        if (hp) hp->invulnerable = 0.0f;   // ticks hurt through the short protection after hits...
                        Entity src(a.source, this);
                        float amount = d->damagePerSecond;
                        if (amount > 0.0f) {   // armour stops hits, not poison: add it back so Hurt takes it off again
                            amount += EquipArmor(e);
                            if (auto* r = e.TryGet<ResistancesComponent>()) amount += r->armor;
                        }
                        Hurt(e, amount, d->damageType, src.Valid() && src != e ? src : Entity());
                        if (!e.Valid()) break;
                        if ((hp = e.TryGet<HealthComponent>())) hp->invulnerable = inv;   // ...and don't give any
                    }
                }
            }
            if (!e.Valid()) break;
            sc = e.TryGet<StatusComponent>();
            if (!sc || i >= sc->list.size()) break;
            if (m_registry.valid(a.particles)) {   // the effect follows
                auto& t = m_registry.get<TransformComponent>(a.particles);
                t.position = e.Transform().position + glm::vec3(0, 1.0f, 0);
            }
            sc->list[i] = a;
        }
        if (!e.Valid() || !(sc = e.TryGet<StatusComponent>())) continue;
        for (size_t i = sc->list.size(); i-- > 0;)
            if (sc->list[i].timeLeft <= 0.0f) {
                if (m_registry.valid(sc->list[i].particles)) DestroyEntity(Entity(sc->list[i].particles, this));
                sc->list.erase(sc->list.begin() + i);
            }
    }
    // the inventory screen's message fades
    if (game.bag.messageTime > 0.0f) game.bag.messageTime -= dt;
}

// =================================================================== crafting ===
bool Scene::CanCraft(Entity e, const RecipeDef& r) const {
    if (!r.needsFlag.empty()) {
        auto it = game.flags.find(r.needsFlag);
        if (it == game.flags.end() || it->second == 0) return false;
    }
    for (auto& n : r.needs) if (CountItem(e, n.item) < n.count) return false;
    return true;
}

bool Scene::Craft(Entity e, int index) {
    if (index < 0 || index >= (int)recipes.size()) return false;
    const RecipeDef r = recipes[index];
    if (!CanCraft(e, r)) return false;
    for (auto& n : r.needs) TakeItemFrom(e, n.item, n.count);
    GiveItemTo(e, r.result, r.count);
    ShowMessage(std::string(GT("Crafted:")) + " " + GT(r.result) + (r.count > 1 ? " x" + std::to_string(r.count) : ""), 1.8f);
    Audio::Play("sounds/coin.wav", 0.45f);
    return true;
}

static std::string Needs(const RecipeDef& r) {
    std::string s;
    for (auto& n : r.needs) {
        if (!s.empty()) s += ", ";
        s += std::to_string(n.count) + " " + GT(n.item);
    }
    return s;
}

void Scene::OpenCrafting(const std::string& station) {
    Entity player = Player();
    std::vector<int> which;
    std::vector<std::string> options, details;
    std::vector<bool> ok;
    for (int i = 0; i < (int)recipes.size(); ++i) {
        auto& r = recipes[i];
        if (r.station != station) continue;
        if (!r.needsFlag.empty() && !game.flags.count(r.needsFlag)) continue;   // not learnt yet
        which.push_back(i);
        options.push_back(GT(r.result) + (r.count > 1 ? " x" + std::to_string(r.count) : ""));
        details.push_back(Needs(r));
        ok.push_back(CanCraft(player, r));
    }
    if (which.empty()) { ShowMessage(GT("Nothing to make here"), 1.5f); return; }
    OpenChoiceMenu(station.empty() ? GT("Crafting") : GT(station), options, [this, which, station](int i) {
        if (i < 0 || i >= (int)which.size()) return;
        Craft(Player(), which[i]);
        if (game.choice.open) OpenCrafting(station);   // fresh counts
    }, details, ok, true);
    game.choice.footer = GT("Pick a recipe to make it    Q close");
}

std::vector<std::string> Scene::BagItems() const {
    std::vector<std::string> names;
    for (auto& it : game.items) if (std::find(names.begin(), names.end(), it) == names.end()) names.push_back(it);
    return names;
}

bool Scene::BagHasEquipment() const {
    for (auto& d : itemDefs) if (!d.slot.empty()) return true;
    return false;
}

void Scene::BagActivate(int cell) {
    Entity player = Player();
    auto& b = game.bag;
    if (cell < 0) {   // an equipment slot: take it off
        int k = -1 - cell;
        if (k >= 0 && k < (int)EquipSlotNames().size() && !Unequip(player, EquipSlotNames()[k])) { b.message = GT("Nothing worn there"); b.messageTime = 1.2f; }
        return;
    }
    auto items = BagItems();
    if (cell >= (int)items.size()) return;
    const std::string& item = items[cell];
    const ItemDef* d = FindItemDef(item);
    if (d && !d->slot.empty()) { Equip(player, item); return; }
    if (d && d->usable) { UseItem(player, item); return; }
    b.message = GT("It can't be used");
    b.messageTime = 1.2f;
    Audio::Play("sounds/land.wav", 0.25f);
}

static constexpr int kBagColumns = 6;

void Scene::UpdateBag() {
    auto& b = game.bag;
    if (!b.open) return;
    if (game.time - b.openedAt > 0.1f &&
        (Input::KeyPressed(Key::I) || Input::KeyPressed(Key::Q) || Input::KeyPressed(Key::Backspace) || Input::MousePressed(Mouse::Right))) {
        b.open = false;
        return;
    }
    int n = (int)BagItems().size();
    int cells = std::max(24, (n + kBagColumns - 1) / kBagColumns * kBagColumns);
    int slots = BagHasEquipment() ? (int)EquipSlotNames().size() : 0;
    int& sel = b.selected;
    if (sel >= cells) sel = cells - 1;
    if (sel < 0 && slots == 0) sel = 0;
    bool left = Input::KeyPressed(Key::A) || Input::KeyPressed(Key::Left), right = Input::KeyPressed(Key::D) || Input::KeyPressed(Key::Right);
    bool up = Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up), down = Input::KeyPressed(Key::S) || Input::KeyPressed(Key::Down);
    if (sel >= 0) {   // the grid
        int col = sel % kBagColumns, row = sel / kBagColumns;
        if (left) { if (col > 0) --sel; else if (slots) sel = -1 - std::min(row, slots - 1); }
        if (right && col < kBagColumns - 1) ++sel;
        if (up && row > 0) sel -= kBagColumns;
        if (down && sel + kBagColumns < cells) sel += kBagColumns;
    } else {           // the equipment column
        int k = -1 - sel;
        if (up && k > 0) sel = -1 - (k - 1);
        if (down && k < slots - 1) sel = -1 - (k + 1);
        if (right) sel = std::min(k, cells / kBagColumns - 1) * kBagColumns;
    }
    if (b.hover != -1000) sel = b.hover;
    int activate = -1000;
    if (b.clicked != -1000) { sel = b.clicked; if (b.doubleClicked) activate = sel; b.clicked = -1000; b.doubleClicked = false; }
    if (game.time - b.openedAt > 0.1f && (Input::KeyPressed(Key::E) || Input::KeyPressed(Key::Enter) || Input::KeyPressed(Key::Space))) activate = sel;
    if (activate != -1000) BagActivate(activate);
}

void Scene::OpenBag() {
    game.bag.open = true;
    game.bag.openedAt = game.time;
    game.bag.selected = std::max(0, game.bag.selected);
    game.bag.messageTime = 0.0f;
}

}   // namespace ember
