// cached_pow / cached_log against the real functions: the same bits for ordinary, special and colliding arguments.
#include "../../ports/psp/psp_libm_cache.h"
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static double real_pow(double b, double e) { return pow(b, e); }
static double real_log(double x) { return log(x); }
static bool same_bits(double a, double b) { return memcmp(&a, &b, sizeof(a)) == 0; }

int main()
{
    static psp_libm_cache::Tables t;
    unsigned seed = 7;
    long bad = 0, checked = 0;
    const double specials[] = {0.0, -0.0, 1.0, -1.0, 2.0, 0.5, 1e-310, 1e308, -1e308, INFINITY, -INFINITY, NAN, 12.0, 128.0 / 12, 1.0 / 12};
    for (int round = 0; round < 3; round++) {          // the second and third round are answered from the cache
        for (double s : specials) {
            for (double base : {2.0, 3.0, 2.0000000000000004, 0.0}) {
                bad += !same_bits(psp_libm_cache::cached_pow(t, base, s, real_pow), pow(base, s)); checked++;
            }
            bad += !same_bits(psp_libm_cache::cached_log(t, s, real_log), log(s)); checked++;
        }
    }
    // far more distinct arguments than slots (collisions and overwriting), each asked several times in a mixed order
    double args[5000];
    for (int i = 0; i < 5000; i++) {
        seed = seed * 1664525u + 1013904223u;
        args[i] = ((int)(seed >> 8) % 40000 - 20000) / 128.0;
    }
    for (int pass = 0; pass < 8; pass++) {
        for (int i = 0; i < 20000; i++) {
            seed = seed * 1664525u + 1013904223u;
            const double a = args[(seed >> 10) % 5000];
            bad += !same_bits(psp_libm_cache::cached_pow(t, 2.0, a / 12.0, real_pow), pow(2.0, a / 12.0)); checked++;
            bad += !same_bits(psp_libm_cache::cached_log(t, fabs(a) + 1.0, real_log), log(fabs(a) + 1.0)); checked++;
        }
    }
    printf("cache_unit_test: %ld results compared, %ld different; pow hits %u computed %u, log hits %u computed %u\n", checked, bad,
           (unsigned)t.pow_hits, (unsigned)t.pow_misses, (unsigned)t.log_hits, (unsigned)t.log_misses);
    return bad ? 1 : 0;
}
