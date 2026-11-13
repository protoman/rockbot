#include "ps3_platform.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#ifdef PS3
#include <sysutil/sysutil.h>
#include <lv2/sysfs.h>
#include <sys/paths.h>
#include <sys/lock.h>
#include <sys/thread.h>
#include <sys/tty.h>
#include <lv2/mutex.h>
#include <lv2/process.h>
#include <sys/file.h>
#include <sys/systime.h>
#include <exception>
#include <new>
#include <io/pad.h>
#include <sys/dbg.h>
#include <lv2/thread.h>
#include <sys/process.h>
#include <rsx/rsx.h>
#include <rsx/commands.h>
#endif

// defined in main.cpp: save the game (when one was started) and leave, like QUIT GAME in the weapons menu
extern void ps3_quit_by_system_request();

namespace ps3_platform {

namespace {

const unsigned int RB_RSX_MIN_FREE_WORDS = 2048; // 8 KB

std::string g_app_path;

bool file_exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string dirname_of(const std::string &path)
{
    size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return std::string();
    }
    return path.substr(0, pos + 1);
}

} // namespace

} // namespace ps3_platform

#ifdef PS3
// Recursive newlib locks.
//
// newlib guards malloc, stdio (every FILE), atexit and the environment with
// recursive locks. PSL1GHT's own implementation allocates them lazily through
// a global "meta lock" that a libc constructor creates; static constructors
// of the game can run before that constructor and then abort() in the first
// atexit registration. An earlier workaround turned all of these locks into
// no-ops. That is wrong: the game is NOT single-threaded (SDL audio, SDL
// timer and SDL_mixer run their own threads), so malloc and stdio were left
// unprotected and the heap/FILE state eventually got corrupted, freezing the
// game after a minute or two.
//
// These replacements are real recursive lwmutexes created lazily on first use
// and guarded by a tiny spinlock, so they do not depend on libc's meta lock
// and are safe during early static construction. The otherwise unused _pad
// field of the lwmutex records the state (0 = not created, 1 = ready,
// 2 = creation failed; in that last case the lock degrades to a no-op instead
// of aborting).
namespace {

enum { RB_LOCK_NEW = 0, RB_LOCK_READY = 1, RB_LOCK_FAILED = 2 };

volatile int g_lock_guard = 0;
volatile int g_lock_failure_reported = 0;

inline sys_lwmutex_t *as_lwmutex(__libc_lock_t *lock)
{
    return reinterpret_cast<sys_lwmutex_t *>(lock);
}

void report_lock_failure(s32 error)
{
    if (__sync_lock_test_and_set(&g_lock_failure_reported, 1) == 0) {
        char msg[64];
        int n = snprintf(msg, sizeof(msg), "rockbot: lwmutex create failed (0x%x), lock disabled\n", (unsigned)error);
        u32 written = 0;
        sysTtyWrite(0 /* stdout */, msg, (u32)n, &written);
    }
}

// Returns the usable lwmutex, or NULL if this lock is disabled.
sys_lwmutex_t *ensure_lock(__libc_lock_t *lock)
{
    sys_lwmutex_t *m = as_lwmutex(lock);
    u32 state = *(volatile u32 *)&m->_pad;
    if (state == RB_LOCK_READY) {
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        return m;
    }
    if (state == RB_LOCK_FAILED) {
        return NULL;
    }

    while (__sync_lock_test_and_set(&g_lock_guard, 1) != 0) {
        sysThreadYield();
    }
    state = *(volatile u32 *)&m->_pad;
    if (state == RB_LOCK_NEW) {
        sys_lwmutex_attr_t attr;
        memset(&attr, 0, sizeof(attr));
        attr.attr_protocol = SYS_LWMUTEX_PROTOCOL_PRIO;
        attr.attr_recursive = SYS_LWMUTEX_ATTR_RECURSIVE;
        memcpy(attr.name, "rblock", 6);
        const s32 r = sysLwMutexCreate(m, &attr);
        __sync_synchronize();
        if (r == 0) {
            state = RB_LOCK_READY;
        } else {
            state = RB_LOCK_FAILED;
            report_lock_failure(r);
        }
        *(volatile u32 *)&m->_pad = state;
    }
    __sync_lock_release(&g_lock_guard);
    return state == RB_LOCK_READY ? m : NULL;
}

} // namespace

extern "C" int __libc_lock_init_recursive(__libc_lock_t *lock)
{
    // Lazy: just reset; the lwmutex is created on first acquire.
    memset(lock, 0, sizeof(*lock));
    return 0;
}

// A library lock that is already taken is recorded (flight recorder + the info the STUCK report prints), and the wait is
// done in 2 s slices so a deadlock shows who owns the lock ("owner" is the lwmutex lock_var, its upper half is the id of
// the thread that holds it) instead of silently waiting for ever.
static volatile u32 g_lock_wait_seconds = 0;
static char g_lock_wait_info[96];

static void rb_hex(char *dst, unsigned int &n, u64 v)
{
    static const char digits[] = "0123456789abcdef";
    for (int shift = 60; shift >= 0; shift -= 4) {
        dst[n++] = digits[(v >> shift) & 15];
    }
}

