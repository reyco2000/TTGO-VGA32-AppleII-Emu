/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : DebugLogic.h
 *  Module : The part of the HTTP debug API that knows nothing of
 *           the board: number, hex and form parsing, the JSON
 *           writer, the request slot between the cores, the
 *           network.cfg dump, the send guard, the 6502 registers
 *           and the USB HID key table. DebugServer.cpp is built
 *           on it; tests/host/debuglogic_test.cpp runs it. The
 *           generic parts are the CoCo3 emulator's debug_logic.h.
 * ============================================================
*/

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "NetConfig.h"

// "123" or "0x7B" (any case of x), the whole string, no sign, no overflow.
inline bool dbgParseU32(const char* s, uint32_t* out)
{
    if (!s || !*s) return false;
    unsigned base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
        if (!*s) return false;
    }
    uint64_t v = 0;
    for (; *s; s++) {
        unsigned d;
        if (*s >= '0' && *s <= '9') d = unsigned(*s - '0');
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = unsigned(*s - 'a') + 10;
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = unsigned(*s - 'A') + 10;
        else return false;
        v = v * base + d;
        if (v > 0xFFFFFFFFull) return false;
    }
    *out = uint32_t(v);
    return true;
}

namespace dbg_detail {
inline int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace dbg_detail

// Hex text to bytes: the count, or -1 for an odd length, a bad character, or more than cap bytes.
inline int dbgHexDecode(const char* s, uint8_t* out, size_t cap)
{
    if (!s) return -1;
    const size_t n = strlen(s);
    if (n & 1 || n / 2 > cap || n / 2 > 0x7FFFFFFF) return -1;
    for (size_t i = 0; i < n; i += 2) {
        const int h = dbg_detail::hexVal(s[i]), l = dbg_detail::hexVal(s[i + 1]);
        if (h < 0 || l < 0) return -1;
        out[i / 2] = uint8_t(h << 4 | l);
    }
    return int(n / 2);
}

// Lowercase hex and a NUL. Returns the characters written (no more than cap - 1, whole bytes).
inline size_t dbgHexEncode(const uint8_t* in, size_t n, char* out, size_t cap)
{
    if (cap == 0) return 0;
    static const char d[] = "0123456789abcdef";
    size_t w = 0;
    for (size_t i = 0; i < n && w + 2 < cap; i++) {
        out[w++] = d[in[i] >> 4];
        out[w++] = d[in[i] & 15];
    }
    out[w] = 0;
    return w;
}

// %XX and '+' (a space) decoded, NUL-terminated. Returns the length, or SIZE_MAX for a bad %
// or when out (cap with the NUL) is too small.
inline size_t dbgUrlDecode(const char* in, size_t n, char* out, size_t cap)
{
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        char c = in[i];
        if (c == '%') {
            if (i + 2 >= n) return SIZE_MAX;
            const int h = dbg_detail::hexVal(in[i + 1]), l = dbg_detail::hexVal(in[i + 2]);
            if (h < 0 || l < 0 || (h | l) == 0) return SIZE_MAX;   // %00 would cut the string
            c = char(h << 4 | l);
            i += 2;
        } else if (c == '+') {
            c = ' ';
        }
        if (w + 1 >= cap) return SIZE_MAX;
        out[w++] = c;
    }
    if (w >= cap) return SIZE_MAX;
    out[w] = 0;
    return w;
}

// "a=1&b=2": the decoded value of key. False if the key is absent, or its value is bad or
// does not fit in out. A key with no = has an empty value.
inline bool dbgFormValue(const char* form, const char* key, char* out, size_t cap)
{
    if (!form || !key || !*key) return false;
    const size_t kl = strlen(key);
    while (*form) {
        const char* end = strchr(form, '&');
        const size_t len = end ? size_t(end - form) : strlen(form);
        if (len >= kl && memcmp(form, key, kl) == 0 && (len == kl || form[kl] == '=')) {
            const char* v = form + (len == kl ? len : kl + 1);
            return dbgUrlDecode(v, size_t(form + len - v), out, cap) != SIZE_MAX;
        }
        form += len + (end ? 1 : 0);
    }
    return false;
}

