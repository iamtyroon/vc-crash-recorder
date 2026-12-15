// CrashRecorder.asi - GTA VC v1.0 crash recorder. Drop in scripts/.
// On a fatal exception writes CrashLogs\crash_<time>.txt + .dmp:
// fault module+offset, registers, stack-scan backtrace, loaded modules,
// memory state, last ~2 min of player position/memory samples, cleo.log tail.
// Test: create CrashLogs\force_report.txt while the game runs -> writes a TEST report (no crash).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>

#define RING 120               // samples kept (1/sec)
#define MAX_REPORTS 5          // per session; first-chance AVs may be handled by the game
#ifndef PLAYERS_ADDR
#define PLAYERS_ADDR 0x94AD28  // VC 1.0 CWorld::Players; [0] = CPed*  (best effort, validated)
#endif
#define PED_POS_OFF 0x34

typedef struct { DWORD tick; float x, y, z; int posOk; DWORD availMB; DWORD loadedMods; } Sample;
static Sample g_ring[RING];
static volatile LONG g_n;
static char g_dir[MAX_PATH], g_root[MAX_PATH];
static volatile LONG g_busy, g_reports;
static DWORD g_start;

static int rd(DWORD addr, void *out, SIZE_T n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(ULONG_PTR)addr, out, n, &got) && got == n;
}
static int sane(float f) { return f > -5000.0f && f < 5000.0f; }

static void w(HANDLE h, const char *fmt, ...) {
    char b[512]; va_list a; va_start(a, fmt);
    int n = wvsprintfA(b, fmt, a); va_end(a);
    DWORD wr; WriteFile(h, b, n, &wr, NULL);
}

static const char *modOf(DWORD addr, DWORD *off, char *buf, int cap) {
    HMODULE m;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(ULONG_PTR)addr, &m)) {
        GetModuleFileNameA(m, buf, cap);
        char *s = strrchr(buf, '\\'); *off = addr - (DWORD)(ULONG_PTR)m;
        return s ? s + 1 : buf;
    }
    return NULL;
}

static int executable(DWORD addr) {
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery((LPCVOID)(ULONG_PTR)addr, &mi, sizeof mi)) return 0;
    return mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

static void f1(char *o, float v) { int t = (int)(v * 10 + (v < 0 ? -0.5f : 0.5f)); wsprintfA(o, "%s%d.%d", (t < 0 ? "-" : ""), (t < 0 ? -t : t) / 10, (t < 0 ? -t : t) % 10); }

static void note(const char *msg) {
    char p[MAX_PATH]; wsprintfA(p, "%s\\recorder.log", g_dir); SYSTEMTIME t; GetLocalTime(&t);
    HANDLE h = CreateFileA(p, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { w(h, "%02d:%02d:%02d %s\r\n", t.wHour, t.wMinute, t.wSecond, msg); CloseHandle(h); }
}

static void sample(void) {
    Sample s = {0}; s.tick = GetTickCount();
    DWORD ped, pos[3];
    if (rd(PLAYERS_ADDR, &ped, 4) && ped > 0x10000 && rd(ped + PED_POS_OFF, pos, 12)) {
        float *f = (float *)pos;
        if (sane(f[0]) && sane(f[1]) && sane(f[2])) { s.x = f[0]; s.y = f[1]; s.z = f[2]; s.posOk = 1; }
    }
    MEMORYSTATUSEX ms = { sizeof ms };
    if (GlobalMemoryStatusEx(&ms)) s.availMB = (DWORD)(ms.ullAvailVirtual >> 20);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32 me = { sizeof me };
        for (BOOL ok = Module32First(snap, &me); ok; ok = Module32Next(snap, &me)) s.loadedMods++;
        CloseHandle(snap);
    }
    static int seen, warned;
    if (s.posOk && !seen) { seen = 1; char a[16], b[16], c2[16], m[128]; f1(a, s.x); f1(b, s.y); f1(c2, s.z);
        wsprintfA(m, "player position readable via 0x%X: %s %s %s (compare with trainer overlay)", PLAYERS_ADDR, a, b, c2); note(m); }
    if (!s.posOk && !seen && !warned && GetTickCount() - g_start > 300000) { warned = 1; note("no valid player position after 5 min: address likely wrong for this build"); }
    g_ring[(DWORD)g_n % RING] = s; InterlockedIncrement(&g_n);
}

