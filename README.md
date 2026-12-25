# Nefes

Tek pluginde vokal zinciri: autotune, gate, EQ, de-esser, kompresör, satürasyon, doubler, delay, reverb ve limiter.
Linux'ta doğrudan çalışır (VST3 ve tek başına uygulama). Wine, hesap, lisans anahtarı ya da internet gerekmez.

*Nefes is a native Linux vocal chain (VST3 + standalone) with built-in autotune, ten styles and text requests in Turkish
or English. Free software under the AGPL-3.0-or-later.*

![Nefes arayüzü](docs/nefes.png)

> Sürüm 0.2. Ses kalitesi yapay seslerle ölçüldü, gerçek vokallerle henüz denenmedi.

## Windows'ta kurulum (FL Studio)

1. [Nefes-0.2-Windows.zip](https://github.com/SedatKamac/nefes/releases/latest) dosyasını indir ve **Tümünü ayıkla** de.
2. İçindeki `Nefes.vst3` klasörünü olduğu gibi `C:\Program Files\Common Files\VST3` içine kopyala.
3. FL Studio'da **Options > Manage plugins > Find installed plugins** ile tarat.
4. Mikserde vokal kanalındaki boş bir **Slot**'a **Nefes**'i ekle.

64 bit Windows gerekir. Plugin imzalı değildir, bu yüzden Windows uyarı gösterebilir.

## Hızlı başlangıç

1. DAW'da vokal kanalına **Nefes**'i ekle.
2. **Sesimi dinle**'ye bas ve normal sesinle söyle. 5 saniyelik vokalden giriş seviyesi ve gate ayarlanır.
3. Soldan bir stil seç ya da üstteki kutuya ne istediğini yaz.
4. Autotune açıksa şarkının tonunu seç. En çok fark yaratan ayar budur. Bilmiyorsan söylemeye devam et: Nefes çoğu
   melodide 20-30 saniye içinde tonu tahmin eder ve sorar, sen **Kullan** demeden değiştirmez.
5. **Parlaklık, Kompresör, Doygunluk, Delay** ve **Reverb** düğmeleriyle ince ayar yap. **Geri al** her adımı geri alır.

Nefes **Basit** görünümde açılır. Bütün ayarlar sağ üstteki **Gelişmiş** görünümündedir.

Reverb, sen söylerken kendiliğinden geri çekilir ve cümle bitince açılır (otomatik sidechain). Basit görünümde
**Söylerken reverb kısılsın** anahtarıyla kapatılır, Gelişmiş görünümde **Duck** ile ayarlanır.

Kutuya yazabileceklerinden bazıları:

| İstek | Ne olur |
|---|---|
| `bana travis scott gibi vokal yap, C# minör` | Karanlık trap yönü, ton C# minör |
| `biraz daha karanlık` | Tizler yumuşar |
| `reverbü azalt delayi artır` | İkisi ayrı ayrı değişir |
| `autotune belli olmasın` | Düzeltme yavaşlar ve doğallaşır |
| `s harfleri çok sert` | De-esser güçlenir |
| `canlı mod` | Gecikme düşer |

Sanatçı adları yalnızca bir ses yönü seçer; sanatçının gerçek ayarları değildir ve sanatçılarla bir bağlantı yoktur.
İstekler bilgisayarında, kelime tanıma ile çözülür. Yapay zekâ servisi kullanılmaz, hiçbir şey internete gönderilmez.

## Autotune

Basit görünümde tek kaydırıcı vardır: **Doğal**dan **Robotik**e. Gelişmiş görünümde:

- **Retune Speed:** 0 ms sert, robotik etki; 20-50 ms modern pop; 100 ms üstü doğal düzeltme.
- **Humanize:** uzun notalarda düzeltmeyi gevşetir, vibrato kalır.
- **Amount:** düzeltmenin gücü.
- **Ses aralığı:** Otomatik çoğu sese uyar. Aralığı seçmek Live modunda gecikmeyi azaltabilir.
- **Studio / Live:** Studio miks içindir (48 kHz'de toplam yaklaşık 51 ms, DAW bunu telafi eder). Live, söylerken kendini
  duymak içindir (aralığa göre toplam 17-32 ms). Gecikme rahatsız ederse kayıtta işlenmemiş sesini dinle.

Autotune tek sesli, kuru ve temiz kayıtta en iyi sonucu verir. Çok fısıltılı bölümler düzeltilmeden kalabilir.

## Kurulum

Derlenmiş `Nefes.vst3` klasörünü `~/.vst3` içine kopyala ve DAW'da pluginleri yeniden tarat.
VST3 destekleyen bir program gerekir (Ardour, Waveform, Bitwig, REAPER gibi). LMMS 1.2 VST3 açamaz.

## Derleme

Gerekenler: C++20 derleyicisi, CMake, Ninja, JUCE 9 ve JUCE'un Linux paketleri. Testler için GoogleTest.

```bash
sudo apt install build-essential cmake ninja-build libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgtest-dev
```

```bash
git clone --branch 9.0.7 --depth 1 https://github.com/juce-framework/JUCE external/JUCE
```

```bash
cmake -S . -B build -G Ninja && cmake --build build -j1
```

`-j1` az bellekli bilgisayarlar içindir; 16 GB ve üstünde kaldırabilirsin. Sonuç `build/Nefes_artefacts/Release` içindedir.

Windows sürümü [GitHub Actions](.github/workflows/windows.yml) ile derlenir. `patches` içindeki küçük JUCE yaması, pencerenin
Wine'da (Bottles) donmasını önler.

Testler: `build/nefes_tests`. `-DNEFES_BUILD_TOOLS=ON` ile iki araç daha derlenir:

- `nefes_render render giris.wav cikis.wav "karanlık trap"` bir dosyayı pluginden geçirir.
- `nefes_hostcheck Nefes.vst3` plugini bir DAW gibi yükleyip sınar.

## Proje düzeni

| Klasör | İçerik |
|---|---|
| `src/dsp` | Ses işleme. JUCE'a bağlı değildir |
| `src/assist` | Stiller, Türkçe ve İngilizce istekler |
| `src/plugin` | JUCE bağlantısı ve arayüz |
| `docs/design` | Tasarım kararları, ölçümler ve bilinen sınırlar |

## Lisans

Nefes: [AGPL-3.0-or-later](LICENSE). [JUCE](https://juce.com) AGPLv3 koşullarıyla kullanılır.
Arayüzdeki yazı tipi Liberation Sans, [SIL OFL 1.1](resources/fonts/LICENSE-OFL.txt) ile dağıtılır.
VST, Steinberg Media Technologies GmbH'nin tescilli markasıdır.
