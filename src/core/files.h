#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace pitwall {
namespace fs = std::filesystem;

std::optional<std::string> readFile(const fs::path& p);
bool writeFileAtomic(const fs::path& p, const std::string& data);   // temp file + rename
std::string pathUtf8(const fs::path& p);
fs::path pathFromUtf8(const std::string& s);
std::string newId();                       // sortable: local time + random tail
std::string nowIso();                      // local time, 2026-12-29T08:40:00
bool safeId(const std::string& id);        // may be used as a file name
}
