# Linux84

1984 Macintosh (128K / 512K / Plus, Motorola 68000) için **400K disketten açılan**,
grafik arayüzlü, Linux komutlarını taklit eden küçük bir işletim sistemi.

## Önemli dürüst not
Gerçek Linux çekirdeği 1984 Mac'te **çalışamaz**: Linux en az ~2–4 MB RAM ister
(Mac 128K'da 128 KB var), m68k Linux MMU'lu 68020/030 ister (68000'de MMU yok) ve
çekirdek tek başına 400K diskete sığmaz. Bu yüzden Linux84, Linux'un *kullanıcı
deneyimini* (komutlar, dizin yapısı, açılış mesajları) sıfırdan yazılmış ~14 KB'lık
bir çekirdekle sunar. Gerçek Linux isteyen biri için: 68030'lu Mac (IIci, SE/30 vb.)
+ EMILE önyükleyici + Debian m68k.

## Özellikler
- Disketten önyükleme (kendi boot block'u, ROM `.Sony` sürücüsü ile çekirdeği yükler)
- Linux tarzı açılış logu, masaüstü, menü çubuğu (@ / Dosya / Terminal / Yardım), saat,
  fare imleci, simgeler, açılır menüler, "Hakkında" penceresi
- Terminal penceresi + kabuk (ksh84), RAM dosya sistemi (`/bin /etc /home/user /tmp /dev /proc`)
- Komutlar: `ls [-l] cd pwd cat head echo touch mkdir rmdir rm [-r] cp mv wc clear
  uname [-a] whoami hostname date uptime free df ps neofetch history about reboot shutdown help`
- Yönlendirme: `komut > dosya`, `komut >> dosya`
- 128K RAM'de çalışır (çekirdek+veri 0x8000–0xFAC8)

## Derleme
```bash
sudo apt-get install gcc-m68k-linux-gnu binutils-m68k-linux-gnu python3-pil
```
```bash
make
```
Çıktı: `build/linux84.dsk` (ham 400K) ve `build/linux84.image` (DiskCopy 4.2).
Hazır imajlar `dist/` klasöründe.

## Çalıştırma
- Emülatör: Mini vMac / Basilisk değil (68000 için Mini vMac) — `linux84.dsk`'yi pencereye sürükleyin (Mac ROM dosyası gerekir).
- Gerçek Mac: `linux84.image`'ı 400K GCR diskete yazın (ör. Greaseweazle / FluxEngine ile) ve disketle açın.

## Not
Gerçek donanımda/emülatörde henüz test edilmedi (bu ortamda Mac ROM yok); derleme ve imaj üretimi doğrulandı.
