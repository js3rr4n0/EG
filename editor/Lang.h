#pragma once
// Editor language (English / Spanish). Every visible string goes through T("English text").
#include <string>

namespace editor {

enum class Language { English = 0, Spanish = 1 };
Language& CurrentLanguage();
const char* T(const char* english);
inline const char* T(const std::string& english) { return T(english.c_str()); }
// Picks the right one of two strings from data files ({"en": ..., "es": ...}).
inline const std::string& Loc(const std::string& en, const std::string& es) {
    return CurrentLanguage() == Language::Spanish && !es.empty() ? es : en;
}

} // namespace editor
