/*
 * HitmanFOVFix.asi - Hitman: Blood Money first-person + inventory FOV fix
 *
 * The game hard-codes a horizontal FOV of 80 for the first-person camera and
 * 50 for the inventory menu's 3D item view. Both were tuned for 4:3 screens, so
 * on wide/ultrawide screens they crop away most of the vertical view.
 * This plugin converts them to "Hor+" for your resolution (same vertical view
 * as 4:3), with optional multipliers / manual overrides in HitmanFOVFix.ini.
 *
 * It finds the code by byte pattern, so it works on any build whose code
 * matches (disc / GOG / Steam after the Steam DRM has decrypted the exe).
 * Nothing is changed on disk; everything happens in memory while the game runs.
 *
 * Build (clang + lld, no Windows SDK needed) - see build.sh.
 */

typedef unsigned int   DWORD;
typedef int            BOOL;
typedef void          *HANDLE;
typedef void          *HMODULE;
typedef unsigned char  BYTE;
typedef unsigned short WORD;
typedef unsigned int   SIZE_T;
#define WINAPI __stdcall
#define NULL ((void *)0)

typedef struct {
    void  *BaseAddress;
    void  *AllocationBase;
    DWORD  AllocationProtect;
    SIZE_T RegionSize;
    DWORD  State;
    DWORD  Protect;
    DWORD  Type;
} MEMORY_BASIC_INFORMATION;

__declspec(dllimport) HANDLE WINAPI CreateThread(void *, SIZE_T, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
__declspec(dllimport) void   WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL   WINAPI VirtualProtect(void *, SIZE_T, DWORD, DWORD *);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) DWORD  WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
__declspec(dllimport) DWORD  WINAPI GetPrivateProfileIntA(const char *, const char *, int, const char *);
__declspec(dllimport) DWORD  WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
__declspec(dllimport) HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL   WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL   WINAPI CloseHandle(HANDLE);
__declspec(dllimport) BOOL   WINAPI FlushInstructionCache(HANDLE, const void *, SIZE_T);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) BOOL   WINAPI DisableThreadLibraryCalls(HMODULE);
__declspec(dllimport) SIZE_T WINAPI VirtualQuery(const void *, MEMORY_BASIC_INFORMATION *, SIZE_T);
__declspec(dllimport) DWORD  WINAPI GetTickCount(void);

int _fltused = 0;

void *memset(void *d, int c, SIZE_T n) { BYTE *p = (BYTE *)d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, SIZE_T n) { BYTE *p = (BYTE *)d; const BYTE *q = (const BYTE *)s; while (n--) *p++ = *q++; return d; }

/* ------------------------------------------------------------------ strings */
static int  s_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void s_cpy(char *d, const char *s) { while ((*d++ = *s++)) {} }
static void s_cat(char *d, const char *s) { s_cpy(d + s_len(d), s); }

static void s_cat_uint(char *d, unsigned v, int base)
{
    char t[16]; int i = 0;
    const char *dig = "0123456789ABCDEF";
    do { t[i++] = dig[v % base]; v /= base; } while (v);
    d += s_len(d);
    if (base == 16) { *d++ = '0'; *d++ = 'x'; }
    while (i) *d++ = t[--i];
    *d = 0;
}

static void s_cat_float(char *d, double f)
{
    if (f < 0) { s_cat(d, "-"); f = -f; }
    unsigned whole = (unsigned)f;
    unsigned frac  = (unsigned)((f - whole) * 100.0 + 0.5);
    if (frac >= 100) { whole++; frac -= 100; }
    s_cat_uint(d, whole, 10);
    s_cat(d, ".");
    if (frac < 10) s_cat(d, "0");
    s_cat_uint(d, frac, 10);
}

static double s_atof(const char *s)
{
    double v = 0, scale = 1; int neg = 0, seen_dot = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') {
            if (seen_dot) { scale /= 10; v += (*s - '0') * scale; }
            else v = v * 10 + (*s - '0');
        } else if (*s == '.' && !seen_dot) seen_dot = 1;
        else break;
    }
    return neg ? -v : v;
}

/* --------------------------------------------------------------------- math */
#define PI 3.14159265358979323846