static void rb_note_lock_wait(sys_lwmutex_t *m)
{
    unsigned int n = 0;
    const char *t = "lock 0x";
    while (*t != 0) {
        g_lock_wait_info[n++] = *t++;
    }
    rb_hex(g_lock_wait_info, n, (u64)(unsigned long)m);
    t = " lock_var 0x";
    while (*t != 0) {
        g_lock_wait_info[n++] = *t++;
    }
    rb_hex(g_lock_wait_info, n, *(volatile u64 *)&m->lock_var);
    g_lock_wait_info[n] = 0;
    ps3_platform::trail("LIBRARY LOCK TAKEN, WAITING:", g_lock_wait_info);
}

extern "C" int __libc_lock_acquire_recursive(__libc_lock_t *lock)
{
    sys_lwmutex_t *m = ensure_lock(lock);
    if (m == NULL) {
        return 0;
    }
    if (sysLwMutexTryLock(m) == 0) {
        return 0;
    }
    rb_note_lock_wait(m);
    int r;
    u32 waited = 0;
    for (;;) {
        r = sysLwMutexLock(m, 2000000); // 2 s
        if ((u32)r != 0x8001000B) { // not ETIMEDOUT
            break;
        }
        waited += 2;
        g_lock_wait_seconds = waited;
        ps3_platform::trail("   still waiting for the library lock", g_lock_wait_info);
    }
    g_lock_wait_seconds = 0;
    ps3_platform::trail("   library lock acquired", NULL);
    return r;
}

extern "C" int __libc_lock_try_acquire_recursive(__libc_lock_t *lock)
{
    sys_lwmutex_t *m = ensure_lock(lock);
    return m ? sysLwMutexTryLock(m) : 0;
}

extern "C" int __libc_lock_release_recursive(__libc_lock_t *lock)
{
    sys_lwmutex_t *m = as_lwmutex(lock);
    if (*(volatile u32 *)&m->_pad != RB_LOCK_READY) {
        return 0;
    }
    return sysLwMutexUnlock(m);
}

extern "C" int __libc_lock_close_recursive(__libc_lock_t *lock)
{
    sys_lwmutex_t *m = as_lwmutex(lock);
    if (*(volatile u32 *)&m->_pad == RB_LOCK_READY) {
        sysLwMutexDestroy(m);
    }
    memset(lock, 0, sizeof(*lock));
    return 0;
}
#endif

namespace ps3_platform {

#ifdef PS3
// The PS button (and "quit game" in the XMB) arrives as SYSUTIL_EXIT_GAME. SDL turns it into a quit event, but only a
// screen that polls events acts on it: a waiting loop that does not (an error screen waiting for a button, a stuck file
// operation) used to leave the console frozen with the PS button dead. This second callback (slot 1; SDL has its own)
// only records the request; update() quits the process when the game keeps running 3 seconds after it.
static volatile bool g_exit_requested = false;
static volatile bool g_quit_in_progress = false; // the game is saving and leaving on its own: give it time (see support_thread)
// the game thread (set in setup), read by the support thread to report where a frozen game is (see dump_main_thread_context)
static volatile u64 g_main_thread_id = 0;
static volatile u32 g_main_stack_lo = 0;
static volatile u32 g_main_stack_hi = 0;
static void raw_log_line(const char *a, u32 number, const char *b, const char *c);

static void exit_request_callback(u64 status, u64 param, void *usrdata)
{
    (void)param;
    (void)usrdata;
    // every event is logged (a handful per PS button press: menu open/close, drawing begin/end, exit): when the PS button
    // does not close a frozen game, the log shows whether the console sent anything at all
    raw_log_line("sysutil event received, status (decimal; exit game = 257, menu open = 305, menu close = 306): ", (u32)status, "", "");
    if (status == SYSUTIL_EXIT_GAME) {
        g_exit_requested = true;
    }
}
#endif

bool exit_requested()
{
#ifdef PS3
    return g_exit_requested;
#else
    return false;
#endif
}

void fatal_exit(const char *reason)
{
#ifdef PS3
    log("FATAL: %s - closing the game", reason != NULL ? reason : "unknown");
    log_flush_now();
    sysProcessExit(1);
#else
    (void)reason;
    exit(1);
#endif
}

#ifdef PS3
static void start_support_threads();
#endif

void setup(const char *argv0)
{
#ifdef PS3
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT1, exit_request_callback, NULL);
    start_support_threads();
    {
        // how the process was started shows in the main thread's stack size: ps3load gives 1 MB, the installed package (the XMB)
        // gets the console's default of 64 KB
        sys_ppu_thread_stack_t st;
        st.addr = NULL;
        st.size = 0;
        sysThreadGetStackInformation(&st);
        log("process: main thread stack %u bytes", (unsigned)st.size);
        sys_ppu_thread_t main_id = 0;
        if (sysThreadGetId(&main_id) == 0) {
            g_main_thread_id = (u64)main_id;
        }
        g_main_stack_lo = (u32)(uintptr_t)st.addr;
        g_main_stack_hi = (u32)((uintptr_t)st.addr + st.size);
        // paint the unused part of the stack: the support thread reports how deep the game went (stack high-water mark)
        const u32 here = (u32)(uintptr_t)__builtin_frame_address(0);
        const u32 paint_end = here > g_main_stack_lo + 4096 ? here - 4096 : g_main_stack_lo;
        for (u32 a = g_main_stack_lo; a + 8 <= paint_end; a += 8) {
            *(volatile u64 *)(uintptr_t)a = 0xA5A5A5A5A5A5A5A5ULL;
        }
    }
#endif
    if (argv0 != NULL && argv0[0] == '/') {
        g_app_path = dirname_of(std::string(argv0));
    }
}

