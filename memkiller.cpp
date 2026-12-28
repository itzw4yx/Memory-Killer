#define UNICODE
#define _UNICODE
#include <windows.h>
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
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <algorithm>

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
       PCT, MINUTES, ISLC_STANDBY, ISLC_FREE, TIMER_US, GAME, LANG, COUNT };
static int cfg[COUNT] = {1,1,0,1,1,1,1,1, 1,0,0,0,0,1, 80,30,1024,1024,500,1,0};
static const wchar_t* keys[COUNT] = {L"wset",L"syscache",L"modlist",L"standby",L"standbylow",L"filecache",
    L"regcache",L"combine",L"autopct",L"autotime",L"hotkey",L"islc",L"timer",L"trayclose",
    L"pct",L"minutes",L"islcstandby",L"islcfree",L"timerus",L"gamemode",L"lang"};

static HWND wnd; static HFONT fSmall, fText, fBig;
static int dpi = 96, tab = 0, info = -1;
static std::wstring iniPath, status = L"Hazır";
static NOTIFYICONDATAW nid = {};
static ULONGLONG lastClean = 0, lastIslc = 0;
static UINT taskbarMsg;
static bool timerActive = false, inGame = false;
static volatile LONG busy = 0;
static HWND gameWnd = nullptr;
static ULONGLONG gameSeen = 0;
static int history[80], samples = 0, iconKey = -1;
#define WM_CLEANED (WM_APP + 1)

static const COLORREF BG = RGB(22,24,29), CARD = RGB(33,36,43), TXT = RGB(236,238,242),
    DIM = RGB(140,146,158), ACC = RGB(86,156,255);
static COLORREF Level(int pct) {
    return pct >= 80 ? RGB(255,77,79) : pct >= 60 ? RGB(255,145,50) : pct >= 40 ? RGB(250,204,60) : RGB(62,207,112);
}
static int Load() { MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m); return (int)m.dwMemoryLoad; }
static int S(int v) { return MulDiv(v, dpi, 96); }

