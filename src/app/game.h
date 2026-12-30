#pragma once
// Everything about the installed game: where it is, the plugin, its console.
#include <string>
#include <vector>
#include "files.h"

namespace pitwall::game {

bool isGameFolder(const fs::path& p);
fs::path locate();                              // Steam libraries; empty when not found
fs::path documents();                           // Documents\Euro Truck Simulator 2
fs::path hostPath(const std::string& seen);      // a path as the game sees it; under Proton it belongs to a prefix. Empty when there is nothing
bool isRunning();
unsigned long processId();                      // 0 when the game does not run; only on Windows

enum class PluginState { NoGame, Missing, Outdated, Installed };
PluginState pluginState(const fs::path& gameDir, const std::string& dll);
void installPlugin(const fs::path& gameDir, const std::string& dll);   // throws with a Russian message
void removePlugin(const fs::path& gameDir);

// Types the commands into the developer console of the running game. The console must be
// enabled in config.cfg. Works by keyboard input, so the game window gets the focus.
void sendConsole(const std::vector<std::string>& commands);
}
