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
       PCT, MINUTES, ISLC_STANDBY, ISLC_FREE, TIMER_US, GAME, COUNT };
static int cfg[COUNT] = {1,1,0,1,1,1,1,1, 1,0,0,0,0,1, 80,30,1024,1024,500,1};
static const wchar_t* keys[COUNT] = {L"wset",L"syscache",L"modlist",L"standby",L"standbylow",L"filecache",
    L"regcache",L"combine",L"autopct",L"autotime",L"hotkey",L"islc",L"timer",L"trayclose",
    L"pct",L"minutes",L"islcstandby",L"islcfree",L"timerus",L"gamemode"};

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
    HWND f = GetForegroundWindow();
    ULONGLONG now = GetTickCount64();
    if (f && f != wnd && f != GetShellWindow()) {
        wchar_t cls[64] = L""; GetClassNameW(f, cls, 64);
        QUERY_USER_NOTIFICATION_STATE q;
        bool full = SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN;
        if (!full && wcscmp(cls, L"WorkerW") && wcscmp(cls, L"Progman")) {
            RECT r; MONITORINFO mi = {sizeof(mi)};
            GetWindowRect(f, &r); GetMonitorInfoW(MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), &mi);
            full = !(GetWindowLongW(f, GWL_STYLE) & WS_THICKFRAME) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top
                   && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
        }
        if (full) { gameWnd = f; gameSeen = now; }
    }
    return gameWnd && IsWindow(gameWnd) && now - gameSeen < 120000;
}
static DWORD WINAPI CleanThread(LPVOID param) {
    int mask = (int)(INT_PTR)param, failed = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ULONGLONG before = AvailPhys();
    auto has = [mask](int bit) { return (mask >> bit) & 1; };
    if (has(WSET)) failed += !MemCommand(2);
    if (has(SYSCACHE)) failed += !SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    if (has(FILECACHE)) FlushVolumes();
    if (has(MODLIST)) failed += !MemCommand(3);
    if (has(STANDBY)) failed += !MemCommand(4);
    if (has(STANDBY_LOW)) failed += !MemCommand(5);
    if (has(REGCACHE)) failed += NtSet(155, nullptr, 0) < 0;
    if (has(COMBINE)) { CombineInfo c = {}; failed += NtSet(130, &c, sizeof(c)) < 0; }
    ULONGLONG after = AvailPhys();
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
    DrawTextW(dc, s.c_str(), -1, &r, fmt | DT_VCENTER | DT_SINGLELINE);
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
     L"Uygun, Oyun modu açık kaldığı sürece.", L"Oyunda yalnızca hafif temizlik yapılır."},
    {L"Süreyle temizle", AUTO_TIME_ON, MINUTES, 5, 5, 240, L"dk", L"Belirlediğin dakikada bir temizler.", 1,
     L"Gerekli değil, kapalı kalabilir.", L"RAM boşken de temizlik yapar, faydası azdır."},
    {L"Ctrl+F1 kısayolu", HOTKEY_ON, -1, 0, 0, 0, L"", L"Ctrl+F1 ile elle temizlik yapar.", 1,
     L"Oyun bu tuşları kullanıyorsa çakışır.", L"Beklemedeyken etkisi yoktur."},
    {L"Oyun modu", GAME, -1, 0, 0, 0, L"", L"Tam ekran oyunu algılar ve yalnızca düşük öncelikli standby'ı temizler.", 2,
     L"Oyun oynarken açık tut.", L"Takılma riskini azaltır, tamamen yok etmez. ISLC ayrı çalışır."}};
