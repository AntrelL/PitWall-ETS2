#include "room.h"
#include <cstring>
#include <set>
#include <stdexcept>
#include "monocypher.h"
#include "standings.h"

namespace pitwall {
using Clock = std::chrono::steady_clock;
static std::string text(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }
static const uint8_t* bytes(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }
static uint8_t* bytes(std::string& s) { return reinterpret_cast<uint8_t*>(s.data()); }
static constexpr size_t kNonce = 24, kTag = 16, kSealedLimit = 8 * 1024, kMessageLimit = 64 * 1024, kGuests = 16;

// ---- the part for the own team ----
static std::string teamSecret(const std::string& key) {
    std::string out(32, '\0'); const std::string use = "PitWall team";
    crypto_blake2b_keyed(bytes(out), 32, bytes(key), key.size(), bytes(use), use.size());
    return out;
}
std::string sealForTeam(const std::string& key, const Json& data) {
    if (key.empty()) return "";
    const std::string plain = text(data), secret = teamSecret(key), nonce = randomString(kNonce);
    std::string out = nonce + std::string(plain.size() + kTag, '\0');
    crypto_aead_lock(bytes(out) + kNonce, bytes(out) + kNonce + plain.size(), bytes(secret), bytes(nonce), nullptr, 0, bytes(plain), plain.size());
    static constexpr char hex[] = "0123456789abcdef";
    std::string s; s.reserve(out.size() * 2);
    for (const char c : out) { s += hex[uint8_t(c) >> 4]; s += hex[uint8_t(c) & 15]; }
    return s;
}
std::optional<Json> openFromTeam(const std::string& key, const std::string& sealed) {
    if (key.empty() || sealed.size() % 2 || sealed.size() < (kNonce + kTag) * 2 || sealed.find_first_not_of("0123456789abcdef") != std::string::npos) return std::nullopt;
    std::string raw;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i < sealed.size(); i += 2) raw += char(digit(sealed[i]) << 4 | digit(sealed[i + 1]));
    const size_t n = raw.size() - kNonce - kTag;
    std::string plain(n, '\0'); const std::string secret = teamSecret(key);
    if (crypto_aead_unlock(bytes(plain), bytes(raw) + kNonce + n, bytes(secret), bytes(raw), nullptr, 0, bytes(raw) + kNonce, n)) return std::nullopt;
    Json j = Json::parse(plain, nullptr, false);
    return j.is_object() ? std::optional(std::move(j)) : std::nullopt;
}

// ---- the room ----
void Room::leave() {
    if (on()) changed_ = true;
    guests_.clear(); listener_.reset(); invite_.reset(); channel_.reset(); others_.clear();
    ready_ = false; mode_ = "off"; error_.clear();
}
void Room::host(const std::string& mode, uint16_t port, const std::string& key) {
    leave(); changed_ = true;
    listener_ = std::make_unique<TcpListener>(port, key, mode == "pc");
    mode_ = mode; key_ = key;
}
void Room::join(const std::string& invite) {
    Invite i = parseInvite(invite);
    leave(); changed_ = true;
    invite_ = std::move(i); mode_ = "join"; retry_ = {};
}

void Room::take(const std::string& id, const Json& m) {
    Seen s{checkedPublic(m.at("pub")), m.value("sealed", ""), Clock::now()};
    if (s.sealed.size() > kSealedLimit) s.sealed.clear();
    changed_ |= !others_.count(id);
    others_[id] = std::move(s);
}

void Room::share(const Json& pub, const std::string& sealed) {
    if (invite_) { if (ready_ && channel_ && channel_->waiting() < 64 * 1024) channel_->send("S" + text({{"pub", pub}, {"sealed", sealed}})); return; }
    if (!listener_) return;
    for (const Guest& g : guests_) {
        if (!g.welcome || g.channel->waiting() > 128 * 1024) continue;       // a slow line gets fewer pictures, not older ones
        Json all = Json::array({{{"id", "host"}, {"pub", pub}, {"sealed", sealed}}});
        for (const auto& [id, s] : others_) if (id != g.id) all.push_back({{"id", id}, {"pub", s.pub}, {"sealed", s.sealed}});
        g.channel->send("T" + text(all));
    }
}

void Room::poll() {
    std::vector<std::string> in;
    if (listener_) {
        while (auto c = listener_->accept()) if (guests_.size() < kGuests) guests_.push_back({"g" + std::to_string(next_++), std::move(c)});
        for (size_t i = 0; i < guests_.size(); ++i) {
            Guest& g = guests_[i];
            in.clear();
            bool gone = g.channel->poll(in) == Channel::State::Closed;
            for (const std::string& m : in) {
                if (!g.welcome) {
                    if (m == "J1") { g.welcome = changed_ = true; g.channel->send("W"); }
                    else g.channel->send(std::string("W") + "У участников разные версии PitWall. Обновите программу на всех компьютерах");
                } else if (m.starts_with("S") && m.size() < kMessageLimit) {
                    try { take(g.id, Json::parse(m.begin() + 1, m.end())); } catch (const std::exception&) { gone = true; }      // not one of ours
                } else gone = true;
                if (gone) break;
            }
            if (gone) { changed_ = true; others_.erase(g.id); guests_.erase(guests_.begin() + std::ptrdiff_t(i--)); }
        }
        return;
    }
    if (!invite_) return;
    const auto lost = [&](std::string why) {
        if (why.starts_with("Пилот не отвечает") || why.empty()) why = "Гонка не отвечает: проверьте адрес и что она открыта";
        channel_.reset(); ready_ = false; others_.clear(); error_ = why; changed_ = true; retry_ = Clock::now() + std::chrono::seconds(2);
    };
    if (!channel_) {
        if (Clock::now() < retry_) return;
        try { channel_ = tcpConnect(invite_->ip, invite_->port, invite_->key); channel_->send("J1"); } catch (const std::exception& e) { lost(e.what()); return; }
    }
    const auto state = channel_->poll(in);
    const std::string why = channel_->error();
    for (const std::string& m : in) {
        if (m == "W") { ready_ = changed_ = true; error_.clear(); }
        else if (m.starts_with("W")) { lost(m.substr(1, 400)); return; }
        else if (m.starts_with("T")) try {
            const Json all = Json::parse(m.begin() + 1, m.end());
            std::set<std::string> here;
            for (const Json& d : all) { const std::string id = d.at("id"); if (id.size() > 12 || here.size() >= kGuests + 1) continue; take(id, d); here.insert(id); }
            changed_ |= std::erase_if(others_, [&](const auto& o) { return !here.count(o.first); }) > 0;
        } catch (const std::exception&) { lost("Данные связи повреждены"); return; }
    }
    if (state == Channel::State::Closed) lost(why);
}

Json Room::state() const {
    Json j{{"mode", mode_}, {"error", error_}, {"ready", listener_ || ready_}, {"others", others_.size()}, {"invites", Json::array()}, {"invite", ""}};
    if (invite_) j["invite"] = makeInvite(invite_->ip, invite_->port, invite_->key);
    if (listener_) {
        if (mode_ == "pc") j["invites"].push_back(makeInvite("127.0.0.1", listener_->port(), key_));
        else for (const std::string& ip : localAddresses()) j["invites"].push_back(makeInvite(ip, listener_->port(), key_));
    }
    return j;
}
}
