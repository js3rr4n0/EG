// Story window: conversations with answers (who says what, where each answer leads, what it changes) and
// quests with their steps. People use them through the "Person to talk to" behaviour and through rules.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <algorithm>
#include <cstring>
#include <functional>

namespace editor {

static bool StoryText(const char* label, std::string& value, const char* hint = nullptr, float height = 0.0f) {
    char buf[2048];
    std::snprintf(buf, sizeof(buf), "%s", value.c_str());
    bool changed = height > 0.0f ? ImGui::InputTextMultiline(label, buf, sizeof(buf), {-1, height}, ImGuiInputTextFlags_WordWrap)
                                 : hint ? ImGui::InputTextWithHint(label, hint, buf, sizeof(buf)) : ImGui::InputText(label, buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

static std::string UniqueId(const std::string& base, const std::function<bool(const std::string&)>& taken) {
    if (!taken(base)) return base;
    for (int i = 2;; ++i) { std::string id = base + "_" + std::to_string(i); if (!taken(id)) return id; }
}

bool QuestPicker(const char* label, std::string& id, const Scene& s) {
    bool changed = false;
    const Quest* q = s.FindQuest(id);
    std::string preview = id.empty() ? std::string(T("(choose a quest)")) : q ? (q->title.empty() ? q->id : q->title) : id + " (?)";
    if (ImGui::BeginCombo(label, preview.c_str())) {
        for (auto& x : s.quests) {
            std::string name = (x.title.empty() ? x.id : x.title) + "##" + x.id;
            if (ImGui::Selectable(name.c_str(), x.id == id)) { id = x.id; changed = true; }
        }
        if (s.quests.empty()) ImGui::TextDisabled("%s", T("No quests yet: make one in the Story window."));
        ImGui::EndCombo();
    }
    return changed;
}

bool ConversationPicker(const char* label, std::string& id, const Scene& s) {
    bool changed = false;
    std::string preview = id.empty() ? std::string(T("(choose a conversation)")) : id;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        for (auto& d : s.dialogues)
            if (ImGui::Selectable(d.id.c_str(), d.id == id)) { id = d.id; changed = true; }
        if (s.dialogues.empty()) ImGui::TextDisabled("%s", T("No conversations yet: make one in the Story window."));
        ImGui::EndCombo();
    }
    return changed;
}

bool ConditionEditor(const char* id, StoryCondition& c, const Scene& s) {
    bool changed = false;
    ImGui::PushID(id);
    int t = (int)c.type;
    ImGui::SetNextItemWidth(170.0f);
    if (ImGui::BeginCombo("##type", T(StoryConditionName(c.type)))) {
        for (int i = 0; i < (int)StoryConditionType::Count; ++i)
            if (ImGui::Selectable(T(StoryConditionName((StoryConditionType)i)), i == t)) { c.type = (StoryConditionType)i; changed = true; }
        ImGui::EndCombo();
    }
    switch (c.type) {
        case StoryConditionType::HasItem:
            ImGui::SameLine(); ImGui::SetNextItemWidth(160.0f); changed |= StoryText("##arg", c.arg, T("Gold key"));
            ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f); {
                int n = std::max(1, c.value);
                if (ImGui::InputInt(T("at least"), &n, 0)) { c.value = std::max(1, n); changed = true; }
            }
            break;
        case StoryConditionType::FlagSet: case StoryConditionType::FlagNotSet:
            ImGui::SameLine(); ImGui::SetNextItemWidth(160.0f); changed |= StoryText("##arg", c.arg, T("met_the_mayor")); break;
        case StoryConditionType::QuestNotStarted: case StoryConditionType::QuestActive: case StoryConditionType::QuestDone:
            ImGui::SameLine(); ImGui::SetNextItemWidth(180.0f); changed |= QuestPicker("##q", c.arg, s); break;
        case StoryConditionType::AtQuestStep:
            ImGui::SameLine(); ImGui::SetNextItemWidth(180.0f); changed |= QuestPicker("##q", c.arg, s);
            ImGui::SameLine(); ImGui::SetNextItemWidth(80.0f); changed |= ImGui::InputInt(T("step"), &c.value);
            c.value = std::max(c.value, 1);
            break;
        case StoryConditionType::StatAbove: case StoryConditionType::StatBelow:
            ImGui::SameLine(); ImGui::SetNextItemWidth(110.0f); changed |= StoryText("##arg", c.arg, T("Hunger"));
            ImGui::SameLine(); ImGui::SetNextItemWidth(80.0f); changed |= ImGui::InputInt("##v", &c.value, 0);
            break;
        case StoryConditionType::HasMoney:
            ImGui::SameLine(); ImGui::SetNextItemWidth(90.0f); changed |= ImGui::InputInt("##v", &c.value, 0); break;
        case StoryConditionType::HourAfter: case StoryConditionType::HourBefore:
            ImGui::SameLine(); ImGui::SetNextItemWidth(90.0f); changed |= ImGui::SliderInt("##v", &c.value, 0, 23, "%d:00"); break;
        case StoryConditionType::Season:
            ImGui::SameLine(); ImGui::SetNextItemWidth(120.0f); changed |= StoryText("##arg", c.arg, T("Spring")); break;
        default: break;
    }
    ImGui::PopID();
    return changed;
}

static bool ActionsEditor(const char* id, std::vector<StoryAction>& acts, const Scene& s) {
    bool changed = false;
    ImGui::PushID(id);
    int remove = -1;
    for (size_t i = 0; i < acts.size(); ++i) {
        auto& a = acts[i];
        ImGui::PushID((int)i);
        ImGui::TextDisabled("%s", ICON_ARROW_RIGHT);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(170.0f);
        if (ImGui::BeginCombo("##type", T(StoryActionName(a.type)))) {
            for (int k = 0; k < (int)StoryActionType::Count; ++k)
                if (ImGui::Selectable(T(StoryActionName((StoryActionType)k)), k == (int)a.type)) { a.type = (StoryActionType)k; changed = true; }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200.0f);
        switch (a.type) {
            case StoryActionType::StartQuest: case StoryActionType::NextQuestStep: case StoryActionType::CompleteQuest: case StoryActionType::FailQuest:
                changed |= QuestPicker("##q", a.arg, s); break;
            case StoryActionType::StartConversation: changed |= ConversationPicker("##c", a.arg, s); break;
            case StoryActionType::SetFlag:
                changed |= StoryText("##arg", a.arg, T("flag name"));
                ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f); changed |= ImGui::InputInt("##v", &a.value, 0);
                break;
            case StoryActionType::ClearFlag: changed |= StoryText("##arg", a.arg, T("flag name")); break;
            case StoryActionType::GiveItem: case StoryActionType::TakeItem: {
                changed |= StoryText("##arg", a.arg, T("Gold key"));
                ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f);
                int n = std::max(1, a.value);
                if (ImGui::InputInt("##n", &n, 0)) { a.value = std::max(1, n); changed = true; }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("How many"));
                break;
            }
            case StoryActionType::AddScore: changed |= ImGui::InputInt("##v", &a.value); break;
            case StoryActionType::ShowMessage: case StoryActionType::Win: case StoryActionType::Lose:
                changed |= StoryText("##arg", a.arg, T("message")); break;
            case StoryActionType::ChangeStat:
                ImGui::SetNextItemWidth(120.0f); changed |= StoryText("##arg", a.arg, T("Hunger"));
                ImGui::SameLine(); ImGui::SetNextItemWidth(70.0f); changed |= ImGui::InputInt("##v", &a.value, 0);
                break;
            default: break;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
        ImGui::PopID();
    }
    if (remove >= 0) { acts.erase(acts.begin() + remove); changed = true; }
    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add what happens")).c_str())) { acts.push_back({}); changed = true; }
    ImGui::PopID();
    return changed;
}

