/*
 * mod_menu_inject — native "ODJI" row in the N3 stock left sidebar.
 *
 * Original code (MIT). The N3 slot map and the EW object-vtable GOT offsets
 * are documented facts from the E420Z N3 app's UI-SDK/UI-INTERNALS docs
 * (MIT project; natartos-derived parts are AGPL — no code is copied here):
 *
 *   MxBindableAbstractMenu slots: 55 Reload, 57 Dismiss, 60 Postreload
 *   data source (menu object + 73*8): 11 Size, 12 At
 *   object vtables: libew_gls.so base + 0x6316bf0 (main), +0x6319460 (more)
 *
 * The mod is opt-in: create /data/local/tmp/odji/menu-inject-on and restart
 * the UI. It patches only the *object* vtable and gives the data source its
 * own vtable copy; the shared class descriptors are never touched.
 *
 * Safety: build-gated to fw 0900 (incremental 29024), no /system writes, no
 * frame suppression, no input hooks. The action only writes a small command
 * file under /data/local/tmp/odji/.
 *
 * Entry points:
 *   odji_mod_entry()                 — odji-mods loader (bionic)
 *   natartos_mod_init(loader_dlsym)  — E420Z/n3mods.so loader (freestanding)
 *
 * Build with -DODJI_LOADER for the odji entry (imports dlsym); without it the
 * mod has no direct libc imports and uses the passed resolver.
 *
 * Goggles 3 (e3t_zv902, incremental 38460): build with -DODJI_TARGET_G3.
 * Nothing is read from fixed library offsets there. The vtables come from
 * exported symbols (__vmt_DuThemedControlsMainMenu, ...), the slot numbers
 * are found by a scan for the exported function addresses and must match the
 * statically derived map (55 Reload, 57 Dismiss, 59 Prereload, 60 Postreload;
 * data source 11 Size / 12 At; data source at menu + 0x248; item 0x98 bytes,
 * action value 0x30 bytes). Any mismatch: one log line, then nothing.
 * The G3 row always writes "analog" (ODJI_MENU_FIXED_CMD).
 */
#ifdef ODJI_TARGET_G3
#ifndef ODJI_MENU_FIXED_CMD
#define ODJI_MENU_FIXED_CMD "analog"
#endif
#endif
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>

#ifdef ODJI_LOADER
#include <dlfcn.h>
#endif

#include "../../api.h"

/* ---- raw syscalls (works under both loaders) --------------------------- */

#define __NR_openat     56
#define __NR_read       63
#define __NR_write      64
#define __NR_close      57
#define __NR_mprotect   226
#define __NR_nanosleep  101
#define __NR_mkdirat    34

#define AT_FDCWD        (-100)
#define O_RDONLY        0
#define O_WRONLY        1
#define O_CREAT         0100
#define O_APPEND        02000
#define O_TRUNC         01000
#define PROT_READ       1
#define PROT_WRITE      2

#if defined(__aarch64__)
static long sys_openat(int dirfd, const char *path, int flags, int mode)
{
    register long x0 __asm__("x0") = dirfd;
    register long x1 __asm__("x1") = (long)path;
    register long x2 __asm__("x2") = flags;
    register long x3 __asm__("x3") = mode;
    register long x8 __asm__("x8") = __NR_openat;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
    return x0;
}

static long sys_read(int fd, void *buf, long n)
{
    register long x0 __asm__("x0") = fd;
    register long x1 __asm__("x1") = (long)buf;
    register long x2 __asm__("x2") = n;
    register long x8 __asm__("x8") = __NR_read;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}

static long sys_write(int fd, const void *buf, long n)
{
    register long x0 __asm__("x0") = fd;
    register long x1 __asm__("x1") = (long)buf;
    register long x2 __asm__("x2") = n;
    register long x8 __asm__("x8") = __NR_write;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}

static long sys_close(int fd)
{
    register long x0 __asm__("x0") = fd;
    register long x8 __asm__("x8") = __NR_close;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8) : "memory");
    return x0;
}

static long sys_mprotect(void *addr, long len, int prot)
{
    register long x0 __asm__("x0") = (long)addr;
    register long x1 __asm__("x1") = len;
    register long x2 __asm__("x2") = prot;
    register long x8 __asm__("x8") = __NR_mprotect;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
}

static void sys_sleep_ms(int ms)
{
    long ts[2] = { ms / 1000, (ms % 1000) * 1000000L };
    register long x0 __asm__("x0") = (long)ts;
    register long x1 __asm__("x1") = 0;
    register long x8 __asm__("x8") = __NR_nanosleep;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x8) : "memory");
}

static void sys_mkdir(const char *path)
{
    register long x0 __asm__("x0") = AT_FDCWD;
    register long x1 __asm__("x1") = (long)path;
    register long x2 __asm__("x2") = 0755;
    register long x8 __asm__("x8") = __NR_mkdirat;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
}

#else
static long sys_openat(int d,const char *p,int f,int m){(void)d;(void)p;(void)f;(void)m;return -1;}
static long sys_read(int f,void *b,long n){(void)f;(void)b;(void)n;return -1;}
static long sys_write(int f,const void *b,long n){(void)f;(void)b;(void)n;return -1;}
static long sys_close(int f){(void)f;return -1;}
static long sys_mprotect(void *a,long l,int p){(void)a;(void)l;(void)p;return -1;}
static void sys_sleep_ms(int ms){(void)ms;}
static void sys_mkdir(const char *p){(void)p;}
#endif

/* ---- tiny string/memory helpers (no libc) ------------------------------ */

static int s_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static int s_contains(const char *hay, const char *needle)
{
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (needle[j] && hay[i + j] == needle[j]) j++;
        if (!needle[j]) return 1;
    }
    return 0;
}

static void m_copy(void *dst, const void *src, long n)
{
    char *d = (char *)dst;
    const char *s = (const char *)src;
    while (n-- > 0) *d++ = *s++;
}

static void m_zero(void *dst, long n)
{
    char *d = (char *)dst;
    while (n-- > 0) *d++ = 0;
}

/* ---- logging / command files ------------------------------------------ */

#define STATE_DIR  "/data/local/tmp/odji"
#define LOG_PATH   STATE_DIR "/menu-inject.log"
#define FLAG_PATH  STATE_DIR "/menu-inject-on"
#define CMD_PATH   STATE_DIR "/menu.cmd"

