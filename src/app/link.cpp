#include "link.h"
#include <algorithm>
#include <stdexcept>

namespace pitwall {
using Clock = std::chrono::steady_clock;
static long long now() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
static std::string text(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

// "<letter><number>\n<body>"
static bool split(const std::string& m, int& window, std::string& body) {
    const size_t e = m.find('\n');
    if (e == std::string::npos || e < 2 || e > 5 || m.find_first_not_of("0123456789", 1) != e) return false;
    window = std::stoi(m.substr(1, e - 1)); body = m.substr(e + 1);
    return window < Link::kStep;
}

// ---- driver -----------------------------------------------------------------
void Link::listen(const std::string& mode, uint16_t port, const std::string& key) {
    clients_.clear(); listener_.reset(); error_.clear(); mode_ = "off"; key_ = key; changed_ = true;
    if (mode != "pc" && mode != "net") return;
    listener_ = std::make_unique<TcpListener>(port, key, mode == "pc");
    mode_ = mode;
}

void Link::answer(int window, const std::string& t, bool bulk) {
    for (const auto& c : clients_) if (window / kStep == c->base / kStep && c->welcome) c->channel->send("R" + std::to_string(window - c->base) + "\n" + t, bulk);
}

void Link::broadcast(const std::string& event, const Json& data, const std::string& ready) {
    for (const auto& c : clients_) {
        if (!c->welcome) continue;
        // A slow line: skip frames, but never the ones with new roads.
        if (event == "live" && c->channel->waiting() > 256 * 1024 && !data.contains("roads")) continue;
        if (event == "radio" && c->channel->waiting() > 64 * 1024) continue;          // late voice is useless; the receiver closes by itself
        if (!data.contains("from")) { c->channel->send("E\n" + ready); continue; }
        Json d = data;                                    // "from" is a window; the engineer has other numbers
        const int from = d["from"];
        d["from"] = from / kStep == c->base / kStep ? from - c->base : -1;
        c->channel->send("E\n" + text({{"event", event}, {"data", std::move(d)}}));
    }
}

void Link::pollDriver() {
    if (!listener_) return;
    while (auto channel = listener_->accept()) {
        if (clients_.size() >= 8) break;
        clients_.push_back(std::make_unique<Client>(Client{nextBase_, std::move(channel)}));
        nextBase_ += kStep;
    }
    std::vector<std::string> in;
    for (size_t i = 0; i < clients_.size(); ++i) {
        Client& c = *clients_[i];
        in.clear();
        const auto state = c.channel->poll(in);
        for (const std::string& m : in) {
            int window; std::string body;
            if (!c.welcome) {
                if (m == std::string("H") + PITWALL_VERSION) { c.welcome = true; changed_ = true; c.channel->send("W"); }
                else c.channel->send(std::string("WУ гонщика версия ") + PITWALL_VERSION + ", у вас другая. Обновите PitWall на обоих компьютерах");
            } else if (m.starts_with("P")) c.channel->send(m);
            else if (m.starts_with("C") && split(m, window, body)) onRequest(c.base + window, body);
            if (!listener_) return;                       // the request has switched the access off
        }
        if (state == Channel::State::Closed) { changed_ |= c.welcome; clients_.erase(clients_.begin() + std::ptrdiff_t(i--)); }
    }
}

// ---- engineer ---------------------------------------------------------------
void Link::connect(const std::string& invite) {
    Invite i = parseInvite(invite);
    disconnect();
    listen("off", 0, key_);
    invite_ = std::move(i); retry_ = {}; error_.clear(); changed_ = true;
}
void Link::disconnect() {
    if (!invite_) return;
    lost(""); invite_.reset(); changed_ = true;
}
void Link::lost(const std::string& why) {
    const bool was = std::exchange(welcomed_, false);
    channel_.reset(); delay_ = -1; retry_ = Clock::now() + std::chrono::seconds(2);
    if (!why.empty()) error_ = why;
    changed_ = true;
    const auto waiting = std::move(waiting_); waiting_.clear();
    for (const auto& [key, w] : waiting) onAnswer(key.first, w.method, w.params, "{\"id\":" + key.second + ",\"error\":\"Связь с гонщиком пропала\"}");
    if (was) onLink(false);
}
void Link::request(int window, const Json& id, const std::string& method, const Json& params, const std::string& t) {
    waiting_[{window, text(id)}] = {method, params};
    channel_->send("C" + std::to_string(window) + "\n" + t);
}

void Link::pollEngineer() {
    if (!channel_) {
        if (Clock::now() < retry_) return;
        try { channel_ = tcpConnect(invite_->ip, invite_->port, invite_->key); channel_->send(std::string("H") + PITWALL_VERSION); }
        catch (const std::exception& e) { lost(e.what()); return; }
    }
    std::vector<std::string> in;
    const auto state = channel_->poll(in);
    const std::string why = channel_->error();
    for (const std::string& m : in) {
        int window; std::string body;
        if (m.starts_with("W")) {
            if (m.size() > 1) { lost(m.substr(1)); return; }
            welcomed_ = true; changed_ = true; error_.clear(); ping_ = {};
            onLink(true);
        } else if (m.starts_with("P")) { delay_ = int(now() - std::atoll(m.c_str() + 1)); changed_ = true; }
        else if (m.starts_with("E\n")) onEvent(m.substr(2));
        else if (m.starts_with("R") && split(m, window, body)) {
            // The id says which request this answers. Results start with it and may be large, so only errors are parsed whole.
            std::string id;
            const size_t end = body.find(",\"");
            if (body.starts_with("{\"id\":") && end != std::string::npos) id = body.substr(6, end - 6);
            else if (const Json j = Json::parse(body, nullptr, false); j.is_object() && j.contains("id")) id = text(j["id"]);
            const auto it = waiting_.find({window, id});
            if (it == waiting_.end()) continue;
            const Waiting w = std::move(it->second); waiting_.erase(it);
            onAnswer(window, w.method, w.params, body);
        }
        if (!channel_) return;                            // a handler has disconnected
    }
    if (state == Channel::State::Closed) { lost(why.empty() ? "Гонщик закрыл PitWall или выключил доступ" : why); return; }
    if (welcomed_ && Clock::now() > ping_) { ping_ = Clock::now() + std::chrono::seconds(2); channel_->send("P" + std::to_string(now())); }
}

void Link::poll() { if (invite_) pollEngineer(); else pollDriver(); }

Json Link::state() const {
    Json j{{"remote", remote()}, {"listen", mode_}, {"error", error_}};
    if (invite_) { j["ready"] = welcomed_; j["invite"] = makeInvite(invite_->ip, invite_->port, invite_->key); j["delay"] = delay_; return j; }
    Json invites = Json::array(), engineers = Json::array();
    if (listener_) {
        if (mode_ == "pc") invites.push_back(makeInvite("127.0.0.1", listener_->port(), key_));
        else for (const std::string& ip : localAddresses()) invites.push_back(makeInvite(ip, listener_->port(), key_));
    }
    for (const auto& c : clients_) if (c->welcome) engineers.push_back(c->channel->peer());
    j["invites"] = invites; j["engineers"] = engineers;
    return j;
}
}
