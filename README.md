<p align="center"><img src="logo.png" alt="Memory Killer logosu" width="128"></p>
<h1 align="center">Memory Killer</h1>
<p align="center">Windows için küçük ve sade bir RAM temizleme aracı. Mem Reduct ve ISLC'den esinlenildi, C++ ile yazıldı.</p>
<p align="center"><b>Sürüm 0.9.0-beta.1</b></p>

> **Beta:** Bu sürüm henüz kapsamlı test edilmedi. Hata görürseniz Issues bölümünden bildirin.

## Özellikler

- **Durum ekranı:** renk değiştiren RAM halkası, canlı grafik, standby ve boş bellek bilgisi
- **Temizlik:** program belleği, standby, sistem önbelleği ve gelişmiş temizlik
- **Otomatik temizlik:** kullanım yüzdesine veya süreye göre
- **Oyun modu:** tam ekran oyunda yalnızca düşük öncelikli standby temizlenir
- **ISLC tarzı temizlik:** standby ve boş RAM sınırlarına göre
- **Zamanlayıcı çözünürlüğü:** isteğe bağlı
- **Tepsi simgesi:** RAM yüzdesi, sağ tık menüsü, isteğe bağlı `Ctrl+F1` kısayolu
- Her temizlik ve ISLC ayarının yanında açıklama veren **i** düğmesi

| RAM kullanımı | Renk |
|---|---|
| %40 altı | Yeşil |
| %40–59 | Sarı |
| %60–79 | Turuncu |
| %80 ve üstü | Kırmızı |

## Kurulum

1. Releases bölümünden `MemoryKiller.exe` dosyasını indirin.
2. Yazma izni olan bir klasöre koyup çalıştırın.
3. Yönetici iznini onaylayın.

Gereksinim: 64 bit Windows 10 veya 11 ve yönetici hesabı. Servis veya sürücü kurulmaz. Ayarlar exe'nin yanındaki `settings.ini` dosyasına kaydedilir.

## Bilinmesi gerekenler

- Program FPS artışı veya takılmasız oyun garantisi vermez.
- Program belleğini boşaltmak, programlar verilerini geri yüklerken takılmaya yol açabilir.
- Windows 11'de zamanlayıcının diğer programları etkilemesi için `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\kernel` altında `GlobalTimerResolutionRequests` (DWORD) = `1` ayarı ve yeniden başlatma gerekebilir.
- Exe imzasızdır, SmartScreen veya antivirüs uyarısı çıkabilir.
- Windows ile otomatik başlama henüz yok. Arayüz yalnızca Türkçedir.

## Kaynaktan derleme

MinGW-w64 (`g++` ve `windres` PATH'te) kurulu olmalı. Ardından `build.bat` dosyasını çalıştırın.
