// Conversations with answers, quests and flags. See ember/Story.h.
#include "ember/Scene.h"
#include "ember/Window.h"
#include "ember/Assets.h"
#include "ember/Model.h"
#include "ember/Audio.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/norm.hpp>
#include <cmath>

namespace ember {

const char* StoryActionName(StoryActionType t) {
    static const char* n[] = {"Start quest", "Quest: next step", "Complete quest", "Fail quest", "Set flag", "Clear flag", "Give item",
                              "Take item", "Add score", "Show message", "Start conversation", "Win", "Lose", "Change a player stat",
                              "Open the speaker's shop", "Give the player experience"};
    int i = (int)t;
    return i >= 0 && i < (int)StoryActionType::Count ? n[i] : "?";
}
const char* StoryConditionName(StoryConditionType t) {
    static const char* n[] = {"Always", "Player has item", "Flag is set", "Flag is not set", "Quest not started", "Quest active", "Quest done",
                              "Quest at step", "Player stat above", "Player stat below", "Player has money", "Hour is after",
                              "Hour is before", "Season is", "Player level is at least"};
    int i = (int)t;
    return i >= 0 && i < (int)StoryConditionType::Count ? n[i] : "?";
}

// ------------------------------------------------------------- quests ----
const Quest* Scene::FindQuest(const std::string& id) const {
    for (auto& q : quests) if (q.id == id) return &q;
    return nullptr;
}
const Dialogue* Scene::FindDialogue(const std::string& id) const {
    for (auto& d : dialogues) if (d.id == id) return &d;
    return nullptr;
}
int Scene::QuestStatus(const std::string& id) const {
    auto it = game.questState.find(id);
    return it == game.questState.end() ? 0 : it->second.state;
}
int Scene::QuestStep(const std::string& id) const {
    auto it = game.questState.find(id);
    return it == game.questState.end() ? 0 : it->second.step;
}
static std::string QuestTitle(const Scene& s, const std::string& id) {
    const Quest* q = s.FindQuest(id);
    return q && !q->title.empty() ? q->title : id;
}
void Scene::StartQuest(const std::string& id) {
    if (id.empty() || QuestStatus(id) == 1 || QuestStatus(id) == 2) return;
    auto& st = game.questState[id];
    st.state = 1;
    st.step = 0;
    st.changed = game.time;
    if (game.trackedQuest.empty() || QuestStatus(game.trackedQuest) != 1) game.trackedQuest = id;
    const Quest* q = FindQuest(id);
    game.storyToasts.push_back({q && q->mainStory ? "NEW MAIN QUEST" : "NEW QUEST", QuestTitle(*this, id), 0.0f});
    Audio::Play("sounds/coin.wav", 0.35f);
}
void Scene::AdvanceQuest(const std::string& id) {
    if (QuestStatus(id) == 0) StartQuest(id);
    if (QuestStatus(id) != 1) return;
    auto& st = game.questState[id];
    const Quest* q = FindQuest(id);
    int steps = q ? (int)q->steps.size() : 1;
    if (st.step + 1 >= steps) { CompleteQuest(id); return; }
    ++st.step;
    st.changed = game.time;
    game.storyToasts.push_back({"QUEST UPDATED", q && st.step < (int)q->steps.size() ? q->steps[st.step] : QuestTitle(*this, id), 0.0f});
}
void Scene::CompleteQuest(const std::string& id) {
    if (id.empty() || QuestStatus(id) == 2) return;
    auto& st = game.questState[id];
    st.state = 2;
    st.changed = game.time;
    const Quest* q = FindQuest(id);
    std::string reward;
    if (q) {
        st.step = (int)q->steps.size();
        if (q->rewardScore) { AddScore(q->rewardScore); reward = "+" + std::to_string(q->rewardScore); }
        if (!q->rewardItem.empty()) { GiveItem(q->rewardItem); reward += (reward.empty() ? "" : "   ") + q->rewardItem; }
    }
    game.storyToasts.push_back({"QUEST COMPLETE", QuestTitle(*this, id) + (reward.empty() ? "" : "\n" + reward), 0.0f});
    if (game.trackedQuest == id) {   // follow the next active quest
        game.trackedQuest.clear();
        for (auto& [qid, qs] : game.questState) if (qs.state == 1) { game.trackedQuest = qid; break; }
    }
    Audio::Play("sounds/coin.wav", 0.6f);
}
void Scene::FailQuest(const std::string& id) {
    if (id.empty() || QuestStatus(id) == 2) return;
    auto& st = game.questState[id];
    st.state = 3;
    st.changed = game.time;
    game.storyToasts.push_back({"QUEST FAILED", QuestTitle(*this, id), 0.0f});
    if (game.trackedQuest == id) game.trackedQuest.clear();
}
void Scene::SetFlag(const std::string& name, int value) { if (!name.empty()) game.flags[name] = value; }
int Scene::Flag(const std::string& name) const {
    auto it = game.flags.find(name);
    return it == game.flags.end() ? 0 : it->second;
}

bool Scene::Check(const StoryCondition& c) const {
    switch (c.type) {
        case StoryConditionType::Always: return true;
        case StoryConditionType::HasItem: return c.value > 1 ? CountItem(c.arg) >= c.value : HasItem(c.arg);   // value: at least this many (4.0)
        case StoryConditionType::FlagSet: return Flag(c.arg) != 0;
        case StoryConditionType::FlagNotSet: return Flag(c.arg) == 0;
        case StoryConditionType::QuestNotStarted: return QuestStatus(c.arg) == 0;
        case StoryConditionType::QuestActive: return QuestStatus(c.arg) == 1;
        case StoryConditionType::QuestDone: return QuestStatus(c.arg) == 2;
        case StoryConditionType::AtQuestStep: return QuestStatus(c.arg) == 1 && QuestStep(c.arg) + 1 == c.value;
        case StoryConditionType::StatAbove: return GetStat(const_cast<Scene*>(this)->Player(), c.arg) > (float)c.value;
        case StoryConditionType::StatBelow: return GetStat(const_cast<Scene*>(this)->Player(), c.arg) < (float)c.value;
        case StoryConditionType::HasMoney: return game.score >= c.value;
        case StoryConditionType::HourAfter: return environment.timeOfDay >= (float)c.value;
        case StoryConditionType::HourBefore: return environment.timeOfDay < (float)c.value;
        case StoryConditionType::Season: return SeasonName() == c.arg;
        case StoryConditionType::LevelAtLeast: return LevelOf(const_cast<Scene*>(this)->Player()) >= c.value;
        default: return true;
    }
}

void Scene::Run(const StoryAction& a, Entity speaker) {
    switch (a.type) {
        case StoryActionType::StartQuest: StartQuest(a.arg); break;
        case StoryActionType::NextQuestStep: AdvanceQuest(a.arg); break;
        case StoryActionType::CompleteQuest: CompleteQuest(a.arg); break;
        case StoryActionType::FailQuest: FailQuest(a.arg); break;
        case StoryActionType::SetFlag: SetFlag(a.arg, a.value); break;
        case StoryActionType::ClearFlag: SetFlag(a.arg, 0); break;
        case StoryActionType::GiveItem: for (int i = 0; i < std::max(1, a.value); ++i) GiveItem(a.arg); break;   // value: how many (4.0)
        case StoryActionType::TakeItem:
            for (int i = 0; i < std::max(1, a.value); ++i) {
                auto it = std::find(game.items.begin(), game.items.end(), a.arg);
                if (it == game.items.end()) break;
                game.items.erase(it);
            }
            break;
        case StoryActionType::AddScore: AddScore(a.value); break;
        case StoryActionType::ShowMessage: ShowMessage(a.arg); break;
        case StoryActionType::StartConversation: StartConversation(a.arg, speaker); break;
        case StoryActionType::Win: Win(a.arg); break;
        case StoryActionType::Lose: Lose(a.arg); break;
        case StoryActionType::ChangeStat: ChangeStat(Player(), a.arg, (float)a.value); break;
        case StoryActionType::OpenShop: if (speaker) OpenShop(speaker); break;
        case StoryActionType::GiveXP: GiveXP(Player(), a.value); break;
        default: break;
    }
}

// -------------------------------------------------------- conversations ----
void Scene::StartDialog(const std::string& speaker, const std::vector<std::string>& lines) {
    if (lines.empty()) return;
    m_talk = TalkState();
    m_talk.temp = Dialogue();
    m_talk.temp.speakerName = speaker;
    for (auto& l : lines) { DialogueLine dl; dl.text = l; dl.camera = DialogueCamera::Keep; m_talk.temp.lines.push_back(dl); }
    m_talk.dialogue = -2;
    m_talk.active = true;
    m_talk.started = game.time;
    EnterLine(0);
}

bool Scene::StartConversation(const std::string& id, Entity speaker) {
    int idx = -1;
    for (size_t i = 0; i < dialogues.size(); ++i) if (dialogues[i].id == id) { idx = (int)i; break; }
    if (idx < 0 || dialogues[idx].lines.empty()) return false;
    bool wasActive = m_talk.active;
    glm::vec3 cp = m_talk.camPos, ct = m_talk.camTarget;
    bool hadCam = m_talk.haveCam;
    float started = m_talk.started;
    m_talk = TalkState();
    m_talk.dialogue = idx;
    m_talk.speaker = speaker ? speaker.Handle() : entt::null;
    m_talk.active = true;
    m_talk.started = wasActive ? started : game.time;
    if (wasActive) { m_talk.camPos = cp; m_talk.camTarget = ct; m_talk.haveCam = hadCam; }
    EnterLine(0);
    return true;
}

void Scene::EndConversation() {
    if (!m_talk.active) return;
    m_talk.active = false;
    m_talk.ended = game.time;
}

const DialogueLine* Scene::TalkLine() const {
    if (!m_talk.active) return nullptr;
    const Dialogue* d = m_talk.dialogue == -2 ? &m_talk.temp : (m_talk.dialogue >= 0 && m_talk.dialogue < (int)dialogues.size() ? &dialogues[m_talk.dialogue] : nullptr);
    if (!d || m_talk.line < 0 || m_talk.line >= (int)d->lines.size()) return nullptr;
    return &d->lines[m_talk.line];
}

void Scene::EnterLine(int index) {
    const Dialogue* d = m_talk.dialogue == -2 ? &m_talk.temp : (m_talk.dialogue >= 0 && m_talk.dialogue < (int)dialogues.size() ? &dialogues[m_talk.dialogue] : nullptr);
    if (!d || index < 0 || index >= (int)d->lines.size()) { EndConversation(); return; }
    m_talk.line = index;
    m_talk.lineStart = game.time;
    m_talk.selected = 0;
    m_talk.visible.clear();
    const DialogueLine& l = d->lines[index];
    for (size_t i = 0; i < l.choices.size(); ++i) if (Check(l.choices[i].condition)) m_talk.visible.push_back((int)i);
    int dlg = m_talk.dialogue;
    Entity sp(m_talk.speaker, this);
    std::vector<StoryAction> acts = l.actions;   // actions may start another conversation
    for (auto& a : acts) {
        Run(a, sp);
        if (!m_talk.active || m_talk.dialogue != dlg || m_talk.line != index) return;
    }
}

Scene::TalkView Scene::Talk() const {
    TalkView v;
    const DialogueLine* l = TalkLine();
    if (!l) return v;
    const Dialogue* d = m_talk.dialogue == -2 ? &m_talk.temp : &dialogues[m_talk.dialogue];
    v.active = true;
    v.text = l->text;
    v.age = game.time - m_talk.lineStart;
    v.playerSpeaks = l->speaker == "@player";
    if (v.playerSpeaks) v.speaker = "You";
    else if (!l->speaker.empty()) v.speaker = l->speaker;
    else if (!d->speakerName.empty()) v.speaker = d->speakerName;
    else if (m_registry.valid(m_talk.speaker)) v.speaker = m_registry.get<TagComponent>(m_talk.speaker).name;
    for (int i : m_talk.visible) v.choices.push_back(l->choices[i].text);
    v.selected = m_talk.selected;
    int next = l->next == -2 ? m_talk.line + 1 : l->next;
    v.last = v.choices.empty() && (next < 0 || next >= (int)d->lines.size());
    return v;
}

void Scene::SelectChoice(int i) {
    if (m_talk.active && i >= 0 && i < (int)m_talk.visible.size()) m_talk.selected = i;
}

void Scene::PickChoice(int i) {
    const DialogueLine* l = TalkLine();
    if (!l || i < 0 || i >= (int)m_talk.visible.size()) return;
    const DialogueChoice c = l->choices[m_talk.visible[i]];   // copy: actions can change the dialogue list
    int dlg = m_talk.dialogue, line = m_talk.line;
    Entity sp(m_talk.speaker, this);
    for (auto& a : c.actions) {
        Run(a, sp);
        if (!m_talk.active || m_talk.dialogue != dlg || m_talk.line != line) return;   // it started another conversation
    }
    if (c.next < 0) EndConversation(); else EnterLine(c.next);
}

void Scene::UpdateTalk(float dt) {
    for (auto& t : game.storyToasts) t.time += dt;
    while (!game.storyToasts.empty() && game.storyToasts.front().time > 4.5f) game.storyToasts.erase(game.storyToasts.begin());
    const DialogueLine* l = TalkLine();
    if (!l) { if (m_talk.active) EndConversation(); return; }
    // the two turn to face each other
    if (m_registry.valid(m_talk.speaker)) {
        Entity sp(m_talk.speaker, this), pl = Player();
        if (pl && pl != sp) {
            glm::vec3 d = pl.Transform().position - sp.Transform().position;
            d.y = 0.0f;
            if (glm::length2(d) > 1e-4f) {
                auto turn = [&](Entity e, const glm::vec3& dir) {
                    float want = glm::degrees(std::atan2(-dir.x, -dir.z));
                    float& y = e.Transform().rotation.y;
                    float diff = std::fmod(want - y + 540.0f, 360.0f) - 180.0f;
                    y += diff * std::min(1.0f, dt * 6.0f);
                };
                turn(sp, d);
                turn(pl, -d);
            }
        }
    }
    float age = game.time - m_talk.lineStart;
    if (age < 0.12f) return;   // the key that opened it must not skip the first line
    bool typing = age < (float)l->text.size() / 45.0f;
    bool advance = Input::KeyPressed(Key::E) || Input::KeyPressed(Key::Space) || Input::KeyPressed(Key::Enter) || Input::MousePressed(Mouse::Left);
    if (!m_talk.visible.empty()) {
        int n = (int)m_talk.visible.size();
        if (Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up)) m_talk.selected = (m_talk.selected + n - 1) % n;
        if (Input::KeyPressed(Key::S) || Input::KeyPressed(Key::Down)) m_talk.selected = (m_talk.selected + 1) % n;
        float wheel = Input::ScrollDelta();
        if (wheel > 0.5f) m_talk.selected = (m_talk.selected + n - 1) % n;
        if (wheel < -0.5f) m_talk.selected = (m_talk.selected + 1) % n;
        for (int k = 0; k < std::min(n, 9); ++k)
            if (Input::KeyPressed(Key::D1 + k)) { PickChoice(k); return; }
        if (advance) {
            if (typing) m_talk.lineStart = game.time - 100.0f;   // first press shows the whole line
            else PickChoice(m_talk.selected);
        }
        return;
    }
    if (!advance) return;
    if (typing) { m_talk.lineStart = game.time - 100.0f; return; }
    ContinueTalk();
}

