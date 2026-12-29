// The plugin in the folder of the game: the same on both systems, because Proton runs the Windows game.
#include "game.h"
#include <stdexcept>

namespace pitwall::game {
bool isGameFolder(const fs::path& p) {
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p / "bin" / "win_x64" / "eurotrucks2.exe", ec);
}

static fs::path pluginFile(const fs::path& dir) { return dir / "bin" / "win_x64" / "plugins" / "ets2-pitwall.dll"; }

PluginState pluginState(const fs::path& dir, const std::string& dll) {
    if (!isGameFolder(dir)) return PluginState::NoGame;
    const auto installed = readFile(pluginFile(dir));
    if (!installed) return PluginState::Missing;
    return *installed == dll ? PluginState::Installed : PluginState::Outdated;
}

void installPlugin(const fs::path& dir, const std::string& dll) {
    if (!isGameFolder(dir)) throw std::runtime_error("Сначала укажите папку игры");
    if (!writeFileAtomic(pluginFile(dir), dll))
        throw std::runtime_error(isRunning() ? "Закройте игру: пока она запущена, плагин заменить нельзя"
                                             : "Нет доступа к папке игры. Запустите PitWall от имени администратора");
}

void removePlugin(const fs::path& dir) {
    std::error_code ec;
    fs::remove(pluginFile(dir), ec);
    if (ec) throw std::runtime_error("Не удалось удалить плагин. Закройте игру и повторите");
}
}
