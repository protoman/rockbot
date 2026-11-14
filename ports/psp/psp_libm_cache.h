#ifndef PSP_LIBM_CACHE_H
#define PSP_LIBM_CACHE_H

// An exact cache for pow(2, x) and log(x), for libxmp-lite on the PSP.
//
// The PSP's FPU does single precision only: every double operation is software, a pow() or log() takes about 80 us (libxmp-lite calls them
// for the period limits of every voice on every tick: about 1200 pow and 350 log calls per second of music, 12 % of the CPU, measured with
// music_bench.txt, see psp_music.cpp). The answers repeat, so they are remembered: the value of a hit is the value the real function
// returned the first time for exactly the same argument bits, so the result of the program does not change by one bit.
//
// ports/psp links with -Wl,--wrap=pow -Wl,--wrap=log (CMakeLists.txt): every call to pow/log, in libxmp-lite and in the game, comes
// to __wrap_pow/__wrap_log (psp_libm_cache.cpp). Only pow with the base 2.0 is cached, other bases go straight to the real one. The audio
// thread and the main thread may both come here without a lock: an entry is five words, the last one a check word over the other four,
// so a torn entry (one thread was interrupted half way through writing it) is a miss and not a wrong answer.
//
// Pure integer code on the argument bits (no double comparisons: those are software calls too), no SDK types: tested on the PC with a
// LD_PRELOAD library (tests/psp_libm_cache).

#include <stdint.h>
#include <string.h>

namespace psp_libm_cache {

struct Entry {
    volatile uint32_t key_hi, key_lo, val_hi, val_lo, check;
};

enum { SLOTS = 256 };           // per table
const uint32_t CHECK_SALT = 0x9E3779B9u;

struct Tables {
    Entry pow2[SLOTS];
    Entry log[SLOTS];
    volatile uint32_t pow_hits, pow_misses, log_hits, log_misses;  // approximate: two threads may lose a count
};

inline void split(double d, uint32_t &hi, uint32_t &lo)
{
    uint64_t u;
    memcpy(&u, &d, sizeof(u));
    hi = (uint32_t)(u >> 32);
    lo = (uint32_t)u;
}

inline double join(uint32_t hi, uint32_t lo)
{
    const uint64_t u = ((uint64_t)hi << 32) | lo;
    double d;
    memcpy(&d, &u, sizeof(d));
    return d;
}

inline unsigned int slot_of(uint32_t hi, uint32_t lo)
{
    return ((hi * 0x9E3779B1u) ^ (lo * 0x85EBCA77u)) >> 24;   // 0..255
}

// true and the stored value when this table holds the answer for the key
inline bool find(Entry *table, uint32_t hi, uint32_t lo, double &out)
{
    Entry &e = table[slot_of(hi, lo)];
    const uint32_t kh = e.key_hi, kl = e.key_lo, vh = e.val_hi, vl = e.val_lo, ck = e.check;
    if (kh != hi || kl != lo || ck != (kh ^ kl ^ vh ^ vl ^ CHECK_SALT)) {
        return false;
    }
    out = join(vh, vl);
    return true;
}

inline void store(Entry *table, uint32_t hi, uint32_t lo, double value)
{
    uint32_t vh, vl;
    split(value, vh, vl);
    Entry &e = table[slot_of(hi, lo)];
    e.check = 0;                       // while the entry is half written it matches nothing
    e.key_hi = hi;
    e.key_lo = lo;
    e.val_hi = vh;
    e.val_lo = vl;
    e.check = hi ^ lo ^ vh ^ vl ^ CHECK_SALT;
}

// 2.0 as bits: 0x4000000000000000
inline bool is_two(double base)
{
    uint32_t hi, lo;
    split(base, hi, lo);
    return hi == 0x40000000u && lo == 0;
}

// how many answers came from the cache and how many were computed (since boot); only in the PSP build (psp_libm_cache.cpp)
void counts(unsigned int &pow_hits, unsigned int &pow_misses, unsigned int &log_hits, unsigned int &log_misses);

typedef double (*Pow)(double, double);
typedef double (*Log)(double);

inline double cached_pow(Tables &t, double base, double exponent, Pow real)
{
    if (!is_two(base)) {
        return real(base, exponent);
    }
    uint32_t hi, lo;
    split(exponent, hi, lo);
    double v;
    if (find(t.pow2, hi, lo, v)) {
        t.pow_hits++;
        return v;
    }
    v = real(base, exponent);
    store(t.pow2, hi, lo, v);
    t.pow_misses++;
    return v;
}

inline double cached_log(Tables &t, double x, Log real)
{
    uint32_t hi, lo;
    split(x, hi, lo);
    double v;
    if (find(t.log, hi, lo, v)) {
        t.log_hits++;
        return v;
    }
    v = real(x);
    store(t.log, hi, lo, v);
    t.log_misses++;
    return v;
}

}

#endif
