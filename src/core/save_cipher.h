#pragma once
// The wrapper "ScsC" the game puts around its saves: AES-256-CBC over a zlib stream. The key is the same for everybody and has been public
// for years (SII_Decrypt, TS SE Tool). The game also loads saves without the wrapper, so nothing has to be wrapped again.
#include <optional>
#include <string>

namespace pitwall {
bool isWrappedSave(const std::string& data);
std::optional<std::string> unwrapSave(const std::string& data);     // nothing: damaged
std::string aesDecryptCbc(const std::string& data, const std::string& key, const std::string& iv);      // AES-256, whole blocks; for the test
}
