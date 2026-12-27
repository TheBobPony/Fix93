// Fix93: lets Windows use Direct3D feature level 9_3 on a graphics card it marks down to 9_1 (made for the GeForce 6200).
// One x64 program: installer, Windows service and helper. It changes programs in memory only; Windows' own files are not touched.
// Build: see build.cmd (MinGW-w64 GCC).
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <shellapi.h>
#include <sddl.h>
#include <wtsapi32.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <wchar.h>
#include <wctype.h>
#include <conio.h>

#define VERSION L"6.1 (C)"
#define SVC L"Fix93"
#define THEME L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define LONGPATH 1024

static wchar_t Me[LONGPATH], Dir[LONGPATH], Win[MAX_PATH], LogFile[LONGPATH], StateFile[LONGPATH], OffFile[LONGPATH];
static BOOL Echo, NoLog, Logon, Auto = TRUE;            // Logon: running on the logon screen, before anyone has signed in
static DWORD Session; static ULONGLONG T0;
static const wchar_t *Desk = L"dwm", *Shell = L"explorer"; static double Settle = 8, Healthy = 60;

static double Now(void) { return (GetTickCount64() - T0) / 1000.0; }
static BOOL Is(const wchar_t *a, const wchar_t *b) { return CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL; }
static BOOL Starts(const wchar_t *s, const wchar_t *p) { int n = (int)wcslen(p); return (int)wcslen(s) >= n && CompareStringOrdinal(s, n, p, n, TRUE) == CSTR_EQUAL; }
static BOOL Ends(const wchar_t *s, const wchar_t *p) { size_t a = wcslen(s), b = wcslen(p); return a >= b && Is(s + a - b, p); }
static BOOL Exists(const wchar_t *f) { return GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES; }
static void Fmt(wchar_t *o, int n, const wchar_t *f, ...) { va_list v; va_start(v, f); _vsnwprintf(o, n - 1, f, v); o[n - 1] = 0; va_end(v); }
static void InDir(wchar_t *o, const wchar_t *name) { Fmt(o, LONGPATH, L"%ls\\%ls", Dir, name); }
static BOOL Parent(wchar_t *p) { wchar_t *s = wcsrchr(p, L'\\'); if (!s || s < p + 2) return FALSE; *s = 0; return TRUE; }

// ---- small files
static char *ReadAll(const wchar_t *f, DWORD max, DWORD *len) {
  HANDLE h = CreateFileW(f, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL); LARGE_INTEGER z; char *b = NULL; DWORD got = 0;
  if (h == INVALID_HANDLE_VALUE) return NULL;
  if (GetFileSizeEx(h, &z) && z.QuadPart <= max && (b = malloc((size_t)z.QuadPart + 2))) {
    if (!ReadFile(h, b, (DWORD)z.QuadPart, &got, NULL)) { free(b); b = NULL; } else { b[got] = b[got + 1] = 0; if (len) *len = got; }
  }
  CloseHandle(h); return b;
}
static BOOL WriteText(const wchar_t *f, const wchar_t *s) {
  char u[4096]; DWORD w; int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, u, sizeof u, NULL, NULL); if (n < 1) return FALSE;
  HANDLE h = CreateFileW(f, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
  BOOL ok = WriteFile(h, u, n - 1, &w, NULL); CloseHandle(h); return ok;
}
static int ReadNumber(const wchar_t *f) { char *b = ReadAll(f, 4096, NULL); int n = b ? atoi(b) : 0; free(b); return n; }

