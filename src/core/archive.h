#pragma once
// Read-only access to mod packages: HashFS v1 and v2 (*.scs), zip archives and plain folders.
// Packages come from the internet, so every offset and size is checked before use.
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include "files.h"

namespace pitwall {

class Archive {
public:
    struct Entry { std::string name; bool folder; };
    virtual ~Archive() = default;
    // Paths use '/', without the leading one: "def/vehicle/truck".
    virtual std::optional<std::string> read(const std::string& path) = 0;
    virtual std::vector<Entry> list(const std::string& folder) = 0;
    static std::unique_ptr<Archive> open(const fs::path& p);            // null: not a package or damaged
    // Packages inside this one: downloads are often a zip with the .scs in it. The game itself does not read them there.
    virtual std::vector<std::pair<std::string, std::unique_ptr<Archive>>> packages() { return {}; }
};

uint64_t cityHash64(const std::string& s);                              // CityHash 1.0, names in HashFS
std::optional<std::string> inflateRaw(const char* data, size_t size, size_t limit);     // deflate stream
std::optional<std::string> inflateZlib(const std::string& data, size_t limit);
std::string makeZip(const std::vector<std::pair<std::string, std::string>>& files);     // not compressed, same input = same bytes
}
