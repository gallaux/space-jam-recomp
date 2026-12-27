// SPDX-License-Identifier: GPL-3.0-only
// Online play. Adapted from cps2recomp's port/netplay.cpp, Copyright (C) 2026 Tommy McLeroy: its packets, its
// host between the joining machines, its pacing (Ready) and rollback (Frame), cut down to what this game
// needs.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#include "net.h"
#include "packets.h"
#include "cps2recomp/portmap.h"
#include "cps2recomp/udp_socket.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <future>
#include <map>
#include <string>
#include <vector>
extern "C" {
#include "input.h"
#include "rt.h"
#include "snap.h"
#include "sound.h"
}
using port::NetAddress;
using port::UdpSocket;

namespace {
constexpr int kProtocol = 9, kMostMachines = 4, kMostSeats = 2, kMostAhead = 8, kInputs = 128, kHashEvery = 60;
constexpr size_t kMostConfig = 4096;
using Controls = std::array<uint16_t, kMostSeats>;

uint64_t NowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

struct Link {
    NetAddress address;
    std::string name;
    int machine = 0, people = 1;
    bool started = false, gone = false;
    uint64_t lastHeard = 0, greeted = 0, frame = 0;
    std::array<uint64_t, kMostMachines> has{};
    double ahead = 0, theirAhead = 0, ping = -1;
    int farthest = 0;
    uint32_t echo = 0;
    uint64_t echoAt = 0;
    std::map<uint64_t, uint32_t> hashes;
};

struct Kept {
    std::array<Controls, kMostMachines> used{};
    uint32_t hash = 0;
};

NetOptions opt;
std::string joinHost, text, where, ended;
int joinPort = NET_PORT;
bool on = false, booting = false, searching = false;
int hostsGame = 0;
UdpSocket sock;
NetAddress hostAddress;
bool hostKnown = false;
uint64_t helloAt = 0;
std::vector<Link> links;
int machines = 0, local = 0, delayFrames = 1;
std::array<int, kMostMachines> people{}, firstPlayer{};
std::string ownName;
std::vector<std::pair<std::string, int>> roster; // (joining) as the host says: names, and which machine
int myPlace = -1;
bool begin = false, startNow = false;
std::string dataDir;
uint32_t content = 0;
std::string config;
uint32_t agreed = 0; // the host's SJ.CFG: difficulty, time and so on are the same for all
std::array<std::array<Controls, kInputs>, kMostMachines> inputs{};
std::array<uint64_t, kMostMachines> upTo{};
std::array<bool, kMostMachines> left{};
std::array<Kept, 16> kept;
uint64_t frame = 0, confirmed = 0, waitedAt = ~0ull, sentAt = 0, sentFrame = ~0ull;
std::array<uint64_t, kMostMachines> sentUpTo{};
int waitTicks = 0;
std::map<uint64_t, uint32_t> ourHashes;
uint64_t lastHashFrame = 0;
uint32_t lastHash = 0;
int rollbacks = 0, deepest = 0;
uint64_t secondAt = 0;
int secondCount = 0, secondDeepest = 0;
uint64_t totalBack = 0, totalAgain = 0, waits = 0;
std::future<port::portmap::Mapping> forwarding;
port::portmap::Mapping forward;
bool forwardKnown = false;

struct Late {
    uint64_t due;
    NetAddress to;
    std::vector<uint8_t> data;
};

std::deque<Late> late;
uint32_t rnd = 1; // tests

unsigned Random(unsigned n) {
    rnd = rnd * 1103515245u + 12345u;
    return n ? (rnd >> 16) % n : 0;
}

void Flush() {
    const uint64_t now = NowMs();
    for (auto it = late.begin(); it != late.end();)
        if (it->due <= now) {
            sock.Send(it->to, it->data.data(), it->data.size());
            it = late.erase(it);
        } else
            ++it;
}

void SendTo(const NetAddress &to, const std::vector<uint8_t> &p) {
    if (opt.loss && Random(100) < static_cast<unsigned>(opt.loss)) return;
    if (opt.lag || opt.jitter)
        late.push_back(
            {NowMs() + static_cast<uint64_t>(opt.lag) + Random(static_cast<unsigned>(opt.jitter) + 1), to, p});
    else
        sock.Send(to, p.data(), p.size());
}

void SendAll(const std::vector<uint8_t> &p) {
    for (Link &l : links)
        if (!l.gone) SendTo(l.address, p);
}

Link *LinkFrom(const NetAddress &a) {
    for (Link &l : links)
        if (l.address == a) return &l;
    return nullptr;
}

std::string NameOf(const char *t) {
    std::string o;
    for (; t && *t && o.size() < 12; t++) {
        const char c = static_cast<char>(toupper(static_cast<unsigned char>(*t)));
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') o += c;
    }
    return o.empty() ? "PLAYER" : o;
}

uint32_t Content(const char *dir) {
    static uint32_t h;
    static std::string of;
    if (h && of == dir) return h;
    const std::string exe = std::string(dir) + "/SJ.EXE";
    FILE *f = fopen(exe.c_str(), "rb");
    int c;
    h = 2166136261u;
    of = dir;
    if (f) {
        while ((c = getc(f)) != EOF) h = (h ^ static_cast<uint32_t>(c)) * 16777619u;
        fclose(f);
    }
    return h;
}

int Here() {
    int n = opt.people;
    for (const Link &l : links) n += l.people;
    return n;
}

void End(const std::string &why, bool tell) {
    if (!ended.empty()) return;
    ended = why;
    fprintf(stderr, "[online] %s\n", why.c_str());
    if (tell) {
        Writer w(kRefuse);
        w.Text(why);
        for (int i = 0; i < 3; i++) SendAll(w.out);
    }
}

std::vector<uint8_t> StartFor(int machine) {
    Writer w(kStart);
    w.U8(static_cast<unsigned>(machines));
    w.U8(static_cast<unsigned>(machine));
    w.U8(static_cast<unsigned>(delayFrames));
    for (int m = 0; m < machines; m++) w.U8(static_cast<unsigned>(people[m]));
    w.Text(config);
    w.U32(agreed);
    return w.out;
}

void Begin() { // everybody is known: the game starts, from its very beginning, on every machine
    int n = 0;
    for (int m = 0; m < machines; m++) {
        firstPlayer[m] = n;
        n += people[m];
    }
    on = booting = true;
    rt_cfg.virtual_files = 1;
    fprintf(stderr, "[online] match of %d players at %d machines; this is machine %d (player %d%s), delay %d\n", n,
            machines, local + 1, firstPlayer[local] + 1, people[local] > 1 ? " and the next" : "", delayFrames);
    for (Link &l : links) l.lastHeard = NowMs();
}

uint64_t Slowest() {
    uint64_t s = ~0ull;
    for (int m = 0; m < machines; m++)
        if (m != local) s = std::min(s, upTo[m]);
    return s;
}

// The frame this machine is on, the controls the link lacks, how far this machine has everyone's, the clock,
// the last hash
void SendInputs(Link &link) {
    const uint64_t now = NowMs();
    Writer w(kControls);
    w.U32(static_cast<uint32_t>(frame));
    int carried[kMostMachines], count = 0;
    auto first = [&](int m) { return std::max<uint64_t>(link.has[m], upTo[m] > 64 ? upTo[m] - 64 : 0); };
    for (int m = 0; m < machines; m++)
        if (m != link.machine && (opt.hosting || m == local) && first(m) < upTo[m]) carried[count++] = m;
    w.U8(static_cast<unsigned>(count));
    for (int i = 0; i < count; i++) {
        const int m = carried[i];
        const uint64_t from = first(m);
        w.U8(static_cast<unsigned>(m));
        w.U32(static_cast<uint32_t>(from));
        w.U8(static_cast<unsigned>(upTo[m] - from));
        for (uint64_t at = from; at < upTo[m]; at++)
            for (int p = 0; p < people[m]; p++) w.U16(inputs[m][at % kInputs][p]);
    }
    for (int m = 0; m < machines; m++) w.U32(static_cast<uint32_t>(upTo[m]));
    w.U16(static_cast<unsigned>(
        static_cast<uint16_t>(static_cast<int16_t>(std::lround(std::clamp(link.ahead, -100.0, 100.0) * 100)))));
    w.U32(static_cast<uint32_t>(lastHashFrame));
    w.U32(lastHash);
    w.U32(static_cast<uint32_t>(now));
    w.U32(link.echo);
    w.U32(static_cast<uint32_t>(link.echoAt ? now - link.echoAt : 0));
    double most = 0;
    for (const Link &o : links)
        if (opt.hosting && &o != &link && !o.gone) most = std::max(most, o.ping);
    w.U16(static_cast<unsigned>(std::min(most, 60000.0)));
    SendTo(link.address, w.out);
}

void SendAllInputs() {
    const uint64_t now = NowMs();
    if (sentFrame == frame && sentUpTo == upTo && now - sentAt < 32) return;
    sentAt = now;
    sentFrame = frame;
    sentUpTo = upTo;
    for (Link &l : links)
        if (!l.gone) SendInputs(l);
}

void Gone(Link &link, const std::string &why) {
    link.gone = true;
    if (!opt.hosting) {
        End(why, false);
        return;
    } // (the host is the way to everybody)
    left[link.machine] = true; // (the host plays on for them, with nothing pressed, and says so to the others)
    text = why;
    fprintf(stderr, "[online] %s\n", why.c_str());
    if (std::all_of(links.begin(), links.end(), [](const Link &l) { return l.gone; }))
        End(links.size() == 1 ? why : "Everybody else has left.", false);
}

void TakeControls(Link &link, Reader in) {
    const uint64_t now = NowMs();
    const uint64_t theirFrame = in.U32();
    const unsigned count = in.U8();

    struct Block {
        int machine;
        uint64_t first;
        unsigned count;
        Controls c[256];
    };

    static Block blocks[kMostMachines];
    if (count > kMostMachines) return;
    for (unsigned b = 0; b < count; b++) {
        Block &k = blocks[b];
        k.machine = static_cast<int>(in.U8());
        k.first = in.U32();
        k.count = in.U8();
        if (!in.ok || k.machine >= machines || k.machine == local || (opt.hosting && k.machine != link.machine))
            return;
        for (unsigned n = 0; n < k.count; n++) {
            k.c[n] = {};
            for (int p = 0; p < people[k.machine]; p++) k.c[n][p] = static_cast<uint16_t>(in.U16());
        }
    }
    std::array<uint64_t, kMostMachines> has{};
    for (int m = 0; m < machines; m++) has[m] = in.U32();
    const double theirs = static_cast<int16_t>(in.U16()) / 100.0;
    const uint64_t hashFrame = in.U32();
    const uint32_t hash = in.U32();
    const uint32_t sent = in.U32(), echoed = in.U32(), held = in.U32();
    const int farthest = static_cast<int>(in.U16());
    if (!in.ok) return;
    const bool fresh = !link.echoAt || (sent != link.echo && static_cast<uint32_t>(sent - link.echo) < 0x80000000u);
    link.started = true;
    link.lastHeard = now;
    link.frame = std::max(link.frame, theirFrame);
    for (int m = 0; m < machines; m++)
        if (has[m] <= upTo[m]) link.has[m] = std::max(link.has[m], has[m]);
    for (unsigned b = 0; b < count; b++) {
        const Block &k = blocks[b];
        uint64_t &known = upTo[k.machine];
        if (k.first > known || left[k.machine]) continue;
        for (uint64_t at = known; at < k.first + k.count; at++)
            if (at < confirmed + kInputs - 16) {
                inputs[k.machine][at % kInputs] = k.c[at - k.first];
                known = at + 1;
            }
    }
    if (hashFrame && hashFrame < frame + kInputs) link.hashes[hashFrame] = hash;
    if (!fresh) return;
    link.theirAhead = theirs;
    link.echo = sent;
    link.echoAt = now;
    if (echoed) {
        const double rtt = static_cast<double>(static_cast<uint32_t>(static_cast<uint32_t>(now) - echoed - held));
        if (rtt < 10000) link.ping = link.ping >= 0 ? link.ping * 0.9 + rtt * 0.1 : rtt;
    }
    link.farthest = farthest;
}

void Compare() {
    for (Link &l : links)
        for (auto it = l.hashes.begin(); it != l.hashes.end();) {
            const auto ours = ourHashes.find(it->first);
            if (ours != ourHashes.end() && ours->second != it->second)
                End("The games came apart (at frame " + std::to_string(it->first) + "): the match is stopped.", true);
            if (ours != ourHashes.end() || it->first + kHashEvery * 20 < confirmed)
                it = l.hashes.erase(it);
            else
                ++it;
        }
    while (!ourHashes.empty() && ourHashes.begin()->first + kHashEvery * 20 < confirmed)
        ourHashes.erase(ourHashes.begin());
}

void Hello(const NetAddress &from, Reader in) { // hosting, before the match
    const unsigned protocol = in.U16();
    const uint32_t theirs = in.U32();
    const int n = std::clamp(static_cast<int>(in.U8()), 1, kMostSeats);
    const std::string name = NameOf(in.Text().c_str());
    if (!in.ok) return;
    Link *link = LinkFrom(from);
    std::string no;
    if (protocol != kProtocol)
        no = "The two programs are different versions.";
    else if (theirs != content)
        no = "The two copies of the game are different.";
    else if (!link && (on || links.size() + 1 >= kMostMachines || Here() + n > opt.players))
        no = on ? "The match has already begun." : "The match is full.";
    if (!no.empty()) {
        Writer w(kRefuse);
        w.Text(no);
        SendTo(from, w.out);
        return;
    }
    if (!link) {
        Link l;
        l.address = from;
        l.people = n;
        links.push_back(l);
        link = &links.back();
        fprintf(stderr, "[online] a machine with %d joined\n", l.people);
    }
    link->lastHeard = NowMs();
    link->name = name;
    if (on) {
        SendTo(from, StartFor(link->machine));
        return;
    }
    Writer w(kWelcome);
    w.U8(static_cast<unsigned>(Here()));
    w.U8(static_cast<unsigned>(opt.players));
    {
        unsigned place = 1;
        for (const Link &l : links) {
            if (&l == link) break;
            place++;
        }
        w.U8(place);
        w.U8(static_cast<unsigned>(links.size() + 1));
    }
    w.U8(static_cast<unsigned>(opt.people));
    w.Text(ownName);
    for (const Link &l : links) {
        w.U8(static_cast<unsigned>(l.people));
        w.Text(l.name);
    }
    w.U8(static_cast<unsigned>(minigame_online));
    SendTo(from, w.out);
}

void Receive() {
    uint8_t p[4096];
    NetAddress from;
    int got;
    Flush();
    for (int n = 0; n < 500 && (got = sock.Receive(p, sizeof p, from)) >= 0; n++) {
        if (got < 5 || memcmp(p, kMagic, 4)) continue;
        Reader in(p, static_cast<size_t>(got));
        Link *link = LinkFrom(from);
        switch (p[4]) {
        case kHello:
            if (opt.hosting) Hello(from, in);
            break;
        case kFind:
            if (opt.hosting && !on && in.U16() == kProtocol && in.U32() == content && Here() < opt.players) {
                Writer w(kFound);
                w.U32(content);
                w.Text(ownName);
                w.U8(static_cast<unsigned>(Here()));
                w.U16(static_cast<unsigned>(joinPort));
                sock.Send(from, w.out.data(), w.out.size());
            }
            break;
        case kWelcome:
            if (!opt.hosting && !on) {
                const int here = static_cast<int>(in.U8()), all = static_cast<int>(in.U8());
                myPlace = static_cast<int>(in.U8());
                std::vector<std::pair<std::string, int>> r;
                const int count = static_cast<int>(in.U8());
                for (int m = 0; m < count && m < kMostMachines; m++) {
                    const int n = static_cast<int>(in.U8());
                    const std::string name = NameOf(in.Text().c_str());
                    for (int p = 0; p < n && p < 2; p++) r.push_back({p ? name + " 2" : name, m});
                }
                const int game = static_cast<int>(in.U8());
                if (!in.ok) break;
                roster = r;
                hostsGame = std::clamp(game, 0, 6);
                hostAddress = from;
                hostKnown = true;
                searching = false;
                if (links.empty()) links.emplace_back();
                links[0].address = from;
                links[0].lastHeard = NowMs();
                text = "Found the host. Players here: " + std::to_string(here) + " of " + std::to_string(all) + ".";
            }
            break;
        case kStart:
            // (its welcome may have been lost on the way, and it sends no more of them)
            if (!opt.hosting && !on && links.empty() && hostKnown && from == hostAddress) {
                link = &links.emplace_back();
                link->address = from;
                link->lastHeard = NowMs();
            }
            if (!opt.hosting && !on && link) {
                machines = static_cast<int>(in.U8());
                local = static_cast<int>(in.U8());
                delayFrames = std::clamp(static_cast<int>(in.U8()), 0, 6);
                if (machines < 2 || machines > kMostMachines || local < 1 || local >= machines) break;
                int players = 0;
                for (int m = 0; m < machines; m++) {
                    people[m] = std::clamp(static_cast<int>(in.U8()), 1, kMostSeats);
                    players += people[m];
                }
                config = in.Text();
                agreed = in.U32();
                if (in.ok && players <= NPADS && config.size() <= kMostConfig && MINI_OF(agreed) <= 6 &&
                    COURT(agreed) <= 9)
                    Begin();
            }
            break;
        case kRefuse: {
            const std::string why = Printable(in.Text());
            if (link || (!opt.hosting && !on)) {
                if (on)
                    End(why, false);
                else
                    ended = why;
            }
        } break;
        case kBye:
            if (link && !link->gone) {
                if (on)
                    Gone(*link, opt.hosting ? "A player left." : "The host left.");
                else if (!opt.hosting)
                    ended = "The host left.";
                else {
                    links.erase(links.begin() + (link - links.data()));
                }
            }
            break;
        case kControls:
            if (on && link && !link->gone) TakeControls(*link, in);
            break;
        }
    }
}

void Compose(uint64_t at) { // the controls frame `at` runs with: real, or guessed as the last that came
    uint16_t raw[NPADS] = {};
    Kept &k = kept[at % kept.size()];
    int n = 0;
    for (int m = 0; m < machines; m++) {
        const uint64_t known = upTo[m];
        k.used[m] = at < known ? inputs[m][at % kInputs] : known ? inputs[m][(known - 1) % kInputs] : Controls{};
        for (int p = 0; p < people[m]; p++) raw[n++] = k.used[m][p];
    }
    InputFrame in;
    input_from_raw(raw, n, &in);
    input_frame(&in);
}

void Take(uint64_t at) {
    snap_take(at);
    if (at % kHashEvery == 0) kept[at % kept.size()].hash = snap_hash();
}

void Quiet() {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    sound_quiet = 1;
    sound_mix(pcm, sound_due());
    sound_quiet = 0;
}

void Reset() { // as if nothing had been played yet
    sock = UdpSocket();
    links.clear();
    roster.clear();
    ended.clear();
    text.clear();
    where.clear();
    late.clear();
    joinHost.clear();
    on = booting = searching = hostKnown = forwardKnown = startNow = false;
    machines = local = 0;
    people = {};
    firstPlayer = {};
    inputs = {};
    upTo = {};
    left = {};
    kept = {};
    frame = confirmed = sentAt = helloAt = 0;
    waitedAt = sentFrame = ~0ull;
    sentUpTo = {};
    waitTicks = 0;
    ourHashes.clear();
    lastHashFrame = 0;
    lastHash = 0;
    rollbacks = deepest = secondCount = secondDeepest = 0;
    secondAt = totalBack = totalAgain = waits = 0;
    myPlace = -1;
    forward = {};
    joinPort = NET_PORT;
}

struct Found {
    NetGame game;
    uint64_t at;
};

std::vector<Found> found;
UdpSocket finder;
bool finding = false;
uint64_t findAt = 0;
} // namespace