static const wchar_t* dict[][2] = {
    {L"Durum", L"Status"},
    {L"Temizlik", L"Cleaning"},
    {L"Akıcılık", L"Smooth"},
    {L"Oyun", L"Game"},
    {L"Profil", L"Profile"},
    {L"Kullanılan", L"Used"},
    {L"Sanal bellek", L"Virtual memory"},
    {L"Standby listesi", L"Standby list"},
    {L"Boş bellek", L"Free memory"},
    {L"Zamanlayıcı", L"Timer"},
    {L"Belleği temizle", L"Clean memory"},
    {L"Hazır", L"Ready"},
    {L"Temizleniyor", L"Cleaning"},
    {L"okunamadı", L"unavailable"},
    {L"önerilen", L"recommended"},
    {L"Kapatmak için tıkla", L"Click to close"},
    {L"Performans etkisi", L"Performance impact"},
    {L"Oyun için: uygun değil", L"For games: not suitable"},
    {L"Oyun için: duruma göre", L"For games: depends"},
    {L"Oyun için: uygun", L"For games: suitable"},
    {L"Aç", L"Open"},
    {L"Çıkış", L"Exit"},
    {L"dk", L"min"},
    {L"Oyun yok", L"No game"},
    {L"+ Oyun ekle", L"+ Add game"},
    {L"+ Kara listeye ekle", L"+ Add to blacklist"},
    {L"Dosyadan seç...", L"Choose file..."},
    {L"Oyunlarım", L"My games"},
    {L"Kara liste", L"Blacklist"},
    {L"Ctrl+F1 başka programda kullanılıyor", L"Ctrl+F1 is used by another program"},
    {L"Liste dolu", L"List is full"},
    {L"Program belleği", L"Program memory"},
    {L"Standby önbelleği", L"Standby cache"},
    {L"Sistem önbelleği", L"System cache"},
    {L"Gelişmiş temizlik", L"Advanced cleaning"},
    {L"Dolunca temizle", L"Clean when full"},
    {L"Süreyle temizle", L"Clean on timer"},
    {L"Ctrl+F1 kısayolu", L"Ctrl+F1 hotkey"},
    {L"Oyun modu", L"Game mode"},
    {L"Otomatik temizlik", L"Always on"},
    {L"Önbellek sınırı", L"Cache limit"},
    {L"Boş RAM sınırı", L"Free RAM limit"},
    {L"Hızlı zamanlayıcı", L"Fast timer"},
    {L"Zamanlayıcı hızı", L"Timer interval"},
    {L"Açık programların RAM'de tuttuğu veriyi boşaltır. Yüzde hemen düşer.", L"Empties the data open programs keep in RAM. Usage drops at once."},
    {L"Oyun sırasında kullanılmamalı. Oyun modu bunu oyunda atlar.", L"Not for use during a game. Game mode skips it."},
    {L"Programlar veriyi geri yüklerken takılma ve kare düşüşü olabilir.", L"Programs may stutter while reloading their data."},
    {L"Windows'un son kullanılan dosyaları hazır tuttuğu önbelleği siler.", L"Clears the cache of recently used files."},
    {L"Yalnızca önbellek dolunca takılan oyunlarda işe yarar.", L"Helps only games that stutter when the cache fills."},
    {L"Silinen dosyalar diskten tekrar okunur, ilk yükleme yavaşlayabilir.", L"Files are read from disk again, so loading may slow."},
    {L"Dosya ve kayıt defteri önbelleklerini boşaltır, bekleyen yazmaları diske aktarır.", L"Clears file and registry caches and flushes pending writes."},
    {L"Oyunda gerek yok. Oyun modu bunu oyunda atlar.", L"Not needed in games. Game mode skips it."},
    {L"Kısa süreli disk kullanımı yaratır.", L"Causes brief disk activity."},
    {L"Değiştirilmiş sayfaları diske yazar ve aynı içerikli bellek sayfalarını birleştirir.", L"Writes modified pages to disk and merges identical pages."},
    {L"Uygun değil. Oyun modu bunu oyunda atlar.", L"Not suitable. Game mode skips it."},
    {L"İşlemci ve disk yükü oluşturur. Kapalı kalması en iyisi.", L"Adds CPU and disk load. Best left off."},
    {L"RAM kullanımı bu yüzdeye ulaşınca temizler, en sık dakikada bir.", L"Cleans when RAM usage reaches this level, at most once a minute."},
    {L"Uygun, Oyun modu açık kaldığı sürece.", L"Suitable while Game mode stays on."},
    {L"Oyun algılanınca bu temizlik durur.", L"This cleaning pauses while a game is detected."},
    {L"Belirlediğin dakikada bir temizler.", L"Cleans every chosen number of minutes."},
    {L"Gerekli değil, kapalı kalabilir.", L"Not necessary, can stay off."},
    {L"RAM boşken de temizlik yapar, faydası azdır.", L"Cleans even when RAM is free, with little benefit."},
    {L"Ctrl+F1 ile elle temizlik yapar.", L"Cleans manually with Ctrl+F1."},
    {L"Oyun bu tuşları kullanıyorsa çakışır.", L"Conflicts if your game uses these keys."},
    {L"Beklemedeyken etkisi yoktur.", L"No effect while idle."},
    {L"Oyunu algılar, ağır temizliği durdurur ve takılma önlemeyi çalıştırır.", L"Detects games, pauses heavy cleaning and runs stutter protection."},
    {L"Oyun oynarken açık tut.", L"Keep it on while gaming."},
    {L"Takılma riskini azaltır, tamamen yok etmez.", L"Lowers stutter risk but cannot remove it."},
    {L"Oyun yokken de iki sınır aşılınca standby önbelleğini siler.", L"Also clears the standby cache outside games when both limits are passed."},
    {L"Oyunlarda Oyun modu bunu zaten yapar.", L"Game mode already does this in games."},
    {L"Takılma artarsa Oyun modunu da kapatıp dene.", L"If stutter gets worse, try turning Game mode off too."},
    {L"Standby önbelleği bu boyuta ulaşmadan temizlik yapılmaz.", L"Nothing is cleared until the standby cache reaches this size."},
    {L"1024 MB iyi bir başlangıçtır.", L"1024 MB is a good start."},
    {L"Düşük değer daha sık temizlik demektir.", L"A lower value means more frequent cleaning."},
    {L"Boş RAM bunun altına inmeden temizlik yapılmaz.", L"Nothing is cleared until free RAM drops below this."},
    {L"Profil sekmesi RAM'ine göre ayarlar.", L"The Profile tab sets it for your RAM."},
    {L"Yüksek değer daha sık temizlik demektir.", L"A higher value means more frequent cleaning."},
    {L"Windows zamanlayıcısını daha sık çalıştırır.", L"Runs the Windows timer more often."},
    {L"Bazı oyunlarda kare zamanlaması düzelebilir. FPS artışı garanti değil.", L"May improve frame pacing in some games. No FPS guarantee."},
    {L"Güç tüketimi artar. Windows 11'de ek kayıt defteri ayarı gerekebilir.", L"Uses more power. Windows 11 may need a registry setting."},
    {L"Zamanlayıcı aralığı. 500 µs, 0.5 ms demektir.", L"Timer interval. 500 µs means 0.5 ms."},
    {L"500 veya 1000 µs denenebilir.", L"Try 500 or 1000 µs."},
    {L"Küçük değer işlemciyi daha sık uyandırır.", L"A smaller value wakes the CPU more often."},
    {L"Profil: oyun yokken tam temizlik, oyun varken yalnızca takılma önleme.", L"Profile: full cleaning outside games, only stutter protection in games."},
    {L"ISLC ve zamanlayıcı ayarları kapalı gelir.", L"Always-on cleaning and the timer stay off."},
};
static std::wstring T(const std::wstring& s) {
    if (cfg[LANG])
        for (auto& p : dict) if (s == p[0]) return p[1];
    return s;
}
static std::wstring L2(const wchar_t* tr, const wchar_t* en) { return cfg[LANG] ? en : tr; }
typedef std::vector<std::wstring> Names;
static Names games, blocked;
static std::wstring gameName;
static void LoadList(const wchar_t* key, Names& out) {
    wchar_t buf[1024]; GetPrivateProfileStringW(L"lists", key, L"", buf, 1024, iniPath.c_str());
    std::wstring all = buf; size_t a = 0;
    while (a < all.size() && out.size() < 4) {
        size_t b = all.find(L'|', a); if (b == std::wstring::npos) b = all.size();
        if (b > a) out.push_back(all.substr(a, b - a));
        a = b + 1;
    }
}
static void SaveList(const wchar_t* key, const Names& v) {
    std::wstring all; for (auto& n : v) all += n + L"|";
    WritePrivateProfileStringW(L"lists", key, all.c_str(), iniPath.c_str());
}
static bool Has(const Names& v, const std::wstring& n) {
    for (auto& x : v) if (!_wcsicmp(x.c_str(), n.c_str())) return true;
    return false;
}
// Full screen apps that are not games
static bool Ignored(const std::wstring& n) {
    static const Names builtin = {L"explorer.exe", L"chrome.exe", L"msedge.exe", L"firefox.exe", L"opera.exe", L"brave.exe",
        L"vlc.exe", L"mpc-hc64.exe", L"PotPlayerMini64.exe", L"POWERPNT.EXE", L"Code.exe", L"Discord.exe",
        L"Teams.exe", L"ms-teams.exe", L"Zoom.exe", L"ApplicationFrameHost.exe", L"SearchHost.exe", L"mstsc.exe"};
    return Has(blocked, n) || Has(builtin, n);
}
static std::wstring PidName(DWORD pid) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return L"";
    wchar_t path[MAX_PATH] = L""; DWORD len = MAX_PATH;
    QueryFullProcessImageNameW(p, 0, path, &len); CloseHandle(p);
    std::wstring s = path;
    return s.substr(s.find_last_of(L'\\') + 1);
}
static std::wstring ExeName(HWND h) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    return PidName(pid);
}
// Exe names of programs that are playing sound right now, on any output device
static Names AudioApps() {
    Names found;
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IMMDeviceEnumerator* all = nullptr; IMMDeviceCollection* devices = nullptr; UINT count = 0;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all))
        && SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices))) devices->GetCount(&count);
    for (UINT d = 0; d < count; d++) {
        IMMDevice* device = nullptr; IAudioSessionManager2* manager = nullptr; IAudioSessionEnumerator* list = nullptr; int n = 0;
        if (SUCCEEDED(devices->Item(d, &device))
            && SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)&manager))
            && SUCCEEDED(manager->GetSessionEnumerator(&list))) list->GetCount(&n);
        for (int i = 0; i < n; i++) {
            IAudioSessionControl* c = nullptr; IAudioSessionControl2* c2 = nullptr; AudioSessionState state; DWORD pid = 0;
            if (FAILED(list->GetSession(i, &c))) continue;
            if (SUCCEEDED(c->GetState(&state)) && state == AudioSessionStateActive
                && SUCCEEDED(c->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&c2))) {
                if (SUCCEEDED(c2->GetProcessId(&pid)) && pid) found.push_back(PidName(pid));
                else found.push_back(L"system");
                c2->Release();
            }
            c->Release();
        }
        if (list) list->Release();
        if (manager) manager->Release();
        if (device) device->Release();
    }
    if (devices) devices->Release();
    if (all) all->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    return found;
}
// Trims programs one by one, leaving the audio engine and the playing apps alone
static void TrimExcept(const Names& audio) {
    static const Names keep = {L"audiodg.exe", L"csrss.exe", L"dwm.exe"};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more; more = Process32NextW(snap, &e)) {
        if (Has(keep, e.szExeFile) || Has(audio, e.szExeFile)) continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_QUOTA, FALSE, e.th32ProcessID);
        if (p) { SetProcessWorkingSetSize(p, (SIZE_T)-1, (SIZE_T)-1); CloseHandle(p); }
    }
    CloseHandle(snap);
}
static std::wstring RunningGame() {
    std::wstring found;
    if (games.empty()) return found;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return found;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more && found.empty(); more = Process32NextW(snap, &e))
        if (Has(games, e.szExeFile)) found = e.szExeFile;
    CloseHandle(snap);
    return found;
}

