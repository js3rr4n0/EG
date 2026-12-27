#pragma once
// Lua scripts (4.0): the "Lua script" behaviour (game/LuaScript.cpp).
#include <string>

struct lua_State;
namespace ember { class Scene; struct GuiPainter; }

namespace ember::game {
void RegisterLuaGame(lua_State* L, Scene* scene);   // LuaGame.cpp: more functions for the ember table (on top of the stack), and ui
void SetLuaPainter(GuiPainter* g);                  // what ui draws with, only during gui()
// The last error of a script file ("" when it loaded and ran fine).
const std::string& LuaError(const std::string& file);
// A starting script for "New script" in the editor (printf format with the file's name).
extern const char* kLuaTemplate;
}   // namespace ember::game
