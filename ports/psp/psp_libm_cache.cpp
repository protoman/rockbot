#include "psp_libm_cache.h"

#ifdef PSP

// the linker redirects every call to pow() and log() here (-Wl,--wrap=pow -Wl,--wrap=log), __real_* are the C library's own
extern "C" {
double __real_pow(double base, double exponent);
double __real_log(double x);

double __wrap_pow(double base, double exponent);
double __wrap_log(double x);
}

namespace {
psp_libm_cache::Tables g_tables;   // zero at start: key 0 with check 0 never matches (the check of an entry carries a salt)
}

extern "C" double __wrap_pow(double base, double exponent)
{
    return psp_libm_cache::cached_pow(g_tables, base, exponent, __real_pow);
}

extern "C" double __wrap_log(double x)
{
    return psp_libm_cache::cached_log(g_tables, x, __real_log);
}

namespace psp_libm_cache {
void counts(unsigned int &pow_hits, unsigned int &pow_misses, unsigned int &log_hits, unsigned int &log_misses)
{
    pow_hits = g_tables.pow_hits;
    pow_misses = g_tables.pow_misses;
    log_hits = g_tables.log_hits;
    log_misses = g_tables.log_misses;
}
}

#endif
