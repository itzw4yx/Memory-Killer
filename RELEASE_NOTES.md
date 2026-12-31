# Memory Killer v0.16.0

## Türkçe

### Yeni
- **Temizlik:** Tepsideyken otomatik temizlik (yüzde veya süre) yapılınca Windows bildirimi (varsayılan kapalı; oyun sırasında gösterilmez).
- **Akıcılık:** Sistem dosya önbelleği sınırı (varsayılan kapalı, 256 MB adımlarla). Uygulama kapanınca sınır kaldırılır.
- **Oyun:** Başlayınca temizle, çıkışta temizle, işlemci önceliği Yüksek. Üçü de varsayılan kapalıdır ve Oyun modu açıkken çalışır.
- **Ayarlar:** Özel kısayol tuşu (kutuya tıkla, tuşlara bas, Esc iptal). Temizlik sekmesindeki Ctrl+F1 satırının yerini aldı.

### Değişenler
- X düğmesi ve tepsi menüsündeki Çıkış, onay sormadan ayarları kaydedip kapatır.
- Temizlik biter bitmez halka, yüzde, grafik ve tepsi simgesi yenilenir.
- Açılır menülerin köşeleri 12 piksel yuvarlak; tepsi simgesi yuvarlak.
- Sonuç yazısı yalnızca `Boşalan: X MB`. Saat, önbellek, ses ve hata sayısı artık gösterilmez.
- Ses çalarken yalnızca program belleği ve düşük öncelikli standby temizlenir.
- Elle temizlik artık çalışma kümelerini tek seferde boşaltmaz; süreçler tek tek kırpılır, `audiodg.exe` ve ses uygulamaları korunur. Biraz daha yavaştır ve boşalan miktar daha düşük görünebilir.
- Oyun listelerinde aynı anda 3 öğe görünür (yeni anahtarlara yer açmak için).
- Görev Zamanlayıcı işlemleri `schtasks.exe` yerine COM (`ITaskService`) ile yapılır.
- Kurucu `zlib` sıkıştırması kullanır ve güncellemeden önce uygulamadan kapanmasını ister.
- Sistem testinde hata sayısı mesajının çevrilmemesi düzeltildi.

### Bilinen sınırlamalar
- Gerçek Windows'ta test edilmedi; Linux üzerinde Wine ile denendi.
- Wine'da doğrulanamayanlar: dosya önbelleği sınırı, ses koruması, standby temizliği, zamanlayıcı, Görev Zamanlayıcı görevlerinin gerçek davranışı.
- CPU ve RAM tüketimi ölçülmedi.
- "UAC uyarısını geç" açıkken kurulum kısayolları hâlâ `schtasks.exe /run` kullanır.
- Uygulama zorla sonlandırılırsa dosya önbelleği sınırı yeniden başlatmaya veya uygulama yeniden açılıp kapatılana kadar kalabilir.
- Bazı hile korumaları öncelik değişikliğini engelleyebilir.
- İmzasız, yalnızca 64 bit Windows 10 ve 11. Defender veya SmartScreen uyarısı yine çıkabilir.

## English

### New
- **Cleaning:** Windows notification after an automatic (usage or timer) cleaning while in the tray (off by default; not shown during a game).
- **Smoothness:** System file cache limit (off by default, 256 MB steps). Removed when the app closes.
- **Game:** Clean at start, clean after exit, High CPU priority. All off by default; they need Game mode.
- **Settings:** Custom hotkey (click the box, press the keys, Esc cancels). Replaces the Ctrl+F1 row on the Cleaning tab.

### Changed
- The X button and tray Exit save and close without asking.
- Ring, percentage, graph and tray icon refresh as soon as a cleaning ends.
- Popup menus have 12 px rounded corners; the tray icon is round.
- The result line is just `Freed: X MB`. Time, cache amount, audio note and failure count are no longer shown.
- While audio plays only program memory and the low priority standby list are cleaned.
- Manual cleaning no longer empties all working sets in one call; processes are trimmed one by one and `audiodg.exe` and audio apps are kept. It is slightly slower and may report less freed memory.
- The game lists show 3 entries at a time (to make room for the new switches).
- Task Scheduler work uses COM (`ITaskService`) instead of `schtasks.exe`.
- Setup uses `zlib` compression and asks the running app to close before updating.
- Fixed the untranslated self-test failure count message.

### Known limitations
- Not tested on real Windows; tried with Wine on Linux.
- Not verifiable in Wine: the file cache limit, audio protection, standby cleaning, timer, real Task Scheduler behaviour.
- CPU and RAM use were not measured.
- With "Skip UAC" on, the installer shortcuts still use `schtasks.exe /run`.
- If the app is killed, the file cache limit can stay until a restart or until the app is opened and closed again.
- Some anti-cheats may refuse the priority change.
- Unsigned, 64-bit Windows 10 and 11 only. Defender or SmartScreen may still warn.

## SHA-256
- MemoryKiller-Setup.exe: `a1560be14c1d89945fd1f0891ce87f0e1802db8e7116dd44e25274ec5976c2cb`
- MemoryKiller.exe: `27dcb3ead5b10a1cefa98a0d4cf69db93d71db77ebaeb5432fcc00b56a42cafc`