static void report(EXCEPTION_POINTERS *ep, const char *label) {
    SYSTEMTIME t; GetLocalTime(&t);
    char base[MAX_PATH], path[MAX_PATH], nb[MAX_PATH];
    wsprintfA(base, "%s\\crash_%04d%02d%02d_%02d%02d%02d", g_dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    wsprintfA(path, "%s.txt", base);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    EXCEPTION_RECORD *er = ep->ExceptionRecord; CONTEXT *c = ep->ContextRecord;
    DWORD off = 0; const char *m = modOf((DWORD)(ULONG_PTR)er->ExceptionAddress, &off, nb, MAX_PATH);

    w(h, "== %s  %04d-%02d-%02d %02d:%02d:%02d ==\r\n", label, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    w(h, "Exception 0x%08X at 0x%08X in %s +0x%X\r\n", er->ExceptionCode, (DWORD)(ULONG_PTR)er->ExceptionAddress, m ? m : "(unknown/dynamic memory)", off);
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
        w(h, "Access violation %s address 0x%08X\r\n", er->ExceptionInformation[0] == 0 ? "READING" : er->ExceptionInformation[0] == 1 ? "WRITING" : "EXECUTING", (DWORD)er->ExceptionInformation[1]);
    w(h, "EAX %08X EBX %08X ECX %08X EDX %08X\r\nESI %08X EDI %08X EBP %08X ESP %08X EIP %08X\r\n", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp, c->Eip);

    w(h, "\r\n-- Backtrace (stack scan, return-address candidates; may include stale entries) --\r\n");
    DWORD sp = c->Esp, v, shown = 0;
    for (DWORD i = 0; i < 1024 && shown < 40; i++) {
        if (!rd(sp + i * 4, &v, 4)) break;
        if (v > 0x10000 && executable(v)) {
            DWORD o2; char b2[MAX_PATH]; const char *mm = modOf(v, &o2, b2, MAX_PATH);
            w(h, "  [esp+%03X] 0x%08X  %s +0x%X\r\n", i * 4, v, mm ? mm : "(dynamic)", o2); shown++;
        }
    }

    w(h, "\r\n-- Memory --\r\n");
    MEMORYSTATUSEX ms = { sizeof ms };
    if (GlobalMemoryStatusEx(&ms)) w(h, "Free virtual address space: %u MB of %u MB (32-bit limit; low = out-of-memory crashes)\r\nFree RAM: %u MB\r\n", (DWORD)(ms.ullAvailVirtual >> 20), (DWORD)(ms.ullTotalVirtual >> 20), (DWORD)(ms.ullAvailPhys >> 20));

    w(h, "\r\n-- Last samples, oldest first (sec before crash | player x y z | free addr-space MB | module count) --\r\n");
    LONG n = g_n; DWORD now = GetTickCount();
    for (LONG i = (n > RING ? n - RING : 0); i < n; i++) {
        Sample *s = &g_ring[i % RING];
        if (s->posOk) { char a[16], b[16], c2[16]; f1(a, s->x); f1(b, s->y); f1(c2, s->z); w(h, "  -%3d s | %s %s %s | %u | %u\r\n", (now - s->tick) / 1000, a, b, c2, s->availMB, s->loadedMods); }
        else          w(h, "  -%3d s | pos n/a | %u | %u\r\n", (now - s->tick) / 1000, s->availMB, s->loadedMods);
    }

    w(h, "\r\n-- Loaded modules --\r\n");
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32 me = { sizeof me };
        for (BOOL ok = Module32First(snap, &me); ok; ok = Module32Next(snap, &me))
            w(h, "  0x%08X  %6u KB  %s\r\n", (DWORD)(ULONG_PTR)me.modBaseAddr, me.modBaseSize / 1024, me.szModule);
        CloseHandle(snap);
    }

    char lp[MAX_PATH]; wsprintfA(lp, "%s\\cleo.log", g_root);
    HANDLE lf = CreateFileA(lp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (lf != INVALID_HANDLE_VALUE) {
        char buf[2048]; DWORD got, sz = GetFileSize(lf, NULL);
        SetFilePointer(lf, sz > sizeof buf ? sz - sizeof buf : 0, NULL, FILE_BEGIN);
        if (ReadFile(lf, buf, sizeof buf, &got, NULL)) { w(h, "\r\n-- cleo.log tail --\r\n"); WriteFile(h, buf, got, &got, NULL); }
        CloseHandle(lf);
    }
    CloseHandle(h);

    // minidump (stacks + module list); dbghelp loaded lazily
    typedef BOOL (WINAPI *MDW)(HANDLE, DWORD, HANDLE, int, void *, void *, void *);
    HMODULE dh = LoadLibraryA("dbghelp.dll");
    MDW mdw = dh ? (MDW)GetProcAddress(dh, "MiniDumpWriteDump") : NULL;
    if (mdw) {
        wsprintfA(path, "%s.dmp", base);
        HANDLE d = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (d != INVALID_HANDLE_VALUE) {
            struct { DWORD tid; EXCEPTION_POINTERS *ep; BOOL cl; } mei = { GetCurrentThreadId(), ep, FALSE };
            mdw(GetCurrentProcess(), GetCurrentProcessId(), d, 0 /*Normal*/, &mei, NULL, NULL);
            CloseHandle(d);
        }
    }
}

static int fatalCode(DWORD c) {
    return c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_PRIV_INSTRUCTION ||
           c == EXCEPTION_INT_DIVIDE_BY_ZERO || c == EXCEPTION_IN_PAGE_ERROR || c == 0xC0000374 /*heap corruption*/ || c == 0xC0000409 /*stack cookie*/;
}

static LONG CALLBACK veh(EXCEPTION_POINTERS *ep) {
    if (!fatalCode(ep->ExceptionRecord->ExceptionCode) || g_reports >= MAX_REPORTS) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedExchange(&g_busy, 1)) return EXCEPTION_CONTINUE_SEARCH;
    InterlockedIncrement(&g_reports);
    report(ep, "EXCEPTION (if the game keeps running, the game handled it)");
    g_busy = 0;
    return EXCEPTION_CONTINUE_SEARCH;
}

static DWORD WINAPI sampler(LPVOID p) {
    (void)p; char trig[MAX_PATH]; wsprintfA(trig, "%s\\force_report.txt", g_dir);
    for (;;) {
        sample();
        if (GetFileAttributesA(trig) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileA(trig);
            CONTEXT c; RtlCaptureContext(&c);
            EXCEPTION_RECORD er = {0}; er.ExceptionCode = 0xE0000001; er.ExceptionAddress = (PVOID)(ULONG_PTR)c.Eip;
            EXCEPTION_POINTERS ep = { &er, &c };
            report(&ep, "TEST REPORT (forced, game not crashing)");
        }
        Sleep(1000);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID res) {
    (void)res;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        GetModuleFileNameA(NULL, g_root, MAX_PATH);
        *strrchr(g_root, '\\') = 0;
        wsprintfA(g_dir, "%s\\CrashLogs", g_root);
        CreateDirectoryA(g_dir, NULL);
        g_start = GetTickCount();
        AddVectoredExceptionHandler(1, veh);
        CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    }
    return TRUE;
}
