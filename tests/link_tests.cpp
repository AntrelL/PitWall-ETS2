// Checks the network channel over the loopback interface.
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
#define closesocket close
#endif
#include <cstdio>
#include <functional>
#include <thread>
#include "channel.h"
#include "room.h"
using namespace pitwall;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

struct Side { std::unique_ptr<Channel> c; std::vector<std::string> in; Channel::State s = Channel::State::Connecting; void step() { if (c) s = c->poll(in); } };
static bool until(const std::function<bool()>& f, int ms = 4000) {
    for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); std::chrono::steady_clock::now() < end; std::this_thread::sleep_for(std::chrono::milliseconds(1))) if (f()) return true;
    return false;
}
template <class F> static std::string thrown(F f) { try { f(); } catch (const std::exception& e) { return e.what(); } return ""; }

int main() {
    const std::string key = newLinkKey();
    TcpListener l(0, key, true);
    Side d, e;
    const auto pump = [&] { if (!d.c) d.c = l.accept(); d.step(); e.step(); };
    const auto join = [&](const std::string& k) { d = {}; e = {}; e.c = tcpConnect("127.0.0.1", l.port(), k); };
    using S = Channel::State;

    join(key);
    e.c->send("hello"); CHECK(until([&] { pump(); return d.in.size() == 1; })); CHECK(d.in[0] == "hello" && d.s == S::Ready && d.c->peer() == "127.0.0.1");
    d.c->send(""); d.c->send(std::string("\0\n\xff", 3)); CHECK(until([&] { pump(); return e.in.size() == 2; })); CHECK(e.in[0].empty() && e.in[1] == std::string("\0\n\xff", 3));

    // A long download arrives whole and lets live data pass.
    e.in.clear();
    std::string big(20'000'000, 'x'); for (size_t i = 0; i < big.size(); i += 997) big[i] = char(i);
    d.c->send(big, true); pump(); for (int i = 0; i < 50; ++i) d.c->send("live " + std::to_string(i));
    CHECK(until([&] { pump(); return e.in.size() == 51; }, 15000));
    CHECK(e.in.size() == 51 && e.in[0] == "live 0" && e.in[49] == "live 49" && e.in[50] == big);
    CHECK(d.c->waiting() == 0);
    for (int i = 0; i < 2000; ++i) { e.c->send(std::to_string(i)); d.c->send(std::to_string(-i)); }
    d.in.clear(); e.in.clear(); CHECK(until([&] { pump(); return d.in.size() == 2000 && e.in.size() == 2000; }));
    CHECK(d.in.back() == "1999" && e.in.back() == "-1999");
    e.c.reset(); CHECK(until([&] { pump(); return d.s == S::Closed; })); CHECK(d.c->error().empty());

    join(newLinkKey()); e.c->send("hello");
    CHECK(until([&] { pump(); return e.s == S::Closed && d.s == S::Closed; })); CHECK(d.in.empty() && e.c->error() == "Неверный ключ");

    // Strangers: rubbish instead of a greeting, then rubbish after a right greeting.
    for (const bool greet : {false, true}) {
        d = {}; e = {};
        const SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(l.port()); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(!connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a));
        std::string junk = greet ? "PTWLINK1" + std::string(32, 'n') + std::string("\x40\0\0\0", 4) + std::string(64, 'j') : "GET / HTTP/1.1\r\nHost: somewhere on this computer\r\n\r\n";
        CHECK(send(s, junk.data(), int(junk.size()), 0) == int(junk.size()));
        CHECK(until([&] { pump(); return d.s == S::Closed; })); CHECK(d.in.empty()); closesocket(s);
    }
    { uint16_t free; { TcpListener t(0, key, true); free = t.port(); } d = {}; e = {}; e.c = tcpConnect("127.0.0.1", free, key); CHECK(until([&] { e.step(); return e.s == S::Closed; }, 8000)); CHECK(e.c->error().starts_with("Пилот не отвечает")); }
    CHECK(!thrown([&] { TcpListener again(l.port(), key, true); }).empty());

    const Invite i = parseInvite("  192.168.0.5:5000\n abcd-efgh-jklm "); CHECK(i.ip == "192.168.0.5" && i.port == 5000 && i.key == "ABCD-EFGH-JKLM");
    CHECK(parseInvite("10.0.0.1 ABCDEFGHJKLM").port == kLinkPort && parseInvite("10.0.0.1 ABCDEFGHJKLM").key == "ABCD-EFGH-JKLM");
    CHECK(parseInvite(makeInvite("fe80::1", 7, key)).ip == "fe80::1" && parseInvite(makeInvite("1.2.3.4", 7, key)).key == key);
    for (const char* bad : {"", "1.2.3.4", "1.2.3.4:0 ABCD-EFGH-JKLM", "1.2.3.4:99999 ABCD-EFGH-JKLM", "1.2.3.4 ABCD-EFGH-JKL", "1.2.3.4 ABCD-EFGH-JKL0"}) CHECK(!thrown([&] { parseInvite(bad); }).empty());
    CHECK(!thrown([&] { tcpConnect("not an ip", 1, key); }).empty());
    CHECK(newLinkKey() != key);
    // A race: the host and two guests. The one of the own team can read the sealed part, the rival cannot, the host does not matter.
    {
        const std::string red = newLinkKey(), blue = newLinkKey();
        Room h, a, b; h.host("pc", 0, key); const std::string where = h.state()["invites"][0];
        a.join(where); b.join(where);
        const auto record = [](const char* name) { return Json{{"name", name}, {"live", true}, {"car", {1, 2, 3, 0, 4}}, {"fuel", 77}, {"run", {{"state", "waiting"}}}}; };
        const auto all = [&] { h.poll(); a.poll(); b.poll(); h.share(record("H"), sealForTeam(red, {{"fuel", 11}})); a.share(record("A"), sealForTeam(blue, {{"fuel", 22}})); b.share(record("B"), sealForTeam(red, {{"fuel", 33}})); };
        CHECK(until([&] { all(); return h.others().size() == 2 && a.others().size() == 2 && b.others().size() == 2; }));
        const auto of = [](const Room& r, const char* name) -> Room::Seen { for (const auto& [id, s] : r.others()) if (s.pub["name"] == name) return s; return {}; };
        CHECK((openFromTeam(red, of(b, "H").sealed) == Json{{"fuel", 11}} && openFromTeam(red, of(h, "B").sealed) == Json{{"fuel", 33}}));
        CHECK(!openFromTeam(red, of(b, "A").sealed) && !openFromTeam(blue, of(a, "B").sealed) && !openFromTeam("", of(a, "B").sealed) && !of(b, "A").pub.contains("fuel"));
        std::string bent = of(b, "H").sealed; bent[60] = bent[60] == '0' ? '1' : '0'; CHECK(!openFromTeam(red, bent) && !openFromTeam(red, "zz") && sealForTeam("", Json::object()).empty());
        // News reach each guest separately, also one that comes later; the clocks of one computer agree.
        h.announce([](const std::string& id) { return Json{{"for", id}}; }); std::optional<Json> na, nb;
        CHECK(until([&] { all(); if (auto n = a.takeNews(); n && !n->empty()) na = n; if (auto n = b.takeNews(); n && !n->empty()) nb = n; return na && nb; })); CHECK(na && nb && (*na)["for"] != (*nb)["for"] && h.others().count((*na)["for"].get<std::string>()));
        for (int i = 0; i < 700; ++i) { all(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } CHECK(std::abs(a.hostAhead()) < 0.02);
        { Room late; late.join(where); std::optional<Json> n; CHECK(until([&] { all(); late.poll(); if (auto x = late.takeNews()) n = x; return !!n; })); CHECK(n && n->contains("for")); }
        a.leave(); CHECK(until([&] { all(); return h.others().size() == 1 && b.others().size() == 1; }));
        h.leave(); CHECK(until([&] { b.poll(); return b.others().empty() && !b.state()["ready"].get<bool>(); }));
        Room c; c.join(makeInvite("127.0.0.1", l.port(), newLinkKey())); CHECK(!thrown([&] { c.join("nonsense"); }).empty() && c.on());
    }
    std::printf(failures ? "%d link checks failed\n" : "link: all checks passed\n", failures);
    return failures != 0;
}
