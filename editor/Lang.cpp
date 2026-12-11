#include "Lang.h"
#include <string>
#include <unordered_map>

namespace editor {

Language& CurrentLanguage() {
    static Language lang = Language::English;
    return lang;
}

#include "LangES.inl"

const char* T(const char* english) {
    if (!english || CurrentLanguage() == Language::English) return english;
    static const std::unordered_map<std::string, const char*> table = SpanishTable();
    auto it = table.find(english);
    return it == table.end() ? english : it->second;
}

} // namespace editor
