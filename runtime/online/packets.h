// SPDX-License-Identifier: GPL-3.0-only
// What the machines send each other: "SJNP", a kind, then numbers (lowest byte first) and texts. From cps2recomp's
// port/netplay.cpp, Copyright (C) 2026 Tommy McLeroy.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

constexpr uint8_t kMagic[4] = {'S', 'J', 'N', 'P'};

enum Kind : uint8_t { kHello = 1, kWelcome, kRefuse, kStart, kControls, kBye, kFind, kFound };

struct Writer {
    std::vector<uint8_t> out;

    explicit Writer(Kind kind) {
        out.assign(kMagic, kMagic + 4);
        out.push_back(kind);
    }

    void U8(unsigned v) { out.push_back(static_cast<uint8_t>(v)); }

    void U16(unsigned v) {
        U8(v);
        U8(v >> 8);
    }

    void U32(uint32_t v) {
        U16(v & 0xffff);
        U16(v >> 16);
    }

    void Text(const std::string &s) {
        U16(static_cast<unsigned>(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    }
};

struct Reader {
    const uint8_t *at, *end;
    bool ok = true;

    Reader(const uint8_t *data, size_t size) : at(data + 5), end(data + size) {}

    unsigned U8() {
        if (at >= end) {
            ok = false;
            return 0;
        }
        return *at++;
    }

    unsigned U16() {
        const unsigned a = U8();
        return a | U8() << 8;
    }

    uint32_t U32() {
        const uint32_t a = U16();
        return a | static_cast<uint32_t>(U16()) << 16;
    }

    std::string Text() {
        const size_t n = U16();
        if (n > static_cast<size_t>(end - at)) {
            ok = false;
            return "";
        }
        std::string s(at, at + n);
        at += n;
        return s;
    }
};

inline std::string Printable(const std::string &t) {
    std::string o;
    for (char c : t)
        if (c >= 32 && c < 127 && o.size() < 200) o += c;
    return o;
}
