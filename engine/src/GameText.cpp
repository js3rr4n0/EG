// Translations of the texts players see (GameText.h). GameLangES.inl is made by tools/make_game_lang.py.
#include "ember/GameText.h"

#include <string>
#include <unordered_map>

namespace ember {

namespace {
struct Pair { const char* en; const char* es; };
#include "GameLangES.inl"

std::string g_lang = "en";
const std::map<std::string, std::string>* g_texts = nullptr;
const std::unordered_map<std::string, const char*>& Spanish() {
    static std::unordered_map<std::string, const char*> m = [] {
        std::unordered_map<std::string, const char*> t;
        for (auto& p : kGameES) t[p.en] = p.es;
        return t;
    }();
    return m;
}
}   // namespace

void SetGameLanguage(const std::string& lang) { g_lang = lang.empty() ? "en" : lang; }
const std::string& GameLanguage() { return g_lang; }
void SetGameTexts(const std::map<std::string, std::string>* texts) { g_texts = texts; }
void ForgetGameTexts(const std::map<std::string, std::string>* texts) { if (g_texts == texts) g_texts = nullptr; }

bool EngineTranslates(const std::string& english, const std::string& lang) {
    return lang == "es" && Spanish().count(english) > 0;
}

const char* GT(const char* english) {
    if (!english || !*english) return english;
    if (g_texts) {
        auto it = g_texts->find(english);
        if (it != g_texts->end() && !it->second.empty()) return it->second.c_str();
    }
    if (g_lang != "es") return english;
    auto& m = Spanish();
    auto it = m.find(english);
    return it == m.end() ? english : it->second;
}

std::string GT(const std::string& english) {
    if (english.empty()) return english;
    if (g_texts) {
        auto it = g_texts->find(english);
        if (it != g_texts->end() && !it->second.empty()) return it->second;
    }
    if (g_lang != "es") return english;
    auto& m = Spanish();
    auto it = m.find(english);
    return it == m.end() ? english : std::string(it->second);
}

}   // namespace ember
