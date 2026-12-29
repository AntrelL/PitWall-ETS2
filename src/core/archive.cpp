#include "archive.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>

namespace pitwall {
namespace {
constexpr size_t kMaxFile = 32u << 20;            // definitions are tiny, nothing larger is ever needed
constexpr size_t kMaxTable = 512u << 20;
constexpr size_t kMaxInner = 256u << 20;          // a compressed package inside another one is unpacked in memory

template <class T> T get(const char* p) { T v; std::memcpy(&v, p, sizeof v); return v; }

// A file, a part of a file or a piece of memory.
class File {
public:
    explicit File(const fs::path& p) : path_(p), f_(p, std::ios::binary) { f_.seekg(0, std::ios::end); size_ = f_ ? uint64_t(f_.tellg()) : 0; }
    explicit File(std::string data) : memory_(std::move(data)) { size_ = memory_->size(); }
    std::unique_ptr<File> part(uint64_t offset, uint64_t count) const {
        if (offset > size_ || count > size_ - offset) return nullptr;
        if (memory_) return std::make_unique<File>(memory_->substr(size_t(offset), size_t(count)));
        auto p = std::make_unique<File>(path_);
        if (base_ + offset + count > p->size_) return nullptr;
        p->base_ = base_ + offset; p->size_ = count;
        return p;
    }
    uint64_t size() const { return size_; }
    std::optional<std::string> at(uint64_t offset, uint64_t count) {
        if (offset > size_ || count > size_ - offset || count > kMaxTable) return std::nullopt;
        if (memory_) return memory_->substr(size_t(offset), size_t(count));
        std::string s(size_t(count), '\0');
        f_.clear();
        f_.seekg(std::streamoff(base_ + offset));
        f_.read(s.data(), std::streamsize(count));
        if (uint64_t(f_.gcount()) != count) return std::nullopt;
        return s;
    }
private:
    fs::path path_;
    std::ifstream f_;
    std::optional<std::string> memory_;
    uint64_t base_ = 0, size_ = 0;
};

// ---- HashFS: files are found by the hash of the path, folders are files with a list of names ----

class HashV1 final : public Archive {
public:
    static std::unique_ptr<Archive> make(std::unique_ptr<File> f, const std::string& head) {
        auto a = std::make_unique<HashV1>();
        a->salt_ = get<uint16_t>(&head[6]);
        const uint32_t n = get<uint32_t>(&head[12]);
        const auto table = f->at(get<uint32_t>(&head[16]), uint64_t(n) * 32);
        if (!table) return nullptr;
        for (uint32_t i = 0; i < n; ++i) {
            const char* p = &(*table)[size_t(i) * 32];
            a->entries_[get<uint64_t>(p)] = {get<uint64_t>(p + 8), get<uint32_t>(p + 16), get<uint32_t>(p + 24), get<uint32_t>(p + 28)};
        }
        a->file_ = std::move(f);
        return a;
    }
    std::optional<std::string> read(const std::string& path) override { return load(path, false); }
    std::vector<Entry> list(const std::string& folder) override {
        std::vector<Entry> out;
        const auto text = load(folder, true);
        if (!text) return out;
        for (size_t a = 0; a < text->size();) {
            size_t b = text->find('\n', a);
            if (b == std::string::npos) b = text->size();
            std::string s = text->substr(a, b - a);
            if (!s.empty() && s.back() == '\r') s.pop_back();
            const bool dir = !s.empty() && s[0] == '*';
            if (dir) s.erase(0, 1);
            if (!s.empty()) out.push_back({s, dir});
            a = b + 1;
        }
        return out;
    }
private:
    struct Item { uint64_t offset; uint32_t flags, size, packed; };
    std::optional<std::string> load(const std::string& path, bool folder) {
        const auto it = entries_.find(cityHash64((salt_ ? std::to_string(salt_) : "") + path));
        if (it == entries_.end() || bool(it->second.flags & 1) != folder) return std::nullopt;
        const Item& e = it->second;
        if (e.size > kMaxFile || e.packed > kMaxFile || (e.flags & 8)) return std::nullopt;      // 8: encrypted
        auto data = file_->at(e.offset, e.packed);
        if (!data || !(e.flags & 2)) return data;
        return inflateZlib(*data, e.size);
    }
    std::unique_ptr<File> file_;
    std::unordered_map<uint64_t, Item> entries_;
    uint16_t salt_ = 0;
};

class HashV2 final : public Archive {
public:
    static std::unique_ptr<Archive> make(std::unique_ptr<File> f, const std::string& head) {
        auto a = std::make_unique<HashV2>();
        a->salt_ = get<uint16_t>(&head[6]);
        const uint64_t n = get<uint32_t>(&head[12]), metas = get<uint32_t>(&head[20]);
        const auto packedEntries = f->at(get<uint64_t>(&head[28]), get<uint32_t>(&head[16])), packedMeta = f->at(get<uint64_t>(&head[36]), get<uint32_t>(&head[24]));
        if (!packedEntries || !packedMeta || n * 16 > kMaxTable || metas * 4 > kMaxTable) return nullptr;
        const auto table = inflateZlib(*packedEntries, size_t(n * 16));
        auto meta = inflateZlib(*packedMeta, size_t(metas * 4));
        if (!table || !meta || table->size() != n * 16) return nullptr;
        for (size_t i = 0; i < n; ++i) {
            const char* p = &(*table)[i * 16];
            a->entries_[get<uint64_t>(p)] = {get<uint32_t>(p + 8), get<uint16_t>(p + 12)};
        }
        a->meta_ = std::move(*meta);
        a->file_ = std::move(f);
        return a;
    }
    std::optional<std::string> read(const std::string& path) override { return load(path, 0x80); }
    std::vector<Entry> list(const std::string& folder) override {
        std::vector<Entry> out;
        const auto d = load(folder, 0x81);
        if (!d || d->size() < 4) return out;
        const size_t n = get<uint32_t>(d->data());
        if (n > d->size() - 4) return out;
        for (size_t i = 0, at = 4 + n; i < n; ++i) {
            const size_t len = uint8_t((*d)[4 + i]);
            if (len > d->size() - at) return out;
            std::string s = d->substr(at, len);
            at += len;
            const bool dir = !s.empty() && s[0] == '/';
            if (dir) s.erase(0, 1);
            if (!s.empty()) out.push_back({s, dir});
        }
        return out;
    }
private:
    struct Item { uint32_t meta; uint16_t count; };
    std::optional<std::string> load(const std::string& path, uint32_t type) {
        const auto it = entries_.find(cityHash64((salt_ ? std::to_string(salt_) : "") + path));
        if (it == entries_.end()) return std::nullopt;
        for (uint32_t k = 0; k < it->second.count; ++k) {
            const uint64_t at = (uint64_t(it->second.meta) + k) * 4;
            if (at + 4 > meta_.size()) return std::nullopt;
            const uint32_t v = get<uint32_t>(&meta_[size_t(at)]);
            if (v >> 24 != type) continue;
            const uint64_t m = uint64_t(v & 0xFFFFFF) * 4;
            if (m + 16 > meta_.size()) return std::nullopt;
            const uint32_t a = get<uint32_t>(&meta_[size_t(m)]), size = get<uint32_t>(&meta_[size_t(m + 4)]) & 0xFFFFFFF, method = a >> 28;
            if (size > kMaxFile || method > 1) return std::nullopt;
            auto data = file_->at(uint64_t(get<uint32_t>(&meta_[size_t(m + 12)])) * 16, a & 0xFFFFFFF);
            if (!data || !method) return data;
            return inflateZlib(*data, size);
        }
        return std::nullopt;
    }
    std::unique_ptr<File> file_;
    std::unordered_map<uint64_t, Item> entries_;
    std::string meta_;
    uint16_t salt_ = 0;
};

// ---- zip ----

std::unique_ptr<Archive> openFile(std::unique_ptr<File> f);

class Zip final : public Archive {
public:
    static std::unique_ptr<Archive> make(std::unique_ptr<File> f) {
        // The end record is followed only by a comment of up to 64 KB.
        const uint64_t tail = std::min<uint64_t>(f->size(), 22 + 65535);
        const auto end = f->at(f->size() - tail, tail);
        if (!end || end->size() < 22) return nullptr;
        const size_t e = end->rfind("PK\x05\x06");
        if (e == std::string::npos || e + 22 > end->size()) return nullptr;
        const uint32_t n = get<uint16_t>(&(*end)[e + 10]), size = get<uint32_t>(&(*end)[e + 12]), offset = get<uint32_t>(&(*end)[e + 16]);
        const auto dir = f->at(offset, size);
        if (!dir) return nullptr;
        auto a = std::make_unique<Zip>();
        size_t p = 0;
        for (uint32_t i = 0; i < n && p + 46 <= dir->size(); ++i) {
            const char* h = &(*dir)[p];
            if (std::memcmp(h, "PK\x01\x02", 4) != 0) break;
            const size_t name = get<uint16_t>(h + 28), extra = get<uint16_t>(h + 30), comment = get<uint16_t>(h + 32);
            if (name > dir->size() - p - 46) break;
            std::string path = dir->substr(p + 46, name);
            std::replace(path.begin(), path.end(), '\\', '/');
            a->add(path, {get<uint32_t>(h + 42), get<uint32_t>(h + 20), get<uint32_t>(h + 24), get<uint16_t>(h + 10), get<uint16_t>(h + 8)});
            p += 46 + name + extra + comment;
        }
        a->file_ = std::move(f);
        return a;
    }
    std::optional<std::string> read(const std::string& path) override {
        const auto it = files_.find(path);
        if (it == files_.end()) return std::nullopt;
        const Item& e = it->second;
        if ((e.flags & 1) || e.size > kMaxFile || e.packed > kMaxFile) return std::nullopt;
        const auto head = file_->at(e.offset, 30);
        if (!head || head->compare(0, 4, "PK\x03\x04") != 0) return std::nullopt;
        auto data = file_->at(uint64_t(e.offset) + 30 + get<uint16_t>(&(*head)[26]) + get<uint16_t>(&(*head)[28]), e.packed);
        if (!data || e.method == 0) return data;
        return e.method == 8 ? inflateRaw(data->data(), data->size(), e.size) : std::nullopt;
    }
    std::vector<std::pair<std::string, std::unique_ptr<Archive>>> packages() override {
        std::vector<std::pair<std::string, std::unique_ptr<Archive>>> out;
        for (const auto& [path, e] : std::map<std::string, Item>(files_.begin(), files_.end())) {
            std::string end = path.size() > 4 ? path.substr(path.size() - 4) : "";
            for (char& c : end) if (c >= 'A' && c <= 'Z') c = char(c + 32);
            if (end != ".scs" || (e.flags & 1)) continue;
            std::unique_ptr<Archive> a;
            if (const auto head = file_->at(e.offset, 30); head && head->compare(0, 4, "PK\x03\x04") == 0) {
                const uint64_t from = uint64_t(e.offset) + 30 + get<uint16_t>(&(*head)[26]) + get<uint16_t>(&(*head)[28]);
                if (e.method == 0) { if (auto part = file_->part(from, e.packed)) a = openFile(std::move(part)); }
                else if (e.method == 8 && e.size <= kMaxInner) if (const auto packed = file_->at(from, e.packed)) if (auto data = inflateRaw(packed->data(), packed->size(), e.size)) a = openFile(std::make_unique<File>(std::move(*data)));
            }
            out.push_back({path, std::move(a)});
        }
        return out;
    }
    std::vector<Entry> list(const std::string& folder) override {
        std::vector<Entry> out;
        if (const auto it = folders_.find(folder); it != folders_.end()) for (const auto& [name, dir] : it->second) out.push_back({name, dir});
        return out;
    }
private:
    struct Item { uint32_t offset, packed, size; uint16_t method, flags; };
    void add(const std::string& path, const Item& item) {
        if (path.empty()) return;
        const bool dir = path.back() == '/';
        std::string p = dir ? path.substr(0, path.size() - 1) : path;
        if (!dir) files_[p] = item;
        for (bool folder = dir; !p.empty(); folder = true) {              // archives may omit entries of folders
            const size_t cut = p.rfind('/');
            const std::string parent = cut == std::string::npos ? "" : p.substr(0, cut), name = cut == std::string::npos ? p : p.substr(cut + 1);
            if (!name.empty() && !folders_[parent].insert({name, folder}).second) break;
            p = parent;
        }
    }
    std::unique_ptr<File> file_;
    std::unordered_map<std::string, Item> files_;
    std::map<std::string, std::set<std::pair<std::string, bool>>> folders_;
};

class Folder final : public Archive {
public:
    explicit Folder(fs::path root) : root_(std::move(root)) {}
    std::optional<std::string> read(const std::string& path) override {
        std::error_code ec;
        const fs::path p = root_ / pathFromUtf8(path);
        if (path.find("..") != std::string::npos || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) > kMaxFile) return std::nullopt;
        return readFile(p);
    }
    std::vector<Entry> list(const std::string& folder) override {
        std::vector<Entry> out;
        std::error_code ec;
        for (fs::directory_iterator it(root_ / pathFromUtf8(folder), ec), end; !ec && it != end; it.increment(ec)) out.push_back({pathUtf8(it->path().filename()), it->is_directory(ec)});
        return out;
    }
private:
    fs::path root_;
};

std::unique_ptr<Archive> openFile(std::unique_ptr<File> f) {
    const auto magic = f->at(0, 4);
    if (!magic) return nullptr;
    if (magic->compare(0, 2, "PK") == 0) return Zip::make(std::move(f));
    const auto head = f->at(0, 44);
    if (!head || head->compare(0, 4, "SCS#") != 0 || head->compare(8, 4, "CITY") != 0) return nullptr;
    const uint16_t version = get<uint16_t>(&(*head)[4]);
    return version == 1 ? HashV1::make(std::move(f), *head) : version == 2 ? HashV2::make(std::move(f), *head) : nullptr;
}

uint32_t crc32(const std::string& s) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; }
        return t;
    }();
    uint32_t c = ~0u;
    for (unsigned char b : s) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}
}

