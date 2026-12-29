#pragma once
// Money and level editor for single-player saves. Works only with text saves
// (g_save_format 2), also when the game has encrypted the text, and always makes a backup copy first.
#include "files.h"
#include "json.hpp"

namespace pitwall {

int64_t levelToXp(int level);              // XP needed to reach the level
int     xpToLevel(int64_t xp);

bool isTextSave(const std::string& data);
std::optional<std::string> readSave(const fs::path& file);     // without the encryption; the contents may still be binary
// Reads the first "name: <integer>" property of a save.
std::optional<int64_t> saveValue(const std::string& data, const std::string& name);
bool setSaveValue(std::string& data, const std::string& name, int64_t value);

// Sets console variables in config.cfg text, keeping everything else intact.
std::string setConfigVars(std::string text, const std::vector<std::pair<std::string, std::string>>& vars);
std::optional<std::string> configVar(const std::string& text, const std::string& name);

nlohmann::json listProfiles(const fs::path& gameDocs);
// Pit stop inside a save: takes the wear off the vehicles the player drives and sets the tank to a share of 0..1, below zero = leave it.
// The same twice changes nothing. Returns how many vehicles were found.
int serviceVehicles(std::string& data, bool repair, double fuel);
struct SaveFile { fs::path file; fs::file_time_type time{}; };
SaveFile latestSave(const fs::path& gameDocs);                 // game.sii of all profiles, file is empty when there is none
// The same in a file, with a copy next to it. Returns the folder of the save. Throws with a Russian message.
std::string serviceSave(const fs::path& file, bool repair, double fuel);
// path is relative to gameDocs, as returned by listProfiles. Throws with a Russian message.
void applySave(const fs::path& gameDocs, const std::string& relative, std::optional<int64_t> money, std::optional<int64_t> xp);
}