static void log_line(const char *msg)
{
    int fd = (int)sys_openat(AT_FDCWD, LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return;
    sys_write(fd, "[menu-inject] ", 14);
    sys_write(fd, msg, s_len(msg));
    sys_write(fd, "\n", 1);
    sys_close(fd);
}

static void log_kv(const char *k, unsigned long v)
{
    char buf[96];
    int i = 0;
    while (*k && i < 40) buf[i++] = *k++;
    buf[i++] = '0'; buf[i++] = 'x';
    int started = 0;
    for (int j = 60; j >= 0; j -= 4) {
        int n = (int)((v >> j) & 0xf);
        if (!started && n == 0 && j > 0) continue;
        started = 1;
        buf[i++] = (char)(n < 10 ? '0' + n : 'a' + n - 10);
    }
    if (!started) buf[i++] = '0';
    buf[i] = 0;
    log_line(buf);
}

static int file_exists(const char *path)
{
    int fd = (int)sys_openat(AT_FDCWD, path, O_RDONLY, 0);
    if (fd < 0) return 0;
    sys_close(fd);
    return 1;
}

static void write_cmd(const char *line)
{
    int fd = (int)sys_openat(AT_FDCWD, CMD_PATH,
                             O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    sys_write(fd, line, s_len(line));
    sys_write(fd, "\n", 1);
    sys_close(fd);
    log_line("action -> menu.cmd");
}

/* ---- build gate -------------------------------------------------------- */

static int supported_build(void)
{
    char buf[8192];
    int fd = (int)sys_openat(AT_FDCWD, "/system/build.prop", O_RDONLY, 0);
    if (fd < 0) return 0;
    long n = sys_read(fd, buf, sizeof buf - 1);
    sys_close(fd);
    if (n <= 0) return 0;
    buf[n] = 0;
#ifdef ODJI_TARGET_G3
    /* The key can be past the first 8 KiB: scan all of the file, and keep a
     * tail so a match across two reads is not lost. */
    fd = (int)sys_openat(AT_FDCWD, "/system/build.prop", O_RDONLY, 0);
    if (fd < 0) return 0;
    int have = 0, found = 0;
    for (int guard = 0; guard < 64 && !found; guard++) {
        n = sys_read(fd, buf + have, (long)sizeof buf - 1 - have);
        if (n <= 0) break;
        have += (int)n;
        buf[have] = 0;
        found = s_contains(buf, "ro.build.version.incremental=38460\n");
        if (have > 64) {
            m_copy(buf, buf + have - 64, 64);
            have = 64;
        }
    }
    sys_close(fd);
    return found;
#else
    return s_contains(buf, "ro.build.version.incremental=29024");
#endif
}

/* ---- resolver / EW symbols -------------------------------------------- */

typedef void  (*fn_voidp)(void *);
typedef void *(*fn_newstr)(const char *);
typedef int   (*fn_size)(void *);
typedef void *(*fn_at)(void *, int);
typedef int   (*fn_setnoi)(void *, int);
typedef int   (*fn_pcreate)(unsigned long *, const void *, void *(*)(void *), void *);
typedef int   (*fn_dladdr)(const void *, void *);

static void *(*g_resolve)(void *handle, const char *name);
static fn_voidp g_orig_reload;
static fn_voidp g_orig_dismiss;
static fn_newstr g_new_str;
static fn_setnoi g_set_noi;
static fn_pcreate g_pthread_create;
static fn_dladdr g_dladdr;

static void *g_ew_base;
static void *g_main_vmt;
static void *g_more_vmt;
static int g_patched_main;
static int g_patched_more;

static void *g_ds;
#ifdef ODJI_TARGET_G3
#define DS_VMT_SLOTS   64
#else
#define DS_VMT_SLOTS   32
#endif
static void *g_ds_vmt[DS_VMT_SLOTS];
static fn_size g_orig_size;
static fn_at g_orig_at;
static int g_wrapped;

static unsigned char g_item[256] __attribute__((aligned(8)));
static unsigned char g_act[64] __attribute__((aligned(8)));
static int g_item_ready;
static int g_action_id;
#ifdef ODJI_TARGET_G3
static void *g_item_obj;                 /* locked EW MxBindableMenuItemData */
static void (*g_lock)(void *);           /* EwLockObject                     */
#endif

#define SLOT_RELOAD    55
#define SLOT_DISMISS   57
#define SLOT_POST      60
#define DS_SIZE        11
#define DS_AT          12
#define DS_OFFSET      (73 * 8)
#define GOT_MAIN       0x6316bf0UL
#define GOT_MORE       0x6319460UL

#ifdef ODJI_TARGET_G3
/* Statically derived from the 38460 libew_gls.so (see README). */
#define SLOT_PRE       59
#define EW_VMT_MAGIC   0x434c4153UL      /* slot 0 of every EW class vtable */
#define VMT_PARENT     2                 /* slot 2 = parent class vtable    */
#define VMT_SIZES      4                 /* low 32 bits = instance size     */
#define MENU_VMT_SLOTS 70
#define ITEM_SIZE      0x98              /* MxBindableMenuItemData          */
#define ACT_SIZE       0x30              /* MxBindableMenuItemActionValue   */

static void **g_menu_base_vmt;           /* __vmt_MxBindableAbstractMenu    */
static void **g_ds_base_vmt;             /* ..AbstractMenuDataSource        */
static void **g_item_vmt;                /* __vmt_MxBindableMenuItemData    */
static void **g_actval_vmt;              /* ..MenuItemActionValue           */
static int g_dead;                       /* a check failed: do nothing      */

static int vmt_ok(void **v)
{
    return v && !((unsigned long)v & 7) && (unsigned long)v[0] == EW_VMT_MAGIC;
}

/* 1 if class vtable v is base or comes from base (parent chain, slot 2). */
static int vmt_is_a(void **v, void **base)
{
    for (int depth = 0; depth < 16; depth++) {
        if (!vmt_ok(v)) return 0;
        if (v == base) return 1;
        v = (void **)v[VMT_PARENT];
    }
    return 0;
}

/* Index of fn in v[8..n), or -1 if it is absent or there twice. */
static int vmt_find(void **v, int n, void *fn)
{
    int hit = -1;
    for (int i = 8; i < n; i++) {
        if (v[i] != fn) continue;
        if (hit >= 0) return -1;
        hit = i;
    }
    return hit;
}
#endif

/* ---- vtable helpers ---------------------------------------------------- */

static int patch_slot(void **v, int slot, void *new_fn, void **out_orig)
{
    void *cur = v[slot];
    if (!cur || cur == new_fn) return cur == new_fn;
    *out_orig = cur;
    unsigned long page = (unsigned long)&v[slot] & ~4095UL;
    if (sys_mprotect((void *)page, 8192, PROT_READ | PROT_WRITE) < 0)
        return 0;
    v[slot] = new_fn;
    sys_mprotect((void *)page, 8192, PROT_READ);
    return 1;
}

static int patch_ds(void *ds)
{
    if (!ds) return 0;
    void **v = *(void ***)ds;
    if (!v) return 0;
    if (v[DS_SIZE] == (void *)0) return 0;

    g_orig_size = (fn_size)v[DS_SIZE];
    g_orig_at = (fn_at)v[DS_AT];
    if (!g_orig_size || !g_orig_at) return 0;

#ifdef ODJI_TARGET_G3
    /* The copy must hold the full class table: the next table starts with
     * the EW magic. No magic in range = unknown size = do not wrap. */
    int nslots = 0;
    for (int i = 13; i <= DS_VMT_SLOTS; i++) {
        if ((unsigned long)v[i] == EW_VMT_MAGIC) { nslots = i; break; }
    }
    if (!nslots) {
        log_line("G3: data source vtable size unknown; not wrapped");
        return 0;
    }
    m_zero(g_ds_vmt, sizeof g_ds_vmt);
    for (int i = 0; i < nslots; i++) g_ds_vmt[i] = v[i];
#else
    for (int i = 0; i < 32; i++) g_ds_vmt[i] = v[i];
#endif
    g_ds_vmt[DS_SIZE] = (void *)0; /* set below after wrap functions exist */
    g_ds_vmt[DS_AT] = (void *)0;
    g_ds = ds;
    return 1;
}

/* ---- data-source wrapper ---------------------------------------------- */

static int wrap_size(void *ds)
{
    if (!g_orig_size) return 0;
#ifdef ODJI_TARGET_G3
    if (!g_item_ready) return g_orig_size(ds);   /* no row: stock list */
#endif
    if (ds == g_ds) return g_orig_size(ds) + 1;
    return g_orig_size(ds);
}

static void *wrap_at(void *ds, int index)
{
    if (!g_orig_at) return 0;
#ifdef ODJI_TARGET_G3
    if (!g_item_ready) return g_orig_at(ds, index);
#endif
    if (ds == g_ds) {
#ifdef ODJI_TARGET_G3
        /* G3: our row is the last one (below "More") */
        int n = g_orig_size(ds);
        if (index == n) return g_item_obj;
        return g_orig_at(ds, index);
#else
        if (index == 0) return g_item_ready ? g_item : g_orig_at(ds, 0);
#endif
        return g_orig_at(ds, index - 1);
    }
    return g_orig_at(ds, index);
}

static void install_wrap(void *ds)
{
    g_ds_vmt[DS_SIZE] = (void *)wrap_size;
    g_ds_vmt[DS_AT] = (void *)wrap_at;
    *(void ***)ds = g_ds_vmt;   /* the data-source object itself is writable */
    g_wrapped = 1;
    log_line("data source wrapped");
}

/* ---- item construction ------------------------------------------------- */

/* The single ODJI row cycles through the host action hub commands. The host
 * daemon (mods/host/menu_actions.py) executes each and consumes the file. */
static const char *const MENU_CYCLE[] = {"analog", "open", "capture", "status", "close"};
static int g_cycle;

static const char *menu_next_cmd(int *idx)
{
    int n = (int)(sizeof MENU_CYCLE / sizeof MENU_CYCLE[0]);
    if (*idx < 0) *idx = 0;
    const char *c = MENU_CYCLE[*idx % n];
    *idx = (*idx + 1) % n;
    return c;
}

#ifdef ODJI_TARGET_G3
static int g3_page_action(void *sender);
#endif

static void menu_action(void *obj, void *sender)
{
    (void)obj;
    (void)sender;
#ifdef ODJI_TARGET_G3
    if (g3_page_action(sender)) return;   /* native page opened */
#endif
#ifdef ODJI_MENU_FIXED_CMD
    (void)menu_next_cmd;
    (void)g_cycle;
    write_cmd(ODJI_MENU_FIXED_CMD);     /* same command on every press */
#else
    write_cmd(menu_next_cmd(&g_cycle));
#endif
}

#ifdef ODJI_TARGET_G3
/* ---- read-only probe: name what each stock row holds (one time) -------- */
static void log_sym(const char *k, unsigned long p)
{
    char buf[200];
    int i = 0;
    while (*k && i < 40) buf[i++] = *k++;
    void *info[4] = {0, 0, 0, 0};
    const char *nm = 0;
    if (p && !(p & 7) && g_dladdr && g_dladdr((void *)p, info) && info[2] &&
        info[3] == (void *)p)
        nm = (const char *)info[2];
    if (nm) { while (*nm && i < 190) buf[i++] = *nm++; buf[i] = 0; log_line(buf); }
    else { buf[i] = 0; log_kv(buf, p); }
}

static void log_xstr(const char *k, unsigned long p)
{
    char buf[120];
    int i = 0;
    while (*k && i < 30) buf[i++] = *k++;
    if (p && !(p & 1)) {
        const unsigned short *w = (const unsigned short *)p;
        for (int j = 0; j < 60 && w[j]; j++) buf[i++] = (w[j] < 128 && w[j] >= 32) ? (char)w[j] : '?';
    }
    buf[i] = 0;
    log_line(buf);
}

static void probe_rows(void *ds)
{
    static int done;
    if (done || !g_orig_size || !g_orig_at) return;
    done = 1;
    int n = g_orig_size(ds);
    log_kv("PROBE rows=", (unsigned long)n);
    for (int r = 0; r < n && r < 24; r++) {
        unsigned long *t = (unsigned long *)g_orig_at(ds, r);
        log_kv("PROBE row ", (unsigned long)r);
        if (!t || ((unsigned long)t & 7)) continue;
        log_sym(" item=", t[0]);
        log_xstr(" title=", t[16]);
        log_xstr(" sub=", t[17]);
        for (int f = 1; f < 19; f++) {
            if (f == 16 || f == 17) continue;
            unsigned long v = t[f];
            if (!v || (v & 7)) continue;
            unsigned long *o = (unsigned long *)v;
            /* object fields: name its class vtable */
            void *info[4] = {0, 0, 0, 0};
            if (g_dladdr && g_dladdr((void *)v, info) && info[1] == g_ew_base) {
                char k[24] = " f__ sym=";
                k[2] = (char)('0' + f / 10); k[3] = (char)('0' + f % 10);
                log_sym(k, v);
                continue;
            }
            if (vmt_ok((void **)o[0])) {
                char k[24] = " f__ obj=";
                k[2] = (char)('0' + f / 10); k[3] = (char)('0' + f % 10);
                log_sym(k, o[0]);
                if (o[0] == (unsigned long)g_actval_vmt || f == 4) {
                    for (int q = 1; q < 6; q++) {
                        unsigned long u = o[q];
                        char kk[24] = "   v_=";
                        kk[4] = (char)('0' + q);
                        if (u && !(u & 7) && vmt_ok(*(void ***)u)) log_sym(kk, *(unsigned long *)u);
                        else log_sym(kk, u);
                    }
                }
            }
        }
    }
}

/* ---- native page (G3) -------------------------------------------------
 * The stock rows "Transmission", "Settings" and "More" open their page with
 * MxMenuDefinitionMenuItem_subMenuAction, which does (verified in 38460):
 *     PopUp(MxBindableMenuItem__Menu(sender), menuDef->+0x78 (menu class),
 *           MxMenuDefinitionMenu_LoadMenuDataSource(menuDef))
 * We do the same with the stock page class and a stock data source class
 * (MxMenuDefinitionabstractMenuDataSource) filled by its own AppendItem with
 * stock MxBindableMenuItemData + MxBindableMenuItemActionValue objects, all
 * made by EwNewObjectIndirect, so the stock UI draws and drives the page.
 * Opt-in: /data/local/tmp/odji/menu-page-on. Any doubt: the row falls back
 * to the overlay command.                                                   */

typedef void *(*fn_newobj)(const void *cls, void *arg);
typedef void  (*fn_setact)(void *act, void *obj, void *method);
typedef int   (*fn_append)(void *ds, void *item);
typedef void *(*fn_popup)(void *parent, const void *cls, void *ds);
typedef void *(*fn_menuof)(void *item);

static fn_newobj g_newobj;
static fn_setact g_setact;
static fn_append g_append;
static fn_popup  g_popup;
static fn_menuof g_menuof;
static void **g_mdds_vmt;     /* __vmt_MxMenuDefinitionabstractMenuDataSource */
static void **g_mitem_vmt;    /* __vmt_MxBindableMenuItem (row view)          */
static void  *g_submenu_fn;   /* MxMenuDefinitionMenuItem_subMenuAction       */
static void **g_page_cls;     /* menu class of the stock pages                */
static int    g_page_ok;      /* all of the above resolved and checked        */

#define PAGE_FLAG  STATE_DIR "/menu-page-on"
#define SV_OFF_PATH     STATE_DIR "/sdr-view-off"
#define VIDEO_STOP_PATH STATE_DIR "/video-stop"
static void sys_unlink(const char *path);
static void touch_file(const char *path);
#define ACMD_PATH  STATE_DIR "/analog.cmd"
#define ACONF_PATH STATE_DIR "/analog.conf"
/* Mode switch (v0.4): the menu only writes a request; autostart/modo.sh (root,
 * started at boot) does the work.  "analog" = hook the radio now (no reboot);
 * "digital" = remember digital and reboot (the hook cannot be undone live). */
#define MODE_REQ_PATH STATE_DIR "/modo.req"

static void mode_request(const char *mode)
{
    int fd = (int)sys_openat(AT_FDCWD, MODE_REQ_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) { log_line("mode: request not written"); return; }
    sys_write(fd, mode, s_len(mode));
    sys_write(fd, "\n", 1);
    sys_close(fd);
    log_line(mode);
}

static const char *const PG_BANDS[6] = {"A", "B", "E", "F", "R", "H"};
static const char *const PG_BAND_NAMES[6] = {
    "A  Boscam A", "B  Boscam B", "E  Boscam E", "F  Fatshark", "R  Raceband", "H  Banda H"
};
static const int PG_FREQ[6][8] = {
    {5865,5845,5825,5805,5785,5765,5745,5725},
    {5733,5752,5771,5790,5809,5828,5847,5866},
    {5705,5685,5665,5645,5885,5905,5925,5945},
    {5740,5760,5780,5800,5820,5840,5860,5880},
    {5658,5695,5732,5769,5806,5843,5880,5917},
    {5653,5703,5753,5803,5853,5903,5953,6003},   /* H8 is above the radio (5969): the engine refuses it */
};
static int g_band = 3, g_chan = 0, g_state_loaded;

/* one object per row kind: the action object tells which row was pressed */
enum { PG_VIEW, PG_BAND, PG_CHAN, PG_SEARCH, PG_CLOSE,
       PG_DIGITAL, PG_DIG_YES, PG_DIG_NO,
       PG_BSEL0 = 16, PG_CSEL0 = 32 };
static void *g_pg_act[48];   /* action value object of each row (last build) */

static void g3_page_resolve(void)
{
    g_newobj = (fn_newobj)g_resolve((void *)0, "EwNewObjectIndirect");
    g_lock = (void (*)(void *))g_resolve((void *)0, "EwLockObject");
    g_setact = (fn_setact)g_resolve((void *)0, "MxBindableMenuItemActionValue_OnSetAction");
    g_append = (fn_append)g_resolve((void *)0, "MxMenuDefinitionabstractMenuDataSource_AppendItem");
    g_popup  = (fn_popup)g_resolve((void *)0, "MxBindableAbstractMenu_PopUp");
    g_menuof = (fn_menuof)g_resolve((void *)0, "MxBindableMenuItem__Menu");
    g_mdds_vmt = (void **)g_resolve((void *)0, "__vmt_MxMenuDefinitionabstractMenuDataSource");
    g_mitem_vmt = (void **)g_resolve((void *)0, "__vmt_MxBindableMenuItem");
    g_submenu_fn = g_resolve((void *)0, "MxMenuDefinitionMenuItem_subMenuAction");
    if (!g_newobj || !g_lock || !g_setact || !g_append || !g_popup || !g_menuof ||
        !vmt_ok(g_mdds_vmt) || !vmt_ok(g_mitem_vmt) || !g_submenu_fn ||
        !vmt_is_a(g_mdds_vmt, g_ds_base_vmt)) {
        log_line("G3 page: symbols missing; page off");
        return;
    }
    log_line("G3 page: symbols ok");
}

/* Take the page class from a stock row that opens a stock page. */
static void g3_find_page_cls(void *ds)
{
    if (g_page_cls || !g_submenu_fn || !g_orig_size || !g_orig_at) return;
    int n = g_orig_size(ds);
    for (int i = 0; i < n && i < 32; i++) {
        unsigned long *t = (unsigned long *)g_orig_at(ds, i);
        if (!t || ((unsigned long)t & 7) || (void **)t[0] != g_item_vmt) continue;
        unsigned long *a = (unsigned long *)t[4];
        if (!a || ((unsigned long)a & 7) || (void **)a[0] != g_actval_vmt) continue;
        if ((void *)a[5] != g_submenu_fn) continue;
        unsigned long *mi = (unsigned long *)a[4];          /* MenuItem   */
        if (!mi || ((unsigned long)mi & 7) || !vmt_ok((void **)mi[0])) continue;
        unsigned long *md = (unsigned long *)mi[6];         /* +0x30 Menu */
        if (!md || ((unsigned long)md & 7) || !vmt_ok((void **)md[0])) continue;
        void **cls = (void **)md[15];                       /* +0x78      */
        if (!vmt_is_a(cls, g_menu_base_vmt)) continue;
        log_sym("G3 page: candidate class=", (unsigned long)cls);
        /* prefer the plain Settings page: Transmission adds pilot/viewer tabs */
        void *info[4] = {0, 0, 0, 0};
        const char *nm = (g_dladdr && g_dladdr(cls, info) && info[2]) ? (const char *)info[2] : "";
        int score = s_contains(nm, "Setting") ? 3 : s_contains(nm, "Transmission") ? 1 : 2;
        static int best;
        if (score > best) { best = score; g_page_cls = cls; }
    }
    if (g_page_cls) log_sym("G3 page: class=", (unsigned long)g_page_cls);
    g_page_ok = g_page_cls && g_newobj && g_setact && g_append && g_popup &&
                g_menuof && vmt_ok(g_mdds_vmt);
    if (!g_page_ok) log_line("G3 page: no stock page class; page off");
}

static int parse_int(const char *s) { int v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }

#define PSTATE_PATH STATE_DIR "/menu-page.state"   /* our last choice */

static void g3_load_state(void)
{
    if (g_state_loaded) return;
    g_state_loaded = 1;
    char buf[2048];
    int fd = (int)sys_openat(AT_FDCWD, PSTATE_PATH, O_RDONLY, 0);
    if (fd < 0) fd = (int)sys_openat(AT_FDCWD, ACONF_PATH, O_RDONLY, 0);
    if (fd < 0) return;
    long n = sys_read(fd, buf, sizeof buf - 1);
    sys_close(fd);
    if (n <= 0) return;
    buf[n] = 0;
    for (int i = 0; i < n; i++) {
        if (i && buf[i - 1] != '\n') continue;
        const char *l = buf + i;
        if (l[0]=='b' && l[1]=='a' && l[2]=='n' && l[3]=='d' && l[4]=='=') {
            for (int b = 0; b < 6; b++)
                if (l[5] == PG_BANDS[b][0] && (l[6] == '\n' || !l[6])) g_band = b;
        }
        if (l[0]=='c' && l[1]=='h' && l[2]=='a' && l[3]=='n' && l[4]=='n' &&
            l[5]=='e' && l[6]=='l' && l[7]=='=') {
            int c = parse_int(l + 8);
            if (c >= 0 && c < 8) g_chan = c;
        }
    }
}

static void append_acmd(const char *line)
{
    int fd = (int)sys_openat(AT_FDCWD, ACMD_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    sys_write(fd, line, s_len(line));
    sys_write(fd, "\n", 1);
    sys_close(fd);
    log_line(line);
}

static int put_s(char *b, int i, const char *s) { while (*s) b[i++] = *s++; return i; }
static int put_d(char *b, int i, int v)
{
    char t[12]; int n = 0;
    if (v == 0) t[n++] = '0';
    while (v > 0) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) b[i++] = t[--n];
    return i;
}

static void g3_tune(void)
{
    char b[96]; int i = 0;
    i = put_s(b, i, "set-mode analog band ");
    i = put_s(b, i, PG_BANDS[g_band]);
    i = put_s(b, i, " ch ");
    i = put_d(b, i, g_chan + 1);
    i = put_s(b, i, " freq ");
    i = put_d(b, i, PG_FREQ[g_band][g_chan]);
    b[i] = 0;
    append_acmd(b);
    /* keep the choice for the next UI start (same keys as analog.conf) */
    i = put_s(b, 0, "band="); i = put_s(b, i, PG_BANDS[g_band]);
    i = put_s(b, i, "\nchannel="); i = put_d(b, i, g_chan); b[i++] = '\n'; b[i] = 0;
    int fd = (int)sys_openat(AT_FDCWD, PSTATE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { sys_write(fd, b, i); sys_close(fd); }
}

static void pg_row_action(void *obj, void *sender);

/* New stock row: item data + action value; title is plain Latin-1. */
static int pg_add(void *ds, const char *title, int id)
{
    void *item = g_newobj(g_item_vmt, 0);
    void *act = g_newobj(g_actval_vmt, 0);
    void *str = g_new_str(title);
    if (!item || !act || !str) return 0;
    g_setact(act, act, (void *)pg_row_action);   /* slot object = real object */
    g_pg_act[id] = act;
    ((unsigned long *)item)[4] = (unsigned long)act;     /* +0x20 value */
    ((unsigned long *)item)[16] = (unsigned long)str;    /* +0x80 title */
    *(int *)((char *)item + 0x90) = 18;   /* row kind: 18 = action row, as the
                                             stock Action4 callers pass (0 = label) */
    g_append(ds, item);
    return 1;
}

static void *pg_build(int page)
{
    void *ds = g_newobj(g_mdds_vmt, 0);
    if (!ds) return 0;
    char b[64]; int i;
    if (page == 0) {
        pg_add(ds, "V\xed" "deo anal\xf3" "gico", PG_VIEW);
        i = put_s(b, 0, "Banda: "); i = put_s(b, i, PG_BAND_NAMES[g_band]); b[i] = 0;
        pg_add(ds, b, PG_BAND);
        i = put_s(b, 0, "Canal: "); i = put_d(b, i, g_chan + 1);
        i = put_s(b, i, "   "); i = put_d(b, i, PG_FREQ[g_band][g_chan]); i = put_s(b, i, " MHz"); b[i] = 0;
        pg_add(ds, b, PG_CHAN);
        pg_add(ds, "Buscar canais", PG_SEARCH);
        pg_add(ds, "Voltar ao digital", PG_DIGITAL);
    } else if (page == 3) {
        pg_add(ds, "Sim: voltar ao digital", PG_DIG_YES);
        pg_add(ds, "Cancelar", PG_DIG_NO);
    } else if (page == 1) {
        for (int k = 0; k < 6; k++) {
            i = put_s(b, 0, k == g_band ? "> " : "   ");
            i = put_s(b, i, PG_BAND_NAMES[k]); b[i] = 0;
            pg_add(ds, b, PG_BSEL0 + k);
        }
    } else {
        for (int k = 0; k < 8; k++) {
            i = put_s(b, 0, k == g_chan ? "> " : "   ");
            i = put_s(b, i, PG_BANDS[g_band]); i = put_d(b, i, k + 1);
            i = put_s(b, i, "   "); i = put_d(b, i, PG_FREQ[g_band][k]); i = put_s(b, i, " MHz"); b[i] = 0;
            pg_add(ds, b, PG_CSEL0 + k);
        }
    }
    return ds;
}

/* The menu that owns the pressed row, or 0. */
static void *pg_menu_of(void *sender)
{
    if (!sender || ((unsigned long)sender & 7)) return 0;
    if (!vmt_is_a(*(void ***)sender, g_mitem_vmt)) return 0;
    void *m = g_menuof(sender);
    if (!m || ((unsigned long)m & 7) || !vmt_is_a(*(void ***)m, g_menu_base_vmt)) return 0;
    return m;
}

static int pg_open(void *sender, int page)
{
    void *parent = pg_menu_of(sender);
    if (!parent) { log_line("G3 page: sender is not a menu row"); return 0; }
    void *ds = pg_build(page);
    if (!ds) return 0;
    void *m = g_popup(parent, g_page_cls, ds);
    log_kv("G3 page: opened ", (unsigned long)page);
    return m != 0;
}

/* Close the list page and refresh the main page under it. */
static void pg_back_to_root(void *sender)
{
    void *sub = pg_menu_of(sender);
    if (!sub) return;
    void *root = *(void **)((char *)sub + 0x258);          /* PopUp parent */
    void **sv = *(void ***)sub;
    ((fn_voidp)sv[SLOT_DISMISS])(sub);
    if (root && !((unsigned long)root & 7) &&
        *(void ***)root == g_page_cls) {
        void *ds = pg_build(0);
        typedef void (*fn_setds)(void *, void *);
        static fn_setds setds;
        if (!setds) setds = (fn_setds)g_resolve((void *)0, "MxBindableAbstractMenu_OnSetDataSource");
        if (ds && setds) {
            setds(root, ds);
            ((fn_voidp)(*(void ***)root)[SLOT_RELOAD])(root);
        }
    }
}

static void pg_row_action(void *obj, void *sender)
{
    int id = -1;
    for (int k = 0; k < 48; k++) if (obj && g_pg_act[k] == obj) { id = k; break; }
    if (id < 0) return;
    switch (id) {
    case PG_VIEW: {
        /* Close this page and the stock menu now, then show the video. */
        sys_unlink(VIDEO_STOP_PATH);
        void *pg = pg_menu_of(sender);
        void *root = pg ? *(void **)((char *)pg + 0x258) : 0;   /* PopUp parent */
        if (pg) ((fn_voidp)(*(void ***)pg)[SLOT_DISMISS])(pg);
        if (root && !((unsigned long)root & 7) && *(void **)root == g_main_vmt)
            ((fn_voidp)(*(void ***)root)[SLOT_DISMISS])(root);   /* our hook -> stock */
        sys_unlink(SV_OFF_PATH);
        log_line("video: on now");
        g3_load_state();
        g3_tune();                   /* the remembered channel, for the analog engine (analog.cmd) */
        mode_request("analog");      /* radio off (digital boot): modo.sh hooks it */
        return;
    }
    case PG_CLOSE:  touch_file(VIDEO_STOP_PATH); log_line("video: stopped"); return;
    case PG_DIGITAL: pg_open(sender, 3); return;
    case PG_DIG_YES:
        touch_file(VIDEO_STOP_PATH);
        mode_request("digital");     /* modo.sh saves it and reboots */
        pg_back_to_root(sender);
        return;
    case PG_DIG_NO:  pg_back_to_root(sender); return;
    case PG_SEARCH: append_acmd("search all"); write_cmd("analog"); return;
    case PG_BAND:   pg_open(sender, 1); return;
    case PG_CHAN:   pg_open(sender, 2); return;
    default: break;
    }
    if (id >= PG_BSEL0 && id < PG_BSEL0 + 6) {
        g_band = id - PG_BSEL0;
        g3_tune();
        pg_back_to_root(sender);
    } else if (id >= PG_CSEL0 && id < PG_CSEL0 + 8) {
        g_chan = id - PG_CSEL0;
        g3_tune();
        pg_back_to_root(sender);
    }
}

/* ---- screen shot for tests: touch $D/ui-shot -> $D/ui-shot-N.raw ------
 * Copies each live 1920x1080 ARGB UI surface (dmabuf mappings of 0x7e9000
 * bytes in this process). Read-only on the surfaces. Opt-in: ui-shot-on.   */
static unsigned long hex_at(const char *s, int *i)
{
    unsigned long v = 0;
    for (;;) {
        char c = s[*i];
        int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
        if (d < 0) break;
        v = v * 16 + (unsigned long)d;
        (*i)++;
    }
    return v;
}

static void sys_unlink(const char *path)
{
    register long x0 __asm__("x0") = AT_FDCWD;
    register long x1 __asm__("x1") = (long)path;
    register long x2 __asm__("x2") = 0;
    register long x8 __asm__("x8") = 35;   /* __NR_unlinkat */
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
}

static void shot_once(void)
{
    static char maps[131072];
    int fd = (int)sys_openat(AT_FDCWD, "/proc/self/maps", O_RDONLY, 0);
    if (fd < 0) return;
    long n = 0, k;
    while (n < (long)sizeof maps - 1 && (k = sys_read(fd, maps + n, (long)sizeof maps - 1 - n)) > 0) n += k;
    sys_close(fd);
    maps[n] = 0;
    int idx = 0;
    for (int i = 0; i < n; ) {
        int ls = i;
        while (i < n && maps[i] != '\n') i++;
        maps[i] = 0;
        if (s_contains(maps + ls, "dmabuf") && s_contains(maps + ls, "rw-s")) {
            int j = ls;
            unsigned long a = hex_at(maps, &j);
            j++;
            unsigned long b = hex_at(maps, &j);
            if ((b - a == 0x7e9000UL || b - a == 0x384000UL) && idx < 8) {
                char path[64];
                int p = put_s(path, 0, STATE_DIR "/ui-shot-");
                path[p++] = (char)('0' + idx); p = put_s(path, p, ".raw"); path[p] = 0;
                int o = (int)sys_openat(AT_FDCWD, path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (o >= 0) { sys_write(o, (void *)a, (long)(b - a)); sys_close(o); }
                idx++;
            }
        }
        i++;
    }
    log_kv("shot surfaces=", (unsigned long)idx);
}

static void *shot_thread(void *arg)
{
    (void)arg;
    for (;;) {
        sys_sleep_ms(300);
        if (file_exists(STATE_DIR "/ui-shot")) {
            sys_unlink(STATE_DIR "/ui-shot");
            shot_once();
        }
    }
    return 0;
}

/* ---- analog video vs stock menu ---------------------------------------
 * sdr-view paints the analog video over the UI unless sdr-view-off exists.
 * While the stock menu is open we pause it; when the menu closes we start it
 * again, unless the user chose "Fechar video" (video-stop).                */
static void touch_file(const char *path)
{
    int fd = (int)sys_openat(AT_FDCWD, path, O_WRONLY | O_CREAT, 0644);
    if (fd >= 0) sys_close(fd);
}

static void video_menu_opened(void)
{
    if (!file_exists(PAGE_FLAG)) return;
    if (!file_exists(SV_OFF_PATH)) { touch_file(SV_OFF_PATH); log_line("menu open: video paused"); }
}

static void video_menu_closed(void)
{
    if (!file_exists(PAGE_FLAG)) return;
    if (!file_exists(VIDEO_STOP_PATH) && file_exists(SV_OFF_PATH)) {
        sys_unlink(SV_OFF_PATH);
        log_line("menu closed: video on");
    }
}

/* BACK closes the stock menu without Dismiss. A closed menu leaves the view
 * tree: CoreView Owner (+0x30, see CoreGroup_Remove) goes to 0. Poll it. */
static void *volatile g_watch_menu;
static void *watch_thread(void *arg)
{
    (void)arg;
    void *last_owner = (void *)1; unsigned last_flags = 0xffffffffu; void *cur = 0;
    int zero = 0;
    for (;;) {
        sys_sleep_ms(150);
        void *m = g_watch_menu;
        if (!m) { cur = 0; continue; }
        if (m != cur) { cur = m; zero = 0; last_owner = (void *)1; last_flags = 0xffffffffu; }
        void *owner = *(void *volatile *)((char *)m + 0x30);
        unsigned flags = *(volatile unsigned *)((char *)m + 0x40);
        if (owner != last_owner || flags != last_flags) {
            if (file_exists(STATE_DIR "/menu-watch-log")) {
                log_kv("watch owner=", (unsigned long)owner);
                log_kv("watch flags=", (unsigned long)flags);
            }
            last_owner = owner; last_flags = flags;
        }
        if (!owner) {
            if (++zero >= 2) {
                video_menu_closed();
                g_watch_menu = 0;
            }
        } else zero = 0;
    }
    return 0;
}

static int g3_page_action(void *sender)
{
    if (!g_page_ok || !file_exists(PAGE_FLAG)) return 0;
    g3_load_state();
    return pg_open(sender, 0);
}

/* G3: clone only a stock row that is a MxBindableMenuItemData with a
 * MxBindableMenuItemActionValue at +0x20. Copy the exact instance sizes. */
static int prepare_item(void *ds)
{
    static int said;
    g_item_ready = 0;
    if (!g_new_str || !g_orig_size || !g_orig_at) return 0;
    int n = g_orig_size(ds);
    if (n < 1 || n > 64) return 0;

    unsigned long *tp = 0;
    for (int i = 0; i < n && !tp; i++) {
        unsigned long *t = (unsigned long *)g_orig_at(ds, i);
        if (!t || ((unsigned long)t & 7) || (void **)t[0] != g_item_vmt) continue;
        unsigned long *a = (unsigned long *)t[4];
        if (!a || ((unsigned long)a & 7) || (void **)a[0] != g_actval_vmt) continue;
        tp = t;
    }
    if (!tp) {
        if (!said) { said = 1; log_line("G3: no action row to use as template; no row added"); }
        return 0;
    }

    /* Real, locked EW objects: the GC walks rows and their action slots, so
     * a static fake object (or a non-object slot target) breaks it. */
    if (!g_item_obj) {
        if (!g_newobj || !g_setact || !g_lock) {
            if (said != 3) { said = 3; log_line("G3: object API missing; no row added"); }
            return 0;
        }
        void *it = g_newobj(g_item_vmt, 0);
        void *ac = g_newobj(g_actval_vmt, 0);
        if (!it || !ac) return 0;
        g_lock(it);
        g_lock(ac);
        g_setact(ac, ac, (void *)menu_action);   /* slot object = the value itself */
        unsigned long *d = (unsigned long *)it;
        for (int w = 5; w < ITEM_SIZE / 8; w++) d[w] = tp[w];  /* icon, conditions, kind */
        d[4] = (unsigned long)ac;
        d[6] = 0;                           /* +0x30: per-row view cache */
        void *title = g_new_str("Analog");
        void *sub = g_new_str("Analog Entry");
        if (!title) return 0;
        d[16] = (unsigned long)title;
        d[17] = sub ? (unsigned long)sub : 0;
        /* Icon: a stock bitmap resource by exported name (file menu-icon,
         * default DuImageQuickBarWifiScreen), loaded the stock way:
         * EwLoadResource(&resource, __vmt_ResourcesBitmap). */
        {
            char nm[80] = "DuImageQuickBarWifiScreen";
            int fd = (int)sys_openat(AT_FDCWD, STATE_DIR "/menu-icon", O_RDONLY, 0);
            if (fd >= 0) {
                long n = sys_read(fd, nm, sizeof nm - 1);
                sys_close(fd);
                if (n > 0) { nm[n] = 0; for (int q = 0; q < n; q++) if (nm[q] == '\n' || nm[q] == '\r') nm[q] = 0; }
            }
            void *(*loadres)(const void *, const void *) =
                (void *(*)(const void *, const void *))g_resolve((void *)0, "EwLoadResource");
            void **bvmt = (void **)g_resolve((void *)0, "__vmt_ResourcesBitmap");
            void *res = nm[0] == 'D' && nm[1] == 'u' ? g_resolve((void *)0, nm) : 0;
            void *bm = (loadres && vmt_ok(bvmt) && res) ? loadres(res, bvmt) : 0;
            if (bm && !((unsigned long)bm & 7) && vmt_is_a(*(void ***)bm, bvmt)) {
                d[5] = (unsigned long)bm;
                log_line("icon set");
            } else {
                log_line("icon: kept the stock one");
            }
        }
        g_item_obj = it;
    }
    g_item_ready = 1;
    if (said != 2) { said = 2; log_line("item ready"); }
    return 1;
}
#else
static int prepare_item(void *ds)
{
    if (!g_new_str || !g_orig_size || !g_orig_at) return 0;
    int n = g_orig_size(ds);
    if (n < 1) return 0;
    /* Use the first (always-enabled) stock row as the item template, as the
     * E420Z menuinject does; the Settings row is only an icon source. */
    int ti = 0;
    void *tmpl = g_orig_at(ds, ti);
    if (!tmpl) return 0;

    unsigned long *tp = (unsigned long *)tmpl;

    /* 64-byte action clone; [4]=object, [5]=method. */
    if (tp[4]) m_copy(g_act, (void *)tp[4], sizeof g_act);
    else m_zero(g_act, sizeof g_act);
    ((unsigned long *)g_act)[4] = (unsigned long)&g_action_id;
    ((unsigned long *)g_act)[5] = (unsigned long)menu_action;

    /* 256-byte item clone; [4]=action, [5]=icon, [16]=title, [17]=subtitle. */
    m_copy(g_item, tmpl, sizeof g_item);
    unsigned long *d = (unsigned long *)g_item;
    d[4] = (unsigned long)g_act;
    if (tp[5]) d[5] = tp[5];
    void *title = g_new_str("ODJI");
    void *sub = g_new_str("Mods");
    if (!title) return 0;
    d[16] = (unsigned long)title;
    d[17] = sub ? (unsigned long)sub : 0;
    g_item_ready = 1;
    log_line("item ready");
    return 1;
}
#endif

/* ---- Reload / Dismiss hooks ------------------------------------------- */

#ifdef ODJI_TARGET_G3
/* G3: the stock Reload reads Size/At itself and ends with Postreload, so the
 * wrap before the stock call is all that is necessary. */
static void hook_reload(void *self)
{
    static int said;
    if (!g_dead && self && *(void **)self == g_main_vmt) {
        video_menu_opened();
        g_watch_menu = self;
        void *ds = *(void **)((char *)self + DS_OFFSET);
        if (ds && !((unsigned long)ds & 7)) {
            void **dv = *(void ***)ds;
            if (g_wrapped && ds == g_ds && dv == g_ds_vmt) {
                prepare_item(ds);
            } else if (vmt_is_a(dv, g_ds_base_vmt)) {
                g_item_ready = 0;
                g_wrapped = 0;
                if (patch_ds(ds)) {
                    install_wrap(ds);
                    if (file_exists(STATE_DIR "/menu-probe-on")) probe_rows(ds);
                    prepare_item(ds);
                    g3_find_page_cls(ds);
                }
            } else {
                g_item_ready = 0;
                if (!said) { said = 1; log_line("G3: object at menu+0x248 is not a menu data source; no row added"); }
            }
        }
    }
    if (g_orig_reload) g_orig_reload(self);
}
#else
static void hook_reload(void *self)
{
    void *ds = *(void **)((char *)self + DS_OFFSET);
    if (ds) {
        if (!g_wrapped || ds != g_ds) {
            if (patch_ds(ds)) install_wrap(ds);
        }
        if (g_wrapped && ds == g_ds) prepare_item(ds);
    }

    if (g_orig_reload) g_orig_reload(self);

    if (ds && g_wrapped) {
        if (g_set_noi) g_set_noi(self, 0);
        void **v = *(void ***)self;
        if (v && v[SLOT_POST])
            ((fn_voidp)v[SLOT_POST])(self);
    }
}
#endif

static void hook_dismiss(void *self)
{
    if (g_orig_dismiss) g_orig_dismiss(self);
#ifdef ODJI_TARGET_G3
    if (!g_dead && self && *(void **)self == g_main_vmt) video_menu_closed();
#endif
}

static int patch_menu(void *vmt, const char *name, int *patched)
{
    if (!vmt || *patched) return 0;
    void **v = (void **)vmt;
    log_kv(name, (unsigned long)vmt);
    int r = patch_slot(v, SLOT_RELOAD, (void *)hook_reload, (void **)&g_orig_reload);
    int d = patch_slot(v, SLOT_DISMISS, (void *)hook_dismiss, (void **)&g_orig_dismiss);
    log_kv("reload=", (unsigned long)r);
    log_kv("dismiss=", (unsigned long)d);
    if (r && d) { *patched = 1; return 1; }
    return 0;
}

/* ---- late init thread -------------------------------------------------- */

static void refresh_vmts(void)
{
#ifdef ODJI_TARGET_G3
    return;                 /* G3: g_main_vmt comes from g3_verify() only */
#endif
    if (!g_ew_base) return;
    void *m = *(void **)((char *)g_ew_base + GOT_MAIN);
    void *o = *(void **)((char *)g_ew_base + GOT_MORE);
    if (m) g_main_vmt = m;
    if (o) g_more_vmt = o;
}

static int resolve_ew(void);

static void *late_thread(void *arg)
{
    (void)arg;
    for (int i = 0; i < 160; i++) {
        sys_sleep_ms(250);
#ifdef ODJI_TARGET_G3
        if (g_dead) {
            log_line("G3: checks failed; nothing patched");
            return 0;
        }
#endif
        if (!g_new_str || !g_set_noi || !g_ew_base) {
            if (!resolve_ew()) continue;
        }
        refresh_vmts();
        if (g_main_vmt && ((void **)g_main_vmt)[SLOT_RELOAD]) {
            if (patch_menu(g_main_vmt, "main", &g_patched_main) &&
                (!g_more_vmt || patch_menu(g_more_vmt, "more", &g_patched_more))) {
                log_line("late vtable patch done");
                return 0;
            }
        }
    }
    log_line("late vtable patch timeout");
    return 0;
}

/* ---- common init ------------------------------------------------------- */

/* Resolve the EW symbols and the object-vtable base. This MUST run late:
 * the n3mods loader preloads mods before dji_glasses has dlopen()ed
 * libew_gls.so, so the symbols are not visible at natartos_mod_init time. */
#ifdef ODJI_TARGET_G3
static int g3_fail(const char *what)
{
    log_line(what);
    g_dead = 1;
    g_main_vmt = 0;
    return 0;
}

/* Resolve all by exported name, then prove the static map. Returns 0 with
 * g_dead clear while libew_gls.so is not loaded yet (the thread tries again),
 * and 0 with g_dead set when a fact does not match (the thread stops). */
static int resolve_ew(void)
{
    if (!g_resolve || g_dead) return 0;
    void *reload = g_resolve((void *)0, "MxBindableAbstractMenu_Reload");
    if (!reload) return 0;                      /* library not loaded yet */

    g_new_str = (fn_newstr)g_resolve((void *)0, "EwNewStringAnsi");
    void *dismiss = g_resolve((void *)0, "MxBindableAbstractMenu_Dismiss");
    void *pre = g_resolve((void *)0, "MxBindableMenu_Prereload");
    void *post = g_resolve((void *)0, "MxBindableMenu_Postreload");
    void *ds_size = g_resolve((void *)0, "MxBindableAbstractMenuDataSource_Size");
    void *ds_at = g_resolve((void *)0, "MxBindableAbstractMenuDataSource_At");
    void **mv = (void **)g_resolve((void *)0, "__vmt_DuThemedControlsMainMenu");
    g_menu_base_vmt = (void **)g_resolve((void *)0, "__vmt_MxBindableAbstractMenu");
    g_ds_base_vmt = (void **)g_resolve((void *)0, "__vmt_MxBindableAbstractMenuDataSource");
    g_item_vmt = (void **)g_resolve((void *)0, "__vmt_MxBindableMenuItemData");
    g_actval_vmt = (void **)g_resolve((void *)0, "__vmt_MxBindableMenuItemActionValue");
    if (!g_new_str || !dismiss || !pre || !post || !ds_size || !ds_at || !mv ||
        !g_menu_base_vmt || !g_ds_base_vmt || !g_item_vmt || !g_actval_vmt)
        return g3_fail("G3: missing exported symbol");

    /* All must be in the same library image as Reload. */
    void *info[4] = {0, 0, 0, 0};
    void *info2[4] = {0, 0, 0, 0};
    if (!g_dladdr || g_dladdr(reload, info) == 0 || !info[1] ||
        g_dladdr(mv, info2) == 0 || info2[1] != info[1])
        return g3_fail("G3: main menu vtable is not in the Reload library");
    g_ew_base = info[1];

    if (!vmt_ok(mv) || !vmt_ok(g_ds_base_vmt) || !vmt_ok(g_item_vmt) ||
        !vmt_ok(g_actval_vmt) || !vmt_is_a(mv, g_menu_base_vmt))
        return g3_fail("G3: vtable magic or class parent mismatch");

    int sr = vmt_find(mv, MENU_VMT_SLOTS, reload);
    int sd = vmt_find(mv, MENU_VMT_SLOTS, dismiss);
    int sp = vmt_find(mv, MENU_VMT_SLOTS, pre);
    int so = vmt_find(mv, MENU_VMT_SLOTS, post);
    log_kv("G3 slot reload=", (unsigned long)sr);
    log_kv("G3 slot dismiss=", (unsigned long)sd);
    log_kv("G3 slot prereload=", (unsigned long)sp);
    log_kv("G3 slot postreload=", (unsigned long)so);
    if (sr != SLOT_RELOAD || sd != SLOT_DISMISS || sp != SLOT_PRE || so != SLOT_POST)
        return g3_fail("G3: menu slot map mismatch (want 55/57/59/60)");

    if (g_ds_base_vmt[DS_SIZE] != ds_size || g_ds_base_vmt[DS_AT] != ds_at)
        return g3_fail("G3: data source slot map mismatch (want 11 Size, 12 At)");

    if (((unsigned long)g_item_vmt[VMT_SIZES] & 0xffffffffUL) != ITEM_SIZE ||
        ((unsigned long)g_actval_vmt[VMT_SIZES] & 0xffffffffUL) != ACT_SIZE ||
        ((unsigned long)mv[VMT_SIZES] & 0xffffffffUL) < DS_OFFSET + 8)
        return g3_fail("G3: object size mismatch (item 0x98, action 0x30)");

    g_main_vmt = mv;
    g_more_vmt = 0;     /* G3 has a More menu too; it is left stock */
    log_kv("ew_base=", (unsigned long)g_ew_base);
    log_kv("main_vmt=", (unsigned long)mv);
    log_line("G3: all checks passed");
    g3_page_resolve();
    return 1;
}
#else
static int resolve_ew(void)
{
    if (!g_resolve) return 0;
    g_new_str = (fn_newstr)g_resolve((void *)0, "EwNewStringAnsi");
    g_set_noi = (fn_setnoi)g_resolve((void *)0, "CoreVerticalList_OnSetNoOfItems");
    void *reload = g_resolve((void *)0, "MxBindableAbstractMenu_Reload");
    if (!g_new_str || !g_set_noi || !reload) return 0;

    /* Dl_info: { const char *fname; void *fbase; const char *sname; void *saddr; } */
    void *info[4] = {0, 0, 0, 0};
    if (!g_dladdr || g_dladdr(reload, info) == 0 || !info[1]) return 0;
    g_ew_base = info[1];
    log_kv("new_str=", (unsigned long)g_new_str);
    log_kv("set_noi=", (unsigned long)g_set_noi);
    log_kv("reload_sym=", (unsigned long)reload);
    log_kv("ew_base=", (unsigned long)g_ew_base);
    return 1;
}
#endif

static void common_init(void)
{
    sys_mkdir(STATE_DIR);
    if (!file_exists(FLAG_PATH)) {
        log_line("disabled (no menu-inject-on flag)");
        return;
    }
    if (!supported_build()) {
#ifdef ODJI_TARGET_G3
        log_line("unsupported build (G3 build needs incremental 38460)");
#else
        log_line("unsupported build (need 0900/29024)");
#endif
        return;
    }
    if (!g_resolve) {
        log_line("no resolver");
        return;
    }

    g_pthread_create = (fn_pcreate)g_resolve((void *)0, "pthread_create");
    g_dladdr = (fn_dladdr)g_resolve((void *)0, "dladdr");
    log_kv("pthread=", (unsigned long)g_pthread_create);
    log_kv("dladdr=", (unsigned long)g_dladdr);
    if (!g_pthread_create || !g_dladdr) {
        log_line("missing libc symbols");
        return;
    }

    unsigned long tid = 0;
    if (g_pthread_create(&tid, 0, late_thread, 0) != 0) {
        log_line("pthread_create failed");
        return;
    }
    log_line("late thread started");
#ifdef ODJI_TARGET_G3
    unsigned long tid2 = 0;
    if (file_exists(STATE_DIR "/ui-shot-on"))
        g_pthread_create(&tid2, 0, shot_thread, 0);
    unsigned long tid3 = 0;
    g_pthread_create(&tid3, 0, watch_thread, 0);
#endif
}

/* ---- entry points ------------------------------------------------------ */

#ifdef ODJI_LOADER
#ifndef RTLD_NOW
#define RTLD_NOW 2
#endif
#ifndef RTLD_NOLOAD
#define RTLD_NOLOAD 4
#endif
static void *g_ew_handle;
static void *odji_resolve(void *handle, const char *name)
{
    (void)handle;
    void *p = dlsym(RTLD_DEFAULT, name);
    if (p) return p;
    /* libew_gls.so is loaded RTLD_LOCAL by dji_glasses; resolve from its
     * handle explicitly (the E420Z loader does the same). */
    if (!g_ew_handle) {
        g_ew_handle = dlopen("libew_gls.so", RTLD_NOW | RTLD_NOLOAD);
        if (!g_ew_handle)
            g_ew_handle = dlopen("/system/lib64/libew_gls.so",
                                 RTLD_NOW | RTLD_NOLOAD);
    }
    if (g_ew_handle) p = dlsym(g_ew_handle, name);
    return p;
}

static int odji_init(void)
{
    g_resolve = odji_resolve;
    common_init();
    return 0;
}

static void odji_exit(void) { }

static const odji_mod_t MOD = {
    .name = "menu-inject",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = odji_init,
    .exit = odji_exit,
    .register_menu = 0,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}
#endif

__attribute__((visibility("default")))
int natartos_mod_init(void *(*loader_dlsym)(void *, const char *))
{
    g_resolve = loader_dlsym;
    common_init();
    return 1;
}

__attribute__((visibility("default")))
int natartos_mod_register(void *(*loader_dlsym)(void *, const char *))
{
    (void)loader_dlsym;
    return 1;
}

/* ---- host-test hooks --------------------------------------------------- */
#ifdef ODJI_MENU_TEST
void odji_menu_test_reset(void)
{
    g_ds = 0; g_wrapped = 0; g_item_ready = 0;
    g_orig_size = 0; g_orig_at = 0;
}
void odji_menu_test_set_ds(void *ds) { g_ds = ds; g_wrapped = 0; }
int  odji_menu_test_prepare(void *ds) { return prepare_item(ds); }
int  odji_menu_test_wrap_size(void *ds) { return wrap_size(ds); }
void *odji_menu_test_wrap_at(void *ds, int i) { return wrap_at(ds, i); }
void *odji_menu_test_item(void) { return g_item; }
void odji_menu_test_set_fns(fn_size s, fn_at a) { g_orig_size = s; g_orig_at = a; }
void odji_menu_test_set_newstr(fn_newstr f) { g_new_str = f; }
void odji_menu_test_install_wrap(void *ds) { install_wrap(ds); }
const char *odji_menu_test_next_cmd(int *idx) { return menu_next_cmd(idx); }
#endif