std::unique_ptr<Archive> Archive::open(const fs::path& p) {
    std::error_code ec;
    if (fs::is_directory(p, ec)) return std::make_unique<Folder>(p);
    return openFile(std::make_unique<File>(p));
}

// ---- inflate, RFC 1951 ----

std::optional<std::string> inflateRaw(const char* data, size_t size, size_t limit) {
    size_t at = 0;
    uint32_t hold = 0;
    int have = 0;
    bool bad = false;
    const auto bits = [&](int n) -> uint32_t {
        while (have < n) {
            if (at >= size) { bad = true; return 0; }
            hold |= uint32_t(uint8_t(data[at++])) << have;
            have += 8;
        }
        const uint32_t v = hold & ((1u << n) - 1);
        hold >>= n; have -= n;
        return v;
    };
    struct Tree { std::array<uint16_t, 16> count{}; std::array<uint16_t, 320> symbol{}; };
    const auto build = [](Tree& t, const uint8_t* len, int n) {
        t = {};
        for (int i = 0; i < n; ++i) ++t.count[len[i]];
        t.count[0] = 0;
        std::array<uint16_t, 16> offset{};
        for (int i = 1; i < 16; ++i) offset[i] = uint16_t(offset[i - 1] + t.count[i - 1]);
        for (int i = 0; i < n; ++i) if (len[i]) t.symbol[offset[len[i]]++] = uint16_t(i);
        int left = 1;
        for (int i = 1; i < 16; ++i) { left = left * 2 - t.count[i]; if (left < 0) return false; }
        return true;
    };
    const auto decode = [&](const Tree& t) -> int {
        int code = 0, first = 0, index = 0;
        for (int i = 1; i < 16; ++i) {
            code |= int(bits(1));
            if (bad) return -1;
            const int n = t.count[i];
            if (code - n < first) return t.symbol[size_t(index + code - first)];
            index += n; first = (first + n) << 1; code <<= 1;
        }
        return -1;
    };
    static constexpr uint16_t lenBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t lenExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t distBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t distExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static constexpr uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    std::string out;
    out.reserve(std::min<size_t>(limit, 1u << 20));
    for (bool last = false; !last;) {
        last = bits(1);
        const uint32_t type = bits(2);
        if (bad || type == 3) return std::nullopt;
        if (type == 0) {
            hold = 0; have = 0;
            if (size - at < 4) return std::nullopt;
            const uint16_t n = get<uint16_t>(data + at), inverse = get<uint16_t>(data + at + 2);
            at += 4;
            if (n != uint16_t(~inverse) || n > size - at || n > limit - out.size()) return std::nullopt;
            out.append(data + at, n);
            at += n;
            continue;
        }
        Tree lit, dist;
        uint8_t len[320] = {};
        if (type == 1) {
            for (int i = 0; i < 288; ++i) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            build(lit, len, 288);
            std::fill(len, len + 30, uint8_t(5));
            build(dist, len, 30);
        } else {
            const int nl = int(bits(5)) + 257, nd = int(bits(5)) + 1, nc = int(bits(4)) + 4;
            if (bad || nl > 286 || nd > 30) return std::nullopt;
            for (int i = 0; i < nc; ++i) len[order[i]] = uint8_t(bits(3));
            Tree codes;
            if (bad || !build(codes, len, 19)) return std::nullopt;
            std::fill(std::begin(len), std::end(len), uint8_t(0));
            for (int i = 0; i < nl + nd;) {
                const int s = decode(codes);
                if (s < 0) return std::nullopt;
                if (s < 16) { len[i++] = uint8_t(s); continue; }
                if (s == 16 && !i) return std::nullopt;
                const uint8_t v = s == 16 ? len[i - 1] : 0;
                int n = s == 16 ? 3 + int(bits(2)) : s == 17 ? 3 + int(bits(3)) : 11 + int(bits(7));
                if (bad || i + n > nl + nd) return std::nullopt;
                while (n--) len[i++] = v;
            }
            if (!build(lit, len, nl) || !build(dist, len + nl, nd)) return std::nullopt;
        }
        for (;;) {
            const int s = decode(lit);
            if (s < 0) return std::nullopt;
            if (s == 256) break;
            if (s < 256) { if (out.size() >= limit) return std::nullopt; out += char(s); continue; }
            if (s > 285) return std::nullopt;
            const size_t n = lenBase[s - 257] + bits(lenExtra[s - 257]);
            const int d = decode(dist);
            if (d < 0 || d > 29) return std::nullopt;
            const size_t back = distBase[d] + bits(distExtra[d]);
            if (bad || back > out.size() || n > limit - out.size()) return std::nullopt;
            for (size_t i = 0; i < n; ++i) out += out[out.size() - back];
        }
    }
    return out;
}