static void L(const wchar_t *f, ...) {
  wchar_t m[1500], x[1600]; char u[4800]; va_list v; SYSTEMTIME t; DWORD w; va_start(v, f); _vsnwprintf(m, COUNT(m) - 1, f, v); m[COUNT(m) - 1] = 0; va_end(v);
  if (Echo) wprintf(L"%ls\n", m);
  if (NoLog) return;
  GetLocalTime(&t); Fmt(x, COUNT(x), L"%04d-%02d-%02d %02d:%02d:%02d.%02d %ls\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds / 10, m);
  int n = WideCharToMultiByte(CP_UTF8, 0, x, -1, u, sizeof u, NULL, NULL); if (n < 1) return;
  HANDLE h = CreateFileW(LogFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return;
  WriteFile(h, u, n - 1, &w, NULL); CloseHandle(h);
}

// ---- the change itself: the four places in d3d10level9.dll that decide on 9_2 and 9_3. "test al,al" becomes "or al,1".
static const short PatCreate[] = { 0x48,0x8d,0x15,-1,-1,-1,-1,0x48,0x8b,0xce,0xe8,-1,-1,-1,-1,0x84,0xc0,0x74,-1,0x48,0x8d,0x15,-1,-1,-1,-1,0x48,0x8b,0xce,0xe8,-1,-1,-1,-1,0x40,0x0f,0xb6,0xff,0xba,1,0,0,0,0x84,0xc0,0x0f,0x45,0xfa };
static const short PatQuery[] = { 0x83,0x0f,0x10,0x48,0x8d,0x15,-1,-1,-1,-1,0x48,0x8b,0xce,0xe8,-1,-1,-1,-1,0x84,0xc0,0x74,-1,0x83,0x0f,0x20,0x48,0x8d,0x15,-1,-1,-1,-1,0x48,0x8b,0xce,0xe8,-1,-1,-1,-1,0x84,0xc0,0x74,0x03,0x83,0x0f,0x40 };
static int Find(const BYTE *d, size_t n, const short *p, int pn, size_t *at) {      // number of matches; *at = the last one
  int hits = 0; for (size_t i = 0; i + pn <= n; i++) { int j = 0; while (j < pn && (p[j] < 0 || d[i + j] == p[j])) j++; if (j == pn) { hits++; *at = i; } } return hits;
}
static BOOL ReadMem(HANDLE p, ULONG_PTR a, void *b, SIZE_T n) { SIZE_T g = 0; return ReadProcessMemory(p, (void *)a, b, n, &g) && g == n; }
static const IMAGE_SECTION_HEADER *Sections(const BYTE *h, size_t n, int *count) {  // bounds-checked: the data comes from another program
  const IMAGE_DOS_HEADER *dos = (const void *)h; if (n < 512 || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || (size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > n) return NULL;
  const IMAGE_NT_HEADERS64 *nt = (const void *)(h + dos->e_lfanew); if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return NULL;
  size_t o = dos->e_lfanew + 24 + (size_t)nt->FileHeader.SizeOfOptionalHeader; *count = nt->FileHeader.NumberOfSections; return o + *count * sizeof(IMAGE_SECTION_HEADER) <= n ? (const void *)(h + o) : NULL;
}
static BOOL Patch(HANDLE p, ULONG_PTR m, wchar_t *why, int wn) {
  BYTE h[4096]; int n = 0, nc = 0, nq = 0; ULONG_PTR c = 0, q = 0; size_t at; if (!ReadMem(p, m, h, sizeof h)) { Fmt(why, wn, L"could not read d3d10level9.dll"); return FALSE; }
  const IMAGE_SECTION_HEADER *s = Sections(h, sizeof h, &n); if (!s) { Fmt(why, wn, L"d3d10level9.dll has an unexpected layout"); return FALSE; }
  for (int i = 0; i < n; i++) {
    if (!(s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    DWORD z = s[i].Misc.VirtualSize; if (!z || z > 0x2000000) continue; BYTE *d = malloc(z); if (!d) { Fmt(why, wn, L"out of memory"); return FALSE; }
    ULONG_PTR a = m + s[i].VirtualAddress; int k;
    if (!ReadMem(p, a, d, z)) { free(d); Fmt(why, wn, L"could not read its code"); return FALSE; }
    if ((k = Find(d, z, PatCreate, COUNT(PatCreate), &at))) { nc += k; c = a + at; }
    if ((k = Find(d, z, PatQuery, COUNT(PatQuery), &at))) { nq += k; q = a + at; }
    free(d);
  }
  if (nc != 1 || nq != 1) { Fmt(why, wn, L"the 9_3 checks were not recognised in this Windows build (%d and %d matches)", nc, nq); return FALSE; }
  ULONG_PTR w[] = { c + 15, c + 43, q + 18, q + 40 };
  for (int i = 0; i < 4; i++) {
    static const BYTE nb[2] = { 0x0c, 0x01 }; BYTE v[2] = { 0, 0 }; DWORD old; SIZE_T g;
    if (!VirtualProtectEx(p, (void *)w[i], 2, PAGE_EXECUTE_READWRITE, &old)) { Fmt(why, wn, L"memory protection refused, error %lu", GetLastError()); return FALSE; }
    WriteProcessMemory(p, (void *)w[i], nb, 2, &g); VirtualProtectEx(p, (void *)w[i], 2, old, &old); FlushInstructionCache(p, (void *)w[i], 2);
    if (!ReadMem(p, w[i], v, 2) || memcmp(v, nb, 2)) { Fmt(why, wn, L"write failed"); return FALSE; }
  }
  return TRUE;
}
static int VerifyFile(const wchar_t *f) {      // reads a d3d10level9.dll from disk and says whether the change fits it
  DWORD len = 0; int n = 0, nc = 0, nq = 0; size_t at; BYTE *b = (BYTE *)ReadAll(f, 0x4000000, &len); const IMAGE_SECTION_HEADER *s = b ? Sections(b, len, &n) : NULL;
  if (!s) { wprintf(L"%ls: not a readable x64 DLL\n", f); free(b); return 1; }
  for (int i = 0; i < n; i++) if ((s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && s[i].PointerToRawData < len) {
    size_t z = min((size_t)s[i].SizeOfRawData, len - s[i].PointerToRawData); nc += Find(b + s[i].PointerToRawData, z, PatCreate, COUNT(PatCreate), &at); nq += Find(b + s[i].PointerToRawData, z, PatQuery, COUNT(PatQuery), &at);
  }
  free(b); wprintf(L"%ls: %ls (%d and %d matches)\n", f, nc == 1 && nq == 1 ? L"supported" : L"NOT supported", nc, nq); return nc == 1 && nq == 1 ? 0 : 1;
}

// ---- asking the graphics card
static FARPROC Sys(const wchar_t *dll, const char *fn) { HMODULE m = LoadLibraryExW(dll, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); return m ? GetProcAddress(m, fn) : NULL; }
static HRESULT Device(int level) {
  typedef HRESULT(WINAPI * CREATE)(void *, int, HMODULE, UINT, const int *, UINT, UINT, void **, int *, void **);
  CREATE f = (CREATE)(void *)Sys(L"d3d11.dll", "D3D11CreateDevice"); void *d = NULL, *c = NULL; int g; return f ? f(NULL, 1, NULL, 0x20, &level, 1, 7, &d, &g, &c) : E_FAIL;
}
static int ProbeHere(int level, BOOL changed) {
  if (changed) {
    wchar_t why[200]; HMODULE m = LoadLibraryExW(L"d3d10level9.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) { L(L"check: d3d10level9.dll could not be loaded"); return -2; }
    if (!Patch(GetCurrentProcess(), (ULONG_PTR)m, why, COUNT(why))) { L(L"check: %ls", why); return -2; }
  }
  return (int)Device(level);
}
// Asks in a separate copy of this program, so no earlier answer or open device can affect the result.
static int Probe(const wchar_t *level, BOOL changed) {
  wchar_t c[LONGPATH + 64]; STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi; DWORD r = (DWORD)-1; Fmt(c, COUNT(c), L"\"%ls\" --probe %ls%ls", Me, level, changed ? L" changed" : L"");
  if (!CreateProcessW(Me, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { L(L"the graphics check could not start, error %lu", GetLastError()); return -1; }
  if (WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &r); else { TerminateProcess(pi.hProcess, 1); L(L"the graphics check for %ls did not answer", level); }
  CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return (int)r;
}
static const wchar_t *Answer(int hr, wchar_t *b) { if (hr >= 0) return L"yes"; if (hr == -2) return L"could not be changed"; Fmt(b, 32, L"no (0x%08X)", (unsigned)hr); return b; }
static BOOL Check(int wait) {                   // TRUE when the change is needed and works on this card
  wchar_t x[32], y[32], z[32]; int a = Probe(L"9100", FALSE); for (double end = Now() + wait; a < 0 && Now() < end; a = Probe(L"9100", FALSE)) Sleep(2000);
  int b = Probe(L"9300", FALSE), c = Probe(L"9300", TRUE);
  L(L"check: 9_1 %ls, 9_3 before the change %ls, 9_3 after the change %ls", Answer(a, x), Answer(b, y), Answer(c, z));
  if (a < 0) { L(L"no Direct3D 11 graphics driver is active, nothing done"); return FALSE; }
  if (b >= 0) { L(L"this graphics card already has 9_3 or better, so the fix is not needed. Nothing done."); return FALSE; }
  if (c < 0) { L(L"nothing done: the change does not work here"); return FALSE; }
  return TRUE;
}

// ---- processes
static int CmpPid(const void *a, const void *b) { DWORD x = *(const DWORD *)a, y = *(const DWORD *)b; return x < y ? -1 : x > y; }
static int Pids(DWORD *b, int max) { DWORD used = 0; if (!EnumProcesses(b, max * sizeof *b, &used)) return 0; int n = used / sizeof *b; qsort(b, n, sizeof *b, CmpPid); return n; }
// Name without .exe, full path, and whether it is Windows' own copy (in Windows or System32)
static BOOL NameOf(DWORD pid, DWORD session, wchar_t *name, wchar_t *file, BOOL *sys) {
  DWORD s, n = LONGPATH; if (!ProcessIdToSessionId(pid, &s) || s != session) return FALSE;
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!h) return FALSE; BOOL ok = QueryFullProcessImageNameW(h, 0, file, &n); CloseHandle(h); if (!ok) return FALSE;
  wchar_t d[LONGPATH], s32[LONGPATH]; Fmt(d, LONGPATH, L"%ls", file); if (!Parent(d)) return FALSE; Fmt(name, MAX_PATH, L"%ls", file + wcslen(d) + 1); if (Ends(name, L".exe")) name[wcslen(name) - 4] = 0;
  Fmt(s32, LONGPATH, L"%ls\\System32", Win); *sys = Is(d, Win) || Is(d, s32); return TRUE;
}
// Finds Windows' own program of that name in a session, or 0. Stops it when asked.
static DWORD FindSystem(const wchar_t *name, DWORD session, BOOL stop) {
  DWORD b[8192], r = 0; int n = Pids(b, COUNT(b)); wchar_t nm[MAX_PATH], f[LONGPATH]; BOOL sys;
  for (int i = 0; i < n; i++) {
    if (!NameOf(b[i], session, nm, f, &sys) || !sys || !Is(nm, name)) continue;
    r = b[i]; if (!stop) break;
    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, b[i]); if (h && TerminateProcess(h, (UINT)-1)) WaitForSingleObject(h, 10000); else L(L"could not restart %ls, error %lu", name, GetLastError());
    if (h) CloseHandle(h);
  }
  return r;
}
static BOOL Privilege(const wchar_t *n) {
  HANDLE t; TOKEN_PRIVILEGES p = { .PrivilegeCount = 1 }; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) return FALSE;
  p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED; BOOL ok = LookupPrivilegeValueW(NULL, n, &p.Privileges[0].Luid) && AdjustTokenPrivileges(t, FALSE, &p, 0, NULL, NULL) && GetLastError() == ERROR_SUCCESS; CloseHandle(t); return ok;
}

// ---- recognition: TRUE for apps built with Microsoft's newer design (WinUI 3), which draw with their own compositor.
// Only looks at file names and the app's manifest.
static BOOL ManifestUses(const wchar_t *f) {
  DWORD n = 0; char *b = ReadAll(f, 0x800000, &n), *t = b; if (!b) return FALSE; BOOL r = FALSE;
  if (n > 2 && (BYTE)b[0] == 0xFF && (BYTE)b[1] == 0xFE) { int k = (n - 2) / 2; for (int i = 0; i < k; i++) b[i] = ((wchar_t *)(void *)(b + 2))[i] < 128 ? (char)((wchar_t *)(void *)(b + 2))[i] : '?'; b[k] = 0; }
  _strlwr(b);
  while (!r && (t = strstr(t, "<packagedependency"))) {
    t += 18; if (!strchr(" \t\r\n", *t)) continue; char *e = strchr(t, '>'); if (!e) break;
    for (char *p = t; !r && (p = strstr(p, "name")) && p < e; p += 4) {
      if (!strchr(" \t\r\n", p[-1])) continue; char *q = p + 4; q += strspn(q, " \t\r\n"); if (*q++ != '=') continue; q += strspn(q, " \t\r\n");
      if (*q == '"' || *q == '\'') r = !strncmp(q + 1, "microsoft.windowsappruntime.", 28);
    }
    t = e;
  }
  free(b); return r;
}
typedef struct SEEN { struct SEEN *next; BOOL modern; wchar_t dir[1]; } SEEN;
static BOOL Modern(const wchar_t *file) {
  if (wcsstr(file, L"\\Windows Defender")) return FALSE;                  // security software is never touched
  static SEEN *seen; wchar_t dir[LONGPATH], d[LONGPATH], f[LONGPATH + 64], sys[MAX_PATH + 16], apps[MAX_PATH + 16]; BOOL r = FALSE;
  Fmt(dir, LONGPATH, L"%ls", file); if (!Parent(dir)) return FALSE; for (SEEN *s = seen; s; s = s->next) if (Is(s->dir, dir)) return s->modern;
  Fmt(sys, COUNT(sys), L"%ls\\Sys", Win); Fmt(apps, COUNT(apps), L"%ls\\SystemApps\\", Win);
  if ((!Is(dir, Win) && !Starts(dir, sys)) || Starts(dir, apps)) {
    Fmt(f, COUNT(f), L"%ls\\dwmcorei.dll", dir); r = Exists(f); if (!r) { Fmt(f, COUNT(f), L"%ls\\Microsoft.WindowsAppRuntime.Bootstrap.dll", dir); r = Exists(f); }
    Fmt(d, LONGPATH, L"%ls", dir);
    for (int i = 0; i < 6 && !r; i++) { Fmt(f, COUNT(f), L"%ls\\AppxManifest.xml", d); if (Exists(f)) { r = ManifestUses(f); if (!r) { Fmt(f, COUNT(f), L"%ls\\dwmcorei.dll", d); r = Exists(f); } break; } if (!Parent(d)) break; }
  }
  SEEN *s = malloc(sizeof *s + wcslen(dir) * sizeof(wchar_t)); if (s) { wcscpy(s->dir, dir); s->modern = r; s->next = seen; seen = s; } return r;
}

// ---- helper: attaches to programs as they start, changes d3d10level9.dll the moment it loads, then lets go
typedef struct { DWORD pid; HANDLE h; wchar_t name[MAX_PATH]; BOOL used, first, patched, crashed, attached; double last, changed; } TARGET;
static TARGET Live[256]; static DWORD Known[8192]; static int NKnown;
static wchar_t Apps[128][MAX_PATH], Blocked[256][MAX_PATH]; static int NApps, NBlocked;
static BOOL Listed(wchar_t (*l)[MAX_PATH], int n, const wchar_t *s) { for (int i = 0; i < n; i++) if (Is(l[i], s)) return TRUE; return FALSE; }
static void Block(const wchar_t *s) { if (NBlocked < COUNT(Blocked) && !Listed(Blocked, NBlocked, s)) Fmt(Blocked[NBlocked++], MAX_PATH, L"%ls", s); }
static TARGET *Get(DWORD pid) { for (int i = 0; i < COUNT(Live); i++) if (Live[i].used && Live[i].pid == pid) return &Live[i]; return NULL; }
static BOOL Have(const wchar_t *n, BOOL patched) { for (int i = 0; i < COUNT(Live); i++) if (Live[i].used && Is(Live[i].name, n) && (!patched || Live[i].patched)) return TRUE; return FALSE; }
static int LiveCount(void) { int n = 0; for (int i = 0; i < COUNT(Live); i++) n += Live[i].used; return n; }
static void Good(void) { if (!Logon) WriteText(StateFile, L"0"); }   // on the logon screen only a real sign-in counts; the service notes that
static void Detach(void) { for (int i = 0; i < COUNT(Live); i++) if (Live[i].used && Live[i].attached) { DebugActiveProcessStop(Live[i].pid); Live[i].attached = FALSE; } }

static void LookForNew(void) {
  static DWORD now[8192]; int n = Pids(now, COUNT(now)); wchar_t nm[MAX_PATH], f[LONGPATH]; BOOL sys; if (!n) return;
  for (int i = 0; i < n; i++) {
    if (bsearch(&now[i], Known, NKnown, sizeof *Known, CmpPid) || !NameOf(now[i], Session, nm, f, &sys) || Listed(Blocked, NBlocked, nm)) continue;
    BOOL core = Is(nm, Desk) || Is(nm, Shell); if (core && !sys) continue;
    if (!core && !Listed(Apps, NApps, nm) && !(Auto && !Logon && Modern(f))) continue;
    TARGET *r = NULL; for (int k = 0; k < COUNT(Live) && !r; k++) if (!Live[k].used) r = &Live[k];
    if (!r) continue;
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, now[i]);
    if (!h || !DebugActiveProcess(now[i])) { if (GetLastError() != ERROR_ACCESS_DENIED || core || Listed(Apps, NApps, nm)) L(L"%ls %lu: could not attach, error %lu", nm, now[i], GetLastError()); if (h) CloseHandle(h); continue; }
    DebugSetProcessKillOnExit(FALSE); memset(r, 0, sizeof *r); r->used = r->first = r->attached = TRUE; r->pid = now[i]; r->h = h; r->last = Now(); wcscpy(r->name, nm);
  }
  memcpy(Known, now, n * sizeof *now); NKnown = n;
}
static void Pump(DWORD wait) {
  BOOL any = FALSE; for (int i = 0; i < COUNT(Live); i++) any |= Live[i].used && Live[i].attached;
  if (!any) { Sleep(wait); return; }
  DEBUG_EVENT e; if (!WaitForDebugEvent(&e, wait)) return;
  DWORD status = DBG_CONTINUE; TARGET *r = Get(e.dwProcessId);
  if (e.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) { if (e.u.CreateProcessInfo.hFile) CloseHandle(e.u.CreateProcessInfo.hFile); }
  else if (e.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
    wchar_t nm[LONGPATH] = L"", why[200] = L""; HANDLE f = e.u.LoadDll.hFile; if (f) { DWORD k = GetFinalPathNameByHandleW(f, nm, LONGPATH, 0); if (k >= LONGPATH) nm[0] = 0; CloseHandle(f); }
    if (r && Ends(nm, L"\\d3d10level9.dll")) {
      BOOL ok = Patch(r->h, (ULONG_PTR)e.u.LoadDll.lpBaseOfDll, why, COUNT(why)); r->last = Now(); if (ok) { r->patched = TRUE; r->changed = r->last; }
      L(L"%ls %lu: %ls%ls%ls", r->name, r->pid, ok ? L"changed" : L"NOT changed, ", why, r->first ? L" (late: it had already loaded graphics)" : L"");
    }
  } else if (e.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
    DWORD x = e.u.Exception.ExceptionRecord.ExceptionCode; if (r && r->first && x == EXCEPTION_BREAKPOINT) r->first = FALSE;
    else { status = DBG_EXCEPTION_NOT_HANDLED; if (!e.u.Exception.dwFirstChance) { if (r) r->crashed = TRUE; L(L"%ls %lu: crashed, exception 0x%08lX", r ? r->name : L"process", e.dwProcessId, x); } }
  } else if (e.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) { if (r) r->attached = FALSE; }
  ContinueDebugEvent(e.dwProcessId, e.dwThreadId, status);
}
static BOOL Tidy(void) {                        // lets go of settled programs, and notices when a changed one ends soon afterwards
  for (int i = 0; i < COUNT(Live); i++) {
    TARGET *r = &Live[i]; if (!r->used) continue;
    if (r->attached && Now() - r->last > (r->patched ? Settle : 60)) { DebugActiveProcessStop(r->pid); r->attached = FALSE; if (r->patched) L(L"%ls %lu: running with the change, released", r->name, r->pid); }
    if (r->attached || WaitForSingleObject(r->h, 0) == WAIT_TIMEOUT) continue;   // still running
    CloseHandle(r->h); r->used = FALSE; if (GetSystemMetrics(SM_SHUTTINGDOWN)) { L(L"signing out or shutting down"); Good(); return FALSE; }
    double age = Now() - r->changed; if (!r->patched || age > Healthy) continue;
    if (Is(r->name, Desk)) {
      wchar_t m[300]; Fmt(m, COUNT(m), L"%ls: %ls ended %.0fs after the change.", Logon ? L"Logon screen part switched off" : L"Switched off", r->name, age); WriteText(OffFile, m);
      L(L"%ls ended soon after the change. %ls is now switched off.", r->name, Logon ? L"The logon screen part" : L"Fix93"); return FALSE;
    }
    if (r->crashed || Is(r->name, Shell)) { Block(r->name); L(L"%ls %ls soon after the change, so it is left alone until the next sign-in", r->name, r->crashed ? L"crashed" : L"ended"); }
  }
  return TRUE;
}
// desk-<session>.txt names the compositor that was changed on the logon screen, so it isn't restarted again after sign-in
static BOOL DeskId(DWORD session, wchar_t *id) {
  DWORD pid = FindSystem(Desk, session, FALSE); FILETIME c, x; if (!pid) return FALSE; HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!h) return FALSE;
  BOOL ok = GetProcessTimes(h, &c, &x, &x, &x); CloseHandle(h); if (ok) Fmt(id, 64, L"%lu %llu", pid, ((ULONGLONG)c.dwHighDateTime << 32) | c.dwLowDateTime); return ok;
}
static void DeskFile(DWORD session, wchar_t *f) { wchar_t n[40]; Fmt(n, COUNT(n), L"desk-%lu.txt", session); InDir(f, n); }
static BOOL DeskOk(DWORD session) {
  wchar_t f[LONGPATH], id[64]; char a[64]; DeskFile(session, f); char *b = ReadAll(f, 4096, NULL); if (!b) return FALSE; BOOL r = DeskId(session, id); if (r) { WideCharToMultiByte(CP_UTF8, 0, id, -1, a, sizeof a, NULL, NULL); b[strcspn(b, "\r\n")] = 0; r = !strcmp(a, b); } free(b); return r;
}

// ---- transparency effects make the taskbar black on this card. Remembers whether Fix93 turned them off.
static void MySid(wchar_t *o, int n) {
  HANDLE t; BYTE b[256]; DWORD g; wchar_t *s; o[0] = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return;
  if (GetTokenInformation(t, TokenUser, b, sizeof b, &g) && ConvertSidToStringSidW(((TOKEN_USER *)(void *)b)->User.Sid, &s)) { Fmt(o, n, L"%ls", s); LocalFree(s); } CloseHandle(t);
}
static BOOL TransparencyOn(void) { DWORD v = 1, n = sizeof v; if (RegGetValueW(HKEY_CURRENT_USER, THEME, L"EnableTransparency", RRF_RT_REG_DWORD, NULL, &v, &n)) return TRUE; return v != 0; }
static BOOL TransparencyOff(void) {             // TRUE when it changed something
  wchar_t sid[200], n[260], f[LONGPATH], old[LONGPATH]; DWORD zero = 0; MySid(sid, COUNT(sid)); Fmt(n, COUNT(n), L"transparency-%ls.txt", sid); InDir(f, n); InDir(old, L"transparency.txt");
  if (!Logon && Exists(old)) { if (Exists(f)) DeleteFileW(old); else MoveFileW(old, f); }
  if (!TransparencyOn()) return FALSE;
  WriteText(f, L"Transparency effects were on, and Fix93 turned them off."); LSTATUS e = RegSetKeyValueW(HKEY_CURRENT_USER, THEME, L"EnableTransparency", REG_DWORD, &zero, sizeof zero);
  if (e) { L(L"could not change transparency effects, error %ld", e); DeleteFileW(f); return FALSE; }
  DWORD_PTR r; SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 1000, &r); L(L"transparency effects were on, turned off"); return TRUE;
}
static BOOL TransparencyRestore(void) {         // every account Fix93 changed, as far as it is loaded now
  wchar_t p[LONGPATH], f[LONGPATH], k[600]; WIN32_FIND_DATAW d; BOOL any = FALSE; InDir(p, L"transparency-*.txt"); HANDLE h = FindFirstFileW(p, &d); if (h == INVALID_HANDLE_VALUE) return FALSE;
  do {
    wchar_t sid[260]; HKEY u; DWORD one = 1; Fmt(sid, COUNT(sid), L"%ls", d.cFileName + 13); if (wcslen(sid) < 5) continue; sid[wcslen(sid) - 4] = 0; Fmt(k, COUNT(k), L"%ls\\%ls", sid, THEME);
    if (RegOpenKeyExW(HKEY_USERS, k, 0, KEY_SET_VALUE, &u)) continue; if (!RegSetValueExW(u, L"EnableTransparency", 0, REG_DWORD, (BYTE *)&one, sizeof one)) { InDir(f, d.cFileName); DeleteFileW(f); any = TRUE; } RegCloseKey(u);
  } while (FindNextFileW(h, &d));
  FindClose(h); return any;
}

static void LoadApps(void) {
  wchar_t f[LONGPATH], w[MAX_PATH]; InDir(f, L"apps.txt"); char *b = ReadAll(f, 0x100000, NULL), *p = b; if (!b) return; if (!strncmp(p, "\xEF\xBB\xBF", 3)) p += 3;
  for (char *x = strtok(p, "\r\n"); x; x = strtok(NULL, "\r\n")) {
    while (*x == ' ' || *x == '\t') x++; size_t n = strlen(x); while (n && (x[n - 1] == ' ' || x[n - 1] == '\t')) x[--n] = 0; if (!n || *x == '#') continue;
    if (!MultiByteToWideChar(CP_UTF8, 0, x, -1, w, COUNT(w))) continue; if (Ends(w, L".exe")) w[wcslen(w) - 4] = 0;
    if (Is(w, L"-*")) Auto = FALSE; else if (w[0] == L'-') { wchar_t *q = w + 1; while (*q == L' ') q++; Block(q); } else if (NApps < COUNT(Apps)) wcscpy(Apps[NApps++], w);
  }
  free(b);
}
static int Helper(void) {
  WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(LogFile, GetFileExInfoStandard, &a) && a.nFileSizeLow > 200000) DeleteFileW(LogFile);
  CreateMutexW(NULL, TRUE, Logon ? L"Fix93Logon" : L"Fix93Helper"); { DWORD e = GetLastError(); if (e == ERROR_ALREADY_EXISTS || e == ERROR_ACCESS_DENIED) return 0; }
  L(L"---- started%ls", Logon ? L" on the logon screen" : L"");
  if (Exists(OffFile)) { L(L"%ls is switched off, nothing done. Install again to switch it back on.", Logon ? L"the logon screen part" : L"Fix93"); return 0; }
  if (GetAsyncKeyState(VK_SHIFT) < 0) { L(L"Shift was held, nothing done this time"); return 0; }
  int starts = ReadNumber(StateFile);
  if (starts >= (Logon ? 3 : 2)) {
    wchar_t m[300]; if (Logon) Fmt(m, COUNT(m), L"nobody signed in the last %d times the logon screen was changed. The logon screen part is now switched off.", starts); else Fmt(m, COUNT(m), L"the last %d sign-ins did not finish properly. Fix93 is now switched off.", starts);
    WriteText(OffFile, m); L(L"%ls", m); return 0;
  }
  Privilege(SE_DEBUG_NAME);
  // If the logon screen part has just changed this very compositor, the card has already passed the check.
  if (!Logon && DeskOk(Session)) L(L"the check already passed on the logon screen"); else if (!Check(30)) return 0;                     // the desktop is only touched if this works
  if (!Logon) {
    LoadApps(); for (double end = Now() + 600; !FindSystem(Shell, Session, FALSE); Sleep(500)) if (Now() > end) { L(L"the desktop did not appear, nothing done"); return 0; }   // for example during Windows setup
    Sleep(3000);
  }
  TransparencyOff(); wchar_t s[20]; Fmt(s, COUNT(s), L"%d", starts + 1); WriteText(StateFile, s);
  NKnown = Pids(Known, COUNT(Known));           // programs that are already open are left alone
  int phase = 0; double at = Now(), done = 0; BOOL begun = FALSE, marked = FALSE;
  if (!Logon && DeskOk(Session)) { L(L"%ls was already changed on the logon screen", Desk); phase = 1; done = Now(); at = done - 3; } else { L(L"restarting %ls", Desk); FindSystem(Desk, Session, TRUE); }
  for (;;) {
    LookForNew(); Pump(phase == 3 && !LiveCount() ? 100 : 10); if (!Tidy()) { Detach(); return 1; }
    if (phase == 0) {
      if (Have(Desk, TRUE)) { phase = 1; at = done = Now(); }
      else if (Now() - at > 30) { L(L"%ls was not changed within 30 seconds, stopping", Desk); Detach(); Good(); return 1; }
    } else if (Logon) {
      for (int i = 0; i < COUNT(Live) && !marked; i++) {
        TARGET *r = &Live[i]; wchar_t id[64], f[LONGPATH], pre[24]; if (!r->used || !r->patched || r->attached || WaitForSingleObject(r->h, 0) != WAIT_TIMEOUT) continue;
        Fmt(pre, COUNT(pre), L"%lu ", r->pid); if (DeskId(Session, id) && Starts(id, pre)) { DeskFile(Session, f); WriteText(f, id); marked = TRUE; }
      }
      if (Now() - done > Healthy) { L(L"logon screen: all well"); Detach(); return 0; }
    } else if (phase == 1 && Now() - at > 2) { if (!Have(Shell, FALSE)) { L(L"restarting %ls", Shell); FindSystem(Shell, Session, TRUE); } phase = 2; at = Now(); }
    else if (phase == 2) {
      if (!begun && !Have(Shell, FALSE) && Now() - at > 6) {
        begun = TRUE; if (!FindSystem(Shell, Session, FALSE)) { wchar_t f[LONGPATH]; Fmt(f, LONGPATH, L"%ls\\%ls.exe", Win, Shell); L(L"starting %ls", Shell); if ((INT_PTR)ShellExecuteW(NULL, NULL, f, NULL, NULL, SW_SHOWNORMAL) <= 32) L(L"could not start it, error %lu", GetLastError()); }
      }
      if (Now() - done > Healthy) { phase = 3; Good(); L(L"all well, watching for: %ls%ls", Auto ? L"newer-design apps" : L"listed apps only", NApps ? L", and the ones in apps.txt" : L""); }
    }
  }
}

// ---- service: starts the helper on the logon screen, and with the user's own administrator rights after each sign-in
typedef BOOL(WINAPI *QUERYTOKEN)(ULONG, PHANDLE);
static BOOL UserToken(DWORD session, HANDLE *t) { static QUERYTOKEN f; if (!f) f = (QUERYTOKEN)(void *)Sys(L"wtsapi32.dll", "WTSQueryUserToken"); return f && f(session, t); }
static HANDLE StartAs(HANDLE token, const wchar_t *args, wchar_t *desktop) {        // process handle, or NULL with the error in GetLastError
  typedef BOOL(WINAPI * MAKE)(void **, HANDLE, BOOL); typedef BOOL(WINAPI * FREE)(void *); MAKE mk = (MAKE)(void *)Sys(L"userenv.dll", "CreateEnvironmentBlock"); FREE fr = (FREE)(void *)Sys(L"userenv.dll", "DestroyEnvironmentBlock");
  void *env = NULL; wchar_t c[LONGPATH + 64]; STARTUPINFOW si = { .cb = sizeof si, .lpDesktop = desktop }; PROCESS_INFORMATION pi; if (!mk || !fr || !mk(&env, token, FALSE)) return NULL;
  Fmt(c, COUNT(c), L"\"%ls\" %ls", Me, args); BOOL ok = CreateProcessAsUserW(token, Me, c, NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, env, Dir, &si, &pi); DWORD e = GetLastError(); fr(env);
  if (!ok) { SetLastError(e); return NULL; } CloseHandle(pi.hThread); return pi.hProcess;
}
static void Launch(DWORD session, const wchar_t *why) {
  HANDLE t, p; DWORD g, v = 0; TOKEN_ELEVATION_TYPE ty = TokenElevationTypeDefault; TOKEN_LINKED_TOKEN lk; BYTE b[256]; wchar_t n[128] = L"?", d[128] = L"", desk[] = L"winsta0\\default"; DWORD nn = COUNT(n), dn = COUNT(d); SID_NAME_USE use;
  if (!UserToken(session, &t)) { if (GetLastError() != ERROR_NO_TOKEN) L(L"service: no access to session %lu, error %lu", session, GetLastError()); return; }
  if (GetTokenInformation(t, TokenElevationType, &ty, sizeof ty, &g) && ty == TokenElevationTypeLimited && GetTokenInformation(t, TokenLinkedToken, &lk, sizeof lk, &g)) { CloseHandle(t); t = lk.LinkedToken; }   // use the full rights
  if (GetTokenInformation(t, TokenUser, b, sizeof b, &g)) LookupAccountSidW(NULL, ((TOKEN_USER *)(void *)b)->User.Sid, n, &nn, d, &dn, &use);
  if (!GetTokenInformation(t, TokenElevation, &v, sizeof v, &g) || !v) L(L"service: %ls\\%ls is not an administrator, skipped", d, n);
  else if ((p = StartAs(t, L"--helper", desk))) { L(L"service: %ls, %ls\\%ls, session %lu, helper started", why, d, n, session); CloseHandle(p); }
  else L(L"service: %ls, %ls\\%ls, session %lu, helper could not start, error %lu", why, d, n, session, GetLastError());
  CloseHandle(t);
}
static CRITICAL_SECTION Lock; static struct { DWORD session; HANDLE h; } Early[64];     // logon screen helpers by session
static HANDLE EarlyFor(DWORD session) { for (int i = 0; i < COUNT(Early); i++) if (Early[i].h && Early[i].session == session) return Early[i].h; return NULL; }
static BOOL SignedIn(DWORD session) { HANDLE t; if (!UserToken(session, &t)) return FALSE; CloseHandle(t); return TRUE; }
static HANDLE StartSystem(DWORD session) {      // nobody has signed in yet, so this one runs with the service's own rights
  HANDLE t, n, p; wchar_t desk[] = L"winsta0\\Winlogon"; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &t)) return NULL;
  BOOL ok = DuplicateTokenEx(t, MAXIMUM_ALLOWED, NULL, SecurityImpersonation, TokenPrimary, &n); DWORD e = GetLastError(); CloseHandle(t); if (!ok) { SetLastError(e); return NULL; }
  p = SetTokenInformation(n, TokenSessionId, &session, sizeof session) ? StartAs(n, L"--logon", desk) : NULL; e = GetLastError(); CloseHandle(n); SetLastError(e); return p;
}
static void Prepare(DWORD session) {
  EnterCriticalSection(&Lock); HANDLE o = EarlyFor(session);
  if (!SignedIn(session) && !(o && WaitForSingleObject(o, 0) == WAIT_TIMEOUT)) {
    HANDLE p = StartSystem(session); if (p) L(L"service: logon screen, session %lu, helper started", session); else L(L"service: logon screen, session %lu, helper could not start, error %lu", session, GetLastError());
    BOOL kept = FALSE; for (int i = 0; p && i < COUNT(Early) && !kept; i++) if (!Early[i].h || Early[i].session == session || WaitForSingleObject(Early[i].h, 0) == WAIT_OBJECT_0) { if (Early[i].h) CloseHandle(Early[i].h); Early[i].session = session; Early[i].h = p; kept = TRUE; }
    if (p && !kept) CloseHandle(p);
  }
  LeaveCriticalSection(&Lock);
}
static void SignIn(DWORD session, const wchar_t *why) {      // lets the logon screen helper finish first, so the two never work on the compositor together
  wchar_t f[LONGPATH]; HANDLE h = NULL, o; InDir(f, L"starts-logon.txt"); WriteText(f, L"0"); EnterCriticalSection(&Lock); if ((o = EarlyFor(session))) DuplicateHandle(GetCurrentProcess(), o, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS); LeaveCriticalSection(&Lock);
  if (h) { for (double end = Now() + 90; Now() < end && WaitForSingleObject(h, 250) == WAIT_TIMEOUT && !DeskOk(session);) { } CloseHandle(h); } Launch(session, why);
}
static int Sessions(DWORD *o, int max) {        // every session with a desktop or a logon screen
  typedef BOOL(WINAPI * ENUM)(HANDLE, DWORD, DWORD, PWTS_SESSION_INFOW *, DWORD *); typedef void(WINAPI * FREE)(void *); ENUM f = (ENUM)(void *)Sys(L"wtsapi32.dll", "WTSEnumerateSessionsW"); FREE fr = (FREE)(void *)Sys(L"wtsapi32.dll", "WTSFreeMemory");
  PWTS_SESSION_INFOW s; DWORD k = 0; int n = 0; if (!f || !fr || !f(NULL, 0, 1, &s, &k)) { L(L"service: could not list the sessions, error %lu", GetLastError()); return 0; }
  for (DWORD i = 0; i < k && n < max; i++) if (s[i].SessionId && (s[i].State == WTSActive || s[i].State == WTSConnected || s[i].State == WTSDisconnected)) o[n++] = s[i].SessionId;
  fr(s); return n;
}
enum { BEGIN, SIGNIN, PREPARE, APPLY }; typedef struct { int what; DWORD session; } JOB;
static DWORD WINAPI Work(void *v) {
  JOB j = *(JOB *)v; DWORD s[64]; free(v);
  if (j.what == SIGNIN) SignIn(j.session, L"signed in"); else if (j.what == PREPARE) Prepare(j.session);
  else for (int i = 0, n = Sessions(s, COUNT(s)); i < n; i++) { if (j.what == APPLY) Launch(s[i], L"apply now"); else if (SignedIn(s[i])) SignIn(s[i], L"already signed in"); else Prepare(s[i]); }
  return 0;
}
static void Queue(int what, DWORD session) { JOB *j = malloc(sizeof *j); if (!j) return; j->what = what; j->session = session; HANDLE h = CreateThread(NULL, 0, Work, j, 0, NULL); if (h) CloseHandle(h); else free(j); }
static SERVICE_STATUS_HANDLE SvcH; static HANDLE SvcStop;
static void Report(DWORD state) { SERVICE_STATUS s = { SERVICE_WIN32_OWN_PROCESS, state, state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SESSIONCHANGE : 0, 0, 0, 0, 0 }; SetServiceStatus(SvcH, &s); }
static DWORD WINAPI Control(DWORD c, DWORD type, void *data, void *ctx) {
  (void)ctx;
  if (c == SERVICE_CONTROL_STOP) { Report(SERVICE_STOP_PENDING); SetEvent(SvcStop); return NO_ERROR; }
  if (c == SERVICE_CONTROL_SESSIONCHANGE) { DWORD s = ((WTSSESSION_NOTIFICATION *)data)->dwSessionId; if (type == WTS_SESSION_LOGON) Queue(SIGNIN, s); if (type == WTS_CONSOLE_CONNECT) Queue(PREPARE, s); return NO_ERROR; }   // the second: a new logon screen, for example after signing out
  if (c == 128) { Queue(APPLY, 0); return NO_ERROR; }
  return c == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}