static const Item pageIslc[] = {
    {L"Otomatik temizlik", ISLC_ON, -1, 0, 0, 0, L"", L"ISLC gibi çalışır: iki sınır birlikte aşılınca standby önbelleğini siler.", 1,
     L"Standby kaynaklı takılma yaşıyorsan dene.", L"Oyun sırasında da temizler. Takılma artarsa kapat."},
    {L"Önbellek sınırı", -1, ISLC_STANDBY, 256, 256, 16384, L"MB", L"Standby önbelleği bu boyuta ulaşmadan temizlik yapılmaz.", 2,
     L"1024 MB iyi bir başlangıçtır.", L"Düşük değer daha sık temizlik demektir."},
    {L"Boş RAM sınırı", -1, ISLC_FREE, 256, 256, 16384, L"MB", L"Boş RAM bunun altına inmeden temizlik yapılmaz.", 2,
     L"8 GB RAM için 1024 MB iyi bir başlangıçtır.", L"Yüksek değer daha sık temizlik demektir."},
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
static int Para(HDC dc, const wchar_t* s, int y, COLORREF c, HFONT f = nullptr) {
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
    cfg[WSET] = cfg[SYSCACHE] = cfg[MODLIST] = cfg[AUTO_TIME_ON] = cfg[ISLC_ON] = cfg[TIMER_ON] = 0;
    cfg[STANDBY] = cfg[AUTO_PCT_ON] = cfg[GAME] = 1;
    cfg[PCT] = autoPct[p]; cfg[ISLC_STANDBY] = 1024; cfg[ISLC_FREE] = freeMB[p];
    Link();
}
static bool Matches(int p) {
    return !cfg[WSET] && !cfg[SYSCACHE] && !cfg[MODLIST] && !cfg[AUTO_TIME_ON] && !cfg[ISLC_ON] && !cfg[TIMER_ON]
        && cfg[STANDBY] && cfg[AUTO_PCT_ON] && cfg[GAME] && cfg[PCT] == autoPct[p]
        && cfg[ISLC_STANDBY] == 1024 && cfg[ISLC_FREE] == freeMB[p];
}

static void Paint(HDC dc) {
    Box(dc, -10, -10, 380, 640, BG);
    const wchar_t* tabs[] = {L"Durum", L"Temizlik", L"ISLC", L"Profil"};
    for (int i = 0; i < 4; i++) {
        Text(dc, tabs[i], 12 + i * 84, 8, 84, 30, fText, i == tab ? TXT : DIM, DT_CENTER);
        if (i == tab) Box(dc, 34 + i * 84, 38, 40, 3, ACC);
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
        Text(dc, status, 24, 416, 312, 24, fSmall, DIM, DT_CENTER);
        return;
    }
    if (tab == 3) {
        int rec = Recommended();
        Text(dc, L"Bu bilgisayar: " + std::to_wstring(RamGB()) + L" GB RAM", 24, 56, 312, 24, fText, TXT, DT_CENTER);
        for (int i = 0; i < 6; i++) {
            int x = 24 + (i % 2) * 162, y = 94 + (i / 2) * 58;
            bool on = Matches(i);
            Box(dc, x, y, 150, 48, on ? ACC : CARD);
            Text(dc, std::to_wstring(ramSizes[i]) + L" GB", x, y + (i == rec ? 4 : 12), 150, 24, fText, on ? BG : TXT, DT_CENTER);
            if (i == rec) Text(dc, L"önerilen", x, y + 27, 150, 16, fSmall, on ? BG : ACC, DT_CENTER);
        }
        int y = Para(dc, L"Profil, oyun için güvenli ayarları uygular: program belleğine dokunulmaz, "
            L"yalnızca standby temizlenir, oyun modu açılır.", 276, TXT);
        Para(dc, L"ISLC ve zamanlayıcı kapalı kalır. ISLC sınırları RAM'ine göre hazır gelir.", y + 6, DIM);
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
            Text(dc, std::to_wstring(cfg[it.value]) + L" " + it.unit, 256, y + 4, 64, 24, fSmall, TXT, DT_CENTER);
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
static void Click(int x, int y) {
    if (y < 44) { tab = std::max(0, std::min(3, (x - 12) / 84)); info = -1; }
    else if (info >= 0) info = -1;
    else if (tab == 0) { if (x >= 24 && x < 336 && y >= 362 && y < 406) Clean(); }
    else if (tab == 3) {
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
    bool byPct = cfg[AUTO_PCT_ON] && (int)m.dwMemoryLoad >= cfg[PCT] && now - lastClean > 60000;
    bool byTime = cfg[AUTO_TIME_ON] && now - lastClean >= cfg[MINUTES] * 60000ULL;
    if (byPct || byTime) Clean();
    ULONGLONG sb, fr;
    if (cfg[ISLC_ON] && now - lastIslc > 10000 && Lists(sb, fr) &&
        sb >= (ULONGLONG)cfg[ISLC_STANDBY] && fr < (ULONGLONG)cfg[ISLC_FREE]) {
        if (MemCommand(4)) status = L"ISLC: standby temizlendi";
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
        status = (inGame ? L"Hafif temizlik: " : L"") + std::to_wstring((ULONGLONG)w) + L" MB boşaltıldı";
        if (l) status += L", " + std::to_wstring((int)l) + L" bölge başarısız";
        InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_HOTKEY: Clean(); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_APP:
        if (LOWORD(l) == WM_LBUTTONUP) Show();
        if (LOWORD(l) == WM_RBUTTONUP) {
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, L"Aç"); AppendMenuW(menu, MF_STRING, 2, L"Belleği temizle");
            AppendMenuW(menu, MF_STRING, 3, L"Çıkış");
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
    iniPath = exe; iniPath = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\settings.ini";
    LoadCfg();
    if (GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) ApplyProfile(Recommended());
    for (const Item* page : {pageClean, pageIslc})
        for (int i = 0; i < (page == pageClean ? 8 : 5); i++)
            if (page[i].value >= 0) cfg[page[i].value] = std::max(page[i].lo, std::min(page[i].hi, cfg[page[i].value]));
    for (int i = 0; i < COUNT; i++) if (i < PCT || i == GAME) cfg[i] = cfg[i] != 0;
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