// key is in form, with a value or none ("hard" in "x=1&hard").
inline bool dbgFormHas(const char* form, const char* key)
{
    if (!form || !key || !*key) return false;
    const size_t kl = strlen(key);
    while (*form) {
        const char* end = strchr(form, '&');
        const size_t len = end ? size_t(end - form) : strlen(form);
        if (len >= kl && memcmp(form, key, kl) == 0 && (len == kl || form[kl] == '=')) return true;
        form += len + (end ? 1 : 0);
    }
    return false;
}

// A request's arguments: the form body first, then the query string, as TTGO's WebServer
// arg() sees them both. Either may be null.
enum class DbgArg : uint8_t { Absent, Ok, Bad };
struct DbgArgs {
    const char* body;
    const char* query;

    // Bad: there, but not URL-decodable into out (cap with the NUL).
    DbgArg get(const char* key, char* out, size_t cap) const
    {
        const char* f = dbgFormHas(body, key) ? body : dbgFormHas(query, key) ? query : nullptr;
        if (!f) return DbgArg::Absent;
        return dbgFormValue(f, key, out, cap) ? DbgArg::Ok : DbgArg::Bad;
    }
    bool has(const char* key) const { return dbgFormHas(body, key) || dbgFormHas(query, key); }
    // A number (dbgParseU32); *out is left alone when Absent or Bad.
    DbgArg u32(const char* key, uint32_t* out) const
    {
        char t[16];
        const DbgArg a = get(key, t, sizeof t);
        if (a != DbgArg::Ok) return a;
        return dbgParseU32(t, out) ? DbgArg::Ok : DbgArg::Bad;
    }
    // "1" or "true", as TTGO's resume= and hard=.
    bool flag(const char* key) const
    {
        char t[8];
        return get(key, t, sizeof t) == DbgArg::Ok && (strcmp(t, "1") == 0 || strcmp(t, "true") == 0);
    }
};

// One memory transfer on the API: at most this many bytes.
constexpr uint32_t kDbgMaxXfer = 4096;

// 1 <= len <= kDbgMaxXfer and addr + len <= limit, computed so that it cannot wrap.
inline bool dbgMemRange(uint32_t addr, uint32_t len, uint32_t limit)
{
    return len >= 1 && len <= kDbgMaxXfer && uint64_t(addr) + len <= limit;
}

// JSON into a fixed buffer, never allocating. Once a write does not fit, ok() is false and
// nothing more is written; the text is always NUL-terminated.
class DbgJson {
public:
    DbgJson(char* buf, size_t cap) : buf_(buf), cap_(cap)
    {
        if (cap_) buf_[0] = 0;
        else ok_ = false;
    }

    DbgJson& key(const char* k)
    {
        comma();
        str(k);
        ch(':');
        need_ = false;
        return *this;
    }
    DbgJson& u(uint32_t v) { return num("%u", v); }
    DbgJson& i(int32_t v) { return num("%d", v); }
    DbgJson& u64(uint64_t v) { return num("%llu", (unsigned long long)v); }
    DbgJson& b(bool v) { return value(v ? "true" : "false"); }
    DbgJson& s(const char* v)
    {
        comma();
        str(v);
        need_ = true;
        return *this;
    }
    DbgJson& raw(const char* v) { return value(v); }
    DbgJson& open(char c)
    {
        comma();
        ch(c);
        need_ = false;
        return *this;
    }
    DbgJson& close(char c)
    {
        ch(c);
        need_ = true;
        return *this;
    }

    bool ok() const { return ok_; }
    const char* c_str() const { return buf_; }
    size_t size() const { return len_; }

private:
    void ch(char c)
    {
        if (!ok_) return;
        if (len_ + 1 >= cap_) {
            ok_ = false;
            return;
        }
        buf_[len_++] = c;
        buf_[len_] = 0;
    }
    void text(const char* t)
    {
        while (*t && ok_) ch(*t++);
    }
    void comma()
    {
        if (need_) ch(',');
    }
    DbgJson& value(const char* t)
    {
        comma();
        text(t);
        need_ = true;
        return *this;
    }
    template <class V> DbgJson& num(const char* fmt, V v)
    {
        char t[24];
        snprintf(t, sizeof t, fmt, v);
        return value(t);
    }
    void str(const char* v)
    {
        ch('"');
        for (; *v && ok_; v++) {
            const unsigned char c = (unsigned char)*v;
            if (c == '"' || c == '\\') {
                ch('\\');
                ch(char(c));
            } else if (c == '\n') {
                text("\\n");
            } else if (c == '\r') {
                text("\\r");
            } else if (c == '\t') {
                text("\\t");
            } else if (c < 0x20 || c >= 0x80) {
                // not known to be UTF-8 (a file name): Latin-1 as the code point
                char t[8];
                snprintf(t, sizeof t, "\\u%04x", c);
                text(t);
            } else {
                ch(char(c));
            }
        }
        ch('"');
    }