static void WINAPI SvcMain(DWORD n, wchar_t **a) {
  (void)a; SvcStop = CreateEventW(NULL, TRUE, FALSE, NULL); if (!(SvcH = RegisterServiceCtrlHandlerExW(SVC, Control, NULL))) return;
  InitializeCriticalSection(&Lock); Privilege(SE_DEBUG_NAME); Report(SERVICE_RUNNING); if (n < 2) Queue(BEGIN, 0);      // the installer passes "wait"
  WaitForSingleObject(SvcStop, INFINITE); Report(SERVICE_STOPPED);
}

// ---- installer
static BOOL Admin(void) { SID_IDENTIFIER_AUTHORITY nt = { SECURITY_NT_AUTHORITY }; PSID g; BOOL r = FALSE; if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &g)) { CheckTokenMembership(NULL, g, &r); FreeSid(g); } return r; }
static BOOL Fail(const wchar_t *what) { DWORD e = GetLastError(); wchar_t m[300] = L""; FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, e, 0, m, COUNT(m), NULL); wprintf(L"%ls: error %lu. %ls\n", what, e, m); return FALSE; }
static BOOL NeedAdmin(void) { if (Admin()) return TRUE; wprintf(L"This needs administrator rights. Right-click Fix93.exe and choose \"Run as administrator\".\n"); return FALSE; }
static SC_HANDLE OpenSvc(DWORD access) { SC_HANDLE m = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, SVC, access) : NULL; DWORD e = GetLastError(); if (m) CloseServiceHandle(m); SetLastError(e); return s; }
static BOOL WaitSvc(SC_HANDLE s, DWORD want) { SERVICE_STATUS q; for (int i = 0; i < 60; i++) { if (!QueryServiceStatus(s, &q)) return FALSE; if (q.dwCurrentState == want) return TRUE; Sleep(250); } return FALSE; }
static BOOL StopSvc(void) { SC_HANDLE s = OpenSvc(SERVICE_STOP | SERVICE_QUERY_STATUS); SERVICE_STATUS q; if (!s) return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST; ControlService(s, SERVICE_CONTROL_STOP, &q); BOOL r = WaitSvc(s, SERVICE_STOPPED); CloseServiceHandle(s); return r; }
static int StopHelpers(BOOL count) {            // only copies running from Fix93's own folder; the service (session 0) is stopped separately
  int n = 0; DWORD sid; PROCESSENTRY32W e = { .dwSize = sizeof e }; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); wchar_t pre[LONGPATH]; if (s == INVALID_HANDLE_VALUE) return 0; Fmt(pre, LONGPATH, L"%ls\\", Dir);
  for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) {
    if ((!Is(e.szExeFile, L"Fix93.exe") && !Is(e.szExeFile, L"Fix93Helper.exe")) || e.th32ProcessID == GetCurrentProcessId() || !ProcessIdToSessionId(e.th32ProcessID, &sid) || !sid) continue;
    wchar_t f[LONGPATH]; DWORD k = LONGPATH; HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | (count ? 0 : PROCESS_TERMINATE | SYNCHRONIZE), FALSE, e.th32ProcessID); if (!h) continue;
    if (QueryFullProcessImageNameW(h, 0, f, &k) && Starts(f, pre)) { n++; if (!count && TerminateProcess(h, 1)) WaitForSingleObject(h, 5000); } CloseHandle(h);
  }
  CloseHandle(s); return n;
}
static void RemoveOldTask(void) {               // batch versions 1 and 2 used a scheduled task
  wchar_t x[MAX_PATH + 40], c[] = L"schtasks.exe /delete /tn Fix93 /f"; STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi; Fmt(x, COUNT(x), L"%ls\\System32\\schtasks.exe", Win);
  if (CreateProcessW(x, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { WaitForSingleObject(pi.hProcess, 15000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
static void Del(const wchar_t *n) { wchar_t f[LONGPATH]; InDir(f, n); DeleteFileW(f); }
static void DelAll(const wchar_t *pat) { wchar_t p[LONGPATH]; WIN32_FIND_DATAW d; InDir(p, pat); HANDLE h = FindFirstFileW(p, &d); if (h == INVALID_HANDLE_VALUE) return; do Del(d.cFileName); while (FindNextFileW(h, &d)); FindClose(h); }

static BOOL Install(void) {
  wchar_t exe[LONGPATH], bin[LONGPATH + 32], f[LONGPATH]; if (!NeedAdmin()) return FALSE;
  if (Probe(L"9300", FALSE) >= 0) { wprintf(L"This graphics card already has 9_3 or better, so it does not need Fix93. Nothing was changed.\n"); return TRUE; }
  if (!StopSvc()) { wprintf(L"The old Fix93 service did not stop. Restart the PC and try again.\n"); return FALSE; }
  StopHelpers(FALSE); if (!CreateDirectoryW(Dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return Fail(L"Could not create the Fix93 folder");
  InDir(exe, L"Fix93.exe"); if (!Is(exe, Me) && !CopyFileW(Me, exe, FALSE)) return Fail(L"Could not copy Fix93.exe");
  Fmt(bin, COUNT(bin), L"\"%ls\" --service", exe); SC_HANDLE m = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE); if (!m) return Fail(L"Could not open the service manager");
  SC_HANDLE s = OpenServiceW(m, SVC, SERVICE_ALL_ACCESS); BOOL ok;
  if (s) ok = ChangeServiceConfigW(s, SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE, bin, NULL, NULL, NULL, NULL, NULL, L"Fix93 graphics helper");
  else ok = (s = CreateServiceW(m, SVC, L"Fix93 graphics helper", SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, bin, NULL, NULL, NULL, NULL, NULL)) != NULL;
  if (!ok) { Fail(L"Could not set up the service"); if (s) CloseServiceHandle(s); CloseServiceHandle(m); return FALSE; }
  SERVICE_DESCRIPTIONW d = { L"Lets Windows use Direct3D feature level 9_3 on a card it marks down to 9_1." }; ChangeServiceConfig2W(s, SERVICE_CONFIG_DESCRIPTION, &d);
  RemoveOldTask(); Del(L"Fix93Helper.exe"); Del(L"task.xml"); Del(L"starts.txt"); Del(L"switched-off.txt"); Del(L"starts-logon.txt"); Del(L"switched-off-logon.txt");
  InDir(f, L"apps.txt"); if (!Exists(f)) WriteText(f, L"# Apps with Microsoft's newer design (WinUI 3) are recognised automatically, so this list is normally empty.\r\n# To add another program, write its name on its own line, for example: SomeApp\r\n# To leave a program alone, put a minus sign in front, for example: -SomeApp\r\n# To turn automatic recognition off, add a line with just: -*\r\n# Sign out and back in after changing this.\r\n");
  wprintf(L"Transparency effects: %ls\n", TransparencyOff() ? L"turned off." : L"already off.");
  const wchar_t *arg[] = { SVC, L"wait" }; ok = StartServiceW(s, 2, arg) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING; if (!ok) Fail(L"The service did not start"); else ok = WaitSvc(s, SERVICE_RUNNING);
  CloseServiceHandle(s); CloseServiceHandle(m); if (!ok) return FALSE;
  wprintf(L"\nInstalled for every administrator account. It covers the logon screen and each sign-in.\nRestart the PC, or use Apply now for the desktop only.\n"); return TRUE;
}
static BOOL Uninstall(void) {
  wchar_t exe[LONGPATH]; if (!NeedAdmin()) return FALSE; StopSvc(); StopHelpers(FALSE); RemoveOldTask();
  SC_HANDLE s = OpenSvc(DELETE); if (s) { BOOL ok = DeleteService(s); if (!ok && GetLastError() != ERROR_SERVICE_MARKED_FOR_DELETE) { Fail(L"Could not remove the service"); CloseServiceHandle(s); return FALSE; } CloseServiceHandle(s); }
  else if (GetLastError() != ERROR_SERVICE_DOES_NOT_EXIST) return Fail(L"Could not open the service");
  if (TransparencyRestore()) wprintf(L"Transparency effects: turned back on, as they were before Fix93.\n");
  const wchar_t *n[] = { L"Fix93Helper.exe", L"Fix93Helper.cs", L"task.xml", L"apps.txt", L"fix93.log", L"starts.txt", L"switched-off.txt", L"starts-logon.txt", L"switched-off-logon.txt", L"Fix93.exe" }; for (int i = 0; i < COUNT(n); i++) Del(n[i]);
  DelAll(L"transparency*.txt"); DelAll(L"desk-*.txt"); InDir(exe, L"Fix93.exe"); if (Exists(exe)) { MoveFileExW(exe, NULL, MOVEFILE_DELAY_UNTIL_REBOOT); MoveFileExW(Dir, NULL, MOVEFILE_DELAY_UNTIL_REBOOT); } else RemoveDirectoryW(Dir);
  wprintf(L"Fix93 is uninstalled. Restart the PC to go back to normal drawing.\n"); return TRUE;
}
static BOOL Apply(BOOL menu) {
  SERVICE_STATUS q; if (!NeedAdmin()) return FALSE; SC_HANDLE s = OpenSvc(SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_USER_DEFINED_CONTROL); if (!s) { wprintf(L"Fix93 is not installed yet.\n"); return FALSE; }
  wprintf(L"The screen may go black briefly and File Explorer restarts. Save your work first.\n"); if (menu) { wprintf(L"Press any key to continue . . .\n"); _getwch(); }
  StopHelpers(FALSE); const wchar_t *arg[] = { SVC, L"wait" }; if (QueryServiceStatus(s, &q) && q.dwCurrentState != SERVICE_RUNNING) StartServiceW(s, 2, arg);
  BOOL ok = WaitSvc(s, SERVICE_RUNNING) && ControlService(s, 128, &q); if (!ok) Fail(L"The service did not answer"); else wprintf(L"Started. Wait about a minute and a half, then use Show status.\n"); CloseServiceHandle(s); return ok;
}
static BOOL LogonSwitch(const wchar_t *v) {
  wchar_t f[LONGPATH]; if (!NeedAdmin()) return FALSE; if (!Exists(Dir)) { wprintf(L"Fix93 is not installed yet.\n"); return FALSE; } InDir(f, L"switched-off-logon.txt");
  if (Is(v, L"off")) { if (!WriteText(f, L"Logon screen: switched off by you. Use /logon on to switch it back on.")) return Fail(L"Could not save that"); }
  else if (Is(v, L"on")) { DeleteFileW(f); Del(L"starts-logon.txt"); } else { wprintf(L"Use /logon on or /logon off.\n"); return FALSE; }
  wprintf(L"Logon screen: %ls, from the next restart.\n", v); return TRUE;
}
static void PrintUtf8(const char *b) { int n = MultiByteToWideChar(CP_UTF8, 0, b, -1, NULL, 0); wchar_t *w = malloc(n * sizeof *w); if (w && MultiByteToWideChar(CP_UTF8, 0, b, -1, w, n)) wprintf(L"%ls\n", w); free(w); }
static void Status(void) {
  wchar_t v[128] = L"?", f[LONGPATH]; DWORD n = sizeof v, u = 0, un = sizeof u; SERVICE_STATUS q; const wchar_t *cv = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"; char *b;
  RegGetValueW(HKEY_LOCAL_MACHINE, cv, L"CurrentBuild", RRF_RT_REG_SZ, NULL, v, &n); RegGetValueW(HKEY_LOCAL_MACHINE, cv, L"UBR", RRF_RT_REG_DWORD, NULL, &u, &un); wprintf(L"Fix93 version " VERSION L", Windows build %ls.%lu\n", v, u);
  n = sizeof v; if (!RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Setup\\State", L"ImageState", RRF_RT_REG_SZ, NULL, v, &n)) wprintf(L"Windows setup state: %ls\n", v);
  SC_HANDLE s = OpenSvc(SERVICE_QUERY_STATUS); wprintf(L"Service: %ls\n", !s ? L"not installed" : QueryServiceStatus(s, &q) && q.dwCurrentState == SERVICE_RUNNING ? L"running" : L"installed, NOT running"); if (s) CloseServiceHandle(s);
  wprintf(L"Helper: %ls\nTransparency effects: %ls\n", StopHelpers(TRUE) ? L"running" : L"not running", TransparencyOn() ? L"ON" : L"off");
  InDir(f, L"switched-off-logon.txt"); if ((b = ReadAll(f, 4096, NULL))) { PrintUtf8(b); free(b); } InDir(f, L"switched-off.txt"); if ((b = ReadAll(f, 4096, NULL))) { PrintUtf8(b); free(b); }
  Echo = NoLog = TRUE; Check(0); Echo = NoLog = FALSE;
  if (!(b = ReadAll(LogFile, 0x1000000, NULL))) { wprintf(L"No log yet.\n"); return; } char *p = b + strlen(b); for (int k = 0; p > b; p--) if (p[-1] == '\n' && ++k > 40) break; wprintf(L"\n"); PrintUtf8(p); free(b);
}
static int Menu(void) {
  if (!Admin()) {                               // double-clicked: ask Windows for administrator rights and start again
    if ((INT_PTR)ShellExecuteW(NULL, L"runas", Me, L"/menu", NULL, SW_SHOWNORMAL) > 32) return 0;
    wprintf(L"Without administrator rights only the status is available.\n\n"); Status(); wprintf(L"\nPress any key to close . . .\n"); _getwch(); return 1;
  }
  for (;;) {
    wprintf(L"\n  Fix93 for DirectX 9 graphics cards\n\n  1  Install\n  2  Show status and log\n  3  Apply now, without signing out\n  4  Uninstall\n  5  Exit\n\nChoose 1-5: "); wint_t c = _getwch(); wprintf(L"%lc\n\n", c);
    if (c == L'1') Install(); else if (c == L'2') Status(); else if (c == L'3') Apply(TRUE); else if (c == L'4') Uninstall(); else if (c == L'5' || c == 27 || c == WEOF) return 0;
  }
}

int wmain(int n, wchar_t **a) {
  wchar_t pf[MAX_PATH]; T0 = GetTickCount64(); SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32); DWORD k = GetModuleFileNameW(NULL, Me, LONGPATH); if (!k || k >= LONGPATH || !GetWindowsDirectoryW(Win, MAX_PATH)) return 1;
  if (!GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH)) wcscpy(pf, L"C:\\Program Files"); Fmt(Dir, LONGPATH, L"%ls\\Fix93", pf); ProcessIdToSessionId(GetCurrentProcessId(), &Session);
  const wchar_t *c = n > 1 ? a[1] : L"/menu"; BOOL inner = c[0] == L'-' && c[1] == L'-'; if (inner) { wcscpy(Dir, Me); Parent(Dir); }       // the running parts always use their own folder
  Logon = Is(c, L"--logon"); if (Logon) { Shell = L""; Healthy = 30; }
  InDir(LogFile, L"fix93.log"); InDir(StateFile, Logon ? L"starts-logon.txt" : L"starts.txt"); InDir(OffFile, Logon ? L"switched-off-logon.txt" : L"switched-off.txt");
  if (Is(c, L"--probe")) return n > 2 ? ProbeHere(wcstol(a[2], NULL, 16), n > 3) : 1;
  if (Is(c, L"--helper") || Logon) return Helper();
  if (Is(c, L"--service")) { SERVICE_TABLE_ENTRYW t[] = { { SVC, SvcMain }, { NULL, NULL } }; return StartServiceCtrlDispatcherW(t) ? 0 : 1; }
  if (Is(c, L"/menu")) return Menu();
  if (Is(c, L"/install")) return !Install(); if (Is(c, L"/uninstall")) return !Uninstall(); if (Is(c, L"/apply")) return !Apply(FALSE); if (Is(c, L"/logon")) return !LogonSwitch(n > 2 ? a[2] : L"");
  if (Is(c, L"/status")) { Status(); return 0; }
  if (Is(c, L"/verify")) { wchar_t f[LONGPATH]; int r = 0; Fmt(f, LONGPATH, L"%ls\\System32\\d3d10level9.dll", Win); if (n < 3) return VerifyFile(f); for (int i = 2; i < n; i++) r |= VerifyFile(a[i]); return r; }
  if (Is(c, L"/recognise")) { for (int i = 2; i < n; i++) wprintf(L"%ls %ls\n", Modern(a[i]) ? L"yes" : L"no ", a[i]); return 0; }
  wprintf(L"Fix93 version " VERSION L"\n\n  Fix93.exe                    menu\n  Fix93.exe /install           /uninstall   /apply   /status\n  Fix93.exe /logon on|off      cover the logon screen or not\n  Fix93.exe /verify [file]     does the change fit this d3d10level9.dll?\n  Fix93.exe /recognise file    does this program use the newer design?\n"); return Is(c, L"/?") ? 0 : 1;
}