void get_filepath(std::string &filepath, int maxpathlen)
{
    (void)maxpathlen;

    // Homebrew launched from the XMB is mounted at /app_home by PSL1GHT.
    // When launched by ps3load/RPCS3 argv[0] points at the EBOOT.BIN instead.
    std::vector<std::string> candidates;
#ifdef PS3
    candidates.push_back(std::string(SYS_APP_HOME) + "/");
#endif
    // the folder the EBOOT was started from comes before the fixed install paths: both games can be installed at the same
    // time (ROCKBOT01, ROCKBOT02), and the fixed path of game 1 used to win, so Rockbot 2 opened the data of Rockbot 1
    if (!g_app_path.empty()) {
        candidates.push_back(g_app_path);
    }
#ifdef PS3
    // the package this build belongs to (ROCKBOT01 = Rockbot 1, ROCKBOT02 = Rockbot 2)
#ifndef ROCKBOT_PS3_GAME_NUMBER
#define ROCKBOT_PS3_GAME_NUMBER 1
#endif
    candidates.push_back(std::string("/dev_hdd0/game/ROCKBOT0") + (char)('0' + ROCKBOT_PS3_GAME_NUMBER) + "/USRDIR/");
#endif

    for (size_t i = 0; i < candidates.size(); i++) {
        if (file_exists(candidates.at(i) + "games")) {
            filepath = candidates.at(i);
            return;
        }
    }

    // Last resort: the directory the EBOOT was loaded from.
    if (!g_app_path.empty()) {
        filepath = g_app_path;
    } else {
        filepath = "/app_home/";
    }
}

void get_savepath(std::string &savepath)
{
    // /dev_hdd0/tmp is writable by homebrew without an installed package.
    PS3_STEP("get_savepath: begin", NULL);
    savepath = "/dev_hdd0/tmp/rockbot";
#ifdef PS3
    PS3_STEP("get_savepath: about to create the save folder", savepath.c_str());
    sysFsMkdir(savepath.c_str(), 0777);
    PS3_STEP("get_savepath: save folder ready", NULL);
#endif
}

#ifdef PS3
// ---- the log, and two helper threads that keep working when the game thread is stuck -----------------------------------
// A freeze used to leave nothing to look at: the game thread wrote the log itself (open, write, fsync, close), so it could
// be the thing that was blocked, and its buffered lines were lost with it. Now:
//  - log() only copies the line into a ring buffer (never blocks, drops the line when the ring is full or another thread
//    is logging at that very moment);
//  - the "support" thread writes the ring to the log file every 20 ms with raw lv2 calls (no libc, so no libc lock can
//    block it); if the file system blocks, only that thread waits;
//  - it also watches the game thread's heartbeat (update() is called by every pad poll and flip): silent for 3 s it logs
//    "STUCK" with the last log line and the file operation in progress; and when the PS button was pressed while the game
//    thread is silent for 1.5 s it quits the process;
//  - the "watcher" thread serves the system callbacks while the game thread is silent (that is how the PS button press
//    arrives), it may block there without blocking the support thread.
// The helper threads use no libc function (only system calls and the little helpers below).
static const char RB_LOG_PATH[] = "/dev_hdd0/tmp/rockbot/rockbot_ps3.log";
static const u32 RB_RING_SIZE = 32768; // power of 2
static char g_ring[RB_RING_SIZE];
static volatile u32 g_ring_head = 0;      // bytes ever written (producer)
static volatile u32 g_ring_tail = 0;      // bytes ever consumed (support thread)
static volatile int g_producer_busy = 0;
static volatile u32 g_ring_dropped = 0;
static volatile int g_drain_busy = 0;
static volatile u32 g_heartbeat = 0;      // incremented by update()
static volatile u32 g_main_stale_ticks = 0; // 100 ms ticks without a heartbeat, set by the support thread
static char g_last_line[160];
static char g_file_op[220];
static const char *volatile g_flip_phase = NULL; // set while the game thread is inside the screen flip

// Flight recorder: the last 32 steps of the game thread (log lines, file operations and their end, image loads...). The
// game thread writes it, the support thread prints it in the STUCK report, so one freeze shows the sequence that led to it.
static const u32 RB_TRAIL_N = 32;
static const u32 RB_TRAIL_LEN = 120;
static char g_trail[RB_TRAIL_N][RB_TRAIL_LEN];
static volatile u32 g_trail_count = 0;

static void put_str(char *dst, u32 &n, u32 cap, const char *s);

static void raw_append(const char *data, u32 len)
{
    s32 fd = -1;
    if (sysLv2FsOpen(RB_LOG_PATH, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_APPEND, &fd, 0666, NULL, 0) != 0) {
        return;
    }
    u64 written = 0;
    sysLv2FsWrite(fd, data, len, &written);
    sysLv2FsFsync(fd);
    sysLv2FsClose(fd);
}