void Scene::ContinueTalk() {
    const DialogueLine* l = TalkLine();
    if (!l) return;
    if (!m_talk.visible.empty()) { PickChoice(m_talk.selected); return; }
    int next = l->next == -2 ? m_talk.line + 1 : l->next;
    if (next < 0) EndConversation(); else EnterLine(next);
}

// Close-up of whoever speaks, the background soft (depth of field). Blends in from the game camera and back out.
RenderCamera Scene::TalkCamera(const RenderCamera& gameCam, int w, int h) {
    glm::mat4 inv = glm::inverse(gameCam.view);
    glm::vec3 gPos = gameCam.position, gFwd = -glm::vec3(inv[2]);
    float gFov = glm::degrees(2.0f * std::atan(1.0f / std::max(gameCam.projection[1][1], 1e-3f)));
    const DialogueLine* l = TalkLine();
    bool want = l && l->camera != DialogueCamera::Keep && m_registry.valid(m_talk.speaker) && !gameCam.orthographic;
    float blendIn = want ? glm::smoothstep(0.0f, 0.7f, game.time - m_talk.started) : 0.0f;
    float blendOut = (!m_talk.active && m_talk.haveCam) ? 1.0f - glm::smoothstep(0.0f, 0.6f, game.time - m_talk.ended) : 0.0f;
    float b = want ? blendIn : blendOut;
    if (b <= 0.001f) { if (!m_talk.active) m_talk.haveCam = false; return gameCam; }
    if (want) {
        Entity sp(m_talk.speaker, this);
        Entity pl = Player();
        auto head = [&](Entity e) {
            auto& t = e.Transform();
            float height = 1.65f;
            if (e.Has<MeshRendererComponent>())
                if (Model* m = Assets::GetModel(e.Get<MeshRendererComponent>().mesh)) height = std::max(0.3f, m->boundsMax.y * 0.9f);
            return t.position + glm::vec3(0.0f, height * std::abs(t.scale.y), 0.0f);
        };
        glm::vec3 sHead = head(sp);
        glm::vec3 pHead = pl ? head(pl) : gPos;
        bool playerShot = l->camera == DialogueCamera::Player && pl;
        bool wide = l->camera == DialogueCamera::Wide;
        glm::vec3 subject = playerShot ? pHead : sHead, other = playerShot ? sHead : pHead;
        glm::vec3 toOther = other - subject;
        toOther.y = 0.0f;
        if (glm::length2(toOther) < 1e-4f) toOther = gPos - subject, toOther.y = 0.0f;
        if (glm::length2(toOther) < 1e-4f) toOther = {0, 0, 1};
        float dist = glm::length(toOther);
        glm::vec3 dir = toOther / dist;
        glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
        float back = wide ? std::max(3.2f, dist * 1.1f) : std::min(1.6f, std::max(0.9f, dist * 0.7f));
        // over the shoulder of the other person, the face a little off centre
        glm::vec3 pos = subject + dir * back + side * (wide ? 1.4f : 0.42f) + glm::vec3(0.0f, wide ? 0.4f : 0.04f, 0.0f);
        glm::vec3 target = subject + side * (wide ? 0.0f : -0.2f) + glm::vec3(0.0f, -0.1f, 0.0f) + (wide ? (other - subject) * 0.5f : glm::vec3(0.0f));
        if (!m_talk.haveCam) { m_talk.camPos = pos; m_talk.camTarget = target; m_talk.haveCam = true; }
        // glide between shots instead of cutting
        float k = 1.0f - std::exp(-glm::clamp(game.time - m_talk.camTime, 0.0f, 0.1f) * 6.0f);
        m_talk.camTime = game.time;
        m_talk.camPos += (pos - m_talk.camPos) * k;
        m_talk.camTarget += (target - m_talk.camTarget) * k;
        m_talk.camFov = wide ? 50.0f : 40.0f;
    }
    RenderCamera rc = gameCam;
    glm::vec3 pos = glm::mix(gPos, m_talk.camPos, b);
    glm::vec3 target = glm::mix(gPos + gFwd * glm::max(glm::length(m_talk.camTarget - gPos), 1.0f), m_talk.camTarget, b);
    rc.position = pos;
    rc.view = glm::lookAt(pos, target, glm::vec3(0, 1, 0));
    float fov = glm::mix(gFov, m_talk.camFov, b);
    rc.projection = glm::perspective(glm::radians(fov), (float)std::max(w, 1) / (float)std::max(h, 1), std::max(0.05f, rc.nearClip * 0.5f), rc.farClip);
    rc.focusDistance = glm::mix(gameCam.focusDistance > 0.0f ? gameCam.focusDistance : 10.0f, glm::length(m_talk.camTarget - pos), b);
    rc.aperture = glm::mix(gameCam.aperture, 2.4f, b);
    return rc;
}