static double m_sqrt(double x) { return __builtin_sqrt(x); }

static double m_sin(double x) /* |x| <= ~pi/2 */
{
    double x2 = x * x, term = x, sum = x;
    for (int i = 1; i < 12; i++) { term *= -x2 / ((2 * i) * (2 * i + 1)); sum += term; }
    return sum;
}
static double m_cos(double x)
{
    double x2 = x * x, term = 1, sum = 1;
    for (int i = 1; i < 12; i++) { term *= -x2 / ((2 * i - 1) * (2 * i)); sum += term; }
    return sum;
}
static double m_tan(double x) { return m_sin(x) / m_cos(x); }

static double m_atan(double x) /* x >= 0 */
{
    if (x > 1.0) return PI / 2 - m_atan(1.0 / x);
    /* two halvings: atan(x) = 2*atan(x / (1 + sqrt(1 + x^2))) */
    double y = x / (1.0 + m_sqrt(1.0 + x * x));
    y = y / (1.0 + m_sqrt(1.0 + y * y));
    double y2 = y * y, term = y, sum = y;
    for (int i = 1; i < 25; i++) { term *= -y2; sum += term / (2 * i + 1); }
    return 4.0 * sum;
}

/* Convert a horizontal FOV tuned for 4:3 to the same vertical view at `aspect`. */
static double hor_plus(double fov43_deg, double aspect)
{
    double half = fov43_deg * PI / 360.0;
    double t = m_tan(half) * (aspect / (4.0 / 3.0));
    return m_atan(t) * 360.0 / PI;
}

/* ------------------------------------------------------------------ logging */
static char g_dir[512];      /* folder of this .asi, with trailing backslash */
static char g_log[16384];

static void log_line(const char *s) { if (s_len(g_log) + s_len(s) + 3 < (int)sizeof(g_log)) { s_cat(g_log, s); s_cat(g_log, "\r\n"); } }

static void log_flush(void)
{
    char path[600]; s_cpy(path, g_dir); s_cat(path, "HitmanFOVFix.log");
    HANDLE h = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 1, NULL, 2 /*CREATE_ALWAYS*/, 0x80, NULL);
    if (h == (HANDLE)-1) return;
    DWORD w; WriteFile(h, g_log, (DWORD)s_len(g_log), &w, NULL);
    CloseHandle(h);
}

/* --------------------------------------------------------------- PE + scan */
typedef struct { BYTE *start; DWORD size; } Range;
static Range g_exec[8]; static int g_nexec;
static BYTE *g_base; static DWORD g_image_size;

static void find_exec_sections(void)
{
    g_base = (BYTE *)GetModuleHandleA(NULL);
    BYTE *nt = g_base + *(DWORD *)(g_base + 0x3C);
    WORD nsec = *(WORD *)(nt + 6);
    WORD optsz = *(WORD *)(nt + 20);
    g_image_size = *(DWORD *)(nt + 24 + 56);
    BYTE *sec = nt + 24 + optsz;
    g_nexec = 0;
    for (int i = 0; i < nsec && g_nexec < 8; i++, sec += 40) {
        DWORD vsize = *(DWORD *)(sec + 8), va = *(DWORD *)(sec + 12), ch = *(DWORD *)(sec + 36);
        if (ch & 0x20000000 /*MEM_EXECUTE*/) { g_exec[g_nexec].start = g_base + va; g_exec[g_nexec].size = vsize; g_nexec++; }
    }
}

/* pattern: bytes, mask: 'x' = must match, '?' = any */
static BYTE *scan(const BYTE *pat, const char *mask)
{
    int n = s_len(mask);
    for (int r = 0; r < g_nexec; r++) {
        BYTE *p = g_exec[r].start, *end = p + g_exec[r].size - n;
        for (; p <= end; p++) {
            int i = 0;
            while (i < n && (mask[i] == '?' || p[i] == pat[i])) i++;
            if (i == n) return p;
        }
    }
    return NULL;
}

static int in_image(const void *p) { return (BYTE *)p >= g_base && (BYTE *)p < g_base + g_image_size; }

