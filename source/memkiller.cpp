#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <initguid.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <objidl.h>
#include <algorithm>
using std::min; using std::max;
#include <gdiplus.h>
#include <string>
#include <vector>
#include <tlhelp32.h>
#include <commdlg.h>
#include <shlobj.h>
#include <taskschd.h>
#include "spring.h"

typedef LONG (NTAPI *NtSet_t)(INT, PVOID, ULONG);
typedef LONG (NTAPI *NtQuery_t)(INT, PVOID, ULONG, PULONG);
typedef LONG (NTAPI *NtSetTimer_t)(ULONG, BOOLEAN, PULONG);
typedef LONG (NTAPI *NtQueryTimer_t)(PULONG, PULONG, PULONG);
static NtSet_t NtSet; static NtQuery_t NtQuery;
static NtSetTimer_t NtSetTimer; static NtQueryTimer_t NtQueryTimer;

struct MemList {
    ULONG_PTR zero, freePages, modified, modifiedNoWrite, bad;
    ULONG_PTR standby[8], repurposed[8], modifiedPageFile;
};
struct CombineInfo { HANDLE event; ULONG_PTR pages; ULONG flags; };

enum { WSET, SYSCACHE, MODLIST, STANDBY, STANDBY_LOW, FILECACHE, REGCACHE, COMBINE,
       AUTO_PCT_ON, AUTO_TIME_ON, HOTKEY_ON, ISLC_ON, TIMER_ON, TRAY_CLOSE,
       PCT, MINUTES, ISLC_STANDBY, ISLC_FREE, TIMER_US, GAME, LANG, MINIMIZED, SKIP_UAC,
       HOTKEY_KEY, NOTIFY, CACHE_ON, CACHE_MB, GAME_START, GAME_END, GAME_PRIO, DEEP, COUNT };
static int cfg[COUNT] = {1,1,0,1,1,1,1,1, 1,0,0,0,0,1, 80,30,1024,1024,500,1,0,0,0,
    MOD_CONTROL << 8 | VK_F1, 0,0,1024, 0,0,0, 0};
static const wchar_t* keys[COUNT] = {L"wset",L"syscache",L"modlist",L"standby",L"standbylow",L"filecache",
    L"regcache",L"combine",L"autopct",L"autotime",L"hotkey",L"islc",L"timer",L"trayclose",
    L"pct",L"minutes",L"islcstandby",L"islcfree",L"timerus",L"gamemode",L"lang",L"minimized",L"skipuac",
    L"hotkeycombo",L"notify",L"cachelimit",L"cachemb",L"gamestart",L"gameend",L"gameprio",L"deepstandby"};

static HWND wnd; static HFONT fSmall, fText, fBig;
static int dpi = 96, tab = 0, info = -1;
static std::wstring iniPath, status = L"Hazır";
static NOTIFYICONDATAW nid = {};
static ULONGLONG lastClean = 0, lastIslc = 0;
static UINT taskbarMsg;
static bool timerActive = false, inGame = false;
static volatile LONG busy = 0;
static int history[80], samples = 0, iconKey = -1;
static HWND edit = nullptr; // inline name editor of the two lists
#define WM_CLEANED (WM_APP + 1)
#define WM_ENDEDIT (WM_APP + 3)
enum { TIMER_TICK = 1, TIMER_CONFIRM = 2, TIMER_SAVE = 3 };
#define WM_FRAME (WM_APP + 4)

static const COLORREF BG = RGB(22,24,29), CARD = RGB(33,36,43), TXT = RGB(236,238,242),
    DIM = RGB(140,146,158), ACC = RGB(86,156,255);
static COLORREF Level(int pct) {
    return pct >= 80 ? RGB(255,77,79) : pct >= 60 ? RGB(255,145,50) : pct >= 40 ? RGB(250,204,60) : RGB(62,207,112);
}
static int Load() { MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m); return (int)m.dwMemoryLoad; }
static int S(int v) { return MulDiv(v, dpi, 96); }

#include "lang.h"
static const wchar_t* langNames[] = {L"Türkçe", L"English", L"Deutsch", L"Español", L"Français", L"Português", L"Italiano", L"Русский", L"Polski", L"Nederlands", L"Indonesia", L"中文"};
// Keys are the Turkish strings; anything that is not a key (file names, numbers) passes through
static std::wstring T(const std::wstring& s) {
    if (cfg[LANG])
        for (auto& p : dict) if (s == p[0]) return p[cfg[LANG]];
    return s;
}
typedef std::vector<std::wstring> Names;
static Names games, blocked;
static std::wstring gameName;
static void LoadList(const wchar_t* key, Names& out) {
    std::vector<wchar_t> buf(1024);
    while (GetPrivateProfileStringW(L"lists", key, L"", buf.data(), (DWORD)buf.size(), iniPath.c_str()) >= buf.size() - 1
           && buf.size() < (1u << 20)) buf.resize(buf.size() * 2);
    std::wstring all = buf.data(); size_t a = 0;
    while (a < all.size()) {
        size_t b = all.find(L'|', a); if (b == std::wstring::npos) b = all.size();
        if (b > a) out.push_back(all.substr(a, b - a));
        a = b + 1;
    }
}
static bool Has(const Names& v, const std::wstring& n) {
    for (auto& x : v) if (!_wcsicmp(x.c_str(), n.c_str())) return true;
    return false;
}
// Full screen apps that are not games
static bool Ignored(const std::wstring& n) {
    static const Names builtin = {L"explorer.exe", L"chrome.exe", L"msedge.exe", L"firefox.exe", L"opera.exe", L"brave.exe",
        L"vlc.exe", L"mpc-hc64.exe", L"PotPlayerMini64.exe", L"POWERPNT.EXE", L"Code.exe", L"Discord.exe",
        L"Teams.exe", L"ms-teams.exe", L"Zoom.exe", L"ApplicationFrameHost.exe", L"SearchHost.exe", L"mstsc.exe", L"SnippingTool.exe", L"ScreenClippingHost.exe", L"ScreenSketch.exe",
        L"ShareX.exe", L"Lightshot.exe", L"obs64.exe", L"LockApp.exe", L"StartMenuExperienceHost.exe", L"ShellExperienceHost.exe",
        L"TextInputHost.exe", L"NVIDIA Overlay.exe", L"GameBar.exe", L"Photos.exe", L"Spotify.exe", L"claude.exe"};
    return Has(blocked, n) || Has(builtin, n);
}
static std::wstring ExeName(HWND h) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return L"";
    wchar_t path[MAX_PATH] = L""; DWORD len = MAX_PATH;
    QueryFullProcessImageNameW(p, 0, path, &len); CloseHandle(p);
    std::wstring s = path;
    return s.substr(s.find_last_of(L'\\') + 1);
}
static const Names known = {L"RobloxPlayerBeta.exe", L"FortniteClient-Win64-Shipping.exe", L"VALORANT-Win64-Shipping.exe",
    L"cs2.exe", L"GTA5.exe", L"r5apex.exe", L"League of Legends.exe", L"Minecraft.Windows.exe"};
static bool Listed(const std::wstring& n) { return Has(games, n) || (Has(known, n) && !Has(blocked, n)); }

// The held game: we keep its handle and only ask whether it has exited, no process scans while idle
static HANDLE gameProc = nullptr;
static DWORD gamePid = 0;
static bool held = false;
static bool gameExited = false; // the held game has closed; consumed by GameSync
static std::wstring candidate;
static ULONGLONG candidateSince = 0;

static void Release() {
    if (gameProc) { CloseHandle(gameProc); gameProc = nullptr; }
    held = false; gamePid = 0;
}
static void Hold(DWORD pid, const std::wstring& name) {
    if (held && pid == gamePid) return;
    if (held && gameProc && WaitForSingleObject(gameProc, 0) == WAIT_OBJECT_0) gameExited = true;
    Release();
    gameName = name; gamePid = pid; held = true;
    gameProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
}
// One-off snapshot: at startup, after a list change and after the held game exits
static void Scan() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more; more = Process32NextW(snap, &e))
        if (Listed(e.szExeFile) || (!gameName.empty() && !_wcsicmp(gameName.c_str(), e.szExeFile) && !Ignored(gameName))) {
            Hold(e.th32ProcessID, e.szExeFile); break;
        }
    CloseHandle(snap);
}
// Looks at the window in front; called when it changes (WinEvent) or moves to another size
static void Evaluate() {
    HWND f = GetForegroundWindow();
    if (!f || f == wnd || f == GetShellWindow()) return;
    std::wstring name = ExeName(f);
    DWORD pid = 0; GetWindowThreadProcessId(f, &pid);
    if (name.empty()) { candidate.clear(); return; }
    if (Listed(name)) { Hold(pid, name); return; }
    wchar_t cls[64] = L"", title[128] = L""; GetClassNameW(f, cls, 64); GetWindowTextW(f, title, 128);
    bool minecraft = !_wcsicmp(name.c_str(), L"javaw.exe") && wcsstr(title, L"Minecraft");
    QUERY_USER_NOTIFICATION_STATE q;
    bool full = SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN;
    if (!full && wcscmp(cls, L"WorkerW") && wcscmp(cls, L"Progman")) {
        RECT r; MONITORINFO mi = {sizeof(mi)};
        GetWindowRect(f, &r); GetMonitorInfoW(MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), &mi);
        full = !(GetWindowLongW(f, GWL_STYLE) & WS_THICKFRAME) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top
               && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
    }
    if ((full || minecraft) && !Ignored(name)) {
        ULONGLONG now = GetTickCount64();
        if (candidate != name) { candidate = name; candidateSince = now; }
        // overlays disappear quickly: require 5 seconds in front, checked by a one-shot timer
        if (minecraft || now - candidateSince >= 5000) Hold(pid, name);
        else SetTimer(wnd, TIMER_CONFIRM, (UINT)(5100 - (now - candidateSince)), nullptr);
    } else candidate.clear();
}
static bool Alive() {
    if (gameProc) return WaitForSingleObject(gameProc, 0) == WAIT_TIMEOUT;
    // only for processes that refuse a handle: look again every 10 seconds
    static ULONGLONG checked = 0; ULONGLONG now = GetTickCount64();
    if (now - checked < 10000) return true;
    checked = now;
    bool found = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return true;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more && !found; more = Process32NextW(snap, &e)) found = e.th32ProcessID == gamePid;
    CloseHandle(snap);
    return found;
}
static bool CheckGame() {
    if (held && !Alive()) { gameExited = true; Release(); Scan(); }
    return held;
}
// A full screen switch does not raise a foreground event; comparing one rectangle catches it
static void WatchFront() {
    static HWND last = nullptr; static RECT lastRect = {}; static LONG lastStyle = 0;
    HWND f = GetForegroundWindow(); RECT r = {};
    if (!f || f == wnd) return;
    GetWindowRect(f, &r); LONG style = GetWindowLongW(f, GWL_STYLE);
    if (f == last && style == lastStyle && EqualRect(&r, &lastRect)) return;
    last = f; lastRect = r; lastStyle = style;
    Evaluate();
}
static void GameSync();
static void CALLBACK OnForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (!cfg[GAME]) return;
    Evaluate();
    bool now = CheckGame();
    if (now != inGame) { inGame = now; InvalidateRect(wnd, nullptr, FALSE); }
    GameSync();
}
// After a list edit or when game mode is switched on
static void Redetect() {
    Release(); gameName.clear(); candidate.clear();
    if (cfg[GAME]) { Scan(); Evaluate(); }
    inGame = cfg[GAME] && held;
    GameSync();
}

static void LoadCfg() {
    for (int i = 0; i < COUNT; i++)
        cfg[i] = GetPrivateProfileIntW(L"s", keys[i], cfg[i], iniPath.c_str());
}
static bool dirty = false;
static void SaveCfg() { dirty = true; if (wnd) SetTimer(wnd, TIMER_SAVE, 1500, nullptr); }
// The whole file in one write (UTF-16, so any file name survives), then swapped into place
static void FlushCfg() {
    if (!dirty) return;
    std::wstring x = L"\xFEFF[s]\r\n";
    for (int i = 0; i < COUNT; i++) x += std::wstring(keys[i]) + L"=" + std::to_wstring(cfg[i]) + L"\r\n";
    x += L"ver=2\r\n[lists]\r\n";
    for (int part = 0; part < 2; part++) {
        x += part ? L"black=" : L"games=";
        for (auto& n : part ? blocked : games) x += n + L"|";
        x += L"\r\n";
    }
    std::wstring tmp = iniPath + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0, size = (DWORD)(x.size() * 2);
    bool ok = WriteFile(f, x.c_str(), size, &n, nullptr) && n == size;
    CloseHandle(f);
    if (ok && MoveFileExW(tmp.c_str(), iniPath.c_str(), MOVEFILE_REPLACE_EXISTING)) dirty = false;
    else DeleteFileW(tmp.c_str());
}
static bool Privilege(const wchar_t* name) {
    HANDLE token; TOKEN_PRIVILEGES tp = {1};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token)) return false;
    bool ok = LookupPrivilegeValueW(nullptr, name, &tp.Privileges[0].Luid);
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    ok = ok && AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return ok;
}
static bool MemCommand(int command) { return NtSet(80, &command, sizeof(command)) >= 0; }