// ----------------------------------------------------------- camera override ----
void Scene::SetCameraOverride(bool on, const glm::vec3& position, const glm::vec3& target, float fov) {
    auto& o = cameraOverride;
    if (on != o.active) o.changed = game.time;
    o.active = on;
    if (on) { o.position = position; o.target = target; o.fov = fov; }
}

RenderCamera Scene::OverrideCamera(const RenderCamera& gameCam, int w, int h) {
    auto& o = cameraOverride;
    float since = game.time - o.changed;
    float b = o.active ? glm::smoothstep(0.0f, 0.8f, since) : 1.0f - glm::smoothstep(0.0f, 0.6f, since);
    if (!o.active && since > 0.6f) return gameCam;
    if (b <= 0.001f || gameCam.orthographic) return gameCam;
    glm::mat4 inv = glm::inverse(gameCam.view);
    glm::vec3 gPos = gameCam.position, gFwd = -glm::vec3(inv[2]);
    float gFov = glm::degrees(2.0f * std::atan(1.0f / std::max(gameCam.projection[1][1], 1e-3f)));
    RenderCamera rc = gameCam;
    glm::vec3 pos = glm::mix(gPos, o.position, b);
    glm::vec3 target = glm::mix(gPos + gFwd * glm::max(glm::length(o.target - gPos), 1.0f), o.target, b);
    rc.position = pos;
    rc.view = glm::lookAt(pos, target, glm::vec3(0, 1, 0));
    rc.projection = glm::perspective(glm::radians(glm::mix(gFov, o.fov, b)), (float)std::max(w, 1) / (float)std::max(h, 1), rc.nearClip, rc.farClip);
    if (o.aperture > 0.0f) { rc.aperture = glm::mix(gameCam.aperture, o.aperture, b); rc.focusDistance = glm::length(o.target - pos); }
    return rc;
}

