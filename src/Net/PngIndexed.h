/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : PngIndexed.h
 *  Module : An 8-bit indexed PNG written row by row to a sink,
 *           with no buffer for the image: stored (uncompressed)
 *           zlib blocks, one IDAT chunk a row. For the HTTP API's
 *           screenshot. The CoCo3 emulator's png_indexed.h.
 * ============================================================
*/

#pragma once
#include <cstddef>
#include <cstdint>

// CRC-32 (IEEE), bitwise, no table (nothing to keep in RAM). Start with crc 0.
inline uint32_t dbgCrc32(uint32_t crc, const uint8_t* p, size_t n)
{
    crc = ~crc;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

// Adler-32. Start with a = 1.
inline uint32_t dbgAdler32(uint32_t a, const uint8_t* p, size_t n)
{
    uint32_t s1 = a & 0xFFFF, s2 = a >> 16;
    for (size_t i = 0; i < n; i++) {
        s1 = (s1 + p[i]) % 65521;
        s2 = (s2 + s1) % 65521;
    }
    return (s2 << 16) | s1;
}

using PngSink = bool (*)(void* ctx, const uint8_t* p, size_t n);

// The whole file, for Content-Length. w in 1..65534 (a row is one stored block), h >= 1,
// colors in 1..256; 0 for anything else.
inline size_t pngIndexedSize(uint16_t w, uint16_t h, uint16_t colors)
{
    if (w == 0 || w > 65534 || h == 0 || colors == 0 || colors > 256) return 0;
    // signature, IHDR, PLTE, rows (chunk 12 + stored block header 5 + filter + pixels),
    // the zlib header in the first row, the Adler chunk, IEND
    return 8 + 25 + (12 + 3 * size_t(colors)) + size_t(h) * (12 + 5 + 1 + w) + 2 + (12 + 4) + 12;
}

class PngIndexed {
public:
    bool begin(uint16_t w, uint16_t h, const uint8_t (*rgb)[3], uint16_t colors, PngSink sink, void* ctx)
    {
        if (!pngIndexedSize(w, h, colors) || !rgb || !sink) return false;
        w_ = w;
        h_ = h;
        y_ = 0;
        adler_ = 1;
        sink_ = sink;
        ctx_ = ctx;
        failed_ = false;
        static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        put(sig, 8);
        const uint8_t ihdr[13] = {0, 0, uint8_t(w >> 8), uint8_t(w), 0, 0, uint8_t(h >> 8), uint8_t(h),
                                  8,      // bit depth
                                  3,      // indexed colour
                                  0, 0, 0};
        chunk("IHDR", ihdr, 13);
        // Only the colours given (3 bytes each: 192 B for 64), straight from rgb, which is
        // already packed RGB: no copy on the caller's stack (httpd's is 4 KB).
        chunk("PLTE", &rgb[0][0], size_t(colors) * 3);
        return !failed_;
    }

    // w indexes, filter type 0, each below the colours given to begin.
    bool row(const uint8_t* idx)
    {
        if (!sink_ || failed_ || y_ >= h_) return false;
        const uint32_t len = uint32_t(w_) + 1;        // filter byte + pixels
        const bool first = y_ == 0;
        const uint32_t dataLen = (first ? 2 : 0) + 5 + len;
        uint8_t hdr[8 + 2 + 5 + 1];
        size_t n = 0;
        lenType(hdr, dataLen, "IDAT");
        n = 8;
        if (first) {
            hdr[n++] = 0x78;    // zlib: deflate, 32 KB window
            hdr[n++] = 0x01;    // no preset dictionary, fastest
        }
        hdr[n++] = y_ + 1 == h_ ? 1 : 0;              // BFINAL on the last block, BTYPE 00 (stored)
        hdr[n++] = uint8_t(len);
        hdr[n++] = uint8_t(len >> 8);
        hdr[n++] = uint8_t(~len);
        hdr[n++] = uint8_t(~len >> 8);
        const uint8_t filter = 0;
        uint32_t crc = dbgCrc32(0, hdr + 4, n - 4);
        crc = dbgCrc32(crc, &filter, 1);
        crc = dbgCrc32(crc, idx, w_);
        adler_ = dbgAdler32(adler_, &filter, 1);
        adler_ = dbgAdler32(adler_, idx, w_);
        put(hdr, n);
        put(&filter, 1);
        put(idx, w_);
        putBe(crc);
        y_++;
        return !failed_;
    }

    // After h rows: the Adler32 of the raw data, then IEND.
    bool end()
    {
        if (!sink_ || failed_ || y_ != h_) return false;
        const uint8_t ad[4] = {uint8_t(adler_ >> 24), uint8_t(adler_ >> 16), uint8_t(adler_ >> 8), uint8_t(adler_)};
        chunk("IDAT", ad, 4);
        chunk("IEND", nullptr, 0);
        sink_ = nullptr;
        return !failed_;
    }

private:
    static void lenType(uint8_t* o, uint32_t len, const char* type)
    {
        o[0] = uint8_t(len >> 24);
        o[1] = uint8_t(len >> 16);
        o[2] = uint8_t(len >> 8);
        o[3] = uint8_t(len);
        for (int i = 0; i < 4; i++) o[4 + i] = uint8_t(type[i]);
    }

    void put(const uint8_t* p, size_t n)
    {
        if (n && !failed_ && !sink_(ctx_, p, n)) failed_ = true;
    }

    void putBe(uint32_t v)
    {
        const uint8_t b[4] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
        put(b, 4);
    }

    void chunk(const char* type, const uint8_t* data, size_t n)
    {
        uint8_t hdr[8];
        lenType(hdr, uint32_t(n), type);
        put(hdr, 8);
        put(data, n);
        putBe(dbgCrc32(dbgCrc32(0, hdr + 4, 4), data, n));
    }

    PngSink sink_ = nullptr;
    void* ctx_ = nullptr;
    uint16_t w_ = 0, h_ = 0, y_ = 0;
    uint32_t adler_ = 1;
    bool failed_ = false;
};
