#include "sii.h"
#include <algorithm>
#include <map>

namespace pitwall::sii {

bool isText(const std::string& d) {
    const size_t p = d.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    return d.compare(p, 8, "SiiNunit") == 0;
}

static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static bool word(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '.'; }

// Skips spaces and comments.
static size_t skip(const std::string& t, size_t p) {
    for (;;) {
        while (p < t.size() && space(t[p])) ++p;
        if (p >= t.size()) return p;
        if (t[p] == '#' || t.compare(p, 2, "//") == 0) p = std::min(t.find('\n', p), t.size());
        else if (t.compare(p, 2, "/*") == 0) { p = t.find("*/", p + 2); p = p == std::string::npos ? t.size() : p + 2; }
        else return p;
    }
}

std::vector<Attribute> parse(const std::string& t) {
    std::vector<Attribute> out;
    for (size_t p = skip(t, 0); p < t.size(); p = skip(t, p)) {
        if (t[p] == '@') { p = std::min(t.find('\n', p), t.size()); continue; }
        if (!word(t[p])) { ++p; continue; }
        Attribute a;
        a.begin = p;
        while (p < t.size() && word(t[p])) a.name += t[p++];
        size_t q = p;
        while (q < t.size() && (t[q] == ' ' || t[q] == '\t')) ++q;
        if (q < t.size() && t[q] == '[') {
            const size_t close = t.find(']', q);
            if (close == std::string::npos) break;
            a.array = true;
            q = close + 1;
        }
        while (q < t.size() && (t[q] == ' ' || t[q] == '\t')) ++q;
        if (q >= t.size() || t[q] != ':') continue;
        ++q;
        while (q < t.size() && (t[q] == ' ' || t[q] == '\t')) ++q;
        size_t e = q;
        if (q < t.size() && t[q] == '"') {
            for (e = q + 1; e < t.size() && t[e] != '"' && t[e] != '\n'; ++e) if (t[e] == '\\') ++e;
            e = std::min(e, t.size());
            a.value = t.substr(q + 1, e - q - 1);
            if (e < t.size() && t[e] == '"') ++e;
        } else if (q < t.size() && t[q] == '(') {
            e = std::min(t.find_first_of(")\n", q), t.size());
            if (e < t.size() && t[e] == ')') ++e;
            a.value = t.substr(q, e - q);
        } else {
            while (e < t.size() && !space(t[e]) && t[e] != '{' && t[e] != '}' && t[e] != '#') ++e;
            a.value = t.substr(q, e - q);
        }
        a.end = p = e;
        out.push_back(std::move(a));
    }
    return out;
}

std::string expand(const std::string& t, const std::string& folder, const std::function<std::optional<std::string>(const std::string&)>& read, int depth) {
    std::string out;
    for (size_t a = 0; a < t.size();) {
        size_t b = t.find('\n', a);
        b = b == std::string::npos ? t.size() : b + 1;
        const std::string line = t.substr(a, b - a);
        a = b;
        const size_t s = line.find_first_not_of(" \t");
        const size_t q1 = line.find('"'), q2 = q1 == std::string::npos ? q1 : line.find('"', q1 + 1);
        if (depth < 8 && s != std::string::npos && line.compare(s, 8, "@include") == 0 && q2 != std::string::npos) {
            std::string path = line.substr(q1 + 1, q2 - q1 - 1);
            path = !path.empty() && path[0] == '/' ? path.substr(1) : folder + "/" + path;
            if (auto text = read(path)) {
                if (text->compare(0, 3, "\xEF\xBB\xBF") == 0) text->erase(0, 3);
                out += expand(*text, path.substr(0, path.rfind('/')), read, depth + 1);
                if (!out.empty() && out.back() != '\n') out += '\n';
                continue;
            }
        }
        out += line;
    }
    return out;
}

std::optional<std::string> value(const std::vector<Attribute>& a, const std::string& name) {
    for (auto it = a.rbegin(); it != a.rend(); ++it) if (!it->array && it->name == name) return it->value;
    return std::nullopt;
}
std::vector<std::string> values(const std::vector<Attribute>& a, const std::string& name) {
    std::vector<std::string> out;
    for (const Attribute& x : a) if (x.array && x.name == name) out.push_back(x.value);
    return out;
}

void set(std::string& t, const std::string& name, const std::vector<std::string>& values, bool array) {
    const auto all = parse(t);
    std::string text;
    for (size_t i = 0; i < values.size(); ++i) text += (i ? "\n\t" : "") + name + (array ? "[]: " : ": ") + values[i];
    std::vector<const Attribute*> old;
    for (const Attribute& a : all) if (a.name == name) old.push_back(&a);       // an array may also have a line with its size
    if (!old.empty()) {
        for (size_t i = old.size(); i-- > 0;) t.replace(old[i]->begin, old[i]->end - old[i]->begin, i ? "" : text);
        return;
    }
    // After the opening brace of the first unit; units are the attributes followed by a brace.
    for (const Attribute& a : all) {
        const size_t p = skip(t, a.end);
        if (p < t.size() && t[p] == '{') { t.insert(p + 1, "\n\t" + text); return; }
    }
}
}
