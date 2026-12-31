#define UNICODE
#define _UNICODE
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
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
       PCT, MINUTES, ISLC_STANDBY, ISLC_FREE, TIMER_US, GAME, LANG, MINIMIZED, COUNT };
static int cfg[COUNT] = {1,1,0,1,1,1,1,1, 1,0,0,0,0,1, 80,30,1024,1024,500,1,0,0};
static const wchar_t* keys[COUNT] = {L"wset",L"syscache",L"modlist",L"standby",L"standbylow",L"filecache",
    L"regcache",L"combine",L"autopct",L"autotime",L"hotkey",L"islc",L"timer",L"trayclose",
    L"pct",L"minutes",L"islcstandby",L"islcfree",L"timerus",L"gamemode",L"lang",L"minimized"};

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
    {L"Ayarlar", L"Settings"},
    {L"Ne temizlensin", L"What to clean"}, {L"Ne zaman temizlensin", L"When to clean"}, {L"Önbellek temizliği", L"Cache cleaning"}, {L"Zamanlayıcı", L"Timer"},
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
    {L"Ses çalan uygulamalara ve öndeki pencereye dokunmaz.", L"Leaves apps with sound and the window in front alone."},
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
static const wchar_t* shortEn[] = {L"Status",L"Cleaning",L"Smooth",L"Game",L"Settings",L"Used",L"Standby list",L"Free memory",L"Clean memory",L"No game",L"Program memory",L"Standby cache",L"System cache",L"Clean when full",L"Clean on timer",L"Ctrl+F1 hotkey",L"Game mode",L"Always on",L"Cache limit",L"Free RAM limit",L"Fast timer",L"Timer interval",L"What to clean",L"When to clean",L"My games",L"Blacklist",L"Add",L"Start with Windows",L"Start minimized",L"Skip UAC prompt",L"Language",L"Run self-test",L"Open",L"Exit",L"Freed",L"Ready"};
static const wchar_t* shortLang[][36] = {
    {L"Status",L"Reinigung",L"Flüssig",L"Spiel",L"Optionen",L"Belegt",L"Standby-Liste",L"Frei",L"Speicher leeren",L"Kein Spiel",L"Programmspeicher",L"Standby-Cache",L"Systemcache",L"Bei voll leeren",L"Nach Zeit leeren",L"Strg+F1 Taste",L"Spielmodus",L"Immer aktiv",L"Cache-Grenze",L"RAM-Grenze",L"Schneller Timer",L"Timer-Intervall",L"Was leeren",L"Wann leeren",L"Meine Spiele",L"Sperrliste",L"Neu",L"Mit Windows starten",L"Minimiert starten",L"UAC überspringen",L"Sprache",L"Selbsttest",L"Öffnen",L"Beenden",L"Befreit",L"Bereit"},
    {L"Estado",L"Limpieza",L"Fluidez",L"Juego",L"Ajustes",L"Usada",L"Lista standby",L"Libre",L"Limpiar memoria",L"Sin juego",L"Memoria de programas",L"Caché standby",L"Caché del sistema",L"Limpiar al llenarse",L"Limpiar por tiempo",L"Atajo Ctrl+F1",L"Modo juego",L"Siempre activo",L"Límite de caché",L"Límite de RAM libre",L"Temporizador rápido",L"Intervalo",L"Qué limpiar",L"Cuándo limpiar",L"Mis juegos",L"Lista negra",L"Añadir",L"Iniciar con Windows",L"Iniciar minimizado",L"Omitir aviso UAC",L"Idioma",L"Autoprueba",L"Abrir",L"Salir",L"Liberado",L"Listo"},
    {L"État",L"Nettoyage",L"Fluidité",L"Jeu",L"Réglages",L"Utilisée",L"Liste standby",L"Libre",L"Nettoyer",L"Aucun jeu",L"Mémoire des programmes",L"Cache standby",L"Cache système",L"Nettoyer si plein",L"Nettoyer par délai",L"Raccourci Ctrl+F1",L"Mode jeu",L"Toujours actif",L"Limite du cache",L"Limite RAM libre",L"Minuteur rapide",L"Intervalle",L"Quoi nettoyer",L"Quand nettoyer",L"Mes jeux",L"Liste noire",L"Ajouter",L"Lancer avec Windows",L"Démarrer réduit",L"Ignorer l’alerte UAC",L"Langue",L"Auto-test",L"Ouvrir",L"Quitter",L"Libéré",L"Prêt"},
    {L"Estado",L"Limpeza",L"Fluidez",L"Jogo",L"Opções",L"Usada",L"Lista standby",L"Livre",L"Limpar memória",L"Sem jogo",L"Memória de programas",L"Cache standby",L"Cache do sistema",L"Limpar quando cheia",L"Limpar por tempo",L"Atalho Ctrl+F1",L"Modo jogo",L"Sempre ativo",L"Limite de cache",L"Limite de RAM livre",L"Timer rápido",L"Intervalo",L"O que limpar",L"Quando limpar",L"Meus jogos",L"Lista negra",L"Adicionar",L"Iniciar com o Windows",L"Iniciar minimizado",L"Ignorar aviso UAC",L"Idioma",L"Autoteste",L"Abrir",L"Sair",L"Liberado",L"Pronto"},
    {L"Stato",L"Pulizia",L"Fluidità",L"Gioco",L"Opzioni",L"In uso",L"Lista standby",L"Libera",L"Pulisci memoria",L"Nessun gioco",L"Memoria programmi",L"Cache standby",L"Cache di sistema",L"Pulisci se piena",L"Pulisci a tempo",L"Tasti Ctrl+F1",L"Modalità gioco",L"Sempre attivo",L"Limite cache",L"Limite RAM libera",L"Timer rapido",L"Intervallo",L"Cosa pulire",L"Quando pulire",L"I miei giochi",L"Lista nera",L"Aggiungi",L"Avvia con Windows",L"Avvia ridotto",L"Salta avviso UAC",L"Lingua",L"Autotest",L"Apri",L"Esci",L"Liberati",L"Pronto"},
    {L"Статус",L"Очистка",L"Плавность",L"Игра",L"Опции",L"Занято",L"Список standby",L"Свободно",L"Очистить память",L"Нет игры",L"Память программ",L"Кэш standby",L"Системный кэш",L"При заполнении",L"По таймеру",L"Клавиши Ctrl+F1",L"Игровой режим",L"Всегда",L"Порог кэша",L"Порог свободной RAM",L"Быстрый таймер",L"Интервал",L"Что очищать",L"Когда очищать",L"Мои игры",L"Чёрный список",L"Добавить",L"Запуск с Windows",L"Запускать свёрнутым",L"Без запроса UAC",L"Язык",L"Самопроверка",L"Открыть",L"Выход",L"Освобождено",L"Готово"},
    {L"Stan",L"Czyszczenie",L"Płynność",L"Gra",L"Opcje",L"Użyte",L"Lista standby",L"Wolne",L"Wyczyść pamięć",L"Brak gry",L"Pamięć programów",L"Pamięć standby",L"Cache systemu",L"Gdy zapełniona",L"Co pewien czas",L"Skrót Ctrl+F1",L"Tryb gry",L"Zawsze",L"Próg cache",L"Próg wolnej RAM",L"Szybki timer",L"Interwał",L"Co czyścić",L"Kiedy czyścić",L"Moje gry",L"Czarna lista",L"Dodaj",L"Start z Windows",L"Start w zasobniku",L"Pomiń monit UAC",L"Język",L"Autotest",L"Otwórz",L"Zakończ",L"Zwolniono",L"Gotowe"},
    {L"Status",L"Opschonen",L"Soepel",L"Spel",L"Opties",L"Gebruikt",L"Standby-lijst",L"Vrij",L"Geheugen wissen",L"Geen spel",L"Programmageheugen",L"Standby-cache",L"Systeemcache",L"Wissen indien vol",L"Wissen op tijd",L"Ctrl+F1-toets",L"Spelmodus",L"Altijd aan",L"Cachelimiet",L"Vrije RAM-limiet",L"Snelle timer",L"Interval",L"Wat wissen",L"Wanneer wissen",L"Mijn spellen",L"Zwarte lijst",L"Nieuw",L"Starten met Windows",L"Geminimaliseerd",L"UAC overslaan",L"Taal",L"Zelftest",L"Openen",L"Afsluiten",L"Vrijgemaakt",L"Klaar"},
    {L"Status",L"Bersihkan",L"Mulus",L"Game",L"Opsi",L"Terpakai",L"Daftar standby",L"Bebas",L"Bersihkan memori",L"Tidak ada game",L"Memori program",L"Cache standby",L"Cache sistem",L"Saat penuh",L"Berkala",L"Tombol Ctrl+F1",L"Mode game",L"Selalu aktif",L"Batas cache",L"Batas RAM bebas",L"Timer cepat",L"Interval",L"Yang dibersihkan",L"Kapan",L"Game saya",L"Daftar hitam",L"Tambah",L"Mulai dengan Windows",L"Mulai diperkecil",L"Lewati UAC",L"Bahasa",L"Tes mandiri",L"Buka",L"Keluar",L"Dibebaskan",L"Siap"},
    {L"状态",L"清理",L"流畅",L"游戏",L"设置",L"已用",L"备用列表",L"可用内存",L"清理内存",L"无游戏",L"程序内存",L"备用缓存",L"系统缓存",L"占满时清理",L"定时清理",L"Ctrl+F1 热键",L"游戏模式",L"始终开启",L"缓存上限",L"可用内存下限",L"高速计时器",L"计时间隔",L"清理内容",L"清理时机",L"我的游戏",L"黑名单",L"添加",L"开机启动",L"启动时最小化",L"跳过 UAC 提示",L"语言",L"自检",L"打开",L"退出",L"已释放",L"就绪"},
};
static const wchar_t* langNames[] = {L"Türkçe", L"English", L"Deutsch", L"Español", L"Français", L"Português", L"Italiano", L"Русский", L"Polski", L"Nederlands", L"Indonesia", L"中文"};
static std::wstring Short(const std::wstring& en) {
    if (cfg[LANG] >= 2)
        for (int i = 0; i < (int)(sizeof(shortEn) / sizeof(*shortEn)); i++)
            if (en == shortEn[i]) return shortLang[cfg[LANG] - 2][i];
    return en;
}
static std::wstring T(const std::wstring& s) {
    if (cfg[LANG])
        for (auto& p : dict) if (s == p[0]) return Short(p[1]);
    return Short(s);
}
static std::wstring L2(const wchar_t* tr, const wchar_t* en) { return cfg[LANG] ? Short(en) : tr; }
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
static std::wstring RunningGame() {
    std::wstring found;
    static const Names known = {L"RobloxPlayerBeta.exe", L"FortniteClient-Win64-Shipping.exe", L"VALORANT-Win64-Shipping.exe",
        L"cs2.exe", L"GTA5.exe", L"r5apex.exe", L"League of Legends.exe", L"Minecraft.Windows.exe"};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return found;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more && found.empty(); more = Process32NextW(snap, &e))
        if (Has(games, e.szExeFile) || (Has(known, e.szExeFile) && !Has(blocked, e.szExeFile)) ||
            (!gameName.empty() && !_wcsicmp(gameName.c_str(), e.szExeFile) && !Ignored(gameName))) found = e.szExeFile;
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
    static std::wstring held, candidate;
    static ULONGLONG scanned = 0, since = 0;
    ULONGLONG now = GetTickCount64();
    HWND f = GetForegroundWindow();
    if (f && f != wnd && f != GetShellWindow()) {
        std::wstring name = ExeName(f);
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
        if ((full || minecraft) && !name.empty() && !Ignored(name)) {
            if (candidate != name) { candidate = name; since = now; }
            // overlays disappear quickly: require 5 seconds in front
            if (minecraft || now - since >= 5000) { gameName = name; scanned = 0; }
        } else candidate.clear();
    }
    if (now - scanned >= 3000) { held = RunningGame(); scanned = now; }
    if (!held.empty()) gameName = held;
    return !held.empty();
}
// Adds every program that is playing on any active output; returns true if anything is
static bool AudioApps(std::vector<std::wstring>& keep) {
    bool playing = false;
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* devices = nullptr; IMMDeviceCollection* list = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&devices))
        && SUCCEEDED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &list))) {
        UINT count = 0; list->GetCount(&count);
        for (UINT d = 0; d < count; d++) {
            IMMDevice* device = nullptr; IAudioSessionManager2* manager = nullptr; IAudioSessionEnumerator* sessions = nullptr;
            if (SUCCEEDED(list->Item(d, &device))
                && SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)&manager))
                && SUCCEEDED(manager->GetSessionEnumerator(&sessions))) {
                int n = 0; sessions->GetCount(&n);
                for (int i = 0; i < n; i++) {
                    IAudioSessionControl* control = nullptr; IAudioSessionControl2* info = nullptr; DWORD pid = 0;
                    if (FAILED(sessions->GetSession(i, &control))) continue;
                    if (SUCCEEDED(control->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&info))) {
                        info->GetProcessId(&pid); info->Release();
                    }
                    AudioSessionState state = AudioSessionStateInactive;
                    control->GetState(&state);
                    control->Release();
                    if (state != AudioSessionStateActive) continue;
                    playing = true; // system sounds report pid 0 and still count
                    if (!pid) continue;
                    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                        wchar_t path[MAX_PATH] = L""; DWORD len = MAX_PATH;
                        if (QueryFullProcessImageNameW(p, 0, path, &len)) {
                            std::wstring name = path; keep.push_back(name.substr(name.find_last_of(L'\\') + 1));
                        }
                        CloseHandle(p);
                    }
                }
            }
            if (sessions) sessions->Release();
            if (manager) manager->Release();
            if (device) device->Release();
        }
    }
    if (list) list->Release();
    if (devices) devices->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    return playing;
}
// The audio services live in shared svchost processes, so they are protected by PID
static std::vector<DWORD> AudioServices() {
    std::vector<DWORD> pids;
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return pids;
    for (const wchar_t* name : {L"Audiosrv", L"AudioEndpointBuilder"}) {
        if (SC_HANDLE service = OpenServiceW(manager, name, SERVICE_QUERY_STATUS)) {
            SERVICE_STATUS_PROCESS info = {}; DWORD bytes = 0;
            if (QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, (BYTE*)&info, sizeof(info), &bytes) && info.dwProcessId)
                pids.push_back(info.dwProcessId);
            CloseServiceHandle(service);
        }
    }
    CloseServiceHandle(manager);
    return pids;
}
// Gentle cleaning: one program at a time, never the protected ones
static void TrimBackground(std::vector<std::wstring> keep) {
    std::vector<DWORD> services = AudioServices();
    for (const wchar_t* n : {L"dwm.exe", L"audiodg.exe", L"csrss.exe", L"winlogon.exe", L"smss.exe", L"wininit.exe", L"services.exe", L"lsass.exe", L"Spotify.exe", L"Discord.exe", L"MemoryKiller.exe"})
        keep.push_back(n);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W e = {sizeof(e)};
    for (BOOL more = Process32FirstW(snap, &e); more; more = Process32NextW(snap, &e)) {
        if (Has(keep, e.szExeFile) || std::find(services.begin(), services.end(), e.th32ProcessID) != services.end()) continue;
        if (HANDLE p = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
            SetProcessWorkingSetSize(p, (SIZE_T)-1, (SIZE_T)-1); CloseHandle(p);
            Sleep(20); // spread the work so nothing spikes
        }
    }
    CloseHandle(snap);
}
static std::vector<std::wstring> keepNames;
static bool Lists(ULONGLONG& standbyMB, ULONGLONG& freeMB);
static volatile int cachedCleared = 0;
static volatile bool audioHold = false;
enum { FULL_CLEAN = 29, TRIM = 30 };
static DWORD WINAPI CleanThread(LPVOID param) {
    int mask = (int)(INT_PTR)param, failed = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ULONGLONG before = AvailPhys(), sbBefore = 0, sbAfter = 0, unused = 0;
    Lists(sbBefore, unused);
    std::vector<std::wstring> keep = keepNames;
    bool playing = AudioApps(keep);
    audioHold = playing;
    if (playing) {
        // these stall the disk or evict pages the audio path is using
        if ((mask >> STANDBY) & 1) mask |= 1 << STANDBY_LOW;
        mask &= ~(1 << SYSCACHE | 1 << FILECACHE | 1 << MODLIST | 1 << STANDBY | 1 << COMBINE);
    }
    auto has = [&mask](int bit) { return (mask >> bit) & 1; };
    if (has(COMBINE)) { CombineInfo c = {}; failed += NtSet(130, &c, sizeof(c)) < 0; }
    if (has(TRIM)) {
        // nothing to protect: empty every working set in one kernel call
        if (!playing && has(FULL_CLEAN) && keep.empty()) failed += !MemCommand(2);
        else TrimBackground(keep);
    }
    if (has(WSET)) failed += !MemCommand(2);
    if (has(SYSCACHE)) failed += !SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    if (has(FILECACHE)) FlushVolumes();
    if (has(MODLIST)) failed += !MemCommand(3);
    if (has(STANDBY)) failed += !MemCommand(4);
    if (has(STANDBY_LOW)) failed += !MemCommand(5);
    if (has(REGCACHE)) failed += NtSet(155, nullptr, 0) < 0;
    ULONGLONG after = AvailPhys();
    Lists(sbAfter, unused);
    cachedCleared = sbBefore > sbAfter ? (int)(sbBefore - sbAfter) : 0;
    PostMessageW(wnd, WM_CLEANED, (WPARAM)(after > before ? (after - before) >> 20 : 0), failed);
    InterlockedExchange(&busy, 0);
    return 0;
}
static bool autoClean = false;
static void Clean(bool automatic = false) {
    if (InterlockedExchange(&busy, 1)) return;
    inGame = cfg[GAME] && DetectGame();
    int mask = 0;
    for (int i = WSET; i <= COMBINE; i++) mask |= cfg[i] << i;
    // Automatic and in-game cleaning is gentle; the button outside games cleans everything allowed
    bool gentle = automatic || inGame;
    keepNames = blocked;
    if (inGame) keepNames.push_back(gameName);
    if (gentle) {
        std::wstring front = ExeName(GetForegroundWindow());
        if (!front.empty()) keepNames.push_back(front);
        mask = 1 << STANDBY_LOW;
    }
    if (cfg[WSET]) mask = (mask & ~(1 << WSET)) | (1 << TRIM);
    if (!gentle) mask |= 1 << FULL_CLEAN;
    autoClean = automatic;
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
    if (action == NIM_MODIFY && (pct == iconKey || (inGame && !IsWindowVisible(wnd)))) return;
    iconKey = pct;
    HICON old = nid.hIcon;
    nid.hIcon = NumberIcon(pct);
    wsprintfW(nid.szTip, L"Memory Killer: %%%d", pct);
    if (!Shell_NotifyIconW(action, &nid) && action == NIM_MODIFY) Shell_NotifyIconW(NIM_ADD, &nid);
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
    {L"Dolunca temizle", AUTO_PCT_ON, PCT, 5, 50, 95, L"%", L"RAM kullanımı bu yüzdeye ulaşınca temizler, en sık dakikada bir.", 2,
     L"Uygun, Oyun modu açık kaldığı sürece.", L"Ses çalan uygulamalara ve öndeki pencereye dokunmaz."},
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
static int Rows() { return tab == 1 ? 7 : 5; }
static void Link() {
    cfg[STANDBY_LOW] = cfg[STANDBY];
    cfg[FILECACHE] = cfg[REGCACHE] = cfg[SYSCACHE];
    cfg[MODLIST] = 0;
    cfg[COMBINE] = cfg[WSET];
}
static int Para(HDC dc, const wchar_t* src, int y, COLORREF c, HFONT f = nullptr) {
    std::wstring tr = T(src); const wchar_t* s = tr.c_str();
    RECT r = {S(36), S(y), S(324), S(y)};
    SelectObject(dc, f ? f : fSmall); SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_CALCRECT);
    r.right = S(324);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK);
    return MulDiv(r.bottom, 96, dpi) + 8;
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
static HFONT fBody;
static int RowY(int i) { return 50 + i * 38 + 22 * (1 + i / 3); }
// Recommended setting for this PC's RAM; returns empty when there is no single right answer
static std::wstring Advice(const Item& it, bool apply) {
    int p = Recommended(), on = -1, value = -1;
    int key = it.toggle >= 0 ? it.toggle : it.value;
    if (key == WSET || key == STANDBY || key == SYSCACHE || key == GAME) on = 1;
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
    if (on >= 0) r = on ? L2(L"Açık", L"On") : L2(L"Kapalı", L"Off");
    if (value >= 0) r += (r.empty() ? L"" : L", ") + std::to_wstring(value) + L" " + T(it.unit);
    return r;
}
static void Info(HDC dc) {
    const Item& it = Page()[info];
    Box(dc, 0, 0, 360, 450, CARD, 1);
    int y = Para(dc, it.label, 14, ACC, fText);
    y = Para(dc, it.what, y, TXT, fBody) + 2;
    const wchar_t* v[] = {L"Oyun için: uygun değil", L"Oyun için: duruma göre", L"Oyun için: uygun"};
    const int level[] = {90, 50, 0};
    y = Para(dc, v[it.verdict], y, Level(level[it.verdict]), fText);
    y = Para(dc, it.game, y, TXT, fBody);
    Box(dc, 36, y, 288, 2, DIM);
    y = Para(dc, L"Performans etkisi", y + 10, DIM, fText);
    Para(dc, it.perf, y, TXT, fBody);
    std::wstring advice = Advice(it, false);
    Box(dc, 24, 310, 312, 100, BG);
    Text(dc, std::to_wstring(RamGB()) + L2(L" GB RAM için öneri", L" GB RAM: recommended"), 24, 316, 312, 20, fSmall, DIM, DT_CENTER);
    Text(dc, advice.empty() ? L2(L"İsteğe bağlı", L"Your choice") : advice, 24, 338, 312, 26, fText, TXT, DT_CENTER);
    if (!advice.empty()) {
        Box(dc, 80, 370, 200, 32, ACC);
        Text(dc, L2(L"Öneriyi uygula", L"Apply"), 80, 370, 200, 32, fText, BG, DT_CENTER);
    }
    Text(dc, L"Kapatmak için tıkla", 16, 420, 328, 24, fSmall, DIM, DT_CENTER);
}

