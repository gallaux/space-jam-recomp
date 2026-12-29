#include "code.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "net.h"

enum { SHORT = 7, LONG = 10, BITS = 5, ADDRESS_BITS = 32, PORT_BITS = 16 };

static const char letters[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; /* without I, L, O and U, easily misread */

/* The digits that are left over find most typing mistakes. The number is also mixed up, so that two similar addresses
 * do not look the same. */
static uint64_t check_of(uint64_t value, int bits) {
    return (value * 0x9e3779b97f4a7c15u >> 40) & ((1u << bits) - 1);
}

#define MIX 0x5a17c93e60d5u

int code_of_address(const char *address, char *code, size_t size) {
    unsigned a, b, c, d, port = NET_PORT;
    uint64_t value;
    int length, bits, i, at = 0;
    if (sscanf(address, "%u.%u.%u.%u:%u", &a, &b, &c, &d, &port) < 4 || (a | b | c | d) > 255 || !port ||
        port > 65535)
        return 0;
    value = (uint64_t)a << 24 | b << 16 | c << 8 | d;
    length = port == NET_PORT ? SHORT : LONG;
    bits = ADDRESS_BITS + (length == LONG ? PORT_BITS : 0);
    if (length == LONG) value = value << PORT_BITS | port;
    value ^= MIX & ((1ull << bits) - 1);
    value |= check_of(value, length * BITS - bits) << bits;
    if (size < (size_t)length + 2) return 0;
    for (i = 0; i < length; i++) {
        if (i == (length + 1) / 2) code[at++] = '-';
        code[at++] = letters[value >> (length - 1 - i) * BITS & 31];
    }
    code[at] = 0;
    return 1;
}

static int digit_of(char c) {
    const char *at;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == 'O') c = '0';
    if (c == 'I' || c == 'L') c = '1';
    at = c ? strchr(letters, c) : NULL;
    return at ? (int)(at - letters) : -1;
}

int address_of_code(const char *code, char *address, size_t size) {
    uint64_t value = 0;
    unsigned port = NET_PORT;
    int length = 0, bits;
    for (; *code; code++) {
        const int digit = digit_of(*code);
        if (*code == '-' || *code == ' ') continue;
        if (digit < 0 || ++length > LONG) return 0;
        value = value << BITS | (uint64_t)digit;
    }
    if (length != SHORT && length != LONG) return 0;
    bits = ADDRESS_BITS + (length == LONG ? PORT_BITS : 0);
    if (value >> bits != check_of(value & ((1ull << bits) - 1), length * BITS - bits)) return 0;
    value = (value & ((1ull << bits) - 1)) ^ (MIX & ((1ull << bits) - 1));
    if (length == LONG) {
        port = (unsigned)(value & 0xffff);
        value >>= PORT_BITS;
    }
    snprintf(address, size, "%u.%u.%u.%u:%u", (unsigned)(value >> 24 & 255), (unsigned)(value >> 16 & 255),
             (unsigned)(value >> 8 & 255), (unsigned)(value & 255), port);
    return port > 0;
}