static void FlushVolumes() {
    wchar_t volume[MAX_PATH];
    HANDLE find = FindFirstVolumeW(volume, MAX_PATH);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        size_t len = wcslen(volume);
        if (len && volume[len - 1] == L'\\') volume[len - 1] = 0;
        HANDLE h = CreateFileW(volume, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) { FlushFileBuffers(h); CloseHandle(h); }
    } while (FindNextVolumeW(find, volume, MAX_PATH));
    FindVolumeClose(find);
}
static ULONGLONG AvailPhys() {
    MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m); return m.ullAvailPhys;
}
// Selective trim, used while a game or a blacklisted program has to keep its memory
static void TrimBackground(std::vector<std::wstring> keep) {
    for (const wchar_t* n : {L"dwm.exe", L"csrss.exe", L"winlogon.exe", L"smss.exe", L"wininit.exe", L"services.exe", L"lsass.exe", L"MemoryKiller.exe", L"audiodg.exe"})
        keep.push_back(n);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more; more = Process32NextW(snap, &e)) {
        if (Has(keep, e.szExeFile)) continue;
        if (HANDLE p = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
            SetProcessWorkingSetSize(p, (SIZE_T)-1, (SIZE_T)-1); CloseHandle(p);
            Sleep(5); // spread the work so nothing spikes
        }
    }
    CloseHandle(snap);
}
static std::vector<std::wstring> keepNames;
static bool Lists(ULONGLONG& standbyMB, ULONGLONG& freeMB);
enum { TRIM = 30 };
static DWORD WINAPI CleanThread(LPVOID param) {
    int mask = (int)(INT_PTR)param;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ULONGLONG before = AvailPhys();
    auto has = [mask](int bit) { return (mask >> bit) & 1; };
    if (has(COMBINE)) { CombineInfo c = {}; NtSet(130, &c, sizeof(c)); }
    // the one-call "empty all working sets" has no exceptions, so trim process by process
    if (has(TRIM)) TrimBackground(keepNames);
    if (has(SYSCACHE)) SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    if (has(FILECACHE)) FlushVolumes();
    if (has(MODLIST)) MemCommand(3);
    if (has(DEEP)) MemCommand(4);
    if (has(STANDBY_LOW)) MemCommand(5);
    if (has(REGCACHE)) NtSet(155, nullptr, 0);
    ULONGLONG after = AvailPhys();
    PostMessageW(wnd, WM_CLEANED, (WPARAM)(after > before ? (after - before) >> 20 : 0), 0);
    InterlockedExchange(&busy, 0);
    return 0;
}
enum CleanKind { MANUAL, AUTO, AT_GAME_START, AT_GAME_END };
static bool autoClean = false; // usage or timer cleaning: the only kind that may notify
// Returns false if a cleaning is already running
static bool Clean(CleanKind kind = MANUAL) {
    if (InterlockedExchange(&busy, 1)) return false;
    if (cfg[GAME]) Evaluate();
    inGame = cfg[GAME] && CheckGame();
    int mask = 0;
    for (int i = WSET; i <= COMBINE; i++) mask |= cfg[i] << i;
    // every cleaning runs at full strength; only the game and the blacklist keep their memory
    keepNames = blocked;
    if (inGame) keepNames.push_back(gameName);
    // modified list and full standby purge are opt-in: they can make audio crackle
    mask |= cfg[DEEP] << DEEP;
    if (cfg[STANDBY]) mask |= 1 << STANDBY_LOW;
    if (cfg[WSET]) mask |= 1 << TRIM;
    mask &= ~(1 << WSET);
    autoClean = kind == AUTO;
    lastClean = GetTickCount64();
    status = L"Temizleniyor";
    HANDLE t = CreateThread(nullptr, 0, CleanThread, (LPVOID)(INT_PTR)mask, 0, nullptr);
    if (t) CloseHandle(t); else InterlockedExchange(&busy, 0);
    return true;
}

// Priority boost and the one-off cleanings at game start and exit
static HANDLE boosted = nullptr;
static DWORD boostedPid = 0, boostedClass = 0, announced = 0;
static bool startDue = false, endDue = false;
static void Unboost() {
    if (boosted) { SetPriorityClass(boosted, boostedClass); CloseHandle(boosted); boosted = nullptr; }
    boostedPid = 0;
}
static void GameSync() {
    DWORD now = cfg[GAME] && held ? gamePid : 0;
    DWORD want = cfg[GAME_PRIO] ? now : 0;
    if (want != boostedPid) {
        Unboost();
        boostedPid = want; // remembered even if refused, so it is tried once per game
        if (want) if (HANDLE p = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, want)) {
            DWORD old = GetPriorityClass(p);
            if (old && old != HIGH_PRIORITY_CLASS && old != REALTIME_PRIORITY_CLASS && SetPriorityClass(p, HIGH_PRIORITY_CLASS)) {
                boosted = p; boostedClass = old;
            } else CloseHandle(p);
        }
    }
    if (gameExited) { gameExited = false; announced = 0; startDue = false; endDue = cfg[GAME] && cfg[GAME_END]; }
    if (now && now != announced) { announced = now; startDue = cfg[GAME_START]; endDue = false; }
    if (!now) startDue = false;
    // if a cleaning is running, the next tick tries again
    if (startDue && Clean(AT_GAME_START)) startDue = false;
    if (endDue && Clean(AT_GAME_END)) endDue = false;
}

static bool Lists(ULONGLONG& standbyMB, ULONGLONG& freeMB) {
    MemList m = {}; SYSTEM_INFO si; GetSystemInfo(&si);
    if (NtQuery(80, &m, sizeof(m), nullptr) < 0) return false;
    ULONGLONG pages = 0;
    for (ULONG_PTR p : m.standby) pages += p;
    standbyMB = (pages * si.dwPageSize) >> 20;
    freeMB = ((ULONGLONG)(m.zero + m.freePages) * si.dwPageSize) >> 20;
    return true;
}
static void ApplyTimer() {
    ULONG cur;
    if (timerActive) { NtSetTimer(0, FALSE, &cur); timerActive = false; }
    if (cfg[TIMER_ON]) timerActive = NtSetTimer(cfg[TIMER_US] * 10, TRUE, &cur) >= 0;
}

// Hard upper limit for the Windows system file cache. It is system wide, so it is removed on exit.
static bool ApplyCacheLimit() {
    static int appliedMB = 0;
    static SIZE_T oldMin = 0, oldMax = 0;
    static DWORD oldFlags = 0;
    int want = cfg[CACHE_ON] ? cfg[CACHE_MB] : 0;
    if (want == appliedMB) return true;
    if (!appliedMB && !GetSystemFileCacheSize(&oldMin, &oldMax, &oldFlags)) return false;
    bool ok;
    if (want) {
        SIZE_T max = (SIZE_T)want << 20, min = std::min(oldMin, max / 2);
        ok = SetSystemFileCacheSize(min, max, FILE_CACHE_MAX_HARD_ENABLE | FILE_CACHE_MIN_HARD_DISABLE);
    } else {
        SIZE_T max = oldMax;
        if (oldFlags & FILE_CACHE_MAX_HARD_ENABLE) { // left over from a run that was killed
            MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m); max = (SIZE_T)m.ullTotalPhys;
        }
        ok = SetSystemFileCacheSize(oldMin, max, FILE_CACHE_MAX_HARD_DISABLE | FILE_CACHE_MIN_HARD_DISABLE);
    }
    if (ok) appliedMB = want;
    return ok;
}

// The last few percentages keep their icon, so a value swinging 45/46 draws nothing
static struct { int pct; HICON icon; } icons[8];
// Anti-aliased rounded square with the number on it, drawn with alpha
static void RoundRect(Gdiplus::GraphicsPath& p, float x, float y, float side, float radius) {
    float d = radius * 2, far_ = side - d;
    p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + far_, y, d, d, 270, 90);
    p.AddArc(x + far_, y + far_, d, d, 0, 90); p.AddArc(x, y + far_, d, d, 90, 90);
    p.CloseFigure();
}
static HICON DrawIcon32(int pct) {
    using namespace Gdiplus;
    int sz = GetSystemMetrics(SM_CXSMICON);
    Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.Clear(Color(0, 0, 0, 0));
    COLORREF c = Level(pct);
    SolidBrush fill(Color(255, GetRValue(c), GetGValue(c), GetBValue(c)));
    GraphicsPath body;
    RoundRect(body, 0, 0, (REAL)sz, sz * .28f);
    g.FillPath(&fill, &body);

    // Draw the digits on their own layer, then centre their real pixels, not the font's line box
    FontFamily segoe(L"Segoe UI");
    const FontFamily* family = segoe.IsAvailable() ? &segoe : FontFamily::GenericSansSerif();
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    SolidBrush ink(Color(255, GetRValue(BG), GetGValue(BG), GetBValue(BG)));
    std::wstring n = std::to_wstring(std::min(pct, 99));
    int room = sz - 2 * std::max(2, sz / 8), side = sz * 2; // margin keeps digits off the corners
    Bitmap layer(side, side, PixelFormat32bppARGB);
    Graphics t(&layer);
    t.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    int left = 0, top = 0, right = -1, bottom = -1;
    for (float em = sz * .72f; em > 5; em -= .5f) {
        Font font(family, em, FontStyleBold, UnitPixel);
        t.Clear(Color(0, 0, 0, 0));
        t.DrawString(n.c_str(), -1, &font, PointF(sz * .5f, sz * .25f), &format, &ink);
        left = top = side; right = bottom = -1;
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                Color px; layer.GetPixel(x, y, &px);
                if (px.GetAlpha() < 48) continue; // faint fringe would skew the centre
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
            }
        if (right - left < room && bottom - top < room) break;
    }
    if (right >= 0) {
        int w = right - left + 1, h = bottom - top + 1;
        g.DrawImage(&layer, Rect((sz - w) / 2, (sz - h) / 2, w, h), left, top, w, h, UnitPixel);
    }
    // 32-bit DIB with straight alpha, so no background colour gets blended into the edges
    BITMAPV5HEADER bi = {};
    bi.bV5Size = sizeof(bi); bi.bV5Width = sz; bi.bV5Height = -sz; bi.bV5Planes = 1; bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000; bi.bV5GreenMask = 0x0000FF00; bi.bV5BlueMask = 0x000000FF; bi.bV5AlphaMask = 0xFF000000;
    DWORD* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, (BITMAPINFO*)&bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
    if (!color) return nullptr;
    std::vector<BYTE> hole((size_t)((sz + 15) / 16 * 2) * sz, 0); // AND mask: 1 = fully transparent
    DWORD clear = (DWORD)GetRValue(c) << 16 | (DWORD)GetGValue(c) << 8 | GetBValue(c);
    for (int y = 0; y < sz; y++)
        for (int x = 0; x < sz; x++) {
            Color px; bmp.GetPixel(x, y, &px);
            bits[y * sz + x] = px.GetAlpha() ? px.GetValue() : clear;
            if (!px.GetAlpha()) hole[y * ((sz + 15) / 16 * 2) + x / 8] |= 0x80 >> (x % 8);
        }
    HBITMAP mask = CreateBitmap(sz, sz, 1, 1, hole.data());
    ICONINFO ii = {TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask); DeleteObject(color);
    return icon;
}
static HICON NumberIcon(int pct) {
    static int next = 0;
    for (auto& c : icons) if (c.icon && c.pct == pct) return c.icon;
    HICON icon = DrawIcon32(pct);
    if (icons[next].icon && icons[next].icon == nid.hIcon) next = (next + 1) % 8;
    if (icons[next].icon) DestroyIcon(icons[next].icon);
    icons[next] = {pct, icon}; next = (next + 1) % 8;
    return icon;
}
static void DropIcons() {
    for (auto& c : icons) { if (c.icon) DestroyIcon(c.icon); c = {0, nullptr}; }
}
static void UpdateTray(DWORD action) {
    int pct = Load();
    if (action == NIM_MODIFY && (pct == iconKey || (inGame && !IsWindowVisible(wnd)))) return;
    iconKey = pct;
    nid.hIcon = NumberIcon(pct);
    wsprintfW(nid.szTip, L"Memory Killer: %%%d", pct);
    if (!Shell_NotifyIconW(action, &nid) && action == NIM_MODIFY) Shell_NotifyIconW(NIM_ADD, &nid);
}