    char* buf_;
    size_t cap_;
    size_t len_ = 0;
    bool ok_ = true;
    bool need_ = false;     // a value or a closed container was written: a comma comes first
};

// One request at a time from the HTTP task (core 1) to the emulation task (core 0), run
// between frames and while the menu waits for a key. Empty -> Pending (submit) -> Taken (service) -> Done -> Empty (release). cancel()
// on a timeout withdraws a Pending request; once Taken, fn runs and core 0 must wait for done().
class DbgSlot {
public:
    using Fn = void (*)(void* ctx);

    bool submit(Fn fn, void* ctx)
    {
        // Filling is private: the winner owns fn_ and ctx_ until it publishes Pending.
        uint8_t e = Empty;
        if (!st_.compare_exchange_strong(e, Filling, std::memory_order_acq_rel)) return false;
        fn_ = fn;
        ctx_ = ctx;
        st_.store(Pending, std::memory_order_release);
        return true;
    }
    bool service()
    {
        // A plain load first: the emulation task calls this every frame, and most frames
        // there is nothing.
        if (st_.load(std::memory_order_relaxed) != Pending) return false;
        uint8_t e = Pending;
        if (!st_.compare_exchange_strong(e, Taken, std::memory_order_acq_rel)) return false;
        fn_(ctx_);
        st_.store(Done, std::memory_order_release);
        return true;
    }
    bool done() const { return st_.load(std::memory_order_acquire) == Done; }
    void release()
    {
        uint8_t e = Done;
        st_.compare_exchange_strong(e, Empty, std::memory_order_acq_rel);
    }
    bool cancel()
    {
        uint8_t e = Pending;
        return st_.compare_exchange_strong(e, Empty, std::memory_order_acq_rel);
    }

private:
    enum : uint8_t { Empty, Pending, Taken, Done, Filling };
    std::atomic<uint8_t> st_{Empty};
    Fn fn_ = nullptr;
    void* ctx_ = nullptr;
};


// --- network.cfg (/api/nvram) --------------------------------------------------------------
// Every "key=value" line of the file as a JSON string pair, the key in lower case, the last
// line of a key only (as the file is read), blanks around both trimmed. password is never
// sent: "set" or "". Lines with no =, an empty key or one starting with # are skipped.
inline void dbgCfgJson(const char* text, DbgJson& j)
{
    j.open('{');
    auto blank = [](char c) { return c == ' ' || c == '\t'; };
    // The key of the line at t (length len): its start and length, or false.
    auto keyOf = [&](const char* t, size_t len, const char** k, size_t* kl, const char** v, size_t* vl) {
        const char* eq = static_cast<const char*>(memchr(t, '=', len));
        if (!eq) return false;
        const char* ks = t;
        const char* ke = eq;
        while (ks < ke && blank(*ks)) ks++;
        while (ke > ks && blank(ke[-1])) ke--;
        if (ks == ke || *ks == '#') return false;
        const char* vs = eq + 1;
        const char* ve = t + len;
        while (vs < ve && blank(*vs)) vs++;
        while (ve > vs && blank(ve[-1])) ve--;
        *k = ks;
        *kl = size_t(ke - ks);
        *v = vs;
        *vl = size_t(ve - vs);
        return true;
    };
    auto sameKey = [](const char* a, const char* b, size_t n) {
        for (size_t i = 0; i < n; i++) {
            const char x = a[i] >= 'A' && a[i] <= 'Z' ? char(a[i] + 32) : a[i];
            const char y = b[i] >= 'A' && b[i] <= 'Z' ? char(b[i] + 32) : b[i];
            if (x != y) return false;
        }
        return true;
    };
    for (const char* t = text; t && *t;) {
        const char* next;
        const size_t len = netcfg_detail::lineAt(t, &next);
        const char *k, *v;
        size_t kl, vl;
        if (keyOf(t, len, &k, &kl, &v, &vl)) {
            bool later = false;
            for (const char* u = next; *u && !later;) {
                const char* n2;
                const size_t l2 = netcfg_detail::lineAt(u, &n2);
                const char *k2, *v2;
                size_t kl2, vl2;
                later = keyOf(u, l2, &k2, &kl2, &v2, &vl2) && kl2 == kl && sameKey(k, k2, kl);
                u = n2;
            }
            if (!later) {
                char key[24], val[72];
                if (kl < sizeof key) {
                    for (size_t i = 0; i < kl; i++) key[i] = k[i] >= 'A' && k[i] <= 'Z' ? char(k[i] + 32) : k[i];
                    key[kl] = 0;
                    if (strcmp(key, "password") == 0) {
                        j.key(key).s(vl ? "set" : "");
                    } else {
                        // a value past val is cut: network.cfg's are at most 63 bytes
                        const size_t n = vl < sizeof val ? vl : sizeof val - 1;
                        memcpy(val, v, n);
                        val[n] = 0;
                        j.key(key).s(val);
                    }
                }
            }
        }
        t = next;
    }
    j.close('}');
}