void Scene::ScreenRay(float x, float y, float w, float h, glm::vec3& origin, glm::vec3& dir) const {
    glm::mat4 inv = glm::inverse(m_lastViewProj);
    glm::vec2 n(x / std::max(w, 1.0f) * 2.0f - 1.0f, 1.0f - y / std::max(h, 1.0f) * 2.0f);
    glm::vec4 a = inv * glm::vec4(n, -1.0f, 1.0f), b = inv * glm::vec4(n, 1.0f, 1.0f);
    origin = glm::vec3(a) / a.w;
    dir = glm::normalize(glm::vec3(b) / b.w - origin);
}

// ------------------------------------------------------------- choice menu ----
void Scene::OpenChoiceMenu(const std::string& title, const std::vector<std::string>& options, std::function<void(int)> onPick,
                           const std::vector<std::string>& details, const std::vector<bool>& ok, bool keepOpen) {
    auto& c = game.choice;
    int keepSel = c.open ? c.selected : 0;
    c.open = true;
    c.title = title;
    c.options = options;
    c.details = details;
    c.details.resize(options.size());
    c.ok = ok;
    c.ok.resize(options.size(), true);
    c.selected = std::clamp(keepSel, 0, std::max(0, (int)options.size() - 1));
    c.hover = c.clicked = -1;
    c.openedAt = game.time;
    c.onPick = std::move(onPick);
    c.keepOpen = keepOpen;
}