static void LoadCfg() {
    for (int i = 0; i < COUNT; i++)
        cfg[i] = GetPrivateProfileIntW(L"s", keys[i], cfg[i], iniPath.c_str());
}
static void SaveCfg() {
    for (int i = 0; i < COUNT; i++)
        WritePrivateProfileStringW(L"s", keys[i], std::to_wstring(cfg[i]).c_str(), iniPath.c_str());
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
// A full screen game counts as running for 2 minutes after it was last in front (alt-tab, tray clicks)
static bool DetectGame() {
    std::wstring listed = RunningGame();
    if (!listed.empty()) { gameName = listed; return true; }
    HWND f = GetForegroundWindow();
    ULONGLONG now = GetTickCount64();
    std::wstring name = f ? ExeName(f) : L"";
    if (f && f != wnd && f != GetShellWindow() && !name.empty() && !Ignored(name)) {
        wchar_t cls[64] = L""; GetClassNameW(f, cls, 64);
        QUERY_USER_NOTIFICATION_STATE q;
        bool full = SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN;
        if (!full && wcscmp(cls, L"WorkerW") && wcscmp(cls, L"Progman")) {
            RECT r; MONITORINFO mi = {sizeof(mi)};
            GetWindowRect(f, &r); GetMonitorInfoW(MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), &mi);
            full = !(GetWindowLongW(f, GWL_STYLE) & WS_THICKFRAME) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top
                   && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
        }
        if (full) { gameWnd = f; gameSeen = now; gameName = name; }
    }
    return gameWnd && IsWindow(gameWnd) && !Ignored(gameName) && now - gameSeen < 120000;
}
static bool Lists(ULONGLONG& standbyMB, ULONGLONG& freeMB);
static volatile int cachedCleared = 0;
static DWORD WINAPI CleanThread(LPVOID param) {
    int mask = (int)(INT_PTR)param, failed = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ULONGLONG before = AvailPhys(), sbBefore = 0, sbAfter = 0, unused = 0;
    Lists(sbBefore, unused);
    auto has = [mask](int bit) { return (mask >> bit) & 1; };
    Names audio = AudioApps();
    if (!audio.empty()) {
        // Sound is playing: no global flush, it makes the audio crackle
        if (has(WSET)) TrimExcept(audio);
        mask &= 1 << STANDBY_LOW;
    }
    if (has(WSET)) failed += !MemCommand(2);
    if (has(SYSCACHE)) failed += !SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    if (has(FILECACHE)) FlushVolumes();
    if (has(MODLIST)) failed += !MemCommand(3);
    if (has(STANDBY)) failed += !MemCommand(4);
    if (has(STANDBY_LOW)) failed += !MemCommand(5);
    if (has(REGCACHE)) failed += NtSet(155, nullptr, 0) < 0;
    if (has(COMBINE)) { CombineInfo c = {}; failed += NtSet(130, &c, sizeof(c)) < 0; }
    ULONGLONG after = AvailPhys();
    Lists(sbAfter, unused);
    cachedCleared = sbBefore > sbAfter ? (int)(sbBefore - sbAfter) : 0;
    PostMessageW(wnd, WM_CLEANED, (WPARAM)(after > before ? (after - before) >> 20 : 0), failed);
    InterlockedExchange(&busy, 0);
    return 0;
}
static void Clean() {
    if (InterlockedExchange(&busy, 1)) return;
    inGame = cfg[GAME] && DetectGame();
    int mask = 0;
    for (int i = WSET; i <= COMBINE; i++) mask |= cfg[i] << i;
    if (inGame) mask = 1 << STANDBY_LOW;
    lastClean = GetTickCount64();
    status = L"Temizleniyor";
    HANDLE t = CreateThread(nullptr, 0, CleanThread, (LPVOID)(INT_PTR)mask, 0, nullptr);
    if (t) CloseHandle(t); else InterlockedExchange(&busy, 0);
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

static HICON NumberIcon(int pct) {
    int sz = GetSystemMetrics(SM_CXSMICON);
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, sz, sz), mask = CreateBitmap(sz, sz, 1, 1, nullptr);
    HGDIOBJ oldBmp = SelectObject(dc, color);
    RECT r = {0, 0, sz, sz};
    HBRUSH b = CreateSolidBrush(Level(pct));
    FillRect(dc, &r, b); DeleteObject(b);
    HFONT f = CreateFontW(-sz * 3 / 4, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, BG);
    DrawTextW(dc, std::to_wstring(std::min(pct, 99)).c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont); SelectObject(dc, oldBmp);
    HDC mdc = CreateCompatibleDC(screen); HGDIOBJ om = SelectObject(mdc, mask);
    PatBlt(mdc, 0, 0, sz, sz, BLACKNESS); SelectObject(mdc, om);
    ICONINFO ii = {TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(f); DeleteObject(color); DeleteObject(mask);
    DeleteDC(mdc); DeleteDC(dc); ReleaseDC(nullptr, screen);
    return icon;
}
static void UpdateTray(DWORD action) {
    int pct = Load();
    if (action == NIM_MODIFY && pct == iconKey) return;
    iconKey = pct;
    HICON old = nid.hIcon;
    nid.hIcon = NumberIcon(pct);
    wsprintfW(nid.szTip, L"Memory Killer: %%%d", pct);
    Shell_NotifyIconW(action, &nid);
    if (old) DestroyIcon(old);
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
static void Text(HDC dc, const std::wstring& s, int x, int y, int w, int h, HFONT f, COLORREF c, UINT fmt = DT_LEFT) {
    RECT r = {S(x), S(y), S(x + w), S(y + h)};
    SelectObject(dc, f); SetTextColor(dc, c);
    DrawTextW(dc, T(s).c_str(), -1, &r, fmt | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}
static std::wstring GB(ULONGLONG bytes) {
    wchar_t b[32]; swprintf(b, 32, L"%.2f GB", bytes / 1073741824.0); return b;
}
static void Row(HDC dc, int y, const wchar_t* label, const std::wstring& value) {
    Text(dc, label, 24, y, 180, 24, fText, DIM);
    Text(dc, value, 140, y, 196, 24, fText, TXT, DT_RIGHT);
}

struct Item { const wchar_t* label; int toggle, value, step, lo, hi; const wchar_t *unit, *what; int verdict; const wchar_t *game, *perf; };
static const Item pageClean[] = {
    {L"Program belleği", WSET, -1, 0, 0, 0, L"", L"Açık programların RAM'de tuttuğu veriyi boşaltır. Yüzde hemen düşer.", 0,
     L"Oyun sırasında kullanılmamalı. Oyun modu bunu oyunda atlar.", L"Programlar veriyi geri yüklerken takılma ve kare düşüşü olabilir."},
    {L"Standby önbelleği", STANDBY, -1, 0, 0, 0, L"", L"Windows'un son kullanılan dosyaları hazır tuttuğu önbelleği siler.", 1,
     L"Yalnızca önbellek dolunca takılan oyunlarda işe yarar.", L"Silinen dosyalar diskten tekrar okunur, ilk yükleme yavaşlayabilir."},
    {L"Sistem önbelleği", SYSCACHE, -1, 0, 0, 0, L"", L"Dosya ve kayıt defteri önbelleklerini boşaltır, bekleyen yazmaları diske aktarır.", 0,
     L"Oyunda gerek yok. Oyun modu bunu oyunda atlar.", L"Kısa süreli disk kullanımı yaratır."},
    {L"Gelişmiş temizlik", MODLIST, -1, 0, 0, 0, L"", L"Değiştirilmiş sayfaları diske yazar ve aynı içerikli bellek sayfalarını birleştirir.", 0,
     L"Uygun değil. Oyun modu bunu oyunda atlar.", L"İşlemci ve disk yükü oluşturur. Kapalı kalması en iyisi."},
    {L"Dolunca temizle", AUTO_PCT_ON, PCT, 5, 50, 95, L"%", L"RAM kullanımı bu yüzdeye ulaşınca temizler, en sık dakikada bir.", 2,
     L"Uygun, Oyun modu açık kaldığı sürece.", L"Oyun algılanınca bu temizlik durur."},
    {L"Süreyle temizle", AUTO_TIME_ON, MINUTES, 5, 5, 240, L"dk", L"Belirlediğin dakikada bir temizler.", 1,
     L"Gerekli değil, kapalı kalabilir.", L"RAM boşken de temizlik yapar, faydası azdır."},
    {L"Ctrl+F1 kısayolu", HOTKEY_ON, -1, 0, 0, 0, L"", L"Ctrl+F1 ile elle temizlik yapar.", 1,
     L"Oyun bu tuşları kullanıyorsa çakışır.", L"Beklemedeyken etkisi yoktur."},
    {L"Oyun modu", GAME, -1, 0, 0, 0, L"", L"Oyunu algılar, ağır temizliği durdurur ve takılma önlemeyi çalıştırır.", 2,
     L"Oyun oynarken açık tut.", L"Takılma riskini azaltır, tamamen yok etmez."}};
static const Item pageIslc[] = {
    {L"Otomatik temizlik", ISLC_ON, -1, 0, 0, 0, L"", L"Oyun yokken de iki sınır aşılınca standby önbelleğini siler.", 1,
     L"Oyunlarda Oyun modu bunu zaten yapar.", L"Takılma artarsa Oyun modunu da kapatıp dene."},
    {L"Önbellek sınırı", -1, ISLC_STANDBY, 256, 256, 16384, L"MB", L"Standby önbelleği bu boyuta ulaşmadan temizlik yapılmaz.", 2,
     L"1024 MB iyi bir başlangıçtır.", L"Düşük değer daha sık temizlik demektir."},
    {L"Boş RAM sınırı", -1, ISLC_FREE, 256, 256, 16384, L"MB", L"Boş RAM bunun altına inmeden temizlik yapılmaz.", 2,
     L"Profil sekmesi RAM'ine göre ayarlar.", L"Yüksek değer daha sık temizlik demektir."},
    {L"Hızlı zamanlayıcı", TIMER_ON, -1, 0, 0, 0, L"", L"Windows zamanlayıcısını daha sık çalıştırır.", 1,
     L"Bazı oyunlarda kare zamanlaması düzelebilir. FPS artışı garanti değil.", L"Güç tüketimi artar. Windows 11'de ek kayıt defteri ayarı gerekebilir."},
    {L"Zamanlayıcı hızı", -1, TIMER_US, 100, 500, 15600, L"µs", L"Zamanlayıcı aralığı. 500 µs, 0.5 ms demektir.", 1,
     L"500 veya 1000 µs denenebilir.", L"Küçük değer işlemciyi daha sık uyandırır."}};
static const Item* Page() { return tab == 1 ? pageClean : pageIslc; }
static int Rows() { return tab == 1 ? 8 : 5; }
static void Link() {
    cfg[STANDBY_LOW] = cfg[STANDBY];
    cfg[FILECACHE] = cfg[REGCACHE] = cfg[SYSCACHE];
    cfg[COMBINE] = cfg[MODLIST];
}
static int Para(HDC dc, const wchar_t* src, int y, COLORREF c, HFONT f = nullptr) {
    std::wstring tr = T(src); const wchar_t* s = tr.c_str();
    RECT r = {S(32), S(y), S(328), S(y)};
    SelectObject(dc, f ? f : fSmall); SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_CALCRECT);
    r.right = S(328);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK);
    return MulDiv(r.bottom, 96, dpi) + 8;
}
static void Info(HDC dc) {
    const Item& it = Page()[info];
    Box(dc, 16, 50, 328, 384, CARD);
    int y = Para(dc, it.label, 66, ACC, fText);
    y = Para(dc, it.what, y, TXT) + 8;
    const wchar_t* v[] = {L"Oyun için: uygun değil", L"Oyun için: duruma göre", L"Oyun için: uygun"};
    const int level[] = {90, 50, 0};
    y = Para(dc, v[it.verdict], y, Level(level[it.verdict]), fText);
    y = Para(dc, it.game, y, TXT) + 6;
    Box(dc, 32, y, 296, 2, DIM);
    y = Para(dc, L"Performans etkisi", y + 14, DIM, fText);
    Para(dc, it.perf, y, TXT);
    Text(dc, L"Kapatmak için tıkla", 16, 400, 328, 24, fSmall, DIM, DT_CENTER);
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
    cfg[MODLIST] = cfg[AUTO_TIME_ON] = cfg[ISLC_ON] = cfg[TIMER_ON] = 0;
    cfg[STANDBY] = cfg[AUTO_PCT_ON] = cfg[GAME] = 1;
    cfg[PCT] = autoPct[p]; cfg[ISLC_STANDBY] = 1024; cfg[ISLC_FREE] = freeMB[p];
    Link();
}
static bool Matches(int p) {
    return cfg[WSET] && cfg[SYSCACHE] && !cfg[MODLIST] && !cfg[AUTO_TIME_ON] && !cfg[ISLC_ON] && !cfg[TIMER_ON]
        && cfg[STANDBY] && cfg[AUTO_PCT_ON] && cfg[GAME] && cfg[PCT] == autoPct[p]
        && cfg[ISLC_STANDBY] == 1024 && cfg[ISLC_FREE] == freeMB[p];
}

static void Paint(HDC dc) {
    Box(dc, -10, -10, 380, 640, BG);
    const wchar_t* tabs[] = {L"Durum", L"Temizlik", L"Akıcılık", L"Oyun", L"Profil"};
    for (int i = 0; i < 5; i++) {
        Text(dc, tabs[i], i * 72, 8, 72, 30, fText, i == tab ? TXT : DIM, DT_CENTER);
        if (i == tab) Box(dc, 18 + i * 72, 38, 36, 3, ACC);
    }
    if (tab == 0) {
        MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m);
        COLORREF c = Level(m.dwMemoryLoad);
        {
            using namespace Gdiplus;
            Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color line(255, GetRValue(c), GetGValue(c), GetBValue(c));
            Pen track(Color(255, 33, 36, 43), (REAL)S(10)), arc(line, (REAL)S(10)), graph(line, (REAL)S(2));
            arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
            Rect ring(S(120), S(54), S(120), S(120));
            g.DrawArc(&track, ring, 135, 270);
            g.DrawArc(&arc, ring, 135.0f, 2.7f * m.dwMemoryLoad);
            SolidBrush card(Color(255, 33, 36, 43)), fill(Color(45, GetRValue(c), GetGValue(c), GetBValue(c)));
            g.FillRectangle(&card, S(24), S(304), S(312), S(46));
            if (samples > 1) {
                PointF p[82];
                for (int i = 0; i < samples; i++)
                    p[i] = PointF((REAL)S(24) + S(312) * (REAL)i / (samples - 1), (REAL)S(348) - S(42) * history[i] / 100.0f);
                p[samples] = PointF((REAL)S(336), (REAL)S(350)); p[samples + 1] = PointF((REAL)S(24), (REAL)S(350));
                g.FillPolygon(&fill, p, samples + 2);
                g.DrawLines(&graph, p, samples);
            }
        }
        Text(dc, L"%" + std::to_wstring(m.dwMemoryLoad), 120, 78, 120, 64, fBig, c, DT_CENTER);
        Text(dc, inGame ? L"Oyun modu" : L"RAM", 120, 142, 120, 20, fSmall, inGame ? c : DIM, DT_CENTER);
        Box(dc, 300, 52, 44, 22, CARD);
        Text(dc, cfg[LANG] ? L"EN" : L"TR", 300, 52, 44, 22, fSmall, TXT, DT_CENTER);
        Box(dc, 26, 433, 10, 10, inGame ? Level(0) : Level(100), 10);
        Text(dc, inGame ? gameName : L"Oyun yok", 42, 428, 300, 20, fSmall, TXT);
        ULONGLONG sb = 0, fr = 0; bool ok = Lists(sb, fr);
        ULONG lo, hi, cur = 0; NtQueryTimer(&lo, &hi, &cur);
        Row(dc, 178, L"Kullanılan", GB(m.ullTotalPhys - m.ullAvailPhys) + L" / " + GB(m.ullTotalPhys));
        Row(dc, 202, L"Sanal bellek", GB(m.ullTotalPageFile - m.ullAvailPageFile) + L" / " + GB(m.ullTotalPageFile));
        Row(dc, 226, L"Standby listesi", ok ? std::to_wstring(sb) + L" MB" : L"okunamadı");
        Row(dc, 250, L"Boş bellek", ok ? std::to_wstring(fr) + L" MB" : L"okunamadı");
        wchar_t t[32]; swprintf(t, 32, L"%.2f ms", cur / 10000.0);
        Row(dc, 274, L"Zamanlayıcı", t);
        Box(dc, 24, 362, 312, 44, c);
        Text(dc, L"Belleği temizle", 24, 362, 312, 44, fText, BG, DT_CENTER);
        Text(dc, status, 24, 408, 312, 20, fSmall, DIM, DT_CENTER);
        return;
    }
    if (tab == 3) {
        Box(dc, 30, 62, 14, 14, inGame ? Level(0) : Level(100), 14);
        Text(dc, inGame ? L2(L"Oyun algılandı: ", L"Game detected: ") + gameName : L"Oyun yok", 54, 56, 290, 26, fText, TXT);
        for (int part = 0; part < 2; part++) {
            int top = 96 + part * 170; const Names& v = part ? blocked : games;
            Text(dc, part ? L"Kara liste" : L"Oyunlarım", 24, top, 140, 26, fText, DIM);
            Box(dc, 180, top, 164, 26, ACC);
            Text(dc, part ? L"+ Kara listeye ekle" : L"+ Oyun ekle", 180, top, 164, 26, fSmall, BG, DT_CENTER);
            for (size_t i = 0; i < v.size(); i++) {
                int y = top + 34 + (int)i * 30;
                Box(dc, 24, y, 320, 26, CARD);
                Text(dc, v[i], 34, y, 270, 26, fSmall, TXT);
                Text(dc, L"×", 314, y, 24, 26, fText, DIM, DT_CENTER);
            }
        }
        return;
    }
    if (tab == 4) {
        int rec = Recommended();
        Text(dc, L2(L"Bu bilgisayar: ", L"This PC: ") + std::to_wstring(RamGB()) + L" GB RAM", 24, 56, 312, 24, fText, TXT, DT_CENTER);
        for (int i = 0; i < 6; i++) {
            int x = 24 + (i % 2) * 162, y = 94 + (i / 2) * 58;
            bool on = Matches(i);
            Box(dc, x, y, 150, 48, on ? ACC : CARD);
            Text(dc, std::to_wstring(ramSizes[i]) + L" GB", x, y + (i == rec ? 4 : 12), 150, 24, fText, on ? BG : TXT, DT_CENTER);
            if (i == rec) Text(dc, L"önerilen", x, y + 27, 150, 16, fSmall, on ? BG : ACC, DT_CENTER);
        }
        int y = Para(dc, L"Profil: oyun yokken tam temizlik, oyun varken yalnızca takılma önleme.", 276, TXT);
        Para(dc, L"ISLC ve zamanlayıcı ayarları kapalı gelir.", y + 6, DIM);
        return;
    }
    if (info >= 0) { Info(dc); return; }
    for (int i = 0; i < Rows(); i++) {
        const Item& it = Page()[i]; int y = 52 + i * 36;
        if (it.toggle >= 0) {
            bool on = cfg[it.toggle];
            Box(dc, 20, y + 8, 30, 16, on ? ACC : CARD, 16);
            Box(dc, on ? 36 : 22, y + 10, 12, 12, TXT, 12);
        }
        Text(dc, it.label, 60, y, 140, 32, fSmall, TXT);
        Box(dc, 204, y + 7, 18, 18, DIM, 18);
        Box(dc, 205, y + 8, 16, 16, BG, 16);
        Text(dc, L"i", 204, y + 7, 18, 17, fSmall, DIM, DT_CENTER);
        if (it.value >= 0) {
            Box(dc, 232, y + 4, 112, 24, CARD);
            Text(dc, L"−", 232, y + 4, 24, 24, fText, DIM, DT_CENTER);
            Text(dc, std::to_wstring(cfg[it.value]) + L" " + T(it.unit), 256, y + 4, 64, 24, fSmall, TXT, DT_CENTER);
            Text(dc, L"+", 320, y + 4, 24, 24, fText, DIM, DT_CENTER);
        }
    }
}