extern "C" {
int net_players(NetPlayer out[4]) {
    int n = 0;
    auto add = [&](const std::string &name, int here) {
        if (n < 4) {
            snprintf(out[n].name, sizeof out[n].name, "%s", name.c_str());
            out[n++].here = here;
        }
    };
    if (opt.hosting) {
        for (int p = 0; p < opt.people; p++) add(p ? ownName + " 2" : ownName, 1);
        for (const Link &l : links)
            for (int p = 0; p < l.people; p++) add(p ? l.name + " 2" : l.name, 0);
    } else
        for (const auto &r : roster) add(r.first, r.second == myPlace);
    return n;
}

int net_player_here(int p) { return on && p >= firstPlayer[local] && p < firstPlayer[local] + people[local]; }

void net_start(void) {
    if (Here() >= 2) begin = startNow = true;
}

uint32_t net_cheats(void) { return agreed; }

int net_game(void) { return opt.hosting ? minigame_online : hostsGame; }

void net_put_files(void) {
    if (!config.empty()) dos_put_file("SJ.CFG", config.data(), config.size());
}

int net_search(int want) {
    std::string e;
    found.clear();
    findAt = 0;
    finding = false;
    finder = UdpSocket();
    if (want) finding = finder.Open(0, e);
    return finding;
}

int net_games(NetGame out[6]) {
    const uint64_t now = NowMs();
    uint8_t p[1500];
    NetAddress from;
    int got, n = 0;
    if (!finding) return 0;
    if (now - findAt >= 700) {
        Writer w(kFind);
        w.U16(kProtocol);
        w.U32(Content(rt_cfg.cd_dir));
        findAt = now;
        NetAddress all;
        std::string e;
        for (const char *a : {"255.255.255.255", "127.0.0.1"})
            if (UdpSocket::Resolve(a, NET_PORT, all, e, true)) finder.Broadcast(all, w.out.data(), w.out.size());
    }
    while ((got = finder.Receive(p, sizeof p, from)) >= 0) {
        if (got < 5 || memcmp(p, kMagic, 4) || p[4] != kFound) continue;
        Reader in(p, static_cast<size_t>(got));
        Found f{};
        in.U32();
        snprintf(f.game.name, sizeof f.game.name, "%s", NameOf(in.Text().c_str()).c_str());
        f.game.players = static_cast<int>(in.U8());
        const unsigned port = in.U16();
        if (!in.ok) continue;
        const uint8_t *a = from.length == sizeof(sockaddr_in6)
                               ? reinterpret_cast<const sockaddr_in6 *>(from.storage.data())->sin6_addr.s6_addr + 12
                               : reinterpret_cast<const uint8_t *>(
                                     &reinterpret_cast<const sockaddr_in *>(from.storage.data())->sin_addr);
        snprintf(f.game.address, sizeof f.game.address, "%d.%d.%d.%d:%u", a[0], a[1], a[2], a[3], port);
        f.at = now;
        // (this machine answers by its own address and by 127.0.0.1: one line a host)
        auto same = std::find_if(found.begin(), found.end(), [&](const Found &o) {
            return !strcmp(o.game.address, f.game.address) ||
                   (!strcmp(o.game.name, f.game.name) && (a[0] == 127 || !strncmp(o.game.address, "127.", 4)));
        });
        if (same == found.end())
            found.push_back(f);
        else {
            same->at = now;
            same->game.players = f.game.players;
        }
    }
    found.erase(std::remove_if(found.begin(), found.end(), [&](const Found &f) { return now - f.at > 3000; }),
                found.end());
    for (const Found &f : found)
        if (n < 6) out[n++] = f.game;
    return n;
}

const char *net_text(void) { return ended.empty() ? text.c_str() : ended.c_str(); }

const char *net_address(void) { return where.c_str(); }

const char *net_ended(void) { return ended.empty() ? nullptr : ended.c_str(); }

int net_on(void) { return on; }

int net_booting(void) { return booting; }

int net_open(const NetOptions *o, const char *data_dir) {
    Reset();
    const bool wait = o->players == 0;
    opt = *o;
    if (wait) opt.players = 4;
    begin = !wait;
    opt.players = std::clamp(opt.players, 2, 4);
    opt.people = std::clamp(opt.people, 1, 2);
    delayFrames = std::clamp(opt.delay, 0, 6);
    joinPort = opt.port ? opt.port : NET_PORT;
    if (!opt.hosting && opt.address) UdpSocket::Split(opt.address, joinHost, joinPort);
    rnd = static_cast<uint32_t>(NowMs());
    content = Content(data_dir);
    ownName = NameOf(opt.name);
    std::string error;
    if (!sock.Open(opt.hosting ? joinPort : 0, error)) {
        ended = error;
        return 0;
    }
    if (opt.hosting) {
        char cfg[kMostConfig];
        const size_t n = dos_get_file("SJ.CFG", cfg, sizeof cfg);
        config.assign(cfg, n);
        agreed = cheats;
        const uint32_t ip = port::portmap::detail::LocalIp();
        if (ip)
            where = "On this network: " + port::portmap::Ip(ip) +
                    (joinPort == NET_PORT ? "" : ":" + std::to_string(joinPort));
        if (opt.forward)
            forwarding = std::async(std::launch::async, [p = joinPort] { return port::portmap::Open(p, 4000); });
    } else if (joinHost.empty()) {
        searching = true;
    } else if (!UdpSocket::Resolve(joinHost, joinPort, hostAddress, error)) {
        ended = error;
        return 0;
    } else
        hostKnown = true;
    return 1;
}

int net_waiting(void) {
    const uint64_t now = NowMs();
    Receive();
    if (!ended.empty()) return -1;
    if (on) return 1;
    if (opt.hosting) {
        if (forwarding.valid() && forwarding.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            forward = forwarding.get();
            forwardKnown = true;
            where += forward.ok
                         ? (where.empty() ? "" : "\n") + std::string("Over the internet: ") + forward.external
                         : "\nOver the internet: open UDP port " + std::to_string(joinPort) + " in your router";
            fprintf(stderr, "[online] router: %s\n", forward.ok ? forward.external.c_str() : forward.why.c_str());
        }
        links.erase(
            std::remove_if(links.begin(), links.end(), [&](const Link &l) { return now - l.lastHeard > 5000; }),
            links.end());
        text = "Waiting for players: " + std::to_string(Here()) + " of " + std::to_string(opt.players) + " here.";
        if ((begin && (Here() == opt.players || startNow)) && !links.empty()) {
            agreed = cheats | static_cast<uint32_t>(minigame_online) << 21;
            machines = 1;
            local = 0;
            people[0] = opt.people;
            for (Link &l : links) {
                l.machine = machines;
                people[machines++] = l.people;
            }
            for (Link &l : links) SendTo(l.address, StartFor(l.machine));
            Begin();
            return 1;
        }
        return 0;
    }
    if (now - helloAt >= 250) {
        Writer w(kHello);
        w.U16(kProtocol);
        w.U32(content);
        w.U8(static_cast<unsigned>(opt.people));
        w.Text(ownName);
        helloAt = now;
        if (searching) {
            NetAddress all;
            std::string e;
            for (const char *a : {"255.255.255.255", "127.0.0.1"})
                if (UdpSocket::Resolve(a, joinPort, all, e, true)) sock.Broadcast(all, w.out.data(), w.out.size());
        } else if (hostKnown)
            SendTo(hostAddress, w.out);
    }
    if (links.empty())
        text = searching ? "Looking for a match on this network..." : "Calling " + joinHost + "...";
    else if (now - links[0].lastHeard > 5000) {
        links.clear();
        searching = joinHost.empty();
    }
    return 0;
}

int net_ready(void) {
    if (!ended.empty()) return 1;
    Receive();
    const uint64_t now = NowMs();
    for (Link &l : links)
        if (!l.gone && now - l.lastHeard > (l.started ? 6000u : 20000u))
            Gone(l, opt.hosting ? "Lost the connection to a player." : "Lost the connection to the host.");
    if (booting) return 1;
    if (opt.hosting)
        for (Link &l : links)
            if (!l.started && !l.gone && now - l.greeted > 100) {
                SendTo(l.address, StartFor(l.machine));
                l.greeted = now;
            }
    for (int m = 0; m < machines; m++)
        if (left[m])
            while (upTo[m] < frame + static_cast<uint64_t>(delayFrames) + 1) {
                inputs[m][upTo[m] % kInputs] = {};
                upTo[m]++;
            }
    Compare();
    if (!ended.empty()) return 1;
    if (frame >= Slowest() + kMostAhead) {
        waits++;
        SendAllInputs();
        return 0;
    }
    // (once a second: this machine ahead of the others in time gives some of it back)
    if (frame && frame != waitedAt && (waitTicks || frame % 60 == 0)) {
        double lead = 0;
        for (const Link &l : links)
            if (!l.gone && l.frame < frame)
                lead = std::max(lead, std::min((l.ahead - l.theirAhead) / 2, static_cast<double>(frame - l.frame)));
        const int available = static_cast<int>(std::min(lead, 8.0));
        waitTicks = frame % 60 == 0 ? available : std::min(waitTicks, available);
        if (waitTicks > 0) {
            --waitTicks;
            waitedAt = frame;
            waits++;
            SendAllInputs();
            return 0;
        }
    }
    return 1;
}

void net_frame(const uint16_t raw[2]) {
    if (!ended.empty()) { // (over: this machine's players play on alone)
        uint16_t r[NPADS] = {};
        int n = 0;
        InputFrame in;
        for (int m = 0; m < machines; m++)
            for (int p = 0; p < people[m]; p++) r[n++] = m == local ? raw[p] : 0;
        input_from_raw(r, n, &in);
        input_frame(&in);
        return;
    }
    if (booting) {
        int n = 0;
        for (int m = 0; m < machines; m++) n += people[m];
        InputFrame in;
        if (!input_boot(&in, n)) {
            input_frame(&in);
            return;
        } // (to Select Team, the same way everywhere)
        booting = false;
        snap_reset();
        input_raw_reset();
        frame = confirmed = 0;
        fprintf(stderr, "[online] ready, state %08x\n", snap_hash());
        for (int m = 0; m < machines; m++) {
            upTo[m] = std::max<uint64_t>(upTo[m], 0);
        }
        for (int d = 0; d < delayFrames; d++) inputs[local][d] = {};
        for (Link &l : links) l.lastHeard = NowMs();
    }
    for (int p = 0; p < people[local]; p++)
        inputs[local][(frame + static_cast<uint64_t>(delayFrames)) % kInputs][p] = raw[p];
    upTo[local] = frame + static_cast<uint64_t>(delayFrames) + 1;
    for (Link &l : links)
        l.ahead = l.ahead * 0.95 + (static_cast<double>(frame) - static_cast<double>(l.frame)) * 0.05;
    SendAllInputs();
    Flush();
    // The first frame run with a wrong guess: back to it, and on to here again, unseen and unheard
    uint64_t wrong = frame;
    for (int m = 0; m < machines; m++)
        if (m != local)
            for (uint64_t at = confirmed; at < std::min(upTo[m], wrong); at++)
                if (kept[at % kept.size()].used[m] != inputs[m][at % kInputs]) {
                    wrong = at;
                    break;
                }
    if (wrong < frame) {
        if (!snap_back(wrong)) rt_fatal("no snapshot to go back to");
        for (uint64_t at = wrong; at < frame; at++) {
            if (at != wrong) Take(at);
            Compose(at);
            game_step();
            Quiet();
        }
        secondCount++;
        secondDeepest = std::max(secondDeepest, static_cast<int>(frame - wrong));
        totalBack++;
        totalAgain += frame - wrong;
    }
    const uint64_t now = NowMs();
    if (now - secondAt >= 1000) {
        rollbacks = secondCount;
        deepest = secondDeepest;
        secondCount = secondDeepest = 0;
        secondAt = now;
    }
    Take(frame);
    // Every frame before `confirmed` has everybody's real controls, so the state at it is final
    confirmed = std::min(Slowest(), frame);
    for (uint64_t at = lastHashFrame + kHashEvery; at <= confirmed; at += kHashEvery) {
        lastHash = kept[at % kept.size()].hash;
        lastHashFrame = at;
        ourHashes[at] = lastHash;
    }
    Compose(frame);
    frame++;
}

int net_final(void) { return !on || !ended.empty() || confirmed + 1 >= frame; }

void net_stats(int *ping, int *r, int *d) {
    double p = -1;
    for (const Link &l : links)
        if (!l.gone) p = std::max(p, l.ping + l.farthest);
    *ping = static_cast<int>(p);
    *r = rollbacks;
    *d = deepest;
}

uint32_t net_last_hash(uint32_t *f) {
    *f = static_cast<uint32_t>(lastHashFrame);
    return lastHash;
}

void net_close(void) {
    if (on || !links.empty()) {
        Writer w(kBye);
        for (int i = 0; i < 3; i++)
            for (Link &l : links)
                if (!l.gone) sock.Send(l.address, w.out.data(), w.out.size());
        if (on)
            fprintf(stderr, "[online] %llu frames, %llu rollbacks, %llu frames run again, %llu waits\n",
                    static_cast<unsigned long long>(frame), static_cast<unsigned long long>(totalBack),
                    static_cast<unsigned long long>(totalAgain), static_cast<unsigned long long>(waits));
    }
    if (forwarding.valid()) forward = forwarding.get();
    if (forward.made) port::portmap::Close(forward);
    Reset();
    rt_cfg.virtual_files = 0;
}
}