void Scene::CloseChoiceMenu(bool picked) {
    auto& c = game.choice;
    if (!c.open) return;
    auto cb = c.onPick;
    c.open = false;
    c.onPick = nullptr;
    if (!picked && cb) cb(-1);
}

void Scene::UpdateChoiceMenu() {
    auto& c = game.choice;
    if (!c.open) return;
    int n = (int)c.options.size();
    if (n == 0) { CloseChoiceMenu(); return; }
    if (c.hover >= 0 && c.hover < n) c.selected = c.hover;
    if (Input::KeyPressed(Key::W) || Input::KeyPressed(Key::Up)) c.selected = (c.selected + n - 1) % n;
    if (Input::KeyPressed(Key::S) || Input::KeyPressed(Key::Down)) c.selected = (c.selected + 1) % n;
    int pick = -1;
    for (int k = 0; k < std::min(n, 9); ++k) if (Input::KeyPressed(Key::D1 + k)) pick = k;
    if (c.clicked >= 0) { pick = c.clicked; c.clicked = -1; }
    if (game.time - c.openedAt > 0.15f && (Input::KeyPressed(Key::E) || Input::KeyPressed(Key::Enter) || Input::KeyPressed(Key::Space))) pick = c.selected;
    if (Input::KeyPressed(Key::Q) || Input::KeyPressed(Key::Backspace) || Input::MousePressed(Mouse::Right)) { CloseChoiceMenu(); return; }
    if (pick < 0) return;
    if (!c.ok[pick]) { Audio::Play("sounds/land.wav", 0.3f); return; }
    c.selected = pick;
    auto cb = c.onPick;
    if (!c.keepOpen) { c.open = false; c.onPick = nullptr; }
    if (cb) cb(pick);
}

bool Scene::WorldToScreen(const glm::vec3& p, float w, float h, glm::vec2& out) const {
    glm::vec4 c = m_lastViewProj * glm::vec4(p, 1.0f);
    if (c.w <= 0.01f) return false;
    glm::vec3 n = glm::vec3(c) / c.w;
    out = {(n.x * 0.5f + 0.5f) * w, (1.0f - (n.y * 0.5f + 0.5f)) * h};
    return true;
}

} // namespace ember
