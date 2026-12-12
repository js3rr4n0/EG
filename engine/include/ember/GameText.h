#pragma once
// The language of the game itself (3.6): what the player reads - the HUD, menus, settings, messages like
// "Game saved" or "Not enough Mana", shops and bags. English is the original; Spanish for the engine's own texts
// comes with the engine (tools/game_lang_es.py). The game maker's own texts (dialogue, item names, objectives...)
// are translated per game (Scene::translations, editor: Game data > Translations). The player picks a language in
// Settings; a game sets its starting language in Game data > Translations.
#include <map>
#include <string>

namespace ember {

void SetGameLanguage(const std::string& lang);   // "en", "es"
const std::string& GameLanguage();
// The game's own translations for the current language (English text -> translated text), looked up first.
void SetGameTexts(const std::map<std::string, std::string>* texts);
void ForgetGameTexts(const std::map<std::string, std::string>* texts);   // stops using that table if it is the one in use
// The text in the game's language (the English text itself when there is no translation).
const char* GT(const char* english);
bool EngineTranslates(const std::string& english, const std::string& lang);   // the engine already has it in that language
std::string GT(const std::string& english);

}   // namespace ember