std::optional<std::string> inflateZlib(const std::string& d, size_t limit) {
    if (d.size() < 6 || (d[0] & 15) != 8 || (uint8_t(d[0]) * 256 + uint8_t(d[1])) % 31 || (d[1] & 32)) return std::nullopt;
    auto out = inflateRaw(d.data() + 2, d.size() - 2, limit);
    if (!out) return out;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < out->size();) {
        for (const size_t stop = std::min(out->size(), i + 5000); i < stop; ++i) { a += uint8_t((*out)[i]); b += a; }
        a %= 65521; b %= 65521;
    }
    const auto* t = reinterpret_cast<const uint8_t*>(d.data() + d.size() - 4);
    if ((b << 16 | a) != (uint32_t(t[0]) << 24 | uint32_t(t[1]) << 16 | uint32_t(t[2]) << 8 | t[3])) return std::nullopt;
    return out;
}

std::string makeZip(const std::vector<std::pair<std::string, std::string>>& files) {
    std::string out, dir;
    const auto u16 = [](std::string& s, uint32_t v) { s += char(v & 255); s += char(v >> 8 & 255); };
    const auto u32 = [&](std::string& s, uint32_t v) { u16(s, v & 0xFFFF); u16(s, v >> 16); };
    for (const auto& [name, data] : files) {
        const uint32_t offset = uint32_t(out.size()), crc = crc32(data);
        const auto common = [&](std::string& s) {
            u16(s, 20); u16(s, 0x800); u16(s, 0); u16(s, 0); u16(s, 0x21);      // UTF-8 names, stored, 1980-01-01
            u32(s, crc); u32(s, uint32_t(data.size())); u32(s, uint32_t(data.size())); u16(s, uint32_t(name.size())); u16(s, 0);
        };
        out += std::string("PK\x03\x04", 4); common(out); out += name; out += data;
        dir += std::string("PK\x01\x02", 4); u16(dir, 20); common(dir); u16(dir, 0); u16(dir, 0); u16(dir, 0); u32(dir, 0); u32(dir, offset); dir += name;
    }
    const uint32_t start = uint32_t(out.size());
    out += dir;
    out += std::string("PK\x05\x06", 4);
    u32(out, 0); u16(out, uint32_t(files.size())); u16(out, uint32_t(files.size())); u32(out, uint32_t(dir.size())); u32(out, start); u16(out, 0);
    return out;
}

