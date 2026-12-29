#pragma once
#include <string>
namespace pitwall {
bool systemIsRussian();
// Texts of the window over the game. The interface has its own dictionary, src/ui/i18n.js.
std::string english(const std::string& russian);
}
