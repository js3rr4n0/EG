#pragma once
// Conversations with choices and quests (tasks), stored in the scene and edited in the editor's Story window.
//
//   Dialogue  = a list of lines. Each line is said by someone; after it the talk goes on to the next line, jumps
//               to another one, ends, or the player picks one of a few answers.
//   Quest     = a title, a description and steps done in order ("Find the key", "Open the gate").
//   Flags     = named numbers the story remembers ("met_mayor" = 1) for choices that only show up later.
//
// Code can drive all of it: Scene::StartConversation, StartQuest, AdvanceQuest, CompleteQuest, SetFlag...
#include <string>
#include <vector>

namespace ember {

// What a line or an answer does when it happens.
enum class StoryActionType {
    StartQuest = 0, NextQuestStep, CompleteQuest, FailQuest, SetFlag, ClearFlag, GiveItem, TakeItem, AddScore,
    ShowMessage, StartConversation, Win, Lose, ChangeStat, OpenShop,   // ChangeStat: arg stat of the player, value amount; OpenShop: the speaker's
    GiveXP, Count                                                       // 3.4: experience to the player
};
struct StoryAction {
    StoryActionType type = StoryActionType::StartQuest;
    std::string arg;                 // quest id, flag name, item, message, conversation id
    int value = 1;                   // flag value, score, how many items (give / take)
};

// When an answer (or a whole conversation) is available.
enum class StoryConditionType {
    Always = 0, HasItem, FlagSet, FlagNotSet, QuestNotStarted, QuestActive, QuestDone, AtQuestStep,
    StatAbove, StatBelow, HasMoney, HourAfter, HourBefore, Season,   // stats of the player (arg), money >= value, clock, season name
    LevelAtLeast, Count                                              // 3.4: the player's level >= value
};
struct StoryCondition {
    StoryConditionType type = StoryConditionType::Always;
    std::string arg;
    int value = 0;                   // the step for AtQuestStep (1 = first)
};

struct DialogueChoice {
    std::string text;
    int next = -1;                   // line to jump to, -1 ends the conversation
    StoryCondition condition;
    std::vector<StoryAction> actions;
};

enum class DialogueCamera { Speaker = 0, Player, Wide, Keep, Count };

struct DialogueLine {
    std::string speaker;             // "" = the person you talk to, "@player" = you, anything else = that name
    std::string text;
    int next = -2;                   // without answers: -2 the following line, -1 end, n jump to line n
    std::vector<DialogueChoice> choices;
    std::vector<StoryAction> actions;   // done when the line appears
    DialogueCamera camera = DialogueCamera::Speaker;
};

struct Dialogue {
    std::string id;                  // what NPCs and rules use to start it ("mayor_intro")
    std::string speakerName;         // shown in the name box when a line has no speaker ("Mayor Hale")
    StoryCondition when;             // a person with several conversations plays the first one allowed
    std::vector<DialogueLine> lines;
};

struct Quest {
    std::string id;                  // "find_the_cat"
    std::string title;               // "Where is Whiskers?"
    std::string description;
    std::vector<std::string> steps;  // done in order
    bool mainStory = false;
    int rewardScore = 0;
    std::string rewardItem;
};

const char* StoryActionName(StoryActionType t);
const char* StoryConditionName(StoryConditionType t);

} // namespace ember