static int write_code(void *addr, const void *src, SIZE_T n)
{
    DWORD old;
    if (!VirtualProtect(addr, n, 0x40 /*PAGE_EXECUTE_READWRITE*/, &old)) return 0;
    memcpy(addr, src, n);
    VirtualProtect(addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), addr, n);
    return 1;
}

/* fild dword [fov]; push ecx; mov ecx,esi; fstp [esp]; call ...; mov ecx,eax; call PushFOV; mov byte [esi+20],1 */
static const BYTE  PAT_FP[]  = { 0xDB,0x05,0,0,0,0, 0x51, 0x8B,0xCE, 0xD9,0x1C,0x24, 0xE8,0,0,0,0, 0x8B,0xC8, 0xE8,0,0,0,0, 0xC6,0x46,0x20,0x01 };
static const char  MASK_FP[] = "xx????xxxxxxx????xxx????xxxx";
/* mov ecx,[esi+1FC0]; mov edx,[ecx]; push 50.0f; call [edx+1E8] (SetFOV) */
static const BYTE  PAT_INV[]  = { 0x8B,0x8E,0,0,0x00,0x00, 0x8B,0x11, 0x68,0x00,0x00,0x48,0x42, 0xFF,0x92,0xE8,0x01,0x00,0x00 };
static const char  MASK_INV[] = "xx??xxxxxxxxxxxxxxx";


/* -------------------------------------------------------- diagnostic hook */
/* Records every call to the camera's SetFOV (who called it, with what value)
   and samples the cameras' live FOV, so we can see what first person does. */
typedef struct { void *cam; DWORD caller; DWORD fovbits; DWORD count; DWORD first_ms; BYTE code[12]; } FovCall;
static volatile FovCall g_calls[64];
static volatile int g_ncalls, g_dirty;
static DWORD g_t0;
__attribute__((used)) void *g_tramp;
__attribute__((used)) DWORD g_inv_ret = 0xFFFFFFFF, g_inv_val, g_debug;
static BYTE g_tramp_buf[32];

__attribute__((used)) void record(void *cam, DWORD caller, DWORD fovbits)
{
    for (int i = 0; i < g_ncalls; i++)
        if (g_calls[i].caller == caller && g_calls[i].fovbits == fovbits && g_calls[i].cam == cam) { g_calls[i].count++; return; }
    if (g_ncalls >= 64) return;
    volatile FovCall *c = &g_calls[g_ncalls];
    c->cam = cam; c->caller = caller; c->fovbits = fovbits; c->count = 1; c->first_ms = GetTickCount() - g_t0;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((void *)(caller - 12), &mbi, sizeof(mbi)) && mbi.State == 0x1000)
        for (int k = 0; k < 12; k++) c->code[k] = ((BYTE *)caller)[k - 12];
    g_ncalls++; g_dirty = 1;
}

__attribute__((naked)) void setfov_hook(void)
{
    /* SetFOV(float) is __thiscall: ecx = camera, [esp] = return address, [esp+4] = FOV.
       eax/edx are scratch registers for the callee, so we may use them here. */
    __asm__ volatile(
        "movl (%esp), %eax\n\t"
        "cmpl _g_inv_ret, %eax\n\t"
        "jne 1f\n\t"
        "movl _g_inv_val, %eax\n\t"
        "movl %eax, 4(%esp)\n\t"
        "1:\n\t"
        "cmpl $0, _g_debug\n\t"
        "je 2f\n\t"
        "pushal\n\t"
        "pushfl\n\t"
        "movl 36(%esp), %eax\n\t"
        "movl 40(%esp), %edx\n\t"
        "pushl %edx\n\t"
        "pushl %eax\n\t"
        "pushl %ecx\n\t"
        "call _record\n\t"
        "addl $12, %esp\n\t"
        "popfl\n\t"
        "popal\n\t"
        "2:\n\t"
        "jmp *_g_tramp\n\t");
}

/* fld [esp+4]; fmul [deg2rad]; fld st0; fld [ecx+40]; fucompp; fnstsw ax; test ah,44; jnp */
static const BYTE PAT_SETFOV[]  = { 0xD9,0x44,0x24,0x04, 0xD8,0x0D,0,0,0,0, 0xD9,0xC0, 0xD9,0x41,0x40, 0xDA,0xE9, 0xDF,0xE0, 0xF6,0xC4,0x44, 0x7B,0x0F };
static const char PAT_SETFOV_M[] = "xxxxxx????xxxxxxxxxxxxxx";