static void Fonts() {
    if (fSmall) { DeleteObject(fSmall); DeleteObject(fText); DeleteObject(fBig); }
    auto font = [](int px, int weight) {
        return CreateFontW(-S(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    fSmall = font(13, FW_NORMAL); fText = font(15, FW_SEMIBOLD); fBig = font(44, FW_LIGHT);
}
static void ApplyHotkey() {
    UnregisterHotKey(wnd, 1);
    if (cfg[HOTKEY_ON] && !RegisterHotKey(wnd, 1, MOD_CONTROL | 0x4000 /* no repeat */, VK_F1)) status = L"Ctrl+F1 başka programda kullanılıyor";
}
// Menu of running apps (or a file picker) to add a game or a blacklist entry
static void AddEntry(bool black) {
    Names open;
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        Names& v = *(Names*)l;
        if (h != wnd && IsWindowVisible(h) && GetWindowTextLengthW(h) && v.size() < 15) {
            std::wstring n = ExeName(h);
            if (!n.empty() && !Has(v, n) && _wcsicmp(n.c_str(), L"explorer.exe")) v.push_back(n);
        }
        return TRUE;
    }, (LPARAM)&open);
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < open.size(); i++) AppendMenuW(menu, MF_STRING, i + 1, open[i].c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 100, T(L"Dosyadan seç...").c_str());
    POINT p; GetCursorPos(&p);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, p.x, p.y, 0, wnd, nullptr);
    DestroyMenu(menu);
    std::wstring name;
    if (cmd >= 1 && cmd <= (int)open.size()) name = open[cmd - 1];
    else if (cmd == 100) {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW o = {sizeof(o)}; o.hwndOwner = wnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH;
        o.lpstrFilter = L"EXE\0*.exe\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&o)) name = file + o.nFileOffset;
    }
    if (name.empty()) return;
    Names& to = black ? blocked : games; Names& other = black ? games : blocked;
    for (size_t i = 0; i < other.size(); i++)
        if (!_wcsicmp(other[i].c_str(), name.c_str())) other.erase(other.begin() + i--);
    if (!Has(to, name) && to.size() < 4) to.push_back(name);
    gameWnd = nullptr;
    SaveList(L"games", games); SaveList(L"black", blocked);
}
static void Click(int x, int y) {
    if (y < 44) { tab = std::max(0, std::min(4, x / 72)); info = -1; }
    else if (info >= 0) info = -1;
    else if (tab == 0) { if (x >= 300 && x < 344 && y >= 52 && y < 74) { cfg[LANG] ^= 1; status = L"Hazır"; SaveCfg(); } if (x >= 24 && x < 336 && y >= 362 && y < 406) Clean(); }
    else if (tab == 3) {
        for (int part = 0; part < 2; part++) {
            int top = 96 + part * 170; Names& v = part ? blocked : games;
            if (x >= 180 && y >= top && y < top + 26) AddEntry(part);
            int i = y >= top + 34 ? (y - top - 34) / 30 : -1;
            if (x >= 308 && i >= 0 && i < (int)v.size() && y < top + 34 + i * 30 + 26) {
                v.erase(v.begin() + i); gameWnd = nullptr;
                SaveList(L"games", games); SaveList(L"black", blocked);
                break;
            }
        }
    } else if (tab == 4) {
        for (int i = 0; i < 6; i++) {
            int bx = 24 + (i % 2) * 162, by = 94 + (i / 2) * 58;
            if (x >= bx && x < bx + 150 && y >= by && y < by + 48) { ApplyProfile(i); SaveCfg(); ApplyHotkey(); ApplyTimer(); }
        }
    } else {
        int i = (y - 52) / 36;
        if (y < 52 || i >= Rows()) return;
        const Item& it = Page()[i];
        if (x >= 200 && x < 228) info = i;
        else if (it.value >= 0 && x >= 232) {
            int d = x < 256 ? -it.step : x >= 320 ? it.step : 0;
            cfg[it.value] = std::max(it.lo, std::min(it.hi, cfg[it.value] + d));
        } else if (it.toggle >= 0 && x < 200) cfg[it.toggle] ^= 1;
        Link(); SaveCfg(); ApplyHotkey(); ApplyTimer();
    }
    InvalidateRect(wnd, nullptr, FALSE);
}
static void Show() { ShowWindow(wnd, SW_RESTORE); SetForegroundWindow(wnd); }
static void Tick() {
    ULONGLONG now = GetTickCount64();
    MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m);
    inGame = cfg[GAME] && DetectGame();
    if (samples == 80) { memmove(history, history + 1, 79 * sizeof(int)); samples--; }
    history[samples++] = m.dwMemoryLoad;
    bool byPct = !inGame && cfg[AUTO_PCT_ON] && (int)m.dwMemoryLoad >= cfg[PCT] && now - lastClean > 60000;
    bool byTime = !inGame && cfg[AUTO_TIME_ON] && now - lastClean >= cfg[MINUTES] * 60000ULL;
    if (byPct || byTime) Clean();
    ULONGLONG sb, fr;
    if ((cfg[ISLC_ON] || inGame) && now - lastIslc > 10000 && Lists(sb, fr) &&
        sb >= (ULONGLONG)cfg[ISLC_STANDBY] && fr < (ULONGLONG)cfg[ISLC_FREE]) {
        if (MemCommand(AudioApps().empty() ? 4 : 5)) status = L2(L"Takılma önleme: önbellek temizlendi", L"Stutter guard: cache cleared");
        lastIslc = now;
    }
    UpdateTray(NIM_MODIFY);
    if (IsWindowVisible(wnd)) InvalidateRect(wnd, nullptr, FALSE);
    else {
        // Hidden in the tray: hand our own pages back to Windows every 10 seconds
        static ULONGLONG lastTrim = 0;
        if (now - lastTrim >= 10000) {
            SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            lastTrim = now;
        }
    }
}
static void ConfirmExit(HWND h) {
    static bool asking = false;
    if (asking) return;
    asking = true;
    if (MessageBoxW(h, L"Are you sure you want to close the application?", L"Memory Killer",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND | MB_TOPMOST) == IDYES)
        DestroyWindow(h);
    asking = false;
}
static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == taskbarMsg && taskbarMsg) { UpdateTray(NIM_ADD); return 0; }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ old = SelectObject(mem, bmp); SetBkMode(mem, TRANSPARENT);
        Paint(mem);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case 0x02E0: { // WM_DPICHANGED
        dpi = HIWORD(w); Fonts();
        RECT* r = (RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_LBUTTONDOWN: Click(MulDiv(GET_X_LPARAM(l), 96, dpi), MulDiv(GET_Y_LPARAM(l), 96, dpi)); return 0;
    case WM_TIMER: Tick(); return 0;
    case WM_CLEANED:
        status = L2(L"Boşalan ", L"Freed ") + std::to_wstring((ULONGLONG)w) + L" MB, " + L2(L"önbellek ", L"cache ") + std::to_wstring(cachedCleared) + L" MB";
        if (l) status += L", " + std::to_wstring((int)l) + L2(L" hata", L" failed");
        InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_HOTKEY: Clean(); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_APP:
        if (LOWORD(l) == WM_LBUTTONUP) Show();
        if (LOWORD(l) == WM_RBUTTONUP) {
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, T(L"Aç").c_str()); AppendMenuW(menu, MF_STRING, 2, T(L"Belleği temizle").c_str());
            AppendMenuW(menu, MF_STRING, 3, T(L"Çıkış").c_str());
            POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, p.x, p.y, 0, h, nullptr);
            DestroyMenu(menu); PostMessageW(h, WM_NULL, 0, 0);
            if (cmd == 1) Show();
            if (cmd == 2) Clean();
            if (cmd == 3) ConfirmExit(h);
        }
        return 0;
    case WM_SIZE: if (w == SIZE_MINIMIZED) ShowWindow(h, SW_HIDE); return 0;
    case WM_CLOSE: ConfirmExit(h); return 0;
    case WM_DESTROY:
        cfg[TIMER_ON] = 0; ApplyTimer();
        Shell_NotifyIconW(NIM_DELETE, &nid); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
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
    // Windows 11: keep the requested resolution while the window is hidden
    struct { ULONG version, control, state; } throttle = {1, 4, 0};
    SetProcessInformation(GetCurrentProcess(), (PROCESS_INFORMATION_CLASS)4, &throttle, sizeof(throttle));

    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring oldIni = exe; oldIni = oldIni.substr(0, oldIni.find_last_of(L'\\')) + L"\\settings.ini";
    wchar_t appData[MAX_PATH] = L"";
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH)) {
        std::wstring dir = std::wstring(appData) + L"\\MemoryKiller";
        CreateDirectoryW(dir.c_str(), nullptr);
        iniPath = dir + L"\\settings.ini";
        CopyFileW(oldIni.c_str(), iniPath.c_str(), TRUE); // keep settings from older versions
    } else iniPath = oldIni;
    cfg[LANG] = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_TURKISH;
    LoadCfg();
    LoadList(L"games", games); LoadList(L"black", blocked);
    if (GetPrivateProfileIntW(L"s", L"ver", 0, iniPath.c_str()) < 2) { // upgrade old settings
        cfg[WSET] = cfg[SYSCACHE] = 1;
    }
    if (GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) ApplyProfile(Recommended());
    SaveCfg();
    WritePrivateProfileStringW(L"s", L"ver", L"2", iniPath.c_str());
    for (const Item* page : {pageClean, pageIslc})
        for (int i = 0; i < (page == pageClean ? 8 : 5); i++)
            if (page[i].value >= 0) cfg[page[i].value] = std::max(page[i].lo, std::min(page[i].hi, cfg[page[i].value]));
    for (int i = 0; i < COUNT; i++) if (i < PCT || i == GAME || i == LANG) cfg[i] = cfg[i] != 0;
    Link();
    Gdiplus::GdiplusStartupInput gdi; ULONG_PTR token; Gdiplus::GdiplusStartup(&token, &gdi, nullptr);
    HDC screen = GetDC(nullptr); dpi = GetDeviceCaps(screen, LOGPIXELSY); ReleaseDC(nullptr, screen);
    Fonts();

    WNDCLASSW wc = {}; wc.lpfnWndProc = Proc; wc.hInstance = inst; wc.lpszClassName = L"MemoryKiller";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(100)); RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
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
    nid.cbSize = sizeof(nid); nid.hWnd = wnd; nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_APP;
    taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(wnd, taskbarMsg, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(wnd, WM_APP, MSGFLT_ALLOW, nullptr);
    lastClean = GetTickCount64();
    UpdateTray(NIM_ADD); ApplyHotkey(); ApplyTimer();
    SetTimer(wnd, 1, 1000, nullptr);
    ShowWindow(wnd, SW_SHOW);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
