#pragma once
// Text definitions of the game (*.sii, *.sui): finds attributes and replaces their values,
// everything else in the file stays exactly as the author wrote it.
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pitwall::sii {

bool isText(const std::string& data);                       // false: encoded or binary file
struct Attribute {
    std::string name, value;                                // value without quotes
    bool array = false;                                     // name[]: or name[3]:
    size_t begin = 0, end = 0;                              // the whole "name: value" in the text
};
std::vector<Attribute> parse(const std::string& text);      // units look like attributes: "type : name"
// Replaces @include with the file; read gets the absolute path without the leading slash. Unknown files stay as they are.
std::string expand(const std::string& text, const std::string& folder, const std::function<std::optional<std::string>(const std::string&)>& read, int depth = 0);

std::optional<std::string> value(const std::vector<Attribute>& a, const std::string& name);         // the last one wins, as in the game
std::vector<std::string> values(const std::vector<Attribute>& a, const std::string& name);          // of an array
// Sets a value or a whole array in the first unit of the file, adding it when it was not there.
void set(std::string& text, const std::string& name, const std::vector<std::string>& values, bool array);
}