// --- The screenshot's send -------------------------------------------------------------
// One stream's bounds: each send's result (onSend) and, between pieces, the stream as a
// whole (live: the time it may take, and the server still up). A timeout is retried at most
// maxTimeouts times in a row, progress starting the count again; any other error, or 0 (the
// peer gone), fails it. Once failed it stays failed, so a stalled client or a WiFi drop can
// hold the server's one task, and the pause, only so long.
class DbgSendGuard {
public:
    enum class Act : uint8_t { Sent, Retry, Fail };

    DbgSendGuard(uint32_t startMs, uint32_t limitMs, int maxTimeouts)
        : start_(startMs), limit_(limitMs), maxTimeouts_(maxTimeouts)
    {
    }

    // r: what the send returned, bytes when > 0; timeout: it was the socket's send timeout.
    Act onSend(int r, bool timeout)
    {
        if (failed_) return Act::Fail;
        if (r > 0) {
            timeouts_ = 0;
            return Act::Sent;
        }
        if (timeout && timeouts_ < maxTimeouts_) {
            timeouts_++;
            return Act::Retry;
        }
        failed_ = true;
        return Act::Fail;
    }

    // Wrap-safe in millis().
    bool live(uint32_t nowMs, bool serverUp)
    {
        if (!serverUp || nowMs - start_ >= limit_) failed_ = true;
        return !failed_;
    }

    bool failed() const { return failed_; }

private:
    uint32_t start_, limit_;
    int maxTimeouts_;
    int timeouts_ = 0;
    bool failed_ = false;
};


// --- Registers (/api/registers) --------------------------------------------------------

// The 6502's registers as the API sees them. p is the status byte, NV-BDIZC.
struct DbgRegs6502 {
    uint8_t a = 0, x = 0, y = 0, s = 0, p = 0;
    uint16_t pc = 0;
};

// TTGO's key names where the 6502 has the register: a x y, s (also "sp") for the stack
// pointer, pc, and p (also "cc") for the status. A write is a mask of the keys given.
enum : uint8_t { kDbgRegA = 1, kDbgRegX = 2, kDbgRegY = 4, kDbgRegS = 8, kDbgRegPc = 16, kDbgRegP = 32 };
struct DbgRegWrite {
    uint8_t mask = 0;
    DbgRegs6502 v;
};

// The keys present in args. False, with *badKey, for a value that is not a number or does
// not fit its register. No key at all is mask 0.
inline bool dbgRegParse(const DbgArgs& args, DbgRegWrite* out, const char** badKey)
{
    struct Key { const char* key; uint8_t bit; uint32_t max; };
    static const Key keys[] = {
        {"a", kDbgRegA, 0xFF}, {"x", kDbgRegX, 0xFF}, {"y", kDbgRegY, 0xFF}, {"s", kDbgRegS, 0xFF},
        {"sp", kDbgRegS, 0xFF}, {"pc", kDbgRegPc, 0xFFFF}, {"p", kDbgRegP, 0xFF}, {"cc", kDbgRegP, 0xFF},
    };
    *out = DbgRegWrite{};
    for (const Key& k : keys) {
        uint32_t v = 0;
        const DbgArg a = args.u32(k.key, &v);
        if (a == DbgArg::Absent) continue;
        if (a == DbgArg::Bad || v > k.max) {
            *badKey = k.key;
            return false;
        }
        out->mask = uint8_t(out->mask | k.bit);
        switch (k.bit) {
        case kDbgRegA: out->v.a = uint8_t(v); break;
        case kDbgRegX: out->v.x = uint8_t(v); break;
        case kDbgRegY: out->v.y = uint8_t(v); break;
        case kDbgRegS: out->v.s = uint8_t(v); break;
        case kDbgRegPc: out->v.pc = uint16_t(v); break;
        default: out->v.p = uint8_t(v); break;
        }
    }
    return true;
}

