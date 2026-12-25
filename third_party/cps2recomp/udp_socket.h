// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp (port/netplay.h and port/netplay.cpp, unchanged but for being on their own).
#pragma once
#include <array>
#include <cstdint>
#include <string>
namespace port {
// A UDP socket, IPv6 and IPv4 both; the other side's address
struct NetAddress {
    std::array<uint8_t, 128> storage{}; // (a sockaddr_storage)
    int length = 0;
    // (an IPv4 address: as IPv4 too, for a socket that has no IPv6)
    std::array<uint8_t, 16> four{};
    bool hasFour = false;
    bool operator==(const NetAddress &other) const {
        return length == other.length && storage == other.storage;
    }
};
class UdpSocket {
public:
    UdpSocket() = default;
    UdpSocket(UdpSocket &&o) noexcept { *this = static_cast<UdpSocket &&>(o); } // (added for Space Jam)
    UdpSocket &operator=(UdpSocket &&o) noexcept { Shut(); handle = o.handle; six = o.six; o.handle = -1; sendRefusedSaid = false; return *this; }
    void Shut();
    ~UdpSocket();
    bool Open(int port, std::string &error); // (0: any port)
    int LocalPort() const; // (the port it was given)
    static bool Resolve(const std::string &host, int port, NetAddress &address, std::string &error, bool fourOnly = false);
    // "ADDRESS", "ADDRESS:PORT", an IPv6 address, or "[IPv6]:PORT": the address and the port (`port` unless said)
    static void Split(const std::string &text, std::string &host, int &port);
    void Send(const NetAddress &to, const uint8_t *data, size_t size);
    void Broadcast(const NetAddress &to, const uint8_t *data, size_t size); // (added for Space Jam: to a whole network)
    // A packet that has come (its size), or -1 for none yet
    int Receive(uint8_t *data, size_t size, NetAddress &from);
    bool Six() const { return six; }
    // (a name for the log: the first send the system refused is said, with why)
    const char *name = "the game's";

private:
    intptr_t handle = -1;
    bool six = false; // (IPv6, and IPv4 through it)
    bool sendRefusedSaid = false;
};

}