static std::string LinePreview(const Dialogue& d, int i) {
    if (i < 0 || i >= (int)d.lines.size()) return T("End the conversation");
    std::string t = d.lines[i].text.substr(0, 38);
    if (d.lines[i].text.size() > 38) t += "...";
    return std::string(T("Line")) + " " + std::to_string(i + 1) + ":  " + t;
}

static bool LineTarget(const char* label, int& next, const Dialogue& d, bool allowFollowing) {
    bool changed = false;
    std::string preview = next == -2 ? std::string(T("The next line")) : LinePreview(d, next);
    if (ImGui::BeginCombo(label, preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (allowFollowing && ImGui::Selectable(T("The next line"), next == -2)) { next = -2; changed = true; }
        if (ImGui::Selectable(T("End the conversation"), next == -1)) { next = -1; changed = true; }
        for (int i = 0; i < (int)d.lines.size(); ++i)
            if (ImGui::Selectable((LinePreview(d, i) + "##l" + std::to_string(i)).c_str(), next == i)) { next = i; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

void Editor::DrawStory() {
    if (!ImGui::Begin(WinName("Story").c_str(), nullptr, ImGuiWindowFlags_NoFocusOnAppearing)) { ImGui::End(); return; }
    Scene& s = *m_scene;
    bool changed = false;
    ImGui::TextDisabled("%s", T("Conversations with answers and quests. Give a conversation to a \"Person to talk to\", or start it with a rule."));
    if (ImGui::BeginTabBar("##story")) {
        // ------------------------------------------------------------ conversations
        if (ImGui::BeginTabItem((std::string(ICON_COMMENTS "  ") + T("Conversations")).c_str())) {
            static int sel = 0;
            sel = std::min(sel, (int)s.dialogues.size() - 1);
            ImGui::BeginChild("##list", {220, 0}, ImGuiChildFlags_Borders);
            for (int i = 0; i < (int)s.dialogues.size(); ++i)
                if (ImGui::Selectable((s.dialogues[i].id + "##d" + std::to_string(i)).c_str(), sel == i)) sel = i;
            ImGui::Spacing();
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New conversation")).c_str(), {-1, 0})) {
                Dialogue d;
                d.id = UniqueId("conversation", [&](const std::string& id) { return s.FindDialogue(id) != nullptr; });
                d.speakerName = T("Stranger");
                DialogueLine a; a.text = T("Hello there. You look like you could use some work.");
                DialogueChoice c1; c1.text = T("What kind of work?"); c1.next = 1;
                DialogueChoice c2; c2.text = T("Not now."); c2.next = 2;
                a.choices = {c1, c2};
                DialogueLine b; b.text = T("Find my lost cat and I will pay you well."); b.next = -1;
                DialogueLine c; c.text = T("Come back when you change your mind."); c.next = -1;
                d.lines = {a, b, c};
                s.dialogues.push_back(d);
                sel = (int)s.dialogues.size() - 1;
                changed = true;
            }
            if (sel >= 0 && ImGui::Button((std::string(ICON_TRASH "  ") + T("Delete")).c_str(), {-1, 0})) {
                s.dialogues.erase(s.dialogues.begin() + sel);
                sel = std::min(sel, (int)s.dialogues.size() - 1);
                changed = true;
            }
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("##edit", {0, 0}, ImGuiChildFlags_Borders);
            if (sel >= 0 && sel < (int)s.dialogues.size()) {
                Dialogue& d = s.dialogues[sel];
                ImGui::PushItemWidth(320.0f);
                changed |= StoryText(T("Conversation name"), d.id);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Write this name in the \"Conversation\" of a Person to talk to."));
                changed |= StoryText(T("Who talks"), d.speakerName, T("Mayor Hale"));
                ImGui::PopItemWidth();
                ImGui::TextUnformatted(T("Only when"));
                ImGui::SameLine();
                changed |= ConditionEditor("when", d.when, s);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("A person can have several conversations (a|b|c): the first one allowed plays."));
                if (m_state == State::Play) {
                    ImGui::SameLine();
                    if (ImGui::Button((std::string(ICON_PLAY "  ") + T("Play it now")).c_str())) s.StartConversation(d.id, s.FindByID(m_selectedId));
                }
                ImGui::Separator();
                int remove = -1, moveUp = -1;
                for (int i = 0; i < (int)d.lines.size(); ++i) {
                    DialogueLine& l = d.lines[i];
                    ImGui::PushID(i);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.14f, 0.15f, 0.17f, 1.0f));
                    ImGui::BeginChild("##line", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
                    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
                    ImGui::Text("%s  %s %d", ICON_COMMENT, T("Line"), i + 1);
                    ImGui::PopStyleColor();
                    ImGui::SameLine();
                    int who = l.speaker.empty() ? 0 : l.speaker == "@player" ? 1 : 2;
                    ImGui::SetNextItemWidth(170.0f);
                    const char* whoNames[] = {T("The person"), T("You (the player)"), T("Someone else")};
                    if (ImGui::BeginCombo("##who", whoNames[who])) {
                        for (int k = 0; k < 3; ++k)
                            if (ImGui::Selectable(whoNames[k], k == who)) {
                                l.speaker = k == 0 ? "" : k == 1 ? "@player" : (who == 2 ? l.speaker : std::string(T("Guard")));
                                changed = true;
                            }
                        ImGui::EndCombo();
                    }
                    if (who == 2) { ImGui::SameLine(); ImGui::SetNextItemWidth(140.0f); changed |= StoryText("##name", l.speaker); }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(190.0f);
                    const char* cams[] = {T("Close-up of who talks"), T("Close-up of the player"), T("Both of them"), T("Game camera")};
                    int cam = (int)l.camera;
                    if (ImGui::BeginCombo("##cam", cams[cam])) {
                        for (int k = 0; k < 4; ++k) if (ImGui::Selectable(cams[k], k == cam)) { l.camera = (DialogueCamera)k; changed = true; }
                        ImGui::EndCombo();
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Camera while this line is on screen. The background goes soft (depth of field)."));
                    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 60.0f);
                    if (i > 0 && ImGui::SmallButton(ICON_ARROW_UP)) moveUp = i;
                    ImGui::SameLine();
                    if (ImGui::SmallButton(ICON_XMARK)) remove = i;
                    changed |= StoryText("##text", l.text, nullptr, 52.0f);
                    // after the line
                    int mode = l.choices.empty() ? (l.next == -2 ? 0 : l.next == -1 ? 1 : 2) : 3;
                    ImGui::TextUnformatted(T("Then"));
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(200.0f);
                    const char* modes[] = {T("The next line"), T("End the conversation"), T("Jump to a line"), T("The player answers")};
                    if (ImGui::BeginCombo("##then", modes[mode])) {
                        for (int k = 0; k < 4; ++k)
                            if (ImGui::Selectable(modes[k], k == mode)) {
                                changed = true;
                                if (k == 3) { if (l.choices.empty()) { DialogueChoice c; c.text = T("..."); l.choices.push_back(c); } }
                                else { l.choices.clear(); l.next = k == 0 ? -2 : k == 1 ? -1 : std::min(i + 1, (int)d.lines.size() - 1); }
                            }
                        ImGui::EndCombo();
                    }
                    if (mode == 2) { ImGui::SameLine(); ImGui::SetNextItemWidth(260.0f); changed |= LineTarget("##jump", l.next, d, false); }
                    if (mode == 3) {
                        int removeChoice = -1;
                        for (int c = 0; c < (int)l.choices.size(); ++c) {
                            DialogueChoice& ch = l.choices[c];
                            ImGui::PushID(1000 + c);
                            ImGui::Indent(18.0f);
                            ImGui::Text("[%d]", c + 1);
                            ImGui::SameLine();
                            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 300.0f);
                            changed |= StoryText("##ct", ch.text, T("What the player says"));
                            ImGui::SameLine();
                            ImGui::SetNextItemWidth(250.0f);
                            changed |= LineTarget("##to", ch.next, d, false);
                            ImGui::SameLine();
                            if (ImGui::SmallButton(ICON_XMARK)) removeChoice = c;
                            if (ImGui::TreeNode(T("Only if / what it changes"))) {
                                ImGui::TextUnformatted(T("Only if"));
                                ImGui::SameLine();
                                changed |= ConditionEditor("if", ch.condition, s);
                                changed |= ActionsEditor("acts", ch.actions, s);
                                ImGui::TreePop();
                            }
                            ImGui::Unindent(18.0f);
                            ImGui::PopID();
                        }
                        if (removeChoice >= 0) { l.choices.erase(l.choices.begin() + removeChoice); changed = true; }
                        ImGui::Indent(18.0f);
                        if (l.choices.size() < 9 && ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add an answer")).c_str())) {
                            DialogueChoice c; c.text = T("..."); l.choices.push_back(c); changed = true;
                        }
                        ImGui::Unindent(18.0f);
                    }
                    if (ImGui::TreeNode(T("When this line appears"))) {
                        changed |= ActionsEditor("lineacts", l.actions, s);
                        ImGui::TreePop();
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
                if (remove >= 0) {   // fix the jumps that pointed past it
                    d.lines.erase(d.lines.begin() + remove);
                    auto fix = [&](int& n) { if (n == remove) n = -1; else if (n > remove) --n; };
                    for (auto& l : d.lines) { if (l.next >= 0) fix(l.next); for (auto& c : l.choices) if (c.next >= 0) fix(c.next); }
                    changed = true;
                }
                if (moveUp > 0) {
                    std::swap(d.lines[moveUp], d.lines[moveUp - 1]);
                    auto fix = [&](int& n) { if (n == moveUp) n = moveUp - 1; else if (n == moveUp - 1) n = moveUp; };
                    for (auto& l : d.lines) { if (l.next >= 0) fix(l.next); for (auto& c : l.choices) if (c.next >= 0) fix(c.next); }
                    changed = true;
                }
                if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add a line")).c_str())) {
                    DialogueLine l; l.text = "";
                    d.lines.push_back(l);
                    changed = true;
                }
            } else {
                ImGui::TextDisabled("%s", T("Make a conversation with the button on the left."));
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        // ------------------------------------------------------------------ quests
        if (ImGui::BeginTabItem((std::string(ICON_SCROLL "  ") + T("Quests")).c_str())) {
            static int sel = 0;
            sel = std::min(sel, (int)s.quests.size() - 1);
            ImGui::BeginChild("##qlist", {220, 0}, ImGuiChildFlags_Borders);
            for (int i = 0; i < (int)s.quests.size(); ++i) {
                std::string n = (s.quests[i].mainStory ? std::string(ICON_STAR " ") : std::string()) +
                                (s.quests[i].title.empty() ? s.quests[i].id : s.quests[i].title) + "##q" + std::to_string(i);
                if (ImGui::Selectable(n.c_str(), sel == i)) sel = i;
            }
            ImGui::Spacing();
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New quest")).c_str(), {-1, 0})) {
                Quest q;
                q.id = UniqueId("quest", [&](const std::string& id) { return s.FindQuest(id) != nullptr; });
                q.title = T("A new quest");
                q.steps = {T("Talk to someone"), T("Find the thing"), T("Bring it back")};
                q.rewardScore = 100;
                s.quests.push_back(q);
                sel = (int)s.quests.size() - 1;
                changed = true;
            }
            if (sel >= 0 && ImGui::Button((std::string(ICON_TRASH "  ") + T("Delete")).c_str(), {-1, 0})) {
                s.quests.erase(s.quests.begin() + sel);
                sel = std::min(sel, (int)s.quests.size() - 1);
                changed = true;
            }
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("##qedit", {0, 0}, ImGuiChildFlags_Borders);
            if (sel >= 0 && sel < (int)s.quests.size()) {
                Quest& q = s.quests[sel];
                ImGui::PushItemWidth(360.0f);
                changed |= StoryText(T("Title"), q.title);
                changed |= StoryText(T("Quest name (for rules)"), q.id);
                ImGui::PopItemWidth();
                ImGui::TextUnformatted(T("Description"));
                changed |= StoryText("##desc", q.description, nullptr, 60.0f);
                changed |= ImGui::Checkbox(T("Main story"), &q.mainStory);
                ImGui::SeparatorText(T("Steps (done in order)"));
                int remove = -1;
                for (int i = 0; i < (int)q.steps.size(); ++i) {
                    ImGui::PushID(i);
                    ImGui::Text("%d.", i + 1);
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 40.0f);
                    changed |= StoryText("##st", q.steps[i]);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(ICON_XMARK)) remove = i;
                    ImGui::PopID();
                }
                if (remove >= 0) { q.steps.erase(q.steps.begin() + remove); changed = true; }
                if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a step")).c_str())) { q.steps.push_back(""); changed = true; }
                ImGui::SeparatorText(T("Reward"));
                ImGui::SetNextItemWidth(160.0f);
                changed |= ImGui::InputInt(T("Points"), &q.rewardScore, 10);
                ImGui::SetNextItemWidth(240.0f);
                changed |= StoryText(T("Item"), q.rewardItem, T("Silver sword"));
                ImGui::Spacing();
                ImGui::TextWrapped("%s", T("Start it, move it to the next step or finish it from an answer in a conversation, or with a rule "
                                           "(\"Start a quest\", \"Quest: next step\", \"Complete a quest\"). Players see it on screen and in the quest log (J)."));
                if (m_state == State::Play) {
                    int st = s.QuestStatus(q.id);
                    const char* stNames[] = {T("not started"), T("active"), T("done"), T("failed")};
                    ImGui::Text("%s: %s", T("Now"), stNames[std::clamp(st, 0, 3)]);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(T("Start"))) s.StartQuest(q.id);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(T("Next step"))) s.AdvanceQuest(q.id);
                }
            } else {
                ImGui::TextDisabled("%s", T("Make a quest with the button on the left."));
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (changed && m_state == State::Edit) m_dirty = true;
    ImGui::End();
}

} // namespace editor
