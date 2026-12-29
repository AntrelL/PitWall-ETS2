#include "lang.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#endif
#include <map>
#include <vector>

namespace pitwall {
#ifdef _WIN32
bool systemIsRussian() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN; }
#else
bool systemIsRussian() { const char* l = std::getenv("LANG"); return l && std::string(l).starts_with("ru"); }
#endif

std::string english(const std::string& s) {
    // Numbers are replaced by # so one line covers all of them.
    static const std::map<std::string, std::string> table{
        {"Подъезжайте к линии старта сзади", "Approach the start line from behind"},
        {"Развернитесь по направлению движения", "Turn around, face the driving direction"},
        {"До линии # м — старт с хода", "Line in # m, flying start"},
        {"До старта # м", "Start in # m"},
        {"Выровняйте машину правее", "Straighten up: turn right"},
        {"Выровняйте машину левее", "Straighten up: turn left"},
        {"Сдайте назад за линию", "Reverse behind the line"},
        {"Возьмите левее", "Move left"},
        {"Возьмите правее", "Move right"},
        {"Вперёд ещё # м", "Forward # m"}, {"Сдайте назад на # м", "Back # m"},
        {"Стоп", "Stop"},
        {"Держите машину на месте", "Hold the car still"},
        {"Ждём остальных", "Waiting for the others"},
        {"Фальстарт! Вернитесь на место старта", "False start! Return to your grid slot"},
        {"Круг #", "Lap #"}, {"Круг # / #", "Lap # / #"}, {"к лучшему", "to best"}, {"Назад на трассу", "Back to the track"},
        {"# м", "# m"}, {"# км", "# km"}, {"вбок # м     до места # м     угол #°", "offset # m     to box # m     angle #°"},
        {"Старт / финиш", "Start / finish"}, {"Старт", "Start"}, {"Финиш", "Finish"}, {"Сектор #", "Sector #"}, {"Отсечка #", "Split #"}, {"Точка #", "Point #"},
        {"Точка на карте", "Point on the map"},
        {"Бокс, бокс", "Box, box"}, {"Пит-стоп отменён", "Pit stop cancelled"}, {"Работы начались", "Work has begun"}, {"Стоп в боксе. Сохранитесь и выйдите в главное меню", "Stop in the box. Save and leave for the main menu"},
        {"Работы выполнены. Загрузите последнее сохранение", "Work done. Load the latest save"}, {"Пит-стоп выполнен за # с. Поехали", "Pit stop done in # s. Go"},
    };
    std::string key;
    std::vector<std::string> numbers;
    const auto digit = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
    for (size_t i = 0; i < s.size();) {
        if (!digit(i) && !((s[i] == '+' || s[i] == '-') && digit(i + 1))) { key += s[i++]; continue; }
        size_t e = i + 1;
        while (digit(e) || (e < s.size() && s[e] == '.' && digit(e + 1))) ++e;
        numbers.push_back(s.substr(i, e - i));
        key += '#';
        i = e;
    }
    const auto it = table.find(key);
    if (it == table.end()) return s;
    std::string out;
    size_t n = 0;
    for (char c : it->second) if (c == '#' && n < numbers.size()) out += numbers[n++]; else out += c;
    return out;
}
}