static void Balloon(const std::wstring& text) {
    NOTIFYICONDATAW n = nid;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    lstrcpynW(n.szInfoTitle, L"Memory Killer", 64);
    lstrcpynW(n.szInfo, text.c_str(), 256);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void Box(HDC dc, int x, int y, int w, int h, COLORREF c, int round = 8) {
    using namespace Gdiplus;
    Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush b(Color(255, GetRValue(c), GetGValue(c), GetBValue(c)));
    int d = S(std::min(round, std::min(w, h))), X = S(x), Y = S(y), W = S(x + w) - X, H = S(y + h) - Y;
    if (d < 2) { g.FillRectangle(&b, X, Y, W, H); return; }
    GraphicsPath p;
    p.AddArc(X, Y, d, d, 180, 90); p.AddArc(X + W - d, Y, d, d, 270, 90);
    p.AddArc(X + W - d, Y + H - d, d, d, 0, 90); p.AddArc(X, Y + H - d, d, d, 90, 90);
    p.CloseFigure(); g.FillPath(&b, &p);
}
// Draws at the normal size if it fits; otherwise smaller, then on two lines, and only then with "..."
static void Text(HDC dc, const std::wstring& s, int x, int y, int w, int h, HFONT f, COLORREF c, UINT fmt = DT_LEFT) {
    RECT r = {S(x), S(y), S(x + w), S(y + h)};
    std::wstring t = T(s);
    int len = (int)t.size(), rw = r.right - r.left, rh = r.bottom - r.top;
    SelectObject(dc, f); SetTextColor(dc, c);
    SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), len, &sz);
    if (sz.cx <= rw) { DrawTextW(dc, t.c_str(), len, &r, fmt | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); return; }
    LOGFONTW lf; GetObjectW(f, sizeof(lf), &lf);
    int full = -lf.lfHeight;
    HFONT small = nullptr;
    for (int px = full - 1; px >= S(10); px--) {
        if (small) { SelectObject(dc, f); DeleteObject(small); }
        lf.lfHeight = -px; small = CreateFontIndirectW(&lf); SelectObject(dc, small);
        GetTextExtentPoint32W(dc, t.c_str(), len, &sz);
        if (sz.cx <= rw) { DrawTextW(dc, t.c_str(), len, &r, fmt | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); break; }
        RECT m = {r.left, r.top, r.right, r.top};
        DrawTextW(dc, t.c_str(), len, &m, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        if (m.bottom - m.top <= rh && m.right <= r.right) {
            RECT two = r; two.top += (rh - (m.bottom - m.top)) / 2;
            DrawTextW(dc, t.c_str(), len, &two, fmt | DT_WORDBREAK | DT_NOPREFIX); break;
        }
        if (px - 1 < S(10)) DrawTextW(dc, t.c_str(), len, &r, fmt | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    if (small) { SelectObject(dc, f); DeleteObject(small); }
}
static std::wstring GB(ULONGLONG bytes) {
    wchar_t b[32]; swprintf(b, 32, L"%.2f GB", bytes / 1073741824.0); return b;
}
static void Row(HDC dc, int y, const wchar_t* label, const std::wstring& value) {
    SIZE sz; SelectObject(dc, fText); GetTextExtentPoint32W(dc, value.c_str(), (int)value.size(), &sz);
    int v = MulDiv(sz.cx, 96, dpi) + 2;
    Text(dc, label, 24, y, 304 - v, 24, fText, DIM);
    Text(dc, value, 336 - v, y, v, 24, fText, TXT, DT_RIGHT);
}

struct Item { const wchar_t* label; int toggle, value, step, lo, hi; const wchar_t *unit, *what; int verdict; const wchar_t *game, *perf; };
static const Item pageClean[] = {
    {L"Program belleği", WSET, -1, 0, 0, 0, L"", L"Açık programların RAM'de tuttuğu veriyi boşaltır. Yüzde hemen düşer.", 0,
     L"Oyunun belleğine dokunulmaz, diğer programlar temizlenir.", L"Programlar veriyi geri yüklerken takılma ve kare düşüşü olabilir."},
    {L"Standby önbelleği", STANDBY, -1, 0, 0, 0, L"", L"Windows'un önbelleğinin düşük öncelikli kısmını siler.", 1,
     L"Yalnızca önbellek dolunca takılan oyunlarda işe yarar.", L"Silinen dosyalar diskten tekrar okunur, ilk yükleme yavaşlayabilir."},
    {L"Derin Standby temizliği", DEEP, -1, 0, 0, 0, L"", L"Standby önbelleğinin tamamını siler.", 1,
     L"Ses veya oyun açıkken kapalı tut.", L"Takılma ve cızırtı yapabilir; dosyalar diskten tekrar okunur."},
    {L"Değiştirilmiş sayfa listesi (Modified)", MODLIST, -1, 0, 0, 0, L"", L"Diske yazılmayı bekleyen bellek sayfalarını hemen yazdırır.", 1,
     L"Ses veya oyun açıkken kapalı tut.", L"Yoğun disk yazımı takılma ve cızırtı yapabilir."},
    {L"Sistem önbelleği", SYSCACHE, -1, 0, 0, 0, L"", L"Dosya ve kayıt defteri önbelleklerini boşaltır, bekleyen yazmaları diske aktarır.", 0,
     L"Oyun sırasında da temizlenir.", L"Kısa süreli disk kullanımı yaratır."},
    {L"Dolunca temizle", AUTO_PCT_ON, PCT, 5, 30, 95, L"%", L"RAM kullanımı bu yüzdeye ulaşınca temizler, en sık dakikada bir.", 2,
     L"Uygun, Oyun modu açık kaldığı sürece.", L"Ses veya müzik çalsa da tam temizlik yapılır."},
    {L"Süreyle temizle", AUTO_TIME_ON, MINUTES, 5, 5, 240, L"dk", L"Belirlediğin dakikada bir temizler.", 1,
     L"Gerekli değil, kapalı kalabilir.", L"RAM boşken de temizlik yapar, faydası azdır."},
    {L"Temizlik bildirimi", NOTIFY, -1, 0, 0, 0, L"", L"Tepsideyken otomatik temizlik yapılınca sağ altta Windows bildirimi gösterir.", 2,
     L"Oyun sırasında bildirim gösterilmez.", L"Temizlik anı dışında yük yaratmaz."},
    {L"Oyun modu", GAME, -1, 0, 0, 0, L"", L"Oyunu algılar, belleğine dokunmaz ve takılma önlemeyi çalıştırır.", 2,
     L"Oyun oynarken açık tut.", L"Takılma riskini azaltır, tamamen yok etmez."}};
static const Item pageIslc[] = {
    {L"Otomatik temizlik", ISLC_ON, -1, 0, 0, 0, L"", L"Oyun yokken de iki sınır aşılınca standby önbelleğini siler.", 1,
     L"Oyunlarda Oyun modu bunu zaten yapar.", L"Takılma artarsa Oyun modunu da kapatıp dene."},
    {L"Önbellek sınırı", -1, ISLC_STANDBY, 256, 256, 16384, L"MB", L"Standby önbelleği bu boyuta ulaşmadan temizlik yapılmaz.", 2,
     L"1024 MB iyi bir başlangıçtır.", L"Düşük değer daha sık temizlik demektir."},
    {L"Boş RAM sınırı", -1, ISLC_FREE, 256, 256, 16384, L"MB", L"Boş RAM bunun altına inmeden temizlik yapılmaz.", 2,
     L"Aşağıdaki öneriyi uygulayarak RAM'ine göre ayarlayabilirsin.", L"Yüksek değer daha sık temizlik demektir."},
    {L"Hızlı zamanlayıcı", TIMER_ON, -1, 0, 0, 0, L"", L"Windows zamanlayıcısını daha sık çalıştırır.", 1,
     L"Bazı oyunlarda kare zamanlaması düzelebilir. FPS artışı garanti değil.", L"Güç tüketimi artar. Windows 11'de ek kayıt defteri ayarı gerekebilir."},
    {L"Zamanlayıcı hızı", -1, TIMER_US, 100, 500, 15600, L"µs", L"Zamanlayıcı aralığı. 500 µs, 0.5 ms demektir.", 1,
     L"500 veya 1000 µs denenebilir.", L"Küçük değer işlemciyi daha sık uyandırır."},
    {L"Dosya önbelleği sınırı", CACHE_ON, CACHE_MB, 256, 256, 16384, L"MB", L"Windows sistem dosya önbelleğinin büyüyebileceği en yüksek boyutu belirler.", 1,
     L"Yalnızca önbellek RAM'i dolduruyorsa işe yarar.", L"Düşük sınır diskten okumayı artırır. Uygulama kapanınca sınır kaldırılır."}};
static const Item pageGame[] = {
    {L"Oyun başlayınca temizle", GAME_START, -1, 0, 0, 0, L"", L"Oyun algılandığı anda bir kez temizlik yapar.", 1,
     L"Arka plan programlarının belleğini boşaltır, oyuna dokunmaz. Oyun modu açık olmalı.", L"Oyunun ilk saniyelerinde kısa süreli yük olabilir."},
    {L"Oyun çıkışında temizle", GAME_END, -1, 0, 0, 0, L"", L"Oyun kapanınca geride kalan önbelleği temizler.", 2,
     L"Oyun bittikten sonra çalışır. Oyun modu açık olmalı.", L"Dosyalar sonraki açılışta diskten tekrar okunabilir."},
    {L"Yüksek oyun önceliği", GAME_PRIO, -1, 0, 0, 0, L"", L"Algılanan oyunun işlemci önceliğini Yüksek yapar.", 1,
     L"İşlemci zorlandığında yardımcı olabilir. Bazı hile korumaları buna izin vermez. Oyun modu açık olmalı.", L"Ses ve arka plan programları geri planda kalabilir."}};
static const Item pageSet[] = {
    {L"Özel kısayol tuşu", HOTKEY_ON, -1, 0, 0, 0, L"", L"Atadığın tuş birleşimiyle elle temizlik yapar. Değiştirmek için kutuya tıkla.", 1,
     L"Oyun bu tuşları kullanıyorsa çakışır.", L"Beklemedeyken etkisi yoktur."}};
static const Item* Page() { return tab == 1 ? pageClean : tab == 2 ? pageIslc : tab == 3 ? pageGame : pageSet; }
static int Rows() { return tab == 1 ? 9 : tab == 2 ? 6 : tab == 3 ? 3 : 1; }
static void Link() {
    cfg[STANDBY_LOW] = cfg[STANDBY];
    cfg[FILECACHE] = cfg[REGCACHE] = cfg[SYSCACHE];
    cfg[COMBINE] = cfg[WSET];
}
static int Para(HDC dc, const wchar_t* src, int y, COLORREF c, HFONT f, bool draw) {
    std::wstring tr = T(src); const wchar_t* s = tr.c_str();
    RECT r = {S(36), S(y), S(324), S(y)};
    SelectObject(dc, f); SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    r.right = S(324);
    if (draw) DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_NOPREFIX);
    return MulDiv(r.bottom, 96, dpi) + 4;
}
// RAM profiles: safe values for gaming. Program memory, system cache and ISLC stay off.
static const int ramSizes[6] = {4, 8, 12, 16, 24, 32};
static const int autoPct[6] = {85, 85, 85, 80, 80, 80};
static const int freeMB[6] = {512, 1024, 1536, 2048, 3072, 4096};
static int RamGB() {
    ULONGLONG kb = 0;
    if (!GetPhysicallyInstalledSystemMemory(&kb)) {
        MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m); kb = m.ullTotalPhys / 1024;
    }
    return (int)((kb + 524288) / 1048576);
}
static int Recommended() {
    int gb = RamGB(), best = 0;
    for (int i = 1; i < 6; i++) if (abs(ramSizes[i] - gb) < abs(ramSizes[best] - gb)) best = i;
    return best;
}
static void ApplyProfile(int p) {
    cfg[WSET] = cfg[SYSCACHE] = 1;
    cfg[DEEP] = cfg[MODLIST] = cfg[AUTO_TIME_ON] = cfg[ISLC_ON] = cfg[TIMER_ON] = 0;
    cfg[STANDBY] = cfg[AUTO_PCT_ON] = cfg[GAME] = 1;
    cfg[PCT] = autoPct[p]; cfg[ISLC_STANDBY] = 1024; cfg[ISLC_FREE] = freeMB[p];
    Link();
}
// the sixth row of the smoothness page sits under its own heading
// The cleaning page has nine rows (groups of 5, 3, 1), so its rows are slightly tighter
static int Group(int i) { return tab == 1 ? (i < 5 ? 0 : i < 8 ? 1 : 2) : tab == 2 && i == 5 ? 2 : i / 3; }
static bool GroupStart(int i) { return i == 0 || Group(i) != Group(i - 1); }
static int RowH() { return tab == 1 ? 32 : 34; }
static int RowY(int i) {
    if (tab == 1) return 44 + 20 * (Group(i) + 1) + 36 * i;
    return tab == 2 && i == 5 ? 306 : 50 + i * 38 + 22 * (1 + i / 3);
}
// Recommended setting for this PC's RAM; returns empty when there is no single right answer
static std::wstring Advice(const Item& it, bool apply) {
    int p = Recommended(), on = -1, value = -1;
    int key = it.toggle >= 0 ? it.toggle : it.value;
    if (key == WSET || key == STANDBY || key == SYSCACHE || key == GAME) on = 1;
    else if (key == DEEP || key == MODLIST) on = 0;
    else if (key == CACHE_ON) on = 0;
    else if (key == AUTO_PCT_ON) { on = 1; value = autoPct[p]; }
    else if (key == AUTO_TIME_ON || key == ISLC_ON || key == TIMER_ON) on = 0;
    else if (key == ISLC_STANDBY) value = 1024;
    else if (key == ISLC_FREE) value = freeMB[p];
    else if (key == TIMER_US) value = 500;
    if (apply) {
        if (on >= 0 && it.toggle >= 0) cfg[it.toggle] = on;
        if (value >= 0 && it.value >= 0) cfg[it.value] = value;
    }
    std::wstring r;
    if (on >= 0) r = T(on ? L"Açık" : L"Kapalı");
    if (value >= 0) r += (r.empty() ? L"" : L", ") + std::to_wstring(value) + L" " + T(it.unit);
    return r;
}
static const COLORREF EDGE = RGB(52,57,69); // thin card outline
// 12 px corners (Box takes the corner diameter)
static void Card(HDC dc, int x, int y, int w, int h) {
    Box(dc, x, y, w, h, EDGE, 24);
    Box(dc, x + 1, y + 1, w - 2, h - 2, CARD, 22);
}
// Title card and effect card; returns where the second one ends
static int InfoBody(HDC dc, const Item& it, HFONT head, HFONT body, bool draw) {
    const wchar_t* v[] = {L"Oyun için: uygun değil", L"Oyun için: duruma göre", L"Oyun için: uygun"};
    const int level[] = {90, 50, 0};
    auto title = [&](int y, bool d) {
        y = Para(dc, it.label, y + 10, ACC, head, d);
        return Para(dc, it.what, y, TXT, body, d) + 6;
    };
    int end1 = title(10, false);
    if (draw) { Card(dc, 24, 10, 312, end1 - 10); title(10, true); }
    int top = end1 + 8;
    auto effect = [&](bool d) {
        int y = Para(dc, it.game, top + 40, TXT, body, d) + 4;
        if (d) Box(dc, 36, y, 288, 1, EDGE);
        y = Para(dc, L"Performans etkisi", y + 7, DIM, head, d);
        return Para(dc, it.perf, y, TXT, body, d) + 6;
    };
    int end2 = effect(false);
    if (draw) {
        Card(dc, 24, top, 312, end2 - top);
        COLORREF c = Level(level[it.verdict]);
        std::wstring badge = T(v[it.verdict]);
        SIZE sz; SelectObject(dc, fSmall); GetTextExtentPoint32W(dc, badge.c_str(), (int)badge.size(), &sz);
        int w = std::min((int)MulDiv(sz.cx, 96, dpi) + 24, 288);
        COLORREF tint = RGB((GetRValue(c) + 5 * GetRValue(CARD)) / 6, (GetGValue(c) + 5 * GetGValue(CARD)) / 6,
                            (GetBValue(c) + 5 * GetBValue(CARD)) / 6);
        Box(dc, 36, top + 10, w, 22, tint, 22);
        Text(dc, badge, 40, top + 10, w - 8, 22, fSmall, c, DT_CENTER);
        effect(true);
    }
    return end2;
}
static void Info(HDC dc, const Item& it) {
    Box(dc, -10, -10, 380, 640, BG);
    // longer languages get a smaller size until both cards clear the advice card
    for (int px = 14; px >= 10; px--) {
        auto font = [](int size, int weight) {
            return CreateFontW(-S(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        };
        HFONT head = font(px + 1, FW_SEMIBOLD), body = font(px, FW_NORMAL);
        bool fits = InfoBody(dc, it, head, body, false) <= 292 || px == 10;
        if (fits) InfoBody(dc, it, head, body, true);
        SelectObject(dc, fSmall); DeleteObject(head); DeleteObject(body);
        if (fits) break;
    }
    std::wstring advice = Advice(it, false);
    Card(dc, 24, 298, 312, 104);
    Text(dc, std::to_wstring(RamGB()) + L" " + T(L"GB RAM için öneri"), 36, 304, 288, 20, fSmall, DIM, DT_CENTER);
    Text(dc, advice.empty() ? T(L"İsteğe bağlı") : advice, 36, advice.empty() ? 340 : 326, 288, 26, fText, TXT, DT_CENTER);
    if (!advice.empty()) {
        Box(dc, 80, 360, 200, 32, ACC, 24);
        Text(dc, L"Öneriyi uygula", 84, 360, 192, 32, fText, BG, DT_CENTER);
    }
    Card(dc, 110, 411, 140, 30);
    Text(dc, L"Kapat", 114, 411, 132, 30, fSmall, TXT, DT_CENTER);
}


static int tabLeft[5], tabWidth[5];
static bool autoStart = false;
static int scroll[2] = {0, 0};
static const int VISIBLE = 3, ROW = 27;
static int CardTop(int part) { return 182 + part * 128; }
static int GameY(int i) { return 84 + i * 32; }
static const int HOTKEY_Y = 252;
static bool capturing = false; // waiting for the new hotkey
static void ClampScroll() {
    for (int part = 0; part < 2; part++) {
        int n = (int)(part ? blocked : games).size();
        scroll[part] = std::max(0, std::min(scroll[part], n - VISIBLE));
    }
}
static std::wstring KeyName(int combo) {
    int mods = combo >> 8, vk = combo & 0xFF;
    std::wstring r;
    if (mods & MOD_CONTROL) r += L"Ctrl+";
    if (mods & MOD_ALT) r += L"Alt+";
    if (mods & MOD_SHIFT) r += L"Shift+";
    if (mods & MOD_WIN) r += L"Win+";
    if (vk >= VK_F1 && vk <= VK_F24) return r + L"F" + std::to_wstring(vk - VK_F1 + 1);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return r + (wchar_t)vk;
    UINT scan = MapVirtualKeyW(vk, 4 /* MAPVK_VK_TO_VSC_EX */);
    LONG l = (LONG)((scan & 0xFF) << 16) | ((scan & 0xFF00) || (vk >= VK_PRIOR && vk <= VK_DELETE) ? 1 << 24 : 0);
    wchar_t name[32] = L"";
    if (!GetKeyNameTextW(l, name, 32)) wsprintfW(name, L"0x%02X", vk);
    return r + name;
}
static void Toggle(HDC dc, int y, bool on) {
    Box(dc, 34, y, 30, 16, on ? ACC : BG, 16);
    Box(dc, on ? 50 : 36, y + 2, 12, 12, TXT, 12);
}
static void InfoButton(HDC dc, int y) {
    Box(dc, 309, y, 18, 18, DIM, 18);
    Box(dc, 310, y + 1, 16, 16, CARD, 16);
    Text(dc, L"i", 309, y, 18, 17, fSmall, DIM, DT_CENTER);
}

// Live graph, drawn only while this window is the one in front
static void Graph(HDC dc, COLORREF c) {
    Box(dc, 24, 272, 312, 48, CARD);
    if (GetForegroundWindow() != wnd || samples < 2) return;
    POINT p[82];
    for (int i = 0; i < samples; i++)
        p[i] = {S(30) + MulDiv(80 - samples + i, S(300), 79), S(316) - MulDiv(history[i], S(40), 100)};
    p[samples] = {p[samples - 1].x, S(317)}; p[samples + 1] = {p[0].x, S(317)};
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN)), oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, RGB((GetRValue(c) + 3 * GetRValue(CARD)) / 4, (GetGValue(c) + 3 * GetGValue(CARD)) / 4,
                            (GetBValue(c) + 3 * GetBValue(CARD)) / 4));
    Polygon(dc, p, samples + 2);
    HPEN pen = CreatePen(PS_SOLID, S(2), c);
    SelectObject(dc, pen); Polyline(dc, p, samples);
    SelectObject(dc, oldPen); SelectObject(dc, oldBrush); DeleteObject(pen);
}
// Ring and percentage glide to the real load; the frame clock runs only while they move.
static Spring ring_(-1);
static bool animating = false;
// Frame clock: a thread that follows the screen's vertical sync and exists only while something moves
static volatile LONG clockRun = 0, framePending = 0;
static float framePeriod = 1.f / 60; // seconds, from the monitor the window is on
static LONGLONG frameLast = 0;
static LONGLONG Counter() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static float Seconds(LONGLONG ticks) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (float)((double)ticks / f.QuadPart); }
static DWORD WINAPI FrameClock(LPVOID run) {
    while (clockRun == (LONG)(LONG_PTR)run) {
        LONGLONG start = Counter();
        HRESULT hr = DwmFlush(); // returns after the next composed frame
        float spent = Seconds(Counter() - start), rest = framePeriod - spent;
        if (FAILED(hr) || (spent < framePeriod / 4 && rest > .001f)) Sleep((DWORD)(rest * 1000)); // never spin
        if (!InterlockedExchange(&framePending, 1)) PostMessageW(wnd, WM_FRAME, 0, 0);
    }
    return 0;
}
static void StartClock() {
    if (animating) return;
    MONITORINFOEXW mi = {}; mi.cbSize = sizeof(mi);
    DEVMODEW mode = {}; mode.dmSize = sizeof(mode);
    int hz = 60;
    if (GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), (MONITORINFO*)&mi)
        && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
        hz = (int)mode.dmDisplayFrequency;
    framePeriod = 1.f / hz;
    frameLast = Counter(); framePending = 0;
    LONG run = InterlockedIncrement(&clockRun);
    HANDLE t = CreateThread(nullptr, 65536, FrameClock, (LPVOID)(LONG_PTR)run, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (t) { animating = true; CloseHandle(t); }
}
static void StopClock() { InterlockedIncrement(&clockRun); animating = false; }
static int Shown(int load) {
    if (ring_.x < 0) ring_ = Spring((float)load); // first paint: no sweep from zero
    ring_.to = (float)load;
    if (ring_.x != ring_.to || ring_.v != 0) StartClock();
    return std::max(0, std::min(100, (int)(ring_.x + .5f)));
}
// Tab pill: under-damped springs, so it runs slightly past the target and settles back
static Spring pillX(-1), pillW(0);
static void Pill(HDC dc, int x, int w) {
    if (pillX.x < 0) { pillX = Spring((float)x); pillW = Spring((float)w); } // first paint: already in place
    pillX.to = (float)x; pillW.to = (float)w;
    if (pillX.x != pillX.to || pillW.x != pillW.to) StartClock();
    using namespace Gdiplus;
    Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf);
    float k = dpi / 96.f, X = pillX.x * k, Y = 10 * k, W = pillW.x * k, H = 26 * k; // floats: no pixel stepping
    GraphicsPath p;
    p.AddArc(X, Y, H, H, 90, 180); p.AddArc(X + W - H, Y, H, H, 270, 180);
    p.CloseFigure();
    SolidBrush fill(Color(75, 135, 200, 255)); // translucent light blue
    g.FillPath(&fill, &p);
}
// Advances one spring; snaps once the rest of the motion is too small to see
static bool Glide(Spring& a, float dt, float damping) {
    a.step(dt, 380, damping);
    if (std::fabs(a.to - a.x) < .3f && std::fabs(a.v) < 6) { a.x = a.to; a.v = 0; }
    return a.x != a.to || a.v != 0;
}
// Info screen fades and grows in, and leaves the same way
static Spring infoFade(0);
static const Item* infoItem = nullptr;
static void Overlay(HDC dc, int w, int h) {
    if (info >= 0) infoItem = &Page()[info];
    infoFade.to = info >= 0 ? 1.f : 0.f;
    if (infoFade.x != infoFade.to || infoFade.v != 0) StartClock();
    float t = std::max(0.f, std::min(1.f, infoFade.x));
    if (!infoItem || t <= 0) return;
    if (t >= 1) { Info(dc, *infoItem); return; }
    HDC layer = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ old = SelectObject(layer, bmp); SetBkMode(layer, TRANSPARENT);
    Info(layer, *infoItem);
    float scale = .94f + .06f * t;
    int sw = (int)(w * scale), sh = (int)(h * scale);
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, (BYTE)(255 * t), 0};
    SetStretchBltMode(dc, HALFTONE);
    AlphaBlend(dc, (w - sw) / 2, (h - sh) / 2, sw, sh, layer, 0, 0, w, h, blend);
    SelectObject(layer, old); DeleteObject(bmp); DeleteDC(layer);
}
static void Animate() {
    if (!animating) return; // a frame that was still queued when the clock stopped
    LONGLONG now = Counter();
    float dt = std::min(Seconds(now - frameLast), 1.f / 30); // real time, so speed is the same at any Hz
    frameLast = now;
    bool seen = IsWindowVisible(wnd) && !IsIconic(wnd);
    if (!seen) { pillX.x = pillX.to; pillW.x = pillW.to; pillX.v = pillW.v = 0; }
    if (!seen || tab != 0 || info >= 0) { ring_.x = ring_.to; ring_.v = 0; }
    if (!seen) { infoFade.x = infoFade.to; infoFade.v = 0; }
    infoFade.step(dt, 600, 49);
    ring_.step(dt, 380, 39); // critically damped: fast, no overshoot
    bool x = Glide(pillX, dt, 26), w = Glide(pillW, dt, 26);
    if (!x && !w && ring_.x == ring_.to && ring_.v == 0 && infoFade.x == infoFade.to && infoFade.v == 0) StopClock();
    if (seen) RedrawWindow(wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}
static void Paint(HDC dc) {
    Box(dc, -10, -10, 380, 640, BG);
    const wchar_t* tabs[] = {L"Durum", L"Temizlik", L"Akıcılık", L"Oyun", L"Ayarlar"};
    int total = 0;
    HFONT tabFont = fText;
    SelectObject(dc, fText);
    for (int i = 0; i < 5; i++) { std::wstring t = T(tabs[i]); SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); total += MulDiv(sz.cx, 96, dpi) + 2; }
    static HFONT fTiny = nullptr; static int tinyDpi = 0;
    if (total > 292) tabFont = fSmall;
    total = 0;
    SelectObject(dc, tabFont);
    for (int i = 0; i < 5; i++) { std::wstring t = T(tabs[i]); SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); total += MulDiv(sz.cx, 96, dpi) + 2; }
    if (total > 304) {
        if (tinyDpi != dpi) {
            if (fTiny) DeleteObject(fTiny);
            fTiny = CreateFontW(-S(11), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            tinyDpi = dpi;
        }
        tabFont = fTiny;
    }
    total = 0;
    SelectObject(dc, tabFont);
    for (int i = 0; i < 5; i++) {
        std::wstring t = T(tabs[i]); SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
        tabWidth[i] = MulDiv(sz.cx, 96, dpi) + 2; total += tabWidth[i];
    }
    {
        int gap = (312 - total) / 4, pad = std::max(3, std::min(8, gap / 2)), x = 24;
        for (int i = 0; i < tab; i++) x += tabWidth[i] + gap;
        Pill(dc, x - pad, std::max(26, tabWidth[tab] + 2 * pad));
    }
    for (int i = 0, x = 24; i < 5; x += tabWidth[i] + (312 - total) / 4, i++) {
        tabLeft[i] = x;
        Text(dc, tabs[i], x, 8, tabWidth[i], 30, tabFont, i == tab ? TXT : DIM, DT_CENTER);
    }
    if (tab == 0) {
        MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m);
        COLORREF c = Level(m.dwMemoryLoad);
        int shown = Shown((int)m.dwMemoryLoad);
        {
            using namespace Gdiplus;
            Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color line(255, GetRValue(c), GetGValue(c), GetBValue(c));
            Pen track(Color(255, 33, 36, 43), (REAL)S(10)), arc(line, (REAL)S(10));
            arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
            Rect ring(S(120), S(54), S(120), S(120));
            g.DrawArc(&track, ring, 135, 270);
            g.DrawArc(&arc, ring, 135.0f, 2.7f * (animating ? ring_.x : (float)shown));
        }
        Text(dc, L"%" + std::to_wstring(shown), 120, 78, 120, 64, fBig, c, DT_CENTER);
        Text(dc, inGame ? L"Oyun modu" : L"RAM", 120, 142, 120, 20, fSmall, inGame ? c : DIM, DT_CENTER);
        {
            std::wstring g = inGame ? gameName : T(L"Oyun yok"); SIZE sz; SelectObject(dc, fSmall);
            GetTextExtentPoint32W(dc, g.c_str(), (int)g.size(), &sz);
            int w = std::min((int)MulDiv(sz.cx, 96, dpi) + 2, 290), x = (360 - w - 18) / 2;
            Box(dc, x, 433, 10, 10, inGame ? Level(0) : Level(100), 10);
            Text(dc, g, x + 18, 428, w, 20, fSmall, TXT);
        }
        ULONGLONG sb = 0, fr = 0; bool ok = Lists(sb, fr);
        Row(dc, 188, L"Kullanılan", GB(m.ullTotalPhys - m.ullAvailPhys) + L" / " + GB(m.ullTotalPhys));
        Row(dc, 214, L"Standby listesi", ok ? std::to_wstring(sb) + L" MB" : L"okunamadı");
        Row(dc, 240, L"Boş bellek", ok ? std::to_wstring(fr) + L" MB" : L"okunamadı");
        Graph(dc, c);
        Box(dc, 24, 328, 312, 44, c);
        Text(dc, L"Belleği temizle", 30, 328, 300, 44, fText, BG, DT_CENTER);
        Text(dc, status, 24, 380, 312, 38, fSmall, DIM, DT_CENTER);
        return;
    }
    if (tab == 3) {
        Box(dc, 24, 48, 312, 32, CARD);
        Box(dc, 40, 58, 12, 12, inGame ? Level(0) : Level(100), 12);
        Text(dc, inGame ? gameName : T(L"Oyun yok"), 62, 48, 262, 32, fText, TXT);
        for (int i = 0; i < 3; i++) {
            const Item& it = pageGame[i]; int y = GameY(i);
            Box(dc, 24, y, 312, 28, CARD);
            Toggle(dc, y + 6, cfg[it.toggle]);
            Text(dc, it.label, 72, y, 232, 28, fSmall, TXT);
            InfoButton(dc, y + 5);
        }
        for (int part = 0; part < 2; part++) {
            int top = CardTop(part), n = (int)(part ? blocked : games).size();
            const Names& v = part ? blocked : games;
            Box(dc, 24, top, 312, 122, CARD);
            std::wstring title = T(part ? L"Kara liste" : L"Oyunlarım");
            if (n > VISIBLE) title += L" (" + std::to_wstring(n) + L")";
            Text(dc, title, 40, top + 6, 186, 24, fText, DIM);
            Box(dc, 236, top + 6, 88, 24, ACC);
            Text(dc, L"+ " + T(L"Ekle"), 240, top + 6, 80, 24, fSmall, BG, DT_CENTER);
            if (v.empty()) Text(dc, L"—", 24, top + 36, 312, 80, fText, DIM, DT_CENTER);
            for (int i = scroll[part]; i < n && i < scroll[part] + VISIBLE; i++) {
                int y = top + 36 + (i - scroll[part]) * ROW;
                Box(dc, 34, y, 288, 23, BG);
                Text(dc, v[i], 46, y, 222, 23, fSmall, TXT);
                Text(dc, L"✎", 272, y, 24, 23, fSmall, DIM, DT_CENTER);
                Text(dc, L"×", 296, y, 24, 23, fText, DIM, DT_CENTER);
            }
            if (n > VISIBLE) {
                int track = VISIBLE * ROW - 4, size = std::max(16, track * VISIBLE / n);
                Box(dc, 327, top + 36, 5, track, BG, 5);
                Box(dc, 327, top + 36 + (track - size) * scroll[part] / (n - VISIBLE), 5, size, DIM, 5);
            }
        }
        return;
    }
    if (tab == 4) {
        const wchar_t* names[] = {L"Windows ile başlat", L"Küçültülmüş başlat", L"UAC uyarısını geç"};
        const bool on[] = {autoStart, cfg[MINIMIZED] != 0, cfg[SKIP_UAC] != 0};
        for (int i = 0; i < 3; i++) {
            int y = 52 + i * 40;
            Box(dc, 24, y, 312, 34, CARD);
            Box(dc, 34, y + 9, 30, 16, on[i] ? ACC : BG, 16);
            Box(dc, on[i] ? 50 : 36, y + 11, 12, 12, TXT, 12);
            Text(dc, names[i], 72, y, 258, 34, fSmall, TXT);
        }
        Box(dc, 24, 172, 312, 34, CARD);
        Text(dc, L"Dil", 36, 172, 120, 34, fSmall, TXT);
        Text(dc, std::wstring(langNames[cfg[LANG]]) + L"  ›", 156, 172, 168, 34, fSmall, ACC, DT_RIGHT);
        Box(dc, 24, 212, 312, 34, CARD);
        Text(dc, L"Sistem testi çalıştır", 30, 212, 300, 34, fText, ACC, DT_CENTER);
        Box(dc, 24, HOTKEY_Y, 312, 34, CARD);
        Toggle(dc, HOTKEY_Y + 9, cfg[HOTKEY_ON]);
        Text(dc, pageSet[0].label, 72, HOTKEY_Y, 108, 34, fSmall, TXT);
        Box(dc, 184, HOTKEY_Y + 5, 118, 24, capturing ? ACC : BG);
        Text(dc, capturing ? std::wstring(L"Tuşlara bas…") : KeyName(cfg[HOTKEY_KEY]), 188, HOTKEY_Y + 5, 110, 24, fSmall, capturing ? BG : ACC, DT_CENTER);
        InfoButton(dc, HOTKEY_Y + 8);
        return;
    }
    const wchar_t* heads[2][3] = {{L"Ne temizlensin", L"Ne zaman temizlensin", L"Oyun"}, {L"Önbellek temizliği", L"Zamanlayıcı", L"Sistem önbelleği"}};
    for (int i = 0; i < Rows(); i++) {
        const Item& it = Page()[i]; int y = RowY(i), h = RowH(), o = (h - 34) / 2;
        if (GroupStart(i)) Text(dc, heads[tab - 1][Group(i)], 26, y - 21, 310, 18, fSmall, ACC);
        Box(dc, 24, y, 312, h, CARD);
        if (it.toggle >= 0) Toggle(dc, y + 9 + o, cfg[it.toggle]);
        Text(dc, it.label, 72, y, it.value >= 0 ? 123 : 232, h, fSmall, TXT);
        if (it.value >= 0) {
            Box(dc, 198, y + 5 + o, 102, 24, BG);
            Text(dc, L"−", 198, y + 5 + o, 22, 24, fText, DIM, DT_CENTER);
            Text(dc, std::to_wstring(cfg[it.value]) + L" " + T(it.unit), 220, y + 5 + o, 58, 24, fSmall, TXT, DT_CENTER);
            Text(dc, L"+", 278, y + 5 + o, 22, 24, fText, DIM, DT_CENTER);
        }
        InfoButton(dc, y + 8 + o);
    }
}

