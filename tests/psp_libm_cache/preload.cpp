// LD_PRELOAD library for the PC: pow() and log() as the PSP build sees them (the same cache code), for libxmp.so.
#include "../../ports/psp/psp_libm_cache.h"
#include <dlfcn.h>
#include <cstdio>

static psp_libm_cache::Tables g_t;
static double (*next_pow)(double, double);
static double (*next_log)(double);
static double real_pow(double b, double e) { return next_pow(b, e); }
static double real_log(double x) { return next_log(x); }

extern "C" double pow(double b, double e)
{
    if (!next_pow) { next_pow = (double (*)(double, double))dlsym(RTLD_NEXT, "pow"); }
    return psp_libm_cache::cached_pow(g_t, b, e, real_pow);
}
extern "C" double log(double x)
{
    if (!next_log) { next_log = (double (*)(double))dlsym(RTLD_NEXT, "log"); }
    return psp_libm_cache::cached_log(g_t, x, real_log);
}
__attribute__((destructor)) static void report()
{
    fprintf(stderr, "cache: pow hits %u computed %u | log hits %u computed %u\n", (unsigned)g_t.pow_hits, (unsigned)g_t.pow_misses,
            (unsigned)g_t.log_hits, (unsigned)g_t.log_misses);
}