static int install_setfov_hook(BYTE *target)
{
    DWORD old;
    memcpy(g_tramp_buf, target, 10);
    g_tramp_buf[10] = 0xE9;
    *(DWORD *)(g_tramp_buf + 11) = (DWORD)(target + 10) - (DWORD)(g_tramp_buf + 15);
    if (!VirtualProtect(g_tramp_buf, sizeof(g_tramp_buf), 0x40, &old)) return 0;
    g_tramp = g_tramp_buf;
    BYTE jmp[10] = { 0xE9, 0,0,0,0, 0x90,0x90,0x90,0x90,0x90 };
    *(DWORD *)(jmp + 1) = (DWORD)setfov_hook - (DWORD)(target + 5);
    return write_code(target, jmp, 10);
}

static float bits2f(DWORD b) { union { DWORD d; float f; } u; u.d = b; return u.f; }

static void diag_write(void)
{
    char line[256];
    char path[600]; s_cpy(path, g_dir); s_cat(path, "HitmanFOVFix_debug.log");
    static char buf[16384]; buf[0] = 0;
    s_cat(buf, "SetFOV calls (time ms | camera | caller | FOV | count | code before caller)\r\n");
    for (int i = 0; i < g_ncalls; i++) {
        volatile FovCall *c = &g_calls[i];
        line[0] = 0;
        s_cat_uint(line, c->first_ms, 10); s_cat(line, " | ");
        s_cat_uint(line, (unsigned)c->cam, 16); s_cat(line, " | ");
        s_cat_uint(line, c->caller, 16); s_cat(line, " | ");
        s_cat_float(line, bits2f(c->fovbits)); s_cat(line, " | x");
        s_cat_uint(line, c->count, 10); s_cat(line, " | ");
        for (int k = 0; k < 12; k++) { const char *h = "0123456789ABCDEF"; char t[4] = { h[c->code[k] >> 4], h[c->code[k] & 15], ' ', 0 }; s_cat(line, t); }
        if (s_len(buf) + s_len(line) + 4 < (int)sizeof(buf)) { s_cat(buf, line); s_cat(buf, "\r\n"); }
    }
    HANDLE hf = CreateFileA(path, 0x40000000, 1, NULL, 2, 0x80, NULL);
    if (hf == (HANDLE)-1) return;
    DWORD wr; WriteFile(hf, buf, (DWORD)s_len(buf), &wr, NULL); CloseHandle(hf);
}

/* fld [weaponfov]; sub esp,8C; fmul [deg2rad]; push esi; mov esi,ecx; push edi; fld st0; fld [esi+44]
   The camera's second FOV (used for the first-person weapon when post effects are on), default 67.5 */
static const BYTE PAT_WFOV[]  = { 0xD9,0x05,0,0,0,0, 0x81,0xEC,0x8C,0x00,0x00,0x00, 0xD8,0x0D,0,0,0,0, 0x56, 0x8B,0xF1, 0x57, 0xD9,0xC0, 0xD9,0x46,0x44 };
static const char PAT_WFOV_M[] = "xx????xxxxxxxx????xxxxxxxxx";

/* ------------------------------------------------------------------- config */
static double ini_float(const char *ini, const char *key, double def)
{
    char buf[64];
    GetPrivateProfileStringA("FOV", key, "", buf, sizeof(buf), ini);
    if (!buf[0]) return def;
    return s_atof(buf);
}

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