static bool Matches(int p) {
    return cfg[WSET] && cfg[SYSCACHE] && !cfg[MODLIST] && !cfg[AUTO_TIME_ON] && !cfg[ISLC_ON] && !cfg[TIMER_ON]
        && cfg[STANDBY] && cfg[AUTO_PCT_ON] && cfg[GAME] && cfg[PCT] == autoPct[p]
        && cfg[ISLC_STANDBY] == 1024 && cfg[ISLC_FREE] == freeMB[p];
}

static int tabLeft[5], tabWidth[5];
static bool autoStart = false, skipUac = false;
static void Paint(HDC dc) {
    Box(dc, -10, -10, 380, 640, BG);
    const wchar_t* tabs[] = {L"Durum", L"Temizlik", L"Akıcılık", L"Oyun", L"Ayarlar"};
    int total = 0;
    HFONT tabFont = fText;
    SelectObject(dc, fText);
    for (int i = 0; i < 5; i++) { std::wstring t = T(tabs[i]); SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); total += MulDiv(sz.cx, 96, dpi) + 2; }
    if (total > 292) tabFont = fSmall;
    total = 0;
    SelectObject(dc, tabFont);
    for (int i = 0; i < 5; i++) {
        std::wstring t = T(tabs[i]); SIZE sz; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
        tabWidth[i] = MulDiv(sz.cx, 96, dpi) + 2; total += tabWidth[i];
    }
    for (int i = 0, x = 24; i < 5; x += tabWidth[i] + (312 - total) / 4, i++) {
        tabLeft[i] = x;
        Text(dc, tabs[i], x, 8, tabWidth[i], 30, tabFont, i == tab ? TXT : DIM, DT_CENTER);
        if (i == tab) Box(dc, x, 38, tabWidth[i], 3, ACC);
    }
    if (tab == 0) {
        MEMORYSTATUSEX m = {sizeof(m)}; GlobalMemoryStatusEx(&m);
        COLORREF c = Level(m.dwMemoryLoad);
        {
            using namespace Gdiplus;
            Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
            Color line(255, GetRValue(c), GetGValue(c), GetBValue(c));
            Pen track(Color(255, 33, 36, 43), (REAL)S(10)), arc(line, (REAL)S(10));
            arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
            Rect ring(S(120), S(54), S(120), S(120));
            g.DrawArc(&track, ring, 135, 270);
            g.DrawArc(&arc, ring, 135.0f, 2.7f * m.dwMemoryLoad);
        }
        Text(dc, L"%" + std::to_wstring(m.dwMemoryLoad), 120, 78, 120, 64, fBig, c, DT_CENTER);
        Text(dc, inGame ? L"Oyun modu" : L"RAM", 120, 142, 120, 20, fSmall, inGame ? c : DIM, DT_CENTER);
        {
            std::wstring g = inGame ? gameName : T(L"Oyun yok"); SIZE sz; SelectObject(dc, fSmall);
            GetTextExtentPoint32W(dc, g.c_str(), (int)g.size(), &sz);
            int w = std::min((int)MulDiv(sz.cx, 96, dpi) + 2, 290), x = (360 - w - 18) / 2;
            Box(dc, x, 433, 10, 10, inGame ? Level(0) : Level(100), 10);
            Text(dc, g, x + 18, 428, w, 20, fSmall, TXT);
        }
        ULONGLONG sb = 0, fr = 0; bool ok = Lists(sb, fr);
        Row(dc, 204, L"Kullanılan", GB(m.ullTotalPhys - m.ullAvailPhys) + L" / " + GB(m.ullTotalPhys));
        Row(dc, 236, L"Standby listesi", ok ? std::to_wstring(sb) + L" MB" : L"okunamadı");
        Row(dc, 268, L"Boş bellek", ok ? std::to_wstring(fr) + L" MB" : L"okunamadı");
        Box(dc, 24, 328, 312, 44, c);
        Text(dc, L"Belleği temizle", 24, 328, 312, 44, fText, BG, DT_CENTER);
        Text(dc, status, 24, 388, 312, 20, fSmall, DIM, DT_CENTER);
        return;
    }
    if (tab == 3) {
        Box(dc, 24, 52, 312, 44, CARD);
        Box(dc, 40, 68, 12, 12, inGame ? Level(0) : Level(100), 12);
        Text(dc, inGame ? gameName : T(L"Oyun yok"), 62, 52, 262, 44, fText, TXT);
        for (int part = 0; part < 2; part++) {
            int top = 104 + part * 168; const Names& v = part ? blocked : games;
            Box(dc, 24, top, 312, 160, CARD);
            Text(dc, part ? L2(L"Kara liste", L"Blacklist") : L2(L"Oyunlarım", L"My games"), 40, top + 8, 180, 26, fText, DIM);
            Box(dc, 236, top + 8, 88, 26, ACC);
            Text(dc, L"+ " + L2(L"Ekle", L"Add"), 236, top + 8, 88, 26, fSmall, BG, DT_CENTER);
            if (v.empty()) Text(dc, L"—", 24, top + 40, 312, 110, fText, DIM, DT_CENTER);
            for (size_t i = 0; i < v.size(); i++) {
                int y = top + 40 + (int)i * 29;
                Box(dc, 36, y, 288, 25, BG);
                Text(dc, v[i], 48, y, 244, 25, fSmall, TXT);
                Text(dc, L"×", 296, y, 24, 25, fText, DIM, DT_CENTER);
            }
        }
        return;
    }
    if (tab == 4) {
        const std::wstring names[] = {L2(L"Windows ile başlat", L"Start with Windows"), L2(L"Küçültülmüş başlat", L"Start minimized"),
                                      L2(L"UAC uyarısını geç", L"Skip UAC prompt")};
        const bool on[] = {autoStart, cfg[MINIMIZED] != 0, skipUac};
        for (int i = 0; i < 3; i++) {
            int y = 52 + i * 40;
            Box(dc, 24, y, 312, 34, CARD);
            Box(dc, 34, y + 9, 30, 16, on[i] ? ACC : BG, 16);
            Box(dc, on[i] ? 50 : 36, y + 11, 12, 12, TXT, 12);
            Text(dc, names[i], 72, y, 256, 34, fSmall, TXT);
        }
        Box(dc, 24, 172, 312, 34, CARD);
        Text(dc, L2(L"Dil", L"Language"), 36, 172, 120, 34, fSmall, TXT);
        Text(dc, std::wstring(langNames[cfg[LANG]]) + L"  ›", 156, 172, 168, 34, fSmall, ACC, DT_RIGHT);
        Box(dc, 24, 212, 312, 34, CARD);
        Text(dc, L2(L"Sistem testi çalıştır", L"Run self-test"), 24, 212, 312, 34, fText, ACC, DT_CENTER);
        return;
    }
    if (info >= 0) { Info(dc); return; }
    const wchar_t* heads[2][3] = {{L"Ne temizlensin", L"Ne zaman temizlensin", L"Oyun"}, {L"Önbellek temizliği", L"Zamanlayıcı", L""}};
    for (int i = 0; i < Rows(); i++) {
        const Item& it = Page()[i]; int y = RowY(i);
        if (i % 3 == 0) Text(dc, heads[tab - 1][i / 3], 26, y - 21, 300, 18, fSmall, ACC);
        Box(dc, 24, y, 312, 34, CARD);
        if (it.toggle >= 0) {
            bool on = cfg[it.toggle];
            Box(dc, 34, y + 9, 30, 16, on ? ACC : BG, 16);
            Box(dc, on ? 50 : 36, y + 11, 12, 12, TXT, 12);
        }
        Text(dc, it.label, 72, y, 124, 34, fSmall, TXT);
        if (it.value >= 0) {
            Box(dc, 198, y + 5, 102, 24, BG);
            Text(dc, L"−", 198, y + 5, 22, 24, fText, DIM, DT_CENTER);
            Text(dc, std::to_wstring(cfg[it.value]) + L" " + T(it.unit), 220, y + 5, 58, 24, fSmall, TXT, DT_CENTER);
            Text(dc, L"+", 278, y + 5, 22, 24, fText, DIM, DT_CENTER);
        }
        Box(dc, 309, y + 8, 18, 18, DIM, 18);
        Box(dc, 310, y + 9, 16, 16, CARD, 16);
        Text(dc, L"i", 309, y + 8, 18, 17, fSmall, DIM, DT_CENTER);
    }
}