inline void dbgRegApply(const DbgRegWrite& w, DbgRegs6502& r)
{
    if (w.mask & kDbgRegA) r.a = w.v.a;
    if (w.mask & kDbgRegX) r.x = w.v.x;
    if (w.mask & kDbgRegY) r.y = w.v.y;
    if (w.mask & kDbgRegS) r.s = w.v.s;
    if (w.mask & kDbgRegPc) r.pc = w.v.pc;
    if (w.mask & kDbgRegP) r.p = w.v.p;
}

// Numbers in decimal; the status's flags N V B D I Z C as 0/1; cpu; cycles since reset.
inline void dbgRegsJson(const DbgRegs6502& r, bool cmos, uint64_t cycles, DbgJson& j)
{
    j.open('{').key("a").u(r.a).key("x").u(r.x).key("y").u(r.y).key("s").u(r.s).key("sp").u(r.s);
    j.key("pc").u(r.pc).key("p").u(r.p);
    static const char* const kFlags[8] = {"N", "V", "-", "B", "D", "I", "Z", "C"};
    j.key("flags").open('{');
    for (int i = 0; i < 8; i++)
        if (i != 2) j.key(kFlags[i]).u((r.p >> (7 - i)) & 1u);
    j.close('}');
    j.key("cpu").s(cmos ? "65C02" : "6502").key("cycles").u64(cycles).close('}');
}

// --- Keys (/api/key) -------------------------------------------------------------------

// A USB HID keyboard usage, US layout, to the code the Apple's keyboard would latch (7-bit),
// or -1 for one the Apple has no code for. shift and ctrl as held; iie: the //e has lower
// case, the ][+ gets capitals as its keyboard gives them.
inline int dbgHidToApple(uint8_t hid, bool shift, bool ctrl, bool iie)
{
    int c = -1;
    if (hid >= 0x04 && hid <= 0x1D) {
        c = 'a' + (hid - 0x04);
        if (ctrl) return c & 0x1F;
        if (shift || !iie) c -= 'a' - 'A';
        return c;
    }
    if (hid >= 0x1E && hid <= 0x27) {
        static const char plain[] = "1234567890", shifted[] = "!@#$%^&*()";
        return shift ? shifted[hid - 0x1E] : plain[hid - 0x1E];
    }
    if (hid >= 0x59 && hid <= 0x61) return '1' + (hid - 0x59);    // keypad 1-9
    struct Map { uint8_t hid; char plain, shifted; };
    static const Map map[] = {
        {0x2C, ' ', ' '}, {0x2D, '-', '_'}, {0x2E, '=', '+'}, {0x2F, '[', '{'}, {0x30, ']', '}'},
        {0x31, '\\', '|'}, {0x33, ';', ':'}, {0x34, '\'', '"'}, {0x35, '`', '~'}, {0x36, ',', '<'},
        {0x37, '.', '>'}, {0x38, '/', '?'}, {0x54, '/', '/'}, {0x55, '*', '*'}, {0x56, '-', '-'},
        {0x57, '+', '+'}, {0x62, '0', '0'}, {0x63, '.', '.'},
    };
    for (const Map& m : map)
        if (m.hid == hid) return shift ? m.shifted : m.plain;
    switch (hid) {
    case 0x28: case 0x58: return 0x0D;     // Return, keypad Enter
    case 0x29: return 0x1B;                // Esc
    case 0x2A: return 0x08;                // Backspace
    case 0x2B: return 0x09;                // Tab
    case 0x4C: return 0x7F;                // Delete
    case 0x4F: return 0x15;                // right
    case 0x50: return 0x08;                // left
    case 0x51: return 0x0A;                // down
    case 0x52: return 0x0B;                // up
    default: return c;
    }
}
