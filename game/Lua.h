#pragma once
// Lua scripts (4.0): the "Lua script" behaviour (game/LuaScript.cpp).
#include <string>

namespace ember::game {
// The last error of a script file ("" when it loaded and ran fine).
const std::string& LuaError(const std::string& file);
// A starting script for "New script" in the editor (printf format with the file's name).
extern const char* kLuaTemplate;
}   // namespace ember::game
