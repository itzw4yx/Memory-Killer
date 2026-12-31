# Memory Killer v0.15.0

## Türkçe

### Düzeltmeler ve temizlik
- Manifest artık `requireAdministrator` istiyor.
- **UAC uyarısını geç** bu değişiklikle uyumlu hale getirildi: açıkken Setup'ın masaüstü ve Başlat menüsü kısayolları yükseltilmiş görevi çalıştırır. `MemoryKiller.exe` doğrudan açılırsa (veya görev çubuğuna sabitlenmiş eski kısayoldan) UAC yine sorulur.
- Kapatma onayı ve tüm mesajlar, durum yazıları, menüler, sistem testi ve bilgi (i) kutuları 12 dile çevrildi.
- "Boş RAM sınırı" bilgisindeki eski "Profil sekmesi" ifadesi düzeltildi.
- Kullanılmayan kodlar kaldırıldı; `history` artık canlı grafiği besliyor.

### Arka plan
- Oyun algılama olay tabanlı (`SetWinEventHook`). Her 3 saniyedeki süreç taraması kaldırıldı; tarama yalnızca açılışta, liste değişince ve algılanan oyun kapanınca yapılır (oyun tutamacı vermezse 10 saniyede bir kontrol edilir).
- Listedeki bir oyun, öne geldiği anda algılanır.
- Tepsi ikonları önbelleğe alınır (son 8 değer).
- Ayarlar bellekte tutulur; son değişiklikten 1,5 sn sonra veya pencere gizlenince/uygulama kapanınca tek yazmayla kaydedilir.
- Tepsideyken zamanlayıcı 2 saniyede bir çalışır ve Windows uyanmaları birleştirebilir.

### Arayüz ve yeni özellikler
- Dolunca temizle aralığı %30–%95 (5'er adım).
- Durum sekmesinde canlı RAM grafiği (yalnızca pencere öndeyken çizilir).
- Koyu temalı açılır menüler.
- Uzun metinler küçülür veya iki satıra bölünür.
- Oyunlarım ve Kara liste sınırsız; fare tekerleği veya kaydırma çubuğuna tıklayarak kaydırılır.
- Öğe düzenleme: sağ tık (ad düzenle, dosyayla değiştir, diğer listeye taşı, sil) veya ✎ simgesi.

### Bilinen sınırlamalar
- Gerçek Windows'ta test edilmedi; arayüz ve algılama Linux üzerinde Wine ile denendi.
- CPU ve RAM tüketimi Windows'ta ölçülmedi.
- %30 gibi düşük bir sınır, boşta kullanımın üstündeyse her dakika temizlik yapar.
- İmzasız, yalnızca 64 bit Windows 10 ve 11.

## English

### Fixes and cleanup
- The manifest now requests `requireAdministrator`.
- **Skip UAC prompt** was adapted to this: while on, the desktop and Start menu shortcuts made by Setup run the elevated task. Starting `MemoryKiller.exe` directly (or from an older taskbar pin) still shows UAC.
- The exit confirmation, all messages, status lines, menus, the self-test and the (i) explanations are translated into 12 languages.
- Removed the outdated "Profile tab" wording in the free RAM limit explanation.
- Removed dead code; `history` now feeds the live graph.

### Background use
- Game detection is event based (`SetWinEventHook`). The 3-second process scan is gone; processes are scanned only at startup, after list changes and when the detected game exits (a game that refuses a handle is checked every 10 seconds).
- A listed game is detected when it comes to the front.
- Tray icons are cached (last 8 values).
- Settings stay in memory and are saved in one write, 1.5 s after the last change or when the window is hidden or the app closes.
- In the tray the timer runs every 2 seconds and Windows may group its wake-ups.

### Interface and new features
- Clean when full range is 30–95% (steps of 5).
- Live RAM graph on the Status tab (drawn only while the window is in front).
- Dark popup menus.
- Long text shrinks or wraps to two lines.
- My games and Blacklist have no size limit; scroll with the mouse wheel or click the scroll bar.
- Edit entries with right-click (edit name, replace with file, move to other list, remove) or the ✎ icon.

### Known limitations
- Not tested on real Windows; the interface and detection were tried with Wine on Linux.
- CPU and RAM use were not measured on Windows.
- A low limit such as 30% cleans every minute if idle usage is above it.
- Unsigned, 64-bit Windows 10 and 11 only.

## SHA-256
- MemoryKiller-Setup.exe: `db83c569b622f49541afe923acdc540dcdcc77b460226186c2520a4de85dfb0c`
- MemoryKiller.exe: `07e31e85158e18ba0892f57422ae5add32979eb57332f4a2ebf3859139409b6b`