// writes what is in the ring to the file (any thread; one at a time)
static void drain_ring()
{
    if (__sync_lock_test_and_set(&g_drain_busy, 1) != 0) {
        return;
    }
    static char out[RB_RING_SIZE + 64];
    const u32 head = g_ring_head;
    __sync_synchronize();
    u32 tail = g_ring_tail;
    u32 n = 0;
    while (tail != head && n < RB_RING_SIZE) {
        out[n++] = g_ring[tail & (RB_RING_SIZE - 1)];
        tail++;
    }
    const u32 dropped = g_ring_dropped;
    if (dropped != 0) {
        g_ring_dropped = 0;
        const char *msg = "[some log lines were dropped]\n";
        for (u32 i = 0; msg[i] != 0; i++) {
            out[n++] = msg[i];
        }
    }
    if (n > 0) {
        g_ring_tail = tail; // consumed before the write: a blocked write must not make the ring look full forever
        raw_append(out, n);
    }
    __sync_lock_release(&g_drain_busy);
}

static void put_str(char *dst, u32 &n, u32 cap, const char *s)
{
    while (*s != 0 && n + 1 < cap) {
        dst[n++] = *s++;
    }
}

static void put_num(char *dst, u32 &n, u32 cap, u32 v)
{
    char t[12];
    int k = 0;
    if (v == 0) {
        t[k++] = '0';
    }
    while (v > 0 && k < 11) {
        t[k++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (k > 0 && n + 1 < cap) {
        dst[n++] = t[--k];
    }
}

static void raw_log_line(const char *a, u32 number, const char *b, const char *c)
{
    char line[600];
    u32 n = 0;
    put_str(line, n, sizeof(line), a);
    put_num(line, n, sizeof(line), number);
    put_str(line, n, sizeof(line), b);
    put_str(line, n, sizeof(line), c);
    put_str(line, n, sizeof(line), "\n");
    raw_append(line, n);
}

static void dump_trail()
{
    const u32 count = g_trail_count;
    const u32 first = count > RB_TRAIL_N ? count - RB_TRAIL_N : 0;
    for (u32 i = first; i < count; i++) {
        char line[RB_TRAIL_LEN + 40];
        u32 n = 0;
        put_str(line, n, sizeof(line), "  step ");
        put_num(line, n, sizeof(line), i);
        put_str(line, n, sizeof(line), ": ");
        put_str(line, n, sizeof(line), g_trail[i % RB_TRAIL_N]);
        put_str(line, n, sizeof(line), "\n");
        raw_append(line, n);
    }
}

static void dump_why_and_trail(const char *why)
{
    raw_log_line(why, 0, "", "");
    dump_trail();
}

// ---- where is the game thread? -----------------------------------------------------------------------------------------
// The flight recorder only knows the steps the game announced. When the game thread is silent, the support thread asks the
// console where it is: status (running / sleeping in the kernel), program counter, link register, stack pointer and the call
// chain (the PowerPC back chain), and the same for every other thread of the process. The addresses are turned into
// function names with addr2line on the unstripped rockbot_playstation3 ELF. No libc function is used here.

static void put_hex(char *dst, u32 &n, u32 cap, u64 v)
{
    static const char digits[] = "0123456789abcdef";
    put_str(dst, n, cap, "0x");
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4) {
        const u32 d = (u32)((v >> shift) & 0xf);
        if (d != 0) {
            started = true;
        }
        if ((started || shift == 0) && n + 1 < cap) {
            dst[n++] = digits[d];
        }
    }
}

// prints: a hex(x) b hex(y) c hex(z)   (b and c may be NULL)
static void raw_hex_line(const char *a, u64 x, const char *b, u64 y, const char *c, u64 z)
{
    char line[300];
    u32 n = 0;
    put_str(line, n, sizeof(line), a);
    put_hex(line, n, sizeof(line), x);
    if (b != NULL) {
        put_str(line, n, sizeof(line), b);
        put_hex(line, n, sizeof(line), y);
    }
    if (c != NULL) {
        put_str(line, n, sizeof(line), c);
        put_hex(line, n, sizeof(line), z);
    }
    put_str(line, n, sizeof(line), "\n");
    raw_append(line, n);
}

// Each debug call runs on its own throw-away thread, and a line is written just BEFORE the call: if the console never returns
// from one (it hung the support thread the first time), only that probe thread is lost, the log says which call it was, and the
// support thread (log writer, PS button quit) keeps running.
static void probe_thread(void *arg)
{
    const u64 mode = (u64)(uintptr_t)arg;
    const sys_ppu_thread_t id = (sys_ppu_thread_t)g_main_thread_id;
    if (mode == 1) {
        raw_log_line("THREAD: about to ask for the status of the game thread", 0, "", "");
        sys_dbg_ppu_thread_status_t status = PPU_THREAD_STATUS_UNKNOWN;
        const s32 rs = sysDbgGetPPUThreadStatus(id, &status);
        raw_hex_line("THREAD: game thread status (0 idle, 1 runnable, 2 running, 3 sleeping in the kernel, 4 stop, 5 zombie, 7 unknown) ", (u64)status, " call result ", (u64)(u32)rs, NULL, 0);
    } else if (mode == 2) {
        static sys_dbg_ppu_thread_context_t ctx; // about 1.2 KB
        raw_log_line("THREAD: about to read the registers of the game thread", 0, "", "");
        const s32 rc = sysDbgReadPPUThreadContext(id, &ctx);
        if (rc != 0) {
            raw_hex_line("THREAD: registers not readable, result ", (u64)(u32)rc, NULL, 0, NULL, 0);
        } else {
            raw_hex_line("THREAD: game thread pc ", ctx.pc, " lr ", ctx.lr, " sp ", ctx.gpr[1]);
            const u64 lo = g_main_stack_lo;
            const u64 hi = g_main_stack_hi;
            u64 sp = ctx.gpr[1];
            raw_hex_line("THREAD: stack range ", lo, " - ", hi, " toc r2 ", ctx.gpr[2]);
            if (sp >= lo && sp <= hi) {
                raw_hex_line("THREAD: stack bytes in use ", hi - sp, " of ", hi - lo, NULL, 0);
                // call chain: word 0 of a frame points to the caller's frame, the return address into the caller is saved at +16 of it
                for (u32 depth = 0; depth < 28; depth++) {
                    if (sp < lo || sp + 32 > hi) {
                        break;
                    }
                    const u64 back = *(volatile u64 *)(uintptr_t)sp;
                    if (back <= sp || back + 32 > hi || (back & 7) != 0) {
                        break;
                    }
                    raw_hex_line("THREAD: called from ", *(volatile u64 *)(uintptr_t)(back + 16), " (frame at ", back, NULL, 0);
                    sp = back;
                }
            } else {
                raw_hex_line("THREAD: the stack pointer is OUTSIDE the stack range: sp ", sp, NULL, 0, NULL, 0);
            }
        }
    }
    raw_log_line("THREAD: probe finished", mode, "", "");
    sysThreadExit(0);
}

// started by the support thread after 10 s of silence (twice at most per run)
static void start_probe_threads()
{
    static u32 started = 0;
    if (g_main_thread_id == 0 || started >= 2) {
        return;
    }
    started++;
    static sys_ppu_thread_t probe_ids[4];
    raw_log_line("THREAD: starting the probes (status, registers), round ", started, "", "");
    sysThreadCreate(&probe_ids[(started - 1) * 2], probe_thread, (void *)(uintptr_t)1, 900, 0x10000, 0, (char *)"rb_probe_status");
    sysThreadCreate(&probe_ids[(started - 1) * 2 + 1], probe_thread, (void *)(uintptr_t)2, 900, 0x10000, 0, (char *)"rb_probe_regs");
}

static void rb_terminate_handler()
{
    char what[160];
    what[0] = 0;
#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
    try {
        throw;
    } catch (const std::exception &e) {
        u32 n = 0;
        put_str(what, n, sizeof(what), e.what());
        what[n] = 0;
    } catch (...) {
        u32 n = 0;
        put_str(what, n, sizeof(what), "(not a std::exception)");
        what[n] = 0;
    }
#endif
    raw_log_line("TERMINATE: an uncaught exception or abort(): ", 0, "", what);
    dump_why_and_trail("TERMINATE: the last steps:");
    sysProcessExit(1);
}

static void rb_new_handler()
{
    dump_why_and_trail("OUT OF MEMORY: operator new failed. The last steps:");
    sysProcessExit(1);
}

static void support_thread(void *arg)
{
    (void)arg;
    raw_log_line("support thread running", 0, "", "");
    u32 last_heartbeat = g_heartbeat;
    u32 stale = 0;
    u32 tick = 0;
    for (;;) {
        sysUsleep(20000);
        drain_ring();
        tick++;
        if ((tick % 5) != 0) {
            continue;
        }
        const u32 hb = g_heartbeat;
        if (hb != last_heartbeat) {
            last_heartbeat = hb;
            stale = 0;
        } else if (stale < 100000000) {
            stale++;
        }
        g_main_stale_ticks = stale;
        {
            // stack high-water mark of the game thread: the painted part of its stack (see setup) is still untouched below the
            // deepest point the game reached. Logged whenever it grows by 2 KB, so a log shows how close the game came to the end.
            static u32 reported = 0;
            const u32 lo = g_main_stack_lo;
            const u32 hi = g_main_stack_hi;
            if (hi > lo) {
                u32 addr = lo;
                while (addr + 8 <= hi && *(volatile u64 *)(uintptr_t)addr == 0xA5A5A5A5A5A5A5A5ULL) {
                    addr += 8;
                }
                const u32 used = hi - addr;
                if (used > reported + 2048) {
                    reported = used;
                    raw_log_line("stack high-water mark of the game thread (bytes in use): ", used, " of ", "");
                    raw_log_line("   stack size: ", hi - lo, used + 8192 > hi - lo ? "  <-- LESS THAN 8 KB LEFT" : "", "");
                }
            }
        }
        // a quit the game is handling itself (it saves first) gets up to 10 s; otherwise 1.5 s of silence are enough to give up
        if (g_exit_requested == true && ((g_quit_in_progress == false && stale >= 15) || stale >= 100)) {
            raw_log_line("PS button pressed while the game thread was silent for ", stale * 100, " ms: quitting. file operation in progress: ", g_file_op[0] != 0 ? g_file_op : "none");
            raw_log_line("last log line: ", 0, "", g_last_line);
            dump_why_and_trail("the last steps of the game thread:");
            sysProcessExit(0);
        }
        if (stale == 30 || (stale > 30 && (stale % 100) == 0)) {
            raw_log_line("STUCK: the game thread has been silent for ", stale * 100, " ms. file operation in progress: ", g_file_op[0] != 0 ? g_file_op : "none");
            raw_log_line("STUCK: last log line: ", 0, "", g_last_line);
            if (g_flip_phase != NULL) {
                raw_log_line("STUCK: the game thread is inside the screen flip, phase: ", 0, "", g_flip_phase);
            }
            if (g_lock_wait_seconds != 0) {
                raw_log_line("STUCK: the game thread waits for a library lock (seconds): ", g_lock_wait_seconds, " ", g_lock_wait_info);
            }
            if (stale == 30 || stale == 200) {
                dump_why_and_trail("STUCK: the last steps of the game thread, oldest first:");
            }
            if (stale == 100) {
                start_probe_threads();
            }
        }
    }
}

static void watcher_thread(void *arg)
{
    (void)arg;
    for (;;) {
        sysUsleep(100000);
        if (g_main_stale_ticks >= 15) {
            static bool announced = false;
            if (announced == false) {
                announced = true;
                raw_log_line("watcher: the game thread is silent, serving the system callbacks (PS button) from here", 0, "", "");
            }
            sysUtilCheckCallback(); // delivers the PS button press to exit_request_callback (and to SDL)
        }
    }
}

static void start_support_threads()
{
    static sys_ppu_thread_t support_id, watcher_id;
    const s32 r1 = sysThreadCreate(&support_id, support_thread, NULL, 800, 0x10000, THREAD_JOINABLE, (char *)"rb_support");
    const s32 r2 = sysThreadCreate(&watcher_id, watcher_thread, NULL, 850, 0x10000, THREAD_JOINABLE, (char *)"rb_watcher");
    std::set_terminate(rb_terminate_handler);
    std::set_new_handler(rb_new_handler);
    if (r1 != 0 || r2 != 0) {
        log("ERROR: helper threads could not be created: support=0x%08X watcher=0x%08X (no PS button handling when the game is stuck)", (unsigned)r1, (unsigned)r2);
    }
}
#endif

void log(const char *fmt, ...)
{
#ifdef PS3
    char msg[192];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(msg, sizeof(msg) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if (n > (int)sizeof(msg) - 2) {
        n = (int)sizeof(msg) - 2;
    }
    msg[n++] = '\n';
    u32 written = 0;
    sysTtyWrite(0, msg, (u32)n, &written);
    // for the "STUCK" report: the last line logged, even if it was not written yet
    const int keep = (n - 1 < (int)sizeof(g_last_line) - 1) ? (n - 1) : (int)sizeof(g_last_line) - 1;
    memcpy(g_last_line, msg, (size_t)keep);
    g_last_line[keep] = 0;
    trail("log:", g_last_line);
    // into the ring; never waits (see above)
    if (__sync_lock_test_and_set(&g_producer_busy, 1) != 0) {
        return;
    }
    const u32 head = g_ring_head;
    if (head - g_ring_tail + (u32)n > RB_RING_SIZE) {
        g_ring_dropped = g_ring_dropped + 1;
    } else {
        for (int i = 0; i < n; i++) {
            g_ring[(head + (u32)i) & (RB_RING_SIZE - 1)] = msg[i];
        }
        __sync_synchronize();
        g_ring_head = head + (u32)n;
    }
    __sync_lock_release(&g_producer_busy);
#else
    (void)fmt;
#endif
}

// The support thread writes the ring every 20 ms; this only makes sure it is written when the caller is about to leave.
void log_flush()
{
#ifdef PS3
    // nothing to wait for: a blocked file system must never block the game thread
#endif
}

void log_flush_now()
{
#ifdef PS3
    drain_ring(); // from the calling thread, for the moments right before the process exits
    sysUsleep(50000);
    drain_ring();
#endif
}

void flip_phase(const char *phase)
{
#ifdef PS3
    g_flip_phase = phase;
#else
    (void)phase;
#endif
}

unsigned long long timebase()
{
#ifdef PS3
    unsigned long long t;
    __asm__ volatile("mftb %0" : "=r"(t));
    return t;
#else
    return 0;
#endif
}

#ifdef PS3
static unsigned long long g_perf_total[PERF_SLOTS];
static unsigned long long g_perf_busy_max = 0;
static unsigned int g_perf_alpha_calls = 0;
static unsigned int g_perf_frames = 0;
static unsigned long long g_perf_window_start = 0;

// time base ticks -> milliseconds x 10 (79.8 ticks per microsecond)
static unsigned int perf_ms_x10(unsigned long long ticks)
{
    return (unsigned int)(ticks * 10ULL / 79800ULL);
}
#endif

void perf_note(int slot, unsigned long long ticks)
{
#ifdef PS3
    if (slot < 0 || slot >= PERF_SLOTS) {
        return;
    }
    g_perf_total[slot] += ticks;
    if (slot == PERF_BUSY && ticks > g_perf_busy_max) {
        g_perf_busy_max = ticks;
    }
#else
    (void)slot;
    (void)ticks;
#endif
}

void perf_note_alpha_blit(unsigned long long ticks)
{
#ifdef PS3
    g_perf_alpha_calls++;
    perf_note(PERF_ALPHA, ticks);
#else
    (void)ticks;
#endif
}

void perf_frame_end()
{
#ifdef PS3
    const unsigned long long now = timebase();
    if (g_perf_window_start == 0) {
        g_perf_window_start = now;
    }
    g_perf_frames++;
    const unsigned long long elapsed = now - g_perf_window_start;
    if (elapsed < 798000000ULL) { // 10 s
        return;
    }
    const unsigned int n = g_perf_frames;
    const unsigned int fps_x10 = (unsigned int)((unsigned long long)n * 798000000ULL / elapsed);
    const unsigned int busy = perf_ms_x10(g_perf_total[PERF_BUSY] / n);
    const unsigned int busy_max = perf_ms_x10(g_perf_busy_max);
    const unsigned int fill = perf_ms_x10(g_perf_total[PERF_FILL] / n);
    const unsigned int stretch = perf_ms_x10(g_perf_total[PERF_STRETCH] / n);
    const unsigned int flip = perf_ms_x10(g_perf_total[PERF_FLIP] / n);
    const unsigned int alpha = perf_ms_x10(g_perf_total[PERF_ALPHA] / n);
    log("perf: %u frames, %u.%u fps | per frame (ms): game work %u.%u (worst %u.%u) = fill %u.%u + stretch %u.%u + the rest; flip %u.%u (copy + wait for the display); alpha blits %u.%u in %u calls",
        n, fps_x10 / 10, fps_x10 % 10, busy / 10, busy % 10, busy_max / 10, busy_max % 10, fill / 10, fill % 10,
        stretch / 10, stretch % 10, flip / 10, flip % 10, alpha / 10, alpha % 10, g_perf_alpha_calls / n);
    for (int i = 0; i < PERF_SLOTS; i++) {
        g_perf_total[i] = 0;
    }
    g_perf_busy_max = 0;
    g_perf_alpha_calls = 0;
    g_perf_frames = 0;
    g_perf_window_start = now;
#endif
}

void mark_quit_in_progress()
{
#ifdef PS3
    g_quit_in_progress = true;
#endif
}

void trail(const char *what, const char *detail)
{
#ifdef PS3
    const u32 i = g_trail_count;
    char *d = g_trail[i % RB_TRAIL_N];
    u32 n = 0;
    put_str(d, n, RB_TRAIL_LEN, what);
    if (detail != NULL) {
        put_str(d, n, RB_TRAIL_LEN, " ");
        put_str(d, n, RB_TRAIL_LEN, detail);
    }
    d[n] = 0;
    __sync_synchronize();
    g_trail_count = i + 1;
#else
    (void)what;
    (void)detail;
#endif
}

void mark_file(const char *op, const char *path)
{
#ifdef PS3
    trail(op, path);
    u32 n = 0;
    put_str(g_file_op, n, sizeof(g_file_op), op);
    put_str(g_file_op, n, sizeof(g_file_op), " ");
    put_str(g_file_op, n, sizeof(g_file_op), path);
    g_file_op[n] = 0;
#else
    (void)op;
    (void)path;
#endif
}

void mark_file_done()
{
#ifdef PS3
    trail("   ... done", NULL);
    g_file_op[0] = 0;
#endif
}

// SDL_PSL1GHT initialises RSX with a 64 KB command buffer and every
// SDL_Flip appends ~240 bytes through the system gcm calls (gcmSetFlip,
// gcmSetWaitFlip). Those calls do not hop to the next buffer fragment by
// themselves, so the 256th flip runs off the end and the game stalls forever
// waiting for a flip that never happens. The context's callback (installed by
// the system, PSL1GHT's rsx* helpers call it too) does the hop: it writes a
// jump to the next 32 KB fragment and resets begin/current/end. Call it
// ourselves, between frames, while there is still plenty of room for the jump.
#ifdef PS3
extern "C" s32 rsxContextCallback(gcmContextData *context, u32 count);
#endif

void rsx_command_buffer_guard()
{
#ifdef PS3
    gcmContextData *ctx = gGcmContext;
    if (ctx == NULL) {
        return;
    }
    const u32 remaining = (u32)(ctx->end - ctx->current);
    if (remaining >= RB_RSX_MIN_FREE_WORDS) {
        return;
    }
    rsxContextCallback(ctx, 4);
    rsxFlushBuffer(ctx);
#endif
}

// Reads pad 0 straight from libio. SDL_PSL1GHT counts the connected pads only
// once, during SDL_Init, and RPCS3 (and real consoles with a wireless pad) connect
// the pad a little later, so SDL ends up with 0 joysticks and never delivers
// events. Polling libio every frame also handles pads that come and go.
// Bit n of *buttons follows SDL_PSL1GHT's joystick button numbering:
// 0 left, 1 down, 2 right, 3 up, 4 start, 5 R3, 6 L3, 7 select, 8 square,
// 9 cross, 10 circle, 11 triangle, 12 R1, 13 L1, 14 R2, 15 L2.
void pad_read(unsigned int *buttons, int *lx, int *ly)
{
    *buttons = 0;
    *lx = 128;
    *ly = 128;
#ifdef PS3
    static int pad_initialized = 0;
    if (!pad_initialized) {
        ioPadInit(7);   // harmless if SDL already did it
        pad_initialized = 1;
    }
    // ioPadGetData only fills the structure when the input changed since the last
    // call (len == 0 means "no new input"), so remember the last state.
    static unsigned int last_buttons = 0;
    static int last_lx = 128, last_ly = 128;
    padInfo info;
    if (ioPadGetInfo(&info) != 0 || info.status[0] == 0) {
        last_buttons = 0;
        last_lx = last_ly = 128;
        return;
    }
    padData d;
    memset(&d, 0, sizeof(d));
    if (ioPadGetData(0, &d) != 0) {
        return;
    }
    if (d.len == 0) {
        *buttons = last_buttons;
        *lx = last_lx;
        *ly = last_ly;
        return;
    }
    unsigned int b = 0;
    b |= d.BTN_LEFT     ? (1u << 0)  : 0;
    b |= d.BTN_DOWN     ? (1u << 1)  : 0;
    b |= d.BTN_RIGHT    ? (1u << 2)  : 0;
    b |= d.BTN_UP       ? (1u << 3)  : 0;
    b |= d.BTN_START    ? (1u << 4)  : 0;
    b |= d.BTN_R3       ? (1u << 5)  : 0;
    b |= d.BTN_L3       ? (1u << 6)  : 0;
    b |= d.BTN_SELECT   ? (1u << 7)  : 0;
    b |= d.BTN_SQUARE   ? (1u << 8)  : 0;
    b |= d.BTN_CROSS    ? (1u << 9)  : 0;
    b |= d.BTN_CIRCLE   ? (1u << 10) : 0;
    b |= d.BTN_TRIANGLE ? (1u << 11) : 0;
    b |= d.BTN_R1       ? (1u << 12) : 0;
    b |= d.BTN_L1       ? (1u << 13) : 0;
    b |= d.BTN_R2       ? (1u << 14) : 0;
    b |= d.BTN_L2       ? (1u << 15) : 0;
    last_buttons = b;
    last_lx = d.ANA_L_H;
    last_ly = d.ANA_L_V;
    *buttons = b;
    *lx = last_lx;
    *ly = last_ly;
#endif
}

void update()
{
#ifdef PS3
    g_heartbeat++;
    // every pad poll calls this (waiting loops poll about 1000 times a second): at most every 8 ms is plenty
    static u64 last_ms = 0;
    const u64 now_ms = (u64)SDL_GetTicks();
    if (now_ms - last_ms < 8) {
        return;
    }
    last_ms = now_ms;
    sysUtilCheckCallback();
    if (g_exit_requested == true) {
        static u64 first_seen_ms = 0;
        static unsigned int polls_since = 0;
        if (first_seen_ms == 0) {
            first_seen_ms = now_ms == 0 ? 1 : now_ms;
            log("exit requested (PS button): saving the game and leaving");
            log_flush();
            ps3_quit_by_system_request(); // saves like QUIT GAME in the weapons menu and exits; the 3 s limit below is the fallback
        }
        polls_since++;
        // the game is alive (it keeps polling) but ignores the request: stuck in a loop that does not check for it
        if (now_ms - first_seen_ms >= 3000 && polls_since >= 50) {
            log("exit requested %d ms ago and the game is still running: quitting now", (int)(now_ms - first_seen_ms));
            log_flush_now();
            sysProcessExit(0);
        }
    }
#endif
}

void get_default_keys(int keys_codes_copy[BTN_COUNT])
{
    // No keyboard on a stock PS3; joystick defaults are used.
    for (int i = 0; i < BTN_COUNT; i++) {
        keys_codes_copy[i] = -1;
    }
}

void get_default_buttons(st_input_button_config button_codes_copy[BTN_COUNT])
{
    // SDL_PSL1GHT joystick button numbers (src/joystick/psl1ght):
    // 0 left, 1 down, 2 right, 3 up, 4 start, 7 select,
    // 8 square, 9 cross, 10 circle, 11 triangle, 12 R1, 13 L1,
    // 14 R2, 15 L2.
    // Directions: D-pad buttons (0 left, 1 down, 2 right, 3 up). RPCS3's keyboard
    // handler maps the arrow keys to the D-pad too. Each command holds a single
    // binding, so the analog stick can be assigned in the in-game controls menu.
    button_codes_copy[BTN_ATTACK].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_ATTACK].value = 8;   // square
    button_codes_copy[BTN_JUMP].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_JUMP].value = 9;     // cross
    button_codes_copy[BTN_DASH].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_DASH].value = 10;    // circle
    button_codes_copy[BTN_SHIELD].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_SHIELD].value = 11;  // triangle
    button_codes_copy[BTN_L].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_L].value = 13;       // L1
    button_codes_copy[BTN_R].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_R].value = 12;       // R1
    button_codes_copy[BTN_QUIT].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_QUIT].value = 7;     // select
    button_codes_copy[BTN_START].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_START].value = 4;    // start
    button_codes_copy[BTN_LEFT].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_LEFT].value = 0;     // d-pad left
    button_codes_copy[BTN_DOWN].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_DOWN].value = 1;     // d-pad down
    button_codes_copy[BTN_RIGHT].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_RIGHT].value = 2;    // d-pad right
    button_codes_copy[BTN_UP].type = JOYSTICK_INPUT_TYPE_BUTTON;
    button_codes_copy[BTN_UP].value = 3;       // d-pad up
}

void set_default_input_mode(E_INPUT_TYPES *input_type, E_INPUT_MODES *input_mode)
{
    *input_type = INPUT_TYPE_JOYSTICK;
    *input_mode = INPUT_MODE_DIGITAL;
}

E_PLATFORM get_platform()
{
    return PLATFORM_PS3;
}

} // namespace ps3_platform