static void Fonts() {
    if (fSmall) { DeleteObject(fSmall); DeleteObject(fText); DeleteObject(fBig); }
    auto font = [](int px, int weight) {
        return CreateFontW(-S(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    fSmall = font(13, FW_NORMAL); fText = font(15, FW_SEMIBOLD); fBig = font(44, FW_LIGHT);
    if (fBody) DeleteObject(fBody);
    fBody = font(15, FW_NORMAL);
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
    gameName.clear();
    SaveList(L"games", games); SaveList(L"black", blocked);
}
// Runs every function once and writes OK / FAIL for each to test-report.txt
static void SelfTest();
static bool Schtasks(const std::wstring& args) {
    wchar_t dir[MAX_PATH]; GetSystemDirectoryW(dir, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(dir) + L"\\schtasks.exe\" " + args;
    STARTUPINFOW si = {sizeof(si)}; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    DWORD code = 1; WaitForSingleObject(pi.hProcess, 10000); GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code == 0;
}
static std::wstring Xml(std::wstring s) {
    for (size_t i = 0; (i = s.find(L'&', i)) != std::wstring::npos; i += 5) s.replace(i, 1, L"&amp;");
    return s;
}
static void SetAutoStart(bool on) {
    bool ok = false;
    if (!on) ok = Schtasks(L"/delete /tn MemoryKiller /f");
    else {
        wchar_t exe[MAX_PATH], user[256], domain[256]; DWORD n = 256, d = 256;
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (!GetEnvironmentVariableW(L"USERNAME", user, n) || !GetEnvironmentVariableW(L"USERDOMAIN", domain, d)) return;
        std::wstring id = Xml(std::wstring(domain) + L"\\" + user);
        std::wstring x = L"\xFEFF<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
            L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Triggers><LogonTrigger><UserId>" + id + L"</UserId><Delay>PT30S</Delay></LogonTrigger></Triggers>"
            L"<Principals><Principal><UserId>" + id + L"</UserId><LogonType>InteractiveToken</LogonType>"
            L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
            L"<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
            L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><ExecutionTimeLimit>PT0S</ExecutionTimeLimit></Settings>"
            L"<Actions><Exec><Command>" + Xml(exe) + L"</Command><Arguments>/tray</Arguments></Exec></Actions></Task>";
        std::wstring path = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\task.xml";
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w; WriteFile(f, x.c_str(), (DWORD)(x.size() * 2), &w, nullptr); CloseHandle(f);
            ok = Schtasks(L"/create /tn MemoryKiller /xml \"" + path + L"\" /f");
            DeleteFileW(path.c_str());
        }
    }
    if (ok) autoStart = on;
    else MessageBoxW(wnd, L2(L"Başlangıç görevi değiştirilemedi.", L"Could not change the startup task.").c_str(), L"Memory Killer", MB_ICONWARNING);
}
static void SetSkipUac(bool on) {
    bool ok = false;
    wchar_t exe[MAX_PATH], pf[MAX_PATH] = L""; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    GetEnvironmentVariableW(L"ProgramW6432", pf, MAX_PATH);
    if (!on) ok = Schtasks(L"/delete /tn MemoryKillerSkipUac /f");
    else if (!*pf || _wcsnicmp(exe, pf, wcslen(pf))) {
        MessageBoxW(wnd, L2(L"Güvenlik için önce Setup ile Program Files'a kur.", L"For safety, install to Program Files with Setup first.").c_str(), L"Memory Killer", MB_ICONINFORMATION);
        return;
    } else {
        std::wstring x = L"\xFEFF<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Principals><Principal><GroupId>S-1-5-32-544</GroupId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
            L"<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
            L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><MultipleInstancesPolicy>Parallel</MultipleInstancesPolicy></Settings>"
            L"<Actions><Exec><Command>" + Xml(exe) + L"</Command></Exec></Actions></Task>";
        std::wstring path = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\task.xml";
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w; WriteFile(f, x.c_str(), (DWORD)(x.size() * 2), &w, nullptr); CloseHandle(f);
            ok = Schtasks(L"/create /tn MemoryKillerSkipUac /xml \"" + path + L"\" /f");
            DeleteFileW(path.c_str());
        }
    }
    if (ok) skipUac = on;
    else MessageBoxW(wnd, L2(L"Görev değiştirilemedi.", L"Could not change the task.").c_str(), L"Memory Killer", MB_ICONWARNING);
}
static void SelfTest() {
    if (busy || (cfg[GAME] && DetectGame())) {
        MessageBoxW(wnd, L2(L"Önce oyunu kapat.", L"Close the game first.").c_str(), L"Memory Killer", MB_ICONINFORMATION); return;
    }
    if (MessageBoxW(wnd, L2(L"Test tüm temizlikleri bir kez çalıştırır. Devam edilsin mi?",
            L"The test runs every cleaning step once. Continue?").c_str(), L"Memory Killer", MB_YESNO) != IDYES) return;
    std::wstring rep = L"Memory Killer 0.14.1\r\n\r\n";
    int bad = 0;
    auto line = [&](const wchar_t* tr, const wchar_t* en, bool ok, long code = 0) {
        wchar_t hex[20] = L""; if (!ok && code) swprintf(hex, 20, L" (0x%08lX)", code);
        rep += (ok ? L"[OK]   " : L"[FAIL] ") + L2(tr, en) + hex + L"\r\n"; bad += !ok;
    };
    auto nt = [&](const wchar_t* tr, const wchar_t* en, LONG st) { line(tr, en, st >= 0, st); };
    auto mem = [&](const wchar_t* tr, const wchar_t* en, int cmd) { nt(tr, en, NtSet(80, &cmd, sizeof(cmd))); };
    line(L"Yetki: bellek listesi", L"Privilege: memory list", Privilege(L"SeProfileSingleProcessPrivilege"));
    line(L"Yetki: önbellek", L"Privilege: cache", Privilege(L"SeIncreaseQuotaPrivilege"));
    ULONGLONG a = 0, b = 0;
    line(L"Standby ve boş bellek okuma", L"Read standby and free memory", Lists(a, b));
    mem(L"Program belleği", L"Program memory", 2);
    mem(L"Standby listesi", L"Standby list", 4);
    mem(L"Düşük öncelikli standby", L"Low priority standby", 5);
    mem(L"Değiştirilmiş sayfalar", L"Modified pages", 3);
    bool cache = SetSystemFileCacheSize((SIZE_T)-1, (SIZE_T)-1, 0);
    line(L"Sistem dosya önbelleği", L"System file cache", cache, cache ? 0 : GetLastError());
    nt(L"Kayıt defteri önbelleği", L"Registry cache", NtSet(155, nullptr, 0));
    CombineInfo c = {}; nt(L"Sayfa birleştirme", L"Page combining", NtSet(130, &c, sizeof(c)));
    ULONG lo, hi, cur = 0, tmp;
    bool timer = NtSetTimer(5000, TRUE, &tmp) >= 0 && NtQueryTimer(&lo, &hi, &cur) >= 0 && cur <= 5100;
    NtSetTimer(0, FALSE, &tmp); timerActive = false; ApplyTimer();
    line(L"Zamanlayıcı 0.5 ms", L"Timer 0.5 ms", timer);
    line(L"Tepsi simgesi", L"Tray icon", Shell_NotifyIconW(NIM_MODIFY, &nid));
    UnregisterHotKey(wnd, 1);
    line(L"Ctrl+F1 kullanılabilir", L"Ctrl+F1 available", RegisterHotKey(wnd, 2, MOD_CONTROL, VK_F1));
    UnregisterHotKey(wnd, 2); ApplyHotkey();
    wchar_t back[8] = L"";
    WritePrivateProfileStringW(L"test", L"t", L"ok", iniPath.c_str());
    GetPrivateProfileStringW(L"test", L"t", L"", back, 8, iniPath.c_str());
    line(L"Ayar kaydetme", L"Saving settings", !wcscmp(back, L"ok"));
    WritePrivateProfileStringW(L"test", nullptr, nullptr, iniPath.c_str());
    line(L"Uygulama adı okuma (oyun algılama)", L"Reading app names (game detection)", !ExeName(wnd).empty());
    rep += L2(L"\r\nElle denenecekler:\r\n1. Oyunu Oyun sekmesinden ekle, aç: ışık yeşil olmalı.\r\n2. Oyunu kapat: ışık kırmızı olmalı.\r\n3. X: onay sormalı.\r\n4. Küçült: tepsiye gitmeli.\r\n",
              L"\r\nCheck by hand:\r\n1. Add your game on the Game tab and start it: light turns green.\r\n2. Close it: light turns red.\r\n3. X: asks to confirm.\r\n4. Minimize: goes to tray.\r\n");
    std::wstring path = iniPath.substr(0, iniPath.find_last_of(L'\\')) + L"\\test-report.txt";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        std::wstring out = L"\xFEFF" + rep; DWORD n;
        WriteFile(f, out.c_str(), (DWORD)(out.size() * 2), &n, nullptr); CloseHandle(f);
        ShellExecuteW(wnd, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOW);
    }
    status = bad ? L2(L"Test: hata sayısı ", L"Test failures: ") + std::to_wstring(bad) : L2(L"Test: hepsi geçti", L"Test: all passed");
}
static void Click(int x, int y) {
    if (info >= 0) { // overlay covers the whole window
        if (x >= 80 && x < 280 && y >= 370 && y < 402 && !Advice(Page()[info], false).empty()) {
            Advice(Page()[info], true);
            if (Page()[info].toggle == AUTO_PCT_ON) lastClean = 0;
            Link(); SaveCfg(); ApplyHotkey(); ApplyTimer();
        }
        info = -1; InvalidateRect(wnd, nullptr, FALSE); return;
    }
    if (y < 44) { for (int i = 0; i < 5; i++) if (x >= tabLeft[i] - 6) tab = i; info = -1;
        if (tab == 4) { autoStart = Schtasks(L"/query /tn MemoryKiller"); skipUac = Schtasks(L"/query /tn MemoryKillerSkipUac"); } }
    
    else if (tab == 0) { if (x >= 24 && x < 336 && y >= 328 && y < 372) Clean(); }
    else if (tab == 3) {
        for (int part = 0; part < 2; part++) {
            int top = 104 + part * 168; Names& v = part ? blocked : games;
            if (x >= 236 && x < 324 && y >= top + 8 && y < top + 34) AddEntry(part);
            int i = y >= top + 40 ? (y - top - 40) / 29 : -1;
            if (x >= 296 && x < 324 && i >= 0 && i < (int)v.size() && y < top + 65 + i * 29) {
                v.erase(v.begin() + i); gameName.clear();
                SaveList(L"games", games); SaveList(L"black", blocked);
                break;
            }
        }
    } else if (tab == 4) {
        if (y >= 52 && y < 86) SetAutoStart(!autoStart);
        if (y >= 92 && y < 126) { cfg[MINIMIZED] ^= 1; SaveCfg(); }
        if (y >= 132 && y < 166) SetSkipUac(!skipUac);
        if (y >= 172 && y < 206) {
            HMENU menu = CreatePopupMenu();
            for (int i = 0; i < 12; i++) AppendMenuW(menu, MF_STRING | (i == cfg[LANG] ? MF_CHECKED : 0), i + 1, langNames[i]);
            POINT p; GetCursorPos(&p);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD, p.x, p.y, 0, wnd, nullptr);
            DestroyMenu(menu);
            if (cmd) { cfg[LANG] = cmd - 1; status = L"Hazır"; SaveCfg(); }
        }
        if (y >= 212 && y < 246) SelfTest();
    } else {
        int i = 0;
        while (i < Rows() && !(y >= RowY(i) && y < RowY(i) + 34)) i++;
        if (i >= Rows()) return;
        const Item& it = Page()[i];
        if (x >= 304) info = i;
        else if (it.value >= 0 && x >= 198) {
            int d = x < 222 ? -it.step : x >= 276 ? it.step : 0;
            cfg[it.value] = std::max(it.lo, std::min(it.hi, cfg[it.value] + d));
        } else if (it.toggle >= 0 && x < 198) cfg[it.toggle] ^= 1;
        if (it.toggle == AUTO_PCT_ON) lastClean = 0;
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
    bool byTime = !inGame && cfg[AUTO_TIME_ON] && now - lastClean >= cfg[MINUTES] * 60000ULL;
    if (byPct || byTime) Clean(true);
    ULONGLONG sb, fr;
    if ((cfg[ISLC_ON] || inGame) && now - lastIslc > 30000 && Lists(sb, fr) &&
        sb >= (ULONGLONG)cfg[ISLC_STANDBY] && fr < (ULONGLONG)cfg[ISLC_FREE]) {
        std::vector<std::wstring> unused;
        if (MemCommand(AudioApps(unused) ? 5 : 4)) status = L2(L"Takılma önleme: önbellek temizlendi", L"Stutter guard: cache cleared");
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
    case WM_APP + 2: Show(); return 0;
    case WM_CLEANED:
        status = L2(L"Boşalan ", L"Freed ") + std::to_wstring((ULONGLONG)w) + L" MB, " + L2(L"önbellek ", L"cache ") + std::to_wstring(cachedCleared) + L" MB";
        if (autoClean) {
            SYSTEMTIME t; GetLocalTime(&t); wchar_t at[16]; swprintf(at, 16, L"%02d:%02d ", t.wHour, t.wMinute);
            status = L2(L"Oto ", L"Auto ") + at + status;
        }
        if (audioHold) status += L2(L" (ses açık)", L" (audio on)");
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

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR args, int) {
    if (!IsUserAnAdmin()) {
        if (HWND other = FindWindowW(L"MemoryKiller", nullptr)) { PostMessageW(other, WM_APP + 2, 0, 0); return 0; }
        if (Schtasks(L"/run /tn MemoryKillerSkipUac")) return 0;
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
    SaveCfg();
    WritePrivateProfileStringW(L"s", L"ver", L"2", iniPath.c_str());
    for (const Item* page : {pageClean, pageIslc})
        for (int i = 0; i < (page == pageClean ? 7 : 5); i++)
            if (page[i].value >= 0) cfg[page[i].value] = std::max(page[i].lo, std::min(page[i].hi, cfg[page[i].value]));
    for (int i = 0; i < COUNT; i++) if (i < PCT || i == GAME || i == MINIMIZED) cfg[i] = cfg[i] != 0;
    cfg[LANG] = std::max(0, std::min(11, cfg[LANG]));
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
    SetTimer(wnd, 1, 1000, nullptr);
    if (!strstr(args, "/tray") && !cfg[MINIMIZED]) ShowWindow(wnd, SW_SHOW);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