static void Fonts() {
    if (fSmall) { DeleteObject(fSmall); DeleteObject(fText); DeleteObject(fBig); }
    auto font = [](int px, int weight) {
        return CreateFontW(-S(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    fSmall = font(13, FW_NORMAL); fText = font(15, FW_SEMIBOLD); fBig = font(44, FW_LIGHT);
}
static bool RegisterCombo(int id, int combo) {
    return RegisterHotKey(wnd, id, (combo >> 8) | 0x4000 /* no repeat */, combo & 0xFF);
}
static bool ApplyHotkey() {
    UnregisterHotKey(wnd, 1);
    if (!cfg[HOTKEY_ON] || capturing || RegisterCombo(1, cfg[HOTKEY_KEY])) return true;
    status = L"Kısayol başka programda kullanılıyor";
    return false;
}
static void EndCapture() {
    if (!capturing) return;
    capturing = false; ApplyHotkey(); InvalidateRect(wnd, nullptr, FALSE);
}
// A key pressed while the hotkey box is waiting
static void Capture(int vk) {
    if (vk == VK_ESCAPE) { EndCapture(); return; }
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_CAPITAL) return;
    auto down = [](int k) { return (GetKeyState(k) & 0x8000) != 0; };
    int mods = (down(VK_CONTROL) ? MOD_CONTROL : 0) | (down(VK_MENU) ? MOD_ALT : 0) | (down(VK_SHIFT) ? MOD_SHIFT : 0)
             | (down(VK_LWIN) || down(VK_RWIN) ? MOD_WIN : 0);
    if (mods == MOD_ALT && vk == VK_F4) { EndCapture(); PostMessageW(wnd, WM_CLOSE, 0, 0); return; }
    // a plain letter would be swallowed everywhere: require Ctrl, Alt or Win, or a function key
    if (!(mods & (MOD_CONTROL | MOD_ALT | MOD_WIN)) && !(vk >= VK_F1 && vk <= VK_F24)) return;
    int old = cfg[HOTKEY_KEY], wasOn = cfg[HOTKEY_ON];
    cfg[HOTKEY_KEY] = mods << 8 | vk; cfg[HOTKEY_ON] = 1;
    capturing = false;
    if (ApplyHotkey()) { status = L"Hazır"; SaveCfg(); }
    else {
        cfg[HOTKEY_KEY] = old; cfg[HOTKEY_ON] = wasOn; ApplyHotkey();
        MessageBoxW(wnd, T(L"Kısayol başka programda kullanılıyor").c_str(), L"Memory Killer", MB_ICONINFORMATION);
    }
    InvalidateRect(wnd, nullptr, FALSE);
}
// Owner drawn popup menus in the app's colours
struct Entry { int id; std::wstring text; bool checked; };
static void MeasureEntry(HWND h, MEASUREITEMSTRUCT* m) {
    const Entry& e = *(const Entry*)m->itemData;
    HDC dc = GetDC(h); HGDIOBJ old = SelectObject(dc, fSmall); SIZE sz;
    GetTextExtentPoint32W(dc, e.text.c_str(), (int)e.text.size(), &sz);
    SelectObject(dc, old); ReleaseDC(h, dc);
    m->itemWidth = e.id ? std::max((int)sz.cx + S(36), S(140)) : S(140);
    m->itemHeight = e.id ? S(28) : S(9);
}
static void DrawEntry(const DRAWITEMSTRUCT* d) {
    const Entry& e = *(const Entry*)d->itemData;
    HDC dc = d->hDC; RECT r = d->rcItem;
    bool hot = e.id && (d->itemState & ODS_SELECTED);
    SetDCBrushColor(dc, hot ? ACC : CARD); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    if (!e.id) {
        RECT line = {r.left + S(8), (r.top + r.bottom) / 2, r.right - S(8), (r.top + r.bottom) / 2 + 1};
        SetDCBrushColor(dc, DIM); FillRect(dc, &line, (HBRUSH)GetStockObject(DC_BRUSH)); return;
    }
    HGDIOBJ old = SelectObject(dc, fSmall);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, hot ? BG : e.checked ? ACC : TXT);
    if (e.checked) { RECT c = {r.left, r.top, r.left + S(24), r.bottom}; DrawTextW(dc, L"✓", -1, &c, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    r.left += S(24);
    DrawTextW(dc, e.text.c_str(), -1, &r, DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}
// Popup menu windows get 12 px corners: the window is clipped and its system border repainted
static const int CORNER = 12;
static WNDPROC menuProc;
static HWND menuSized = nullptr;
static SIZE menuSize = {};
static void MenuBorder(HWND h, HDC dc) {
    RECT w, c; GetWindowRect(h, &w); GetClientRect(h, &c);
    POINT p = {0, 0}; ClientToScreen(h, &p);
    OffsetRect(&c, p.x - w.left, p.y - w.top); OffsetRect(&w, -w.left, -w.top);
    int save = SaveDC(dc);
    ExcludeClipRect(dc, c.left, c.top, c.right, c.bottom);
    SetDCBrushColor(dc, CARD); FillRect(dc, &w, (HBRUSH)GetStockObject(DC_BRUSH));
    RestoreDC(dc, save);
}
static LRESULT CALLBACK MenuProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCPAINT) {
        HDC dc = GetWindowDC(h); MenuBorder(h, dc); ReleaseDC(h, dc);
        return 0;
    }
    LRESULT r = CallWindowProcW(menuProc, h, msg, w, l);
    if (msg == WM_PRINT) MenuBorder(h, (HDC)w);
    if (msg == WM_WINDOWPOSCHANGED) {
        RECT a; GetWindowRect(h, &a);
        SIZE now = {a.right - a.left, a.bottom - a.top};
        if (now.cx > 0 && (menuSized != h || now.cx != menuSize.cx || now.cy != menuSize.cy)) {
            menuSized = h; menuSize = now;
            // the window owns the region from here on
            SetWindowRgn(h, CreateRoundRectRgn(0, 0, now.cx + 1, now.cy + 1, 2 * S(CORNER), 2 * S(CORNER)), TRUE);
        }
    }
    return r;
}
static LRESULT CALLBACK MenuHook(int code, WPARAM w, LPARAM l) {
    if (code == HCBT_CREATEWND) {
        wchar_t cls[16] = L""; GetClassNameW((HWND)w, cls, 16);
        if (!wcscmp(cls, L"#32768")) {
            menuSized = nullptr;
            menuProc = (WNDPROC)SetWindowLongPtrW((HWND)w, GWLP_WNDPROC, (LONG_PTR)MenuProc);
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static int DarkMenu(HWND owner, const std::vector<Entry>& entries) {
    static HBRUSH back = CreateSolidBrush(CARD);
    HMENU menu = CreatePopupMenu();
    for (auto& e : entries)
        AppendMenuW(menu, MF_OWNERDRAW | (e.id ? 0 : MF_DISABLED), e.id, (LPCWSTR)&e);
    MENUINFO mi = {sizeof(mi)}; mi.fMask = MIM_BACKGROUND; mi.hbrBack = back; SetMenuInfo(menu, &mi);
    POINT p; GetCursorPos(&p);
    HHOOK hook = SetWindowsHookExW(WH_CBT, MenuHook, nullptr, GetCurrentThreadId());
    // no fade: it would show the square window for a moment
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NOANIMATION, p.x, p.y, 0, owner, nullptr);
    if (hook) UnhookWindowsHookEx(hook);
    DestroyMenu(menu);
    return cmd;
}

static std::wstring PickExe() {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW o = {sizeof(o)}; o.hwndOwner = wnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"EXE\0*.exe\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&o) ? std::wstring(file + o.nFileOffset) : std::wstring();
}
static int Find(const Names& v, const std::wstring& n) {
    for (size_t i = 0; i < v.size(); i++) if (!_wcsicmp(v[i].c_str(), n.c_str())) return (int)i;
    return -1;
}
static void ListsChanged() { ClampScroll(); Redetect(); SaveCfg(); InvalidateRect(wnd, nullptr, FALSE); }
static void ShowRow(int part, int i) {
    if (i < scroll[part]) scroll[part] = i;
    if (i >= scroll[part] + VISIBLE) scroll[part] = i - VISIBLE + 1;
}
// Adds name to a list (and takes it off the other one); at = position to overwrite, -1 to append
static void Put(int part, std::wstring name, int at = -1) {
    Names& to = part ? blocked : games; Names& other = part ? games : blocked;
    int i = Find(other, name); if (i >= 0) other.erase(other.begin() + i);
    int same = Find(to, name);
    if (at < 0 || at >= (int)to.size()) {
        if (same < 0) { to.push_back(name); same = (int)to.size() - 1; }
    } else if (same < 0 || same == at) { to[at] = name; same = at; }
    else { to.erase(to.begin() + at); if (same > at) same--; }
    ShowRow(part, same);
    ListsChanged();
}
// Menu of running apps (or a file picker) to add a game or a blacklist entry
static void AddEntry(int part) {
    Names open;
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        Names& v = *(Names*)l;
        if (h != wnd && IsWindowVisible(h) && GetWindowTextLengthW(h)) {
            std::wstring n = ExeName(h);
            if (!n.empty() && !Has(v, n) && _wcsicmp(n.c_str(), L"explorer.exe")) v.push_back(n);
        }
        return TRUE;
    }, (LPARAM)&open);
    std::vector<Entry> menu;
    for (size_t i = 0; i < open.size(); i++) menu.push_back({(int)i + 1, open[i], false});
    if (!open.empty()) menu.push_back({0, L"", false});
    menu.push_back({1000000, T(L"Dosyadan seç..."), false});
    int cmd = DarkMenu(wnd, menu);
    std::wstring name;
    if (cmd >= 1 && cmd <= (int)open.size()) name = open[cmd - 1];
    else if (cmd == 1000000) name = PickExe();
    if (!name.empty()) Put(part, name);
}

// Inline rename
static int editPart = 0, editIndex = 0;
static WNDPROC editProc;
static void EndEdit(bool keep) {
    if (!edit) return;
    HWND e = edit; edit = nullptr; // destroying it sends a focus message back here
    wchar_t buf[MAX_PATH] = L""; GetWindowTextW(e, buf, MAX_PATH);
    DestroyWindow(e);
    Names& v = editPart ? blocked : games;
    if (!keep || editIndex >= (int)v.size()) return;
    std::wstring n = buf;
    n = n.substr(n.find_last_of(L"\\/") + 1);
    size_t a = n.find_first_not_of(L" \t"), b = n.find_last_not_of(L" \t");
    n = a == std::wstring::npos ? L"" : n.substr(a, b - a + 1);
    if (n == v[editIndex]) return;
    if (n.empty() || n.find_first_of(L"<>:\"|?*") != std::wstring::npos) {
        MessageBoxW(wnd, T(L"Geçersiz dosya adı.").c_str(), L"Memory Killer", MB_ICONINFORMATION); return;
    }
    if (n.size() < 4 || _wcsicmp(n.c_str() + n.size() - 4, L".exe")) n += L".exe";
    Put(editPart, n, editIndex);
}
static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE)) { PostMessageW(wnd, WM_ENDEDIT, w == VK_RETURN, (LPARAM)h); return 0; }
    if (msg == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
    if (msg == WM_KILLFOCUS) PostMessageW(wnd, WM_ENDEDIT, 1, (LPARAM)h);
    return CallWindowProcW(editProc, h, msg, w, l);
}
static void StartEdit(int part, int i) {
    EndEdit(true);
    Names& v = part ? blocked : games;
    if (i >= (int)v.size()) return;
    ShowRow(part, i);
    editPart = part; editIndex = i;
    int y = CardTop(part) + 36 + (i - scroll[part]) * ROW;
    edit = CreateWindowW(L"EDIT", v[i].c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(46), S(y + 3), S(224), S(18),
                         wnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!edit) return;
    SendMessageW(edit, WM_SETFONT, (WPARAM)fSmall, TRUE);
    editProc = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)EditProc);
    SetFocus(edit);
    int dot = (int)v[i].find_last_of(L'.');
    SendMessageW(edit, EM_SETSEL, 0, dot);
}
// Which list row is at this point; -1 if none
static int RowAt(int x, int y, int& part) {
    for (part = 0; part < 2; part++) {
        int d = y - CardTop(part) - 36;
        if (x < 34 || x >= 322 || d < 0 || d >= VISIBLE * ROW || d % ROW >= 23) continue;
        int i = scroll[part] + d / ROW;
        if (i < (int)(part ? blocked : games).size()) return i;
    }
    return -1;
}
static void Remove(int part, int i) {
    Names& v = part ? blocked : games;
    v.erase(v.begin() + i); ListsChanged();
}
static void RowMenu(int x, int y) {
    int part, i = RowAt(x, y, part);
    if (i < 0) return;
    std::vector<Entry> menu = {{1, T(L"Düzenle"), false}, {2, T(L"Dosyayla değiştir..."), false},
                               {3, T(L"Diğer listeye taşı"), false}, {0, L"", false}, {4, T(L"Sil"), false}};
    Names& v = part ? blocked : games;
    std::wstring name = v[i];
    int cmd = DarkMenu(wnd, menu);
    if (cmd == 1) StartEdit(part, i);
    if (cmd == 2) { std::wstring n = PickExe(); if (!n.empty()) Put(part, n, i); }
    if (cmd == 3) { v.erase(v.begin() + i); Put(1 - part, name); }
    if (cmd == 4) Remove(part, i);
}
static void Scroll(int part, int rows) {
    EndEdit(true);
    scroll[part] += rows; ClampScroll(); InvalidateRect(wnd, nullptr, FALSE);
}