static DWORD WINAPI worker(void *unused)
{
    (void)unused;
    char ini[600], h4[600], line[256];
    s_cpy(ini, g_dir); s_cat(ini, "HitmanFOVFix.ini");
    s_cpy(h4,  g_dir); s_cat(h4,  "h4.ini");

    g_t0 = GetTickCount();
    log_line("HitmanFOVFix v1.1 - first-person, weapon + inventory FOV fix for Hitman: Blood Money");

    if (!GetPrivateProfileIntA("FOV", "Enabled", 1, ini)) { log_line("Disabled in HitmanFOVFix.ini, nothing changed."); log_flush(); return 0; }

    /* resolution: our ini overrides, otherwise the widescreen fix's h4.ini */
    int w = (int)GetPrivateProfileIntA("FOV", "Width", 0, ini);
    int h = (int)GetPrivateProfileIntA("FOV", "Height", 0, ini);
    if (w <= 0 || h <= 0) { w = (int)GetPrivateProfileIntA("MAIN", "Width", 0, h4); h = (int)GetPrivateProfileIntA("MAIN", "Height", 0, h4); }
    double aspect = (w > 0 && h > 0) ? (double)w / (double)h : 4.0 / 3.0;
    line[0] = 0; s_cat(line, "Resolution: "); s_cat_uint(line, (unsigned)w, 10); s_cat(line, "x"); s_cat_uint(line, (unsigned)h, 10);
    s_cat(line, "  aspect "); s_cat_float(line, aspect); log_line(line);
    if (w <= 0 || h <= 0) log_line("  (no resolution found in HitmanFOVFix.ini or h4.ini - assuming 4:3, so auto values stay default)");

    double fp_manual  = ini_float(ini, "FirstPersonFOV", 0);
    double inv_manual = ini_float(ini, "InventoryFOV", 0);
    double fp_mult    = ini_float(ini, "FirstPersonMultiplier", 1.0);
    double inv_mult   = ini_float(ini, "InventoryMultiplier", 1.0);

    double fp_target  = clampd((fp_manual  > 0 ? fp_manual  : hor_plus(80.0, aspect)) * fp_mult,  20.0, 170.0);
    double inv_target = clampd((inv_manual > 0 ? inv_manual : hor_plus(50.0, aspect)) * inv_mult, 10.0, 170.0);

    find_exec_sections();
    line[0] = 0; s_cat(line, "Game base "); s_cat_uint(line, (unsigned)g_base, 16); s_cat(line, ", code sections: "); s_cat_uint(line, (unsigned)g_nexec, 10); log_line(line);

    BYTE *fp = NULL, *inv = NULL;
    int *fp_var = NULL;
    /* Steam's DRM decrypts the game code shortly after start - keep looking for up to ~2 minutes */
    for (int tries = 0; tries < 1200 && (!fp || !inv); tries++) {
        if (!fp)  fp  = scan(PAT_FP,  MASK_FP);
        if (!inv) inv = scan(PAT_INV, MASK_INV);
        if (!fp || !inv) Sleep(100);
    }

    /* ---- first person: the FOV is a global int the code reads on entering first person */
    if (fp) {
        fp_var = *(int **)(fp + 2);
        line[0] = 0; s_cat(line, "First person: code at "); s_cat_uint(line, (unsigned)fp, 16);
        s_cat(line, ", FOV value at "); s_cat_uint(line, (unsigned)fp_var, 16); log_line(line);
        MEMORY_BASIC_INFORMATION mbi;
        if (!in_image(fp_var) || !VirtualQuery(fp_var, &mbi, sizeof(mbi)) || mbi.State != 0x1000) {
            log_line("  FOV address looks wrong - skipped"); fp_var = NULL;
        } else if (*fp_var < 20 || *fp_var > 170) {
            line[0] = 0; s_cat(line, "  unexpected current value "); s_cat_uint(line, (unsigned)*fp_var, 10); s_cat(line, " - skipped"); log_line(line); fp_var = NULL;
        } else {
            int newv = (int)(fp_target + 0.5);
            line[0] = 0; s_cat(line, "  FOV "); s_cat_uint(line, (unsigned)*fp_var, 10); s_cat(line, " -> "); s_cat_uint(line, (unsigned)newv, 10); log_line(line);
            DWORD old;
            if (VirtualProtect(fp_var, 4, 0x04 /*PAGE_READWRITE*/, &old)) { *fp_var = newv; VirtualProtect(fp_var, 4, old, &old); log_line("  applied"); }
            else { log_line("  could not write - skipped"); fp_var = NULL; }
        }
    } else log_line("First person: code pattern NOT found - first-person FOV unchanged");



    /* ---- first-person weapon FOV (camera's second FOV, used with post effects on). 0 = match first person, -1 = leave alone */
    double wfov = ini_float(ini, "WeaponFOV", 0);
    if (wfov > -0.5) {
        double wtarget = clampd(wfov > 0.001 ? wfov : fp_target, 20.0, 170.0);
        BYTE *wc = scan(PAT_WFOV, PAT_WFOV_M);
        if (wc) {
            float *wv = *(float **)(wc + 2);
            MEMORY_BASIC_INFORMATION mbi;
            line[0] = 0; s_cat(line, "Weapon FOV: code at "); s_cat_uint(line, (unsigned)wc, 16); s_cat(line, ", value at "); s_cat_uint(line, (unsigned)wv, 16); log_line(line);
            if (!in_image(wv) || !VirtualQuery(wv, &mbi, sizeof(mbi)) || mbi.State != 0x1000 || *wv < 67.49f || *wv > 67.51f) log_line("  unexpected address or value - skipped");
            else {
                DWORD old;
                if (VirtualProtect(wv, 4, 0x04, &old)) { *wv = (float)wtarget; VirtualProtect(wv, 4, old, &old);
                    line[0] = 0; s_cat(line, "  67.50 -> "); s_cat_float(line, wtarget); s_cat(line, "  applied (only used with post effects on)"); log_line(line); }
                else log_line("  could not write - skipped");
            }
        } else log_line("Weapon FOV: code pattern NOT found - unchanged");
    } else log_line("Weapon FOV: WeaponFOV = -1 - left unchanged");

    /* ---- inventory: swap the FOV the inventory menu passes to SetFOV (its own code is left untouched) */
    int debug = (int)GetPrivateProfileIntA("FOV", "DebugLog", 0, ini);
    int want_inv = !(inv_target > 49.99 && inv_target < 50.01);
    if (inv) {
        line[0] = 0; s_cat(line, "Inventory: SetFOV call at "); s_cat_uint(line, (unsigned)(inv + 13), 16); log_line(line);
        if (want_inv) {
            float f = (float)inv_target;
            g_inv_val = *(DWORD *)&f;
            g_inv_ret = (DWORD)(inv + 19);   /* return address of: call [edx+1E8] */
            line[0] = 0; s_cat(line, "  FOV 50.00 -> "); s_cat_float(line, f); log_line(line);
        } else log_line("  InventoryFOV = 50 (game default) - left unchanged");
    } else { log_line("Inventory: code pattern NOT found - inventory FOV unchanged"); want_inv = 0; }

    if (want_inv || debug) {
        BYTE *sf = scan(PAT_SETFOV, PAT_SETFOV_M);
        g_debug = (DWORD)debug;
        line[0] = 0; s_cat(line, "SetFOV at "); s_cat_uint(line, (unsigned)sf, 16);
        if (sf && install_setfov_hook(sf)) { s_cat(line, " - hooked"); if (want_inv) s_cat(line, ", inventory FOV active"); if (debug) s_cat(line, ", writing HitmanFOVFix_debug.log"); }
        else { s_cat(line, " - NOT hooked, inventory FOV unchanged"); debug = 0; g_debug = 0; g_inv_ret = 0xFFFFFFFF; }
        log_line(line);
    }
    log_flush();

    int want = fp_var ? *fp_var : 0;
    for (;;) {
        Sleep(debug ? 500 : 2000);
        /* keep the first-person value in place in case the game reloads its data */
        if (fp_var && *fp_var == 80) { DWORD old; if (VirtualProtect(fp_var, 4, 0x04, &old)) { *fp_var = want; VirtualProtect(fp_var, 4, old, &old); } }
        if (debug && g_dirty) { g_dirty = 0; diag_write(); }
        if (!fp_var && !debug) break;
    }
    return 0;
}

BOOL WINAPI DllMain(HMODULE mod, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == 1 /*DLL_PROCESS_ATTACH*/) {
        DisableThreadLibraryCalls(mod);
        DWORD n = GetModuleFileNameA(mod, g_dir, sizeof(g_dir));
        while (n && g_dir[n - 1] != '\\' && g_dir[n - 1] != '/') n--;
        g_dir[n] = 0;
        CreateThread(NULL, 0, worker, NULL, 0, NULL);
    }
    return 1;
}
