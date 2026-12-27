# SES+ (VOLUME+)

Windows 10 ve 11 için çok sade, reklamsız, açık kaynaklı bir ses düğmesi programı.
Klavyendeki düğmeyi (knob) çevir ya da istediğin tuşları ata; Windows ana sesi değişsin.

[English](README.md)

| Program | Kurulum |
| --- | --- |
| ![SES+ ana ekranı](docs/main.png) | ![Kurulumun dil ekranı](docs/setup.png) |

## 19 dil desteği

Hem program hem kurulum şu dillerde:

<table>
<tr>
<td><img src="bayrak/en.png" width="24" alt=""> English</td>
<td><img src="bayrak/tr.png" width="24" alt=""> Türkçe</td>
<td><img src="bayrak/de.png" width="24" alt=""> Deutsch</td>
<td><img src="bayrak/it.png" width="24" alt=""> Italiano</td>
</tr>
<tr>
<td><img src="bayrak/nl.png" width="24" alt=""> Nederlands</td>
<td><img src="bayrak/sv.png" width="24" alt=""> Svenska</td>
<td><img src="bayrak/no.png" width="24" alt=""> Norsk</td>
<td><img src="bayrak/da.png" width="24" alt=""> Dansk</td>
</tr>
<tr>
<td><img src="bayrak/fi.png" width="24" alt=""> Suomi</td>
<td><img src="bayrak/pl.png" width="24" alt=""> Polski</td>
<td><img src="bayrak/cs.png" width="24" alt=""> Čeština</td>
<td><img src="bayrak/sk.png" width="24" alt=""> Slovenčina</td>
</tr>
<tr>
<td><img src="bayrak/hu.png" width="24" alt=""> Magyar</td>
<td><img src="bayrak/ro.png" width="24" alt=""> Română</td>
<td><img src="bayrak/hr.png" width="24" alt=""> Hrvatski</td>
<td><img src="bayrak/es.png" width="24" alt=""> Español</td>
</tr>
<tr>
<td><img src="bayrak/fr.png" width="24" alt=""> Français</td>
<td><img src="bayrak/pt.png" width="24" alt=""> Português</td>
<td><img src="bayrak/id.png" width="24" alt=""> Bahasa Indonesia</td>
</tr>
</table>

Bir çeviride hata görürsen lütfen bir issue aç.

## Özellikler

- Yalnızca Windows ana sesini %1, %5 ya da %10 kademeyle değiştirir
- Klavye knob'u ya da atadığın herhangi bir tuşla çalışır
- Knob tıklaması: sessize alma veya oynat/duraklat
- Konumu seçilebilen kare ekran göstergesi
- 19 dil; kendi çevirini de ekleyebilirsin
- Koyu ve açık tema, yuvarlak ya da köşeli görünüm, özel yazı tipi
- Reklam yok, veri toplama yok, internet bağlantısı yok

## İndir

Son sürümü [Releases](../../releases/latest) sayfasından al.

- **Kurulum**: programı kurar, Windows ile başlatır ve kaldırma programını ekler.
- **Taşınabilir zip**: istediğin yere çıkart, `SES+.exe` dosyasını çalıştır. Diğer her şey `Build` klasöründe durur.

Dosyalar imzalı olmadığı için Windows "bilinmeyen yayıncı" uyarısı gösterebilir.

## İzinler

- Atadığın ses tuşlarını yakalamak için klavye kancası kullanılır. Basılan tuşlar kaydedilmez, bir yere gönderilmez.
- "Windows ile başlat", programı yönetici olarak çalıştıran bir zamanlanmış görev oluşturur.
  Programı yalnızca yöneticinin değiştirebildiği bir klasörde tut (örneğin `Program Files`).

## Kaynaktan derleme

mingw-w64 ve Python 3 kurulu bir Linux'ta:

```sh
sh derle.sh                  # SES+.exe
cd kurulum && sh derle.sh    # Setup SES+.exe ve Uninstall SES+.exe
```

## Çeviri eklemek

`example.ini` dosyasını `Build/Translate` içine kopyala, kendi dilini yaz ve programı yeniden başlat.

## Lisans

[MIT](LICENSE). GitHub simgesi Octicons'tandır: [OCTICONS-LICENSE.txt](OCTICONS-LICENSE.txt).