// ---- CityHash64 1.0. Copyright (c) 2011 Google, Inc., MIT licence, see thirdparty/cityhash.LICENSE ----

namespace {
constexpr uint64_t k0 = 0xc3a5c85c97cb3127ULL, k1 = 0xb492b66fbe98f273ULL, k2 = 0x9ae16a3b2f90404fULL, k3 = 0xc949d7c7509e6557ULL;
using Pair = std::pair<uint64_t, uint64_t>;
uint64_t rot(uint64_t v, int s) { return s ? v >> s | v << (64 - s) : v; }
uint64_t mix(uint64_t v) { return v ^ v >> 47; }
uint64_t hash16(uint64_t u, uint64_t v) {
    constexpr uint64_t m = 0x9ddfea08eb382d69ULL;
    uint64_t a = (u ^ v) * m; a ^= a >> 47;
    uint64_t b = (v ^ a) * m; b ^= b >> 47;
    return b * m;
}
uint64_t q(const char* p) { return get<uint64_t>(p); }
Pair weak32(const char* s, uint64_t a, uint64_t b) {
    a += q(s); b = rot(b + a + q(s + 24), 21);
    const uint64_t c = a;
    a += q(s + 8); a += q(s + 16); b += rot(a, 44);
    return {a + q(s + 24), b + c};
}
}
uint64_t cityHash64(const std::string& str) {
    const char* s = str.data();
    size_t n = str.size();
    if (n > 8 && n <= 16) { const uint64_t a = q(s), b = q(s + n - 8); return hash16(a, rot(b + n, int(n))) ^ b; }
    if (n <= 8) {
        if (n >= 4) return hash16(n + (uint64_t(get<uint32_t>(s)) << 3), get<uint32_t>(s + n - 4));
        if (!n) return k2;
        const uint32_t y = uint8_t(s[0]) + (uint32_t(uint8_t(s[n >> 1])) << 8), z = uint32_t(n) + (uint32_t(uint8_t(s[n - 1])) << 2);
        return mix(y * k2 ^ z * k3) * k2;
    }
    if (n <= 32) {
        const uint64_t a = q(s) * k1, b = q(s + 8), c = q(s + n - 8) * k2, d = q(s + n - 16) * k0;
        return hash16(rot(a - b, 43) + rot(c, 30) + d, a + rot(b ^ k3, 20) - c + n);
    }
    if (n <= 64) {
        uint64_t z = q(s + 24), a = q(s) + (n + q(s + n - 16)) * k0, b = rot(a + z, 52), c = rot(a, 37);
        a += q(s + 8); c += rot(a, 7); a += q(s + 16);
        const uint64_t vf = a + z, vs = b + rot(a, 31) + c;
        a = q(s + 16) + q(s + n - 32); z = q(s + n - 8); b = rot(a + z, 52); c = rot(a, 37);
        a += q(s + n - 24); c += rot(a, 7); a += q(s + n - 16);
        const uint64_t wf = a + z, ws = b + rot(a, 31) + c;
        return mix(mix((vf + ws) * k2 + (wf + vs) * k0) * k0 + vs) * k2;
    }
    uint64_t x = q(s + n - 40), y = q(s + n - 16) + q(s + n - 56), z = hash16(q(s + n - 48) + n, q(s + n - 24));
    Pair v = weak32(s + n - 64, n, z), w = weak32(s + n - 32, y + k1, x);
    x = x * k1 + q(s);
    n = (n - 1) & ~size_t(63);
    do {
        x = rot(x + y + v.first + q(s + 8), 37) * k1;
        y = rot(y + v.second + q(s + 48), 42) * k1;
        x ^= w.second; y += v.first + q(s + 40); z = rot(z + w.first, 33) * k1;
        v = weak32(s, v.second * k1, x + w.first);
        w = weak32(s + 32, z + w.second, y + q(s + 16));
        std::swap(z, x);
        s += 64; n -= 64;
    } while (n);
    return hash16(hash16(v.first, w.first) + mix(y) * k1 + z, hash16(v.second, w.second) + x);
}
}