// Runs every function once and writes OK / FAIL for each to test-report.txt
static void SelfTest();
// Task Scheduler through its COM interface; no schtasks.exe process is started by the app
struct Tasks {
    HRESULT init;
    ITaskService* service = nullptr;
    ITaskFolder* root = nullptr;
    Tasks() {
        init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        VARIANT none; VariantInit(&none);
        if (SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_ITaskService, (void**)&service))
            && SUCCEEDED(service->Connect(none, none, none, none))) {
            BSTR slash = SysAllocString(L"\\");
            service->GetFolder(slash, &root);
            SysFreeString(slash);
        }
    }
    ~Tasks() {
        if (root) root->Release();
        if (service) service->Release();
        if (SUCCEEDED(init)) CoUninitialize();
    }
    IRegisteredTask* Get(const wchar_t* name) {
        IRegisteredTask* task = nullptr;
        BSTR n = SysAllocString(name);
        if (root && FAILED(root->GetTask(n, &task))) task = nullptr;
        SysFreeString(n);
        return task;
    }
    bool Exists(const wchar_t* name) {
        IRegisteredTask* task = Get(name);
        if (task) task->Release();
        return task != nullptr;
    }
    bool Delete(const wchar_t* name) {
        BSTR n = SysAllocString(name);
        bool ok = root && SUCCEEDED(root->DeleteTask(n, 0));
        SysFreeString(n);
        return ok;
    }
    bool Create(const wchar_t* name, const std::wstring& xml, TASK_LOGON_TYPE logon) {
        if (!root) return false;
        VARIANT none; VariantInit(&none);
        BSTR n = SysAllocString(name), x = SysAllocString(xml.c_str());
        IRegisteredTask* task = nullptr;
        bool ok = SUCCEEDED(root->RegisterTask(n, x, TASK_CREATE_OR_UPDATE, none, none, logon, none, &task));
        if (task) task->Release();
        SysFreeString(n); SysFreeString(x);
        return ok;
    }
    bool Run(const wchar_t* name) {
        IRegisteredTask* task = Get(name);
        if (!task) return false;
        VARIANT none; VariantInit(&none);
        IRunningTask* running = nullptr;
        bool ok = SUCCEEDED(task->Run(none, &running));
        if (running) running->Release();
        task->Release();
        return ok;
    }
};
static std::wstring Xml(std::wstring s) {
    for (size_t i = 0; (i = s.find(L'&', i)) != std::wstring::npos; i += 5) s.replace(i, 1, L"&amp;");
    return s;
}
static void SetAutoStart(bool on) {
    bool ok = false;
    if (!on) ok = Tasks().Delete(L"MemoryKiller");
    else {
        wchar_t exe[MAX_PATH], user[256], domain[256]; DWORD n = 256, d = 256;
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (!GetEnvironmentVariableW(L"USERNAME", user, n) || !GetEnvironmentVariableW(L"USERDOMAIN", domain, d)) return;
        std::wstring id = Xml(std::wstring(domain) + L"\\" + user);
        std::wstring x = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
            L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Triggers><LogonTrigger><UserId>" + id + L"</UserId><Delay>PT30S</Delay></LogonTrigger></Triggers>"
            L"<Principals><Principal><UserId>" + id + L"</UserId><LogonType>InteractiveToken</LogonType>"
            L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
            L"<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
            L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><ExecutionTimeLimit>PT0S</ExecutionTimeLimit></Settings>"
            L"<Actions><Exec><Command>" + Xml(exe) + L"</Command><Arguments>/tray</Arguments></Exec></Actions></Task>";
        ok = Tasks().Create(L"MemoryKiller", x, TASK_LOGON_INTERACTIVE_TOKEN);
    }
    if (ok) autoStart = on;
    else MessageBoxW(wnd, T(L"Başlangıç görevi değiştirilemedi.").c_str(), L"Memory Killer", MB_ICONWARNING);
}
// The manifest asks for administrator, so a plain shortcut to the exe always shows the UAC prompt.
// With "Skip UAC" on, the installer's shortcuts start the elevated task instead.
static void Shortcuts(bool viaTask) {
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t exe[MAX_PATH], sys[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring task = std::wstring(sys) + L"\\schtasks.exe", dir = exe;
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    for (int folder : {CSIDL_COMMON_DESKTOPDIRECTORY, CSIDL_COMMON_PROGRAMS}) {
        wchar_t base[MAX_PATH];
        if (FAILED(SHGetFolderPathW(nullptr, folder, nullptr, 0, base))) continue;
        std::wstring lnk = std::wstring(base) + L"\\Memory Killer.lnk";
        if (GetFileAttributesW(lnk.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        IShellLinkW* link = nullptr; IPersistFile* file = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&link))
            && SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void**)&file))) {
            link->SetPath(viaTask ? task.c_str() : exe);
            link->SetArguments(viaTask ? L"/run /tn MemoryKillerSkipUac" : L"");
            link->SetWorkingDirectory(dir.c_str());
            link->SetIconLocation(exe, 0);
            link->SetShowCmd(viaTask ? SW_SHOWMINNOACTIVE : SW_SHOWNORMAL);
            file->Save(lnk.c_str(), TRUE);
        }
        if (file) file->Release();
        if (link) link->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
}
static void SetSkipUac(bool on) {
    bool ok = false;
    wchar_t exe[MAX_PATH], pf[MAX_PATH] = L""; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    GetEnvironmentVariableW(L"ProgramW6432", pf, MAX_PATH);
    if (!on) ok = Tasks().Delete(L"MemoryKillerSkipUac");
    else if (!*pf || _wcsnicmp(exe, pf, wcslen(pf))) {
        MessageBoxW(wnd, T(L"Güvenlik için önce Setup ile Program Files'a kur.").c_str(), L"Memory Killer", MB_ICONINFORMATION);
        return;
    } else {
        std::wstring x = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Principals><Principal><GroupId>S-1-5-32-544</GroupId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
            L"<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
            L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><MultipleInstancesPolicy>Parallel</MultipleInstancesPolicy></Settings>"
            L"<Actions><Exec><Command>" + Xml(exe) + L"</Command></Exec></Actions></Task>";
        ok = Tasks().Create(L"MemoryKillerSkipUac", x, TASK_LOGON_GROUP);
    }
    if (ok) { cfg[SKIP_UAC] = on; SaveCfg(); Shortcuts(on); }
    else MessageBoxW(wnd, T(L"Görev değiştirilemedi.").c_str(), L"Memory Killer", MB_ICONWARNING);
}
static void SelfTest() {
    if (busy || (cfg[GAME] && CheckGame())) {
        MessageBoxW(wnd, T(L"Önce oyunu kapat.").c_str(), L"Memory Killer", MB_ICONINFORMATION); return;
    }
    if (MessageBoxW(wnd, T(L"Test tüm temizlikleri bir kez çalıştırır. Devam edilsin mi?").c_str(), L"Memory Killer", MB_YESNO) != IDYES) return;
    std::wstring rep = L"Memory Killer 1.0\r\n\r\n";
    int bad = 0;
    auto line = [&](const wchar_t* tr, bool ok, long code = 0) {
        wchar_t hex[20] = L""; if (!ok && code) swprintf(hex, 20, L" (0x%08lX)", code);
        rep += (ok ? L"[OK]   " : L"[FAIL] ") + T(tr) + hex + L"\r\n"; bad += !ok;
    };
    auto nt = [&](const wchar_t* tr, LONG st) { line(tr, st >= 0, st); };
    auto mem = [&](const wchar_t* tr, int cmd) { nt(tr, NtSet(80, &cmd, sizeof(cmd))); };
    line(L"Yetki: bellek listesi", Privilege(L"SeProfileSingleProcessPrivilege"));
    line(L"Yetki: önbellek", Privilege(L"SeIncreaseQuotaPrivilege"));
    ULONGLONG a = 0, b = 0;
    line(L"Standby ve boş bellek okuma", Lists(a, b));
    mem(L"Program belleği", 2);
    mem(L"Standby listesi", 4);
    mem(L"Düşük öncelikli standby", 5);
    mem(L"Değiştirilmiş sayfalar", 3);
    bool cache = SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    line(L"Sistem dosya önbelleği", cache, cache ? 0 : GetLastError());
    nt(L"Kayıt defteri önbelleği", NtSet(155, nullptr, 0));
    CombineInfo c = {}; nt(L"Sayfa birleştirme", NtSet(130, &c, sizeof(c)));
    ULONG lo, hi, cur = 0, tmp;
    bool timer = NtSetTimer(5000, TRUE, &tmp) >= 0 && NtQueryTimer(&lo, &hi, &cur) >= 0 && cur <= 5100;
    NtSetTimer(0, FALSE, &tmp); timerActive = false; ApplyTimer();
    line(L"Zamanlayıcı 0.5 ms", timer);
    line(L"Tepsi simgesi", Shell_NotifyIconW(NIM_MODIFY, &nid));
    UnregisterHotKey(wnd, 1);
    line(L"Kısayol tuşu kullanılabilir", RegisterCombo(2, cfg[HOTKEY_KEY]));
    UnregisterHotKey(wnd, 2); ApplyHotkey();
    wchar_t back[8] = L"";
    WritePrivateProfileStringW(L"test", L"t", L"ok", iniPath.c_str());
    GetPrivateProfileStringW(L"test", L"t", L"", back, 8, iniPath.c_str());
    line(L"Ayar kaydetme", !wcscmp(back, L"ok"));
    WritePrivateProfileStringW(L"test", nullptr, nullptr, iniPath.c_str());
    line(L"Uygulama adı okuma (oyun algılama)", !ExeName(wnd).empty());
    rep += L"\r\n";
    for (const wchar_t* k : {L"Elle denenecekler:", L"1. Oyunu Oyun sekmesinden ekle, aç: ışık yeşil olmalı.",
            L"2. Oyunu kapat: ışık kırmızı olmalı.", L"3. X: onay sormadan kapanmalı.", L"4. Küçült: tepsiye gitmeli."}) rep += T(k) + L"\r\n";
    std::wstring path = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\test-report.txt";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        std::wstring out = L"\xFEFF" + rep; DWORD n;
        WriteFile(f, out.c_str(), (DWORD)(out.size() * 2), &n, nullptr); CloseHandle(f);
        ShellExecuteW(wnd, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOW);
    }
    status = bad ? T(L"Test: hata sayısı  ") + std::to_wstring(bad) : T(L"Test: hepsi geçti");
}
// After a setting on the cleaning or smoothness page has changed
static void Changed() {
    Link(); ApplyHotkey(); ApplyTimer();
    if (!ApplyCacheLimit()) {
        cfg[CACHE_ON] = 0;
        ApplyCacheLimit(); // drop a previously applied value
        MessageBoxW(wnd, T(L"Önbellek sınırı uygulanamadı.").c_str(), L"Memory Killer", MB_ICONWARNING);
    }
    SaveCfg();
}
// Redraw at once, without waiting for the next timer tick
static void Refresh() {
    UpdateTray(NIM_MODIFY);
    if (samples) history[samples - 1] = Load(); // the graph drops with the ring
    if (IsWindowVisible(wnd)) RedrawWindow(wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}
static void Click(int x, int y) {
    if (info >= 0) { // overlay covers the whole window
        if (x >= 80 && x < 280 && y >= 360 && y < 392 && !Advice(Page()[info], false).empty()) {
            bool was = cfg[GAME];
            Advice(Page()[info], true);
            if (Page()[info].toggle == AUTO_PCT_ON) lastClean = 0;
            if (was != (bool)cfg[GAME]) Redetect();
            Changed();
        }
        info = -1; InvalidateRect(wnd, nullptr, FALSE); return;
    }
    if (capturing) EndCapture(); // any click leaves the hotkey box
    if (y < 44) { for (int i = 0; i < 5; i++) if (x >= tabLeft[i] - 6) tab = i; info = -1;
        if (tab == 4) autoStart = Tasks().Exists(L"MemoryKiller"); }
    else if (tab == 0) { if (x >= 24 && x < 336 && y >= 328 && y < 372) Clean(); }
    else if (tab == 3) {
        for (int i = 0; i < 3; i++)
            if (x >= 24 && x < 336 && y >= GameY(i) && y < GameY(i) + 28) {
                if (x >= 304) info = i;
                else { cfg[pageGame[i].toggle] ^= 1; SaveCfg(); GameSync(); }
                InvalidateRect(wnd, nullptr, FALSE); return;
            }
        for (int part = 0; part < 2; part++) {
            int top = CardTop(part), n = (int)(part ? blocked : games).size();
            if (x >= 236 && x < 324 && y >= top + 6 && y < top + 30) { AddEntry(part); return; }
            if (n > VISIBLE && x >= 323 && x < 336 && y >= top + 36 && y < top + 36 + VISIBLE * ROW) { // click on the scroll bar: page
                Scroll(part, y < top + 36 + (VISIBLE * ROW - 4) * (scroll[part] * 2 + VISIBLE) / (n * 2) ? -VISIBLE : VISIBLE); return;
            }
        }
        int part, i = RowAt(x, y, part);
        if (i >= 0 && x >= 296) Remove(part, i);
        else if (i >= 0 && x >= 272) StartEdit(part, i);
    } else if (tab == 4) {
        if (y >= 52 && y < 86) SetAutoStart(!autoStart);
        if (y >= 92 && y < 126) { cfg[MINIMIZED] ^= 1; SaveCfg(); }
        if (y >= 132 && y < 166) SetSkipUac(!cfg[SKIP_UAC]);
        if (y >= 172 && y < 206) {
            std::vector<Entry> menu;
            for (int i = 0; i < 12; i++) menu.push_back({i + 1, langNames[i], i == cfg[LANG]});
            int cmd = DarkMenu(wnd, menu);
            if (cmd) { cfg[LANG] = cmd - 1; status = L"Hazır"; SaveCfg(); }
        }
        if (y >= 212 && y < 246) SelfTest();
        if (y >= HOTKEY_Y && y < HOTKEY_Y + 34 && x >= 24 && x < 336) {
            if (x >= 304) info = 0;
            else if (x >= 184) { capturing = true; UnregisterHotKey(wnd, 1); SetFocus(wnd); }
            else { cfg[HOTKEY_ON] ^= 1; SaveCfg(); if (!ApplyHotkey()) MessageBoxW(wnd, T(status).c_str(), L"Memory Killer", MB_ICONINFORMATION); }
        }
    } else {
        int i = 0;
        while (i < Rows() && !(y >= RowY(i) && y < RowY(i) + RowH())) i++;
        if (i >= Rows()) return;
        const Item& it = Page()[i];
        bool was = cfg[GAME];
        if (x >= 304) info = i;
        else if (it.value >= 0 && x >= 198) {
            int d = x < 222 ? -it.step : x >= 276 ? it.step : 0;
            cfg[it.value] = std::max(it.lo, std::min(it.hi, cfg[it.value] + d));
        } else if (it.toggle >= 0 && x < 198) cfg[it.toggle] ^= 1;
        if (info < 0) {
            if (it.toggle == AUTO_PCT_ON) lastClean = 0;
            if (was != (bool)cfg[GAME]) Redetect();
            Changed();
        }
    }
    InvalidateRect(wnd, nullptr, FALSE);
}
static void Show() { ShowWindow(wnd, SW_RESTORE); SetForegroundWindow(wnd); }
static void Tick() {
    ULONGLONG now = GetTickCount64();
    MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m);
    if (cfg[GAME]) WatchFront();
    inGame = cfg[GAME] && CheckGame();
    GameSync();
    static ULONGLONG sampled = 0; // one sample per 2 s whatever the timer interval
    if (now - sampled >= 1900) {
        sampled = now;
        if (samples == 80) { memmove(history, history + 1, 79 * sizeof(int)); samples--; }
        history[samples++] = m.dwMemoryLoad;
    }
    bool byPct = cfg[AUTO_PCT_ON] && (int)m.dwMemoryLoad >= cfg[PCT] && now - lastClean > 60000;
    bool byTime = !inGame && cfg[AUTO_TIME_ON] && now - lastClean >= cfg[MINUTES] * 60000ULL;
    if (byPct || byTime) Clean(AUTO);
    ULONGLONG sb, fr;
    if ((cfg[ISLC_ON] || inGame) && now - lastIslc > 30000 && Lists(sb, fr) &&
        sb >= (ULONGLONG)cfg[ISLC_STANDBY] && fr < (ULONGLONG)cfg[ISLC_FREE]) {
        if (MemCommand(cfg[DEEP] ? 4 : 5)) { status = L"Takılma önleme: önbellek temizlendi"; Refresh(); }
        lastIslc = now;
    }
    UpdateTray(NIM_MODIFY);
    if (IsWindowVisible(wnd)) {
        // in the background, repaint only when the number or the game state changes
        static int shown = -1;
        if (GetForegroundWindow() == wnd || shown != (int)(m.dwMemoryLoad * 2 + inGame)) InvalidateRect(wnd, nullptr, FALSE);
        shown = (int)(m.dwMemoryLoad * 2 + inGame);
    } else {
        // Hidden in the tray: hand our own pages back to Windows every 10 seconds
        static ULONGLONG lastTrim = 0;
        if (now - lastTrim >= 10000) {
            SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            lastTrim = now;
        }
    }
}
// Saves and closes at once
static void Quit(HWND h) {
    EndEdit(true);
    FlushCfg();
    DestroyWindow(h);
}
// Hidden in the tray the timer runs half as often; the tolerance lets Windows group wake-ups
static void Pace(bool visible) { SetCoalescableTimer(wnd, TIMER_TICK, visible ? 1000 : 2000, nullptr, 500); }
static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == taskbarMsg && taskbarMsg) { UpdateTray(NIM_ADD); return 0; }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ old = SelectObject(mem, bmp); SetBkMode(mem, TRANSPARENT);
        Paint(mem);
        Overlay(mem, r.right, r.bottom);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case 0x02E0: { // WM_DPICHANGED
        EndEdit(true); dpi = HIWORD(w); Fonts(); DropIcons(); nid.hIcon = nullptr; iconKey = -1;
        RECT* r = (RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_LBUTTONDOWN: EndEdit(true); Click(MulDiv(GET_X_LPARAM(l), 96, dpi), MulDiv(GET_Y_LPARAM(l), 96, dpi)); return 0;
    case WM_RBUTTONUP:
        EndEdit(true);
        if (tab == 3 && info < 0) RowMenu(MulDiv(GET_X_LPARAM(l), 96, dpi), MulDiv(GET_Y_LPARAM(l), 96, dpi));
        return 0;
    case WM_MOUSEWHEEL: {
        if (tab != 3) return 0;
        static int turned = 0; // touchpads send small steps
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p);
        turned += GET_WHEEL_DELTA_WPARAM(w);
        int rows = turned / WHEEL_DELTA; turned -= rows * WHEEL_DELTA;
        if (rows) Scroll(MulDiv(p.y, 96, dpi) >= CardTop(1) ? 1 : 0, -rows);
        return 0; }
    case WM_ENDEDIT: if ((HWND)l == edit) { EndEdit(w != 0); InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_CTLCOLOREDIT: {
        static HBRUSH back = CreateSolidBrush(BG);
        SetTextColor((HDC)w, TXT); SetBkColor((HDC)w, BG); return (LRESULT)back; }
    case WM_MEASUREITEM: MeasureEntry(h, (MEASUREITEMSTRUCT*)l); return TRUE;
    case WM_DRAWITEM: DrawEntry((const DRAWITEMSTRUCT*)l); return TRUE;
    case WM_TIMER:
        if (w == TIMER_SAVE) { KillTimer(h, TIMER_SAVE); FlushCfg(); }
        else if (w == TIMER_CONFIRM) { KillTimer(h, TIMER_CONFIRM); if (cfg[GAME]) { Evaluate(); inGame = CheckGame(); GameSync(); } }
        else Tick();
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (capturing) { Capture((int)w); return 0; }
        break;
    case WM_SYSCHAR: if (capturing) return 0; break;
    case WM_SYSCOMMAND: if (capturing && (w & 0xFFF0) == SC_KEYMENU) return 0; break;
    case WM_KILLFOCUS: EndCapture(); break;
    case WM_SHOWWINDOW: Pace(w != 0); if (!w) { EndCapture(); FlushCfg(); } break;
    case WM_ACTIVATE: InvalidateRect(h, nullptr, FALSE); break; // graph appears / disappears
    case WM_ENDSESSION:
        if (w) { FlushCfg(); cfg[CACHE_ON] = 0; ApplyCacheLimit(); } // the limit would outlive a sign-out
        return 0;
    case WM_APP + 2: Show(); return 0;
    case WM_CLEANED: {
        std::wstring freed = T(L"Boşalan: ") + std::to_wstring((ULONGLONG)w) + L" MB";
        status = freed;
        if (autoClean && cfg[NOTIFY] && !inGame && !IsWindowVisible(h)) Balloon(freed);
        Refresh();
        return 0; }
    case WM_FRAME: Animate(); InterlockedExchange(&framePending, 0); return 0;
    case WM_HOTKEY: Clean(); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_APP:
        if (LOWORD(l) == WM_LBUTTONUP) Show();
        if (LOWORD(l) == WM_RBUTTONUP) {
            std::vector<Entry> menu = {{1, T(L"Aç"), false}, {2, T(L"Belleği temizle"), false}, {3, T(L"Çıkış"), false}};
            SetForegroundWindow(h);
            int cmd = DarkMenu(h, menu);
            PostMessageW(h, WM_NULL, 0, 0);
            if (cmd == 1) Show();
            if (cmd == 2) Clean();
            if (cmd == 3) Quit(h);
        }
        return 0;
    case WM_SIZE: if (w == SIZE_MINIMIZED) ShowWindow(h, SW_HIDE); return 0;
    case WM_CLOSE: Quit(h); return 0;
    case WM_DESTROY:
        FlushCfg(); // before the timer setting is cleared below
        cfg[TIMER_ON] = 0; ApplyTimer();
        cfg[CACHE_ON] = 0; ApplyCacheLimit();
        Unboost();
        Release();
        Shell_NotifyIconW(NIM_DELETE, &nid); DropIcons(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR args, int) {
    if (!IsUserAnAdmin()) {
        if (HWND other = FindWindowW(L"MemoryKiller", nullptr)) { PostMessageW(other, WM_APP + 2, 0, 0); return 0; }
        if (Tasks().Run(L"MemoryKillerSkipUac")) return 0;
        wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH);
        ShellExecuteW(nullptr, L"runas", self, strstr(args, "/tray") ? L"/tray" : nullptr, nullptr, SW_SHOW);
        return 0;
    }
    CreateMutexW(nullptr, TRUE, L"MemoryKillerSingle");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"MemoryKiller", nullptr)) { ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
        return 0;
    }
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    NtSet = (NtSet_t)(void*)GetProcAddress(nt, "NtSetSystemInformation");
    NtQuery = (NtQuery_t)(void*)GetProcAddress(nt, "NtQuerySystemInformation");
    NtSetTimer = (NtSetTimer_t)(void*)GetProcAddress(nt, "NtSetTimerResolution");
    NtQueryTimer = (NtQueryTimer_t)(void*)GetProcAddress(nt, "NtQueryTimerResolution");
    Privilege(L"SeProfileSingleProcessPrivilege"); Privilege(L"SeIncreaseQuotaPrivilege");
    Privilege(L"SeDebugPrivilege"); // lets the selective trim reach service processes
    // Windows 11: keep the requested resolution while the window is hidden
    struct { ULONG version, control, state; } throttle = {1, 4, 0};
    SetProcessInformation(GetCurrentProcess(), (PROCESS_INFORMATION_CLASS)4, &throttle, sizeof(throttle));

    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    iniPath = exe; iniPath = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\settings.ini";
    cfg[LANG] = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_TURKISH;
    LoadCfg();
    LoadList(L"games", games); LoadList(L"black", blocked);
    if (GetPrivateProfileIntW(L"s", L"ver", 0, iniPath.c_str()) < 2) { // upgrade old settings
        cfg[WSET] = cfg[SYSCACHE] = 1;
    }
    if (GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) ApplyProfile(Recommended());
    // first run of this version: pick up an existing "Skip UAC" task
    if (GetPrivateProfileIntW(L"s", L"skipuac", -1, iniPath.c_str()) == (UINT)-1)
        cfg[SKIP_UAC] = Tasks().Exists(L"MemoryKillerSkipUac");
    dirty = true;
    for (const Item* page : {pageClean, pageIslc})
        for (int i = 0; i < (page == pageClean ? 9 : 6); i++)
            if (page[i].value >= 0) cfg[page[i].value] = std::max(page[i].lo, std::min(page[i].hi, cfg[page[i].value]));
    for (int i = 0; i < COUNT; i++) if (i < PCT || i == GAME || i == MINIMIZED || i == SKIP_UAC || i == NOTIFY || i == CACHE_ON || i >= GAME_START) cfg[i] = cfg[i] != 0;
    if (!(cfg[HOTKEY_KEY] & 0xFF) || cfg[HOTKEY_KEY] > 0xFFF) cfg[HOTKEY_KEY] = MOD_CONTROL << 8 | VK_F1;
    cfg[LANG] = std::max(0, std::min(11, cfg[LANG]));
    Link();
    FlushCfg();
    // the installer rewrites its shortcuts on every update
    if (cfg[SKIP_UAC]) Shortcuts(true);
    // dark frame around the popup menus (Windows 10 1903 and later)
    typedef LONG (NTAPI *Version_t)(OSVERSIONINFOW*);
    OSVERSIONINFOW os = {sizeof(os)};
    Version_t version = (Version_t)(void*)GetProcAddress(nt, "RtlGetVersion");
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (ux && version && version(&os) >= 0 && os.dwBuildNumber >= 18362) {
        typedef int (WINAPI *Mode_t)(int); typedef void (WINAPI *Flush_t)();
        Mode_t mode = (Mode_t)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
        Flush_t flush = (Flush_t)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
        if (mode && flush) { mode(2); flush(); }
    }
    Gdiplus::GdiplusStartupInput gdi; ULONG_PTR token; Gdiplus::GdiplusStartup(&token, &gdi, nullptr);
    HDC screen = GetDC(nullptr); dpi = GetDeviceCaps(screen, LOGPIXELSY); ReleaseDC(nullptr, screen);
    Fonts();

    WNDCLASSW wc = {}; wc.lpfnWndProc = Proc; wc.hInstance = inst; wc.lpszClassName = L"MemoryKiller";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(100)); RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r = {0, 0, S(360), S(450)}; AdjustWindowRect(&r, style, FALSE);
    wnd = CreateWindowW(L"MemoryKiller", L"Memory Killer", style, CW_USEDEFAULT, CW_USEDEFAULT,
                        r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    typedef UINT (WINAPI *Dpi_t)(HWND);
    if (Dpi_t getDpi = (Dpi_t)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")) {
        dpi = getDpi(wnd); Fonts();
        RECT c = {0, 0, S(360), S(450)}; AdjustWindowRect(&c, style, FALSE);
        SetWindowPos(wnd, nullptr, 0, 0, c.right - c.left, c.bottom - c.top, SWP_NOMOVE | SWP_NOZORDER);
    }
    BOOL dark = TRUE; DwmSetWindowAttribute(wnd, 20, &dark, sizeof(dark));
    COLORREF back = BG, title = TXT; // Windows 11: caption, border, caption text
    DwmSetWindowAttribute(wnd, 35, &back, sizeof(back));
    DwmSetWindowAttribute(wnd, 34, &back, sizeof(back));
    DwmSetWindowAttribute(wnd, 36, &title, sizeof(title));
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    nid.cbSize = sizeof(nid); nid.hWnd = wnd; nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_APP;
    taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(wnd, taskbarMsg, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(wnd, WM_APP, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(wnd, WM_APP + 2, MSGFLT_ALLOW, nullptr);
    lastClean = GetTickCount64();
    UpdateTray(NIM_ADD); ApplyHotkey(); ApplyTimer();
    if (!ApplyCacheLimit()) status = L"Önbellek sınırı uygulanamadı.";
    Pace(false);
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                    WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS); // removed by Windows when the process ends
    Redetect(); // games that were already running
    if (!strstr(args, "/tray") && !cfg[MINIMIZED]) ShowWindow(wnd, SW_SHOW);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
