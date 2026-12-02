# Graphite Studio görev listesi

[Fazlar ve ürün yönü](../ROADMAP.md) · [Mevcut ajan komutları](agent-editor.md) · [Faz A test ve açık kabul kaydı](phase-a-validation.md)

**Durum anahtarı** — **Tamamlandı** kabul ölçütleri doğrulanmış iş, **Linux geçti** Linux yazılım kabulü geçti, platform/donanım koşulları ayrı; **Ertelendi** kullanıcı kararıyla sonraya bırakıldı; **Kısmi** kabulü açık iş, **Sırada** yakın teslimat, **Planlandı** bağımlılık veya kapsamı belirli iş, **Öneri** prototip ve ürün değerlendirmesi gerektiren fikir. Tamamlanmış işin kanıtı en altta. Aşama ve bağımlılık sütunları uygulama sırasını gösterir.

## A · Düzenleme temeli ve kalite

| ID | Durum | İş | Bağımlılık | Kabul ölçütü |
| --- | --- | --- | --- | --- |
| A01 | Tamamlandı | Tahribatsız tuval kırpma | — | Serbest ve sabit oranlı kırpma, normalleştirilmiş tuval başlangıcı, önizleme ve iptal. Kırpma dışı kaynak alanı tekrar görünür yapılır. GSP yeniden açılışı ve export sınırı ayrı doğrulanır. |
| A02 | Tamamlandı | Katman dönüşümü | — | Taşıma, ölçek, döndürme, yansıtma, pivot, oran kilidi ve sayısal giriş. Raster, maske ve seçim koordinatları için tutarlı eşleme. Tek onay bir undo adımı. Tekrar dönüşüm orijinal piksel kaynağından hesaplanır. |
| A03 | Tamamlandı | Dolu grup yaşam döngüsü | — | Alt ağaç kopyalama ve silme, kilitli çocukları koruma, çoklu taşıma, yeniden sıralama ve açık hedef geri bildirimi. Kopya bağımsız kimlikler alır ve grup maskesiyle kırpma zincirini korur. |
| A04 | Tamamlandı | Grup birleştirme ve kırpma zincirleri | A03 | Güvenli Merge Down, Merge Visible ve grup rasterleştirme için geçerli kombinasyonlar tanımlanır. Gizli, kilitli ve yarı saydam örneklerde piksel karşılaştırması yapılır. Grup çözülürken maske ve opaklık etkisinin nasıl ele alınacağı önizlemede görünür. |
| A05 | Tamamlandı | Seçim bileştirme | — | Ekleme, çıkarma, kesişim, ters çevirme, genişletme, daraltma, elips ve çokgen. Yarı saydam kapsam sonuçları test edilir ve seçim maskeye aktarılır. |
| A06 | Tamamlandı | Renk ve ton ayarları | — | Hue/Saturation, kanal başına Curves, RGB histogramı ve ayar önayarları. Açılan GSP aynı eğri ve kanal parametreleriyle görüntülenir. |
| A07 | Linux geçti | Fırça ve tablet | — | Basınçla boyut ve opaklık, fırça ucu, akış, aralık, çizgi yumuşatma ve önayar. Fare ve kalem iş akışları test edilir. JSONL/MCP darbelerinde basınç isteğe bağlı parametre olarak korunur. |
| A08 | Ertelendi | Windows ve RTX 3060 başlangıç ölçümü | — | Temiz Windows kurulumunda aç, kaydet, kurtar ve export. RTX 3060 ile 4K/8 katman referansı, yoğun 4K/8K dosyalarda fırça gecikmesi, CPU/GPU bellek tepesi ve önizleme gecikmesi ölçülür. |
| A09 | Linux geçti | Büyük belge ve arka plan işleri | A08 | Karolar, sınırlı GPU geçici tamponları ve asenkron önizleme prototipi ölçülür. Kaydetme ve export için ilerleme ve iptal. Kaynak sınırı aşılırsa belge verisi korunur ve hata görünür olur. |
| A10 | Kısmi | Tekrarlanabilir kalite hattı | — | Linux ve Windows derleme, çekirdek, kompozit ve ajan protokol testleri CI içinde çalışır. Görsel fixture'lar, bozuk dosya testleri ve kesilen kayıttan kurtarma yayın sürecine girer. |
| A11 | Linux geçti | Erişilebilir masaüstü | — | Klavye ile ana düzenleme akışları, görünür odak, ölçekleme, kısayol değiştirme ve mevcut masaüstü yığınına uygun semantik kontrol adları. Windows ve Linux ekran okuyucu doğrulaması ayrı kaydedilir. |
| A12 | Tamamlandı | İnsan ve ajan komut uyumu | — | GUI, bağımsız JSONL/MCP ve canlı oturum kapsam tablosu. Sürümlü şemalar, hata kodu, hedef kimliği ve tuval koordinatları belgelenir. Komut keşfi, önizleme, doğrulama, canlı onay ve revizyon çakışması test edilir. |

## B · Üretim araçları

| ID | Durum | İş | Bağımlılık | Kabul ölçütü |
| --- | --- | --- | --- | --- |
| B01 | Planlandı | Clone Stamp | A07 | Kaynak noktası, hizalı örnekleme, etkin katman veya görünür kompozit örneklemesi ve ayrı rötuş katmanı. Şeffaflık ile kaynak-hedef ofseti test edilir. |
| B02 | Planlandı | Healing ve Spot Healing | B01 | Doku taşınırken hedef tonunun korunması, fırça kapsamı ve seçim sınırı. Kaynak ve çıktı ayrı katmanlarda incelenebilir. |
| B03 | Planlandı | Maske kenarı ve kanallar | A05 | Maske yoğunluğu ve feather, saç gibi ince kenarlar için iyileştirme, maske üst bindirmesi, alfa kanalına kaydetme ve tekrar seçim. |
| B04 | Planlandı | Metin ve tipografi | A02 | Düzenlenebilir metin, satır aralığı, harf aralığı, hizalama, çok satır ve font eksikliği bildirimi. Türkçe, Unicode ve sağdan sola örnek dosyalarıyla yeniden açma testi. |
| B05 | Planlandı | Vektör şekiller ve yollar | A02, A05 | Bézier yol, şekil, dolgu, kontur ve vektör maske. Düğümler ölçekleme ve yeniden açılıştan sonra düzenlenebilir. |
| B06 | Planlandı | Kaynak katmanları ve filtreler | A02, A09 | Gömülü kaynak ve daha sonra bağlantılı varlık, maskeli bulanıklaştırma ve keskinleştirme. Yığın sırası ve parametreler kaydedilir. Bağlantı kayıpsa yeniden bağlama sunulur. |
| B07 | Planlandı | Hizalama, düzen ve ölçüm | A01, A02 | Kılavuzlar, cetvel, snap, katman hizalama ve dağıtma. Seçili katmanların sınırları ve mesafeleri piksel veya fiziksel birimle okunur. |
| B08 | Planlandı | Dolgu, gradyan ve katman efektleri | A06, B05 | Düzenlenebilir gradyan durakları, solid dolgu, kontur ve gölge. Efekt parametreleri maskeler ve grup kompozitiyle doğrulanır. |
| B09 | Planlandı | Ayarlanabilir çalışma alanı ve varlık panosu | A11 | Fotoğraf, çizim ve baskı düzenleri. Fırça, renk, gradyan ve referans görseli önizleme ve arama ile bulunur. |
| B10 | Planlandı | Eylemler ve toplu iş | A12, A09 | Düzenleme komutlarından eylem kaydetme, parametreli yeniden yürütme ve dosya listesi üzerinde toplu kullanım. Ajan ve kullanıcı aynı eylem tanımını çalıştırabilir. |
| B11 | Planlandı | Tuvalde karşılaştırma ve ajan taslakları | A12 | Önce/sonra sürgüsü ve ortak pan/zoom. Ajan aynı belge revizyonu için iki taslak sunar. Kullanıcı tuvalde Orijinal, A ve B arasında geçiş yapar. Seçilen taslak onayla tek undo adımı olarak uygulanır. Ret veya revizyon değişikliği belgeyi korur. |
| B12 | Öneri | Artboard, tekrar kullanılabilir şablon ve export dilimleri | B05, B07, C04 | Tek projeden farklı ölçülerde çıktı. Alan, dosya adı ve önayar eşleşmesi önizlenir. |

## C · Dosya, baskı ve sürüm

| ID | Durum | İş | Bağımlılık | Kabul ölçütü |
| --- | --- | --- | --- | --- |
| C01 | Planlandı | ICC ve renk yönetimi | — | Gömülü profili oku, ata ve dönüştür. Monitör önizlemesi ve export profili kalibrasyon dosyalarıyla kontrol edilir. Profil atama ve dönüşüm ayrı komutlardır. |
| C02 | Planlandı | 16 bit çalışma baştan sona | C01, A09 | İçe aktarma, GSP, fırça, maske, kompozit ve export arasında 16 bit veriyi koru. Kanallar ile GPU ve CPU bellek kullanımı gradyan ve stres dosyalarıyla ölçülür. |
| C03 | Planlandı | Katmanlı PSD okuma ve yazma | A04, C01 | Önce raster, grup, maske ve yaygın karışım modlarını içe aktar. İkinci aşamada katmanlı çıktı ve bağımsız uygulama karşılaştırması. 16 bit PSD için C02 gerekir. Desteklenmeyen yapı için uyarı ve destek tablosu bulunur. |
| C04 | Planlandı | Üretim exportu | A01, C01 | PNG/JPEG/TIFF ve kullanım ölçümlerine göre WebP. Ad, boyut, ICC, alfa ve PPI önayarları. Birden çok çıktı ve mevcut dosya davranışı açıkça kontrol edilir. |
| C05 | Planlandı | Baskı görünümü | C01, C04 | Profil bazlı soft proof, gamut uyarısı, mm/cm/inç, baskı ölçeği, kenar payı ve PDF baskı çıktısı. Ölçülü test sayfası başka bir görüntüleyicide doğrulanır. |
| C06 | Planlandı | Yayın paketleri ve platform doğrulaması | A08, A10 | Windows kurucu ve temiz kaldırma, Linux dağıtım paketi, sürüm notları. Kısayol, yüksek DPI, tablet ve temiz kurulum testleri raporlanır. macOS uygulanabilirliği ayrı değerlendirilir. |
| C07 | Öneri | PSB, büyük katmanlı belge ve ek formatlar | A09, C03 | Düzenlenebilir destek düzeyi, bellek ölçümü ve tanınmayan veri bloklarının raporlanması. RAW içe aktarma için ayrı kapsam değerlendirilir. |
| C08 | Planlandı | Dövme stencil çalışma alanı | B08, C05 | Açılır şablon referans, çizgi ve baskı katmanlarıyla gelir. Siyah-beyaz eşik ve çizgi kalınlığı baskı katmanında önizlenir. A4 çıktı 1:1 fiziksel ölçüde test edilir. Büyük tasarımlar hizalama işaretleriyle sayfalara bölünür. Kaynak çalışma ve baskı varyantı bağımsız saklanır. |

## D · Görüntü zekâsı ve ileri işler

| ID | Durum | İş | Bağımlılık | Kabul ölçütü |
| --- | --- | --- | --- | --- |
| D01 | Planlandı | Nesne, konu ve arka plan seçimi | A05, B03 | Model bir düzenlenebilir maske önerir. Kullanıcı fırçayla düzeltebilir, ajan maskeyi inceleyebilir. İnce kenar ve şeffaflık testleri bulunur. |
| D02 | Planlandı | İçeriğe duyarlı kaldırma | B02, D01 | Seçilen alan ayrı rötuş katmanında doldurulur. Alan, önizleme ve iptal akışları desteklenir. Gölge ve yansıma örnekleri kabul veri setine girer. |
| D03 | Öneri | Maske tabanlı üretken dolgu ve genişletme | A12, B11, D01 | Yerel veya açıkça seçilmiş sağlayıcı. Maske ve referans varlık için kapsam görünür. Kullanıcı varyantları önizler ve onaylayınca seçilen sonuç katman olur. |
| D04 | Öneri | Akıllı büyütme, yeniden kadraj ve yeniden ışıklandırma | A01, A09, D03 | Sonuç öncesi/sonrası, çıktı çözünürlüğü ve değiştirilen alanlar karşılaştırılır. Orijinal kaynak ile sonuç ayrı saklanır. |
| D05 | Öneri | Tekrar kullanılabilir filtre grafiği ve eklentiler | A12, B06 | Sürümlü filtre sözleşmesi ve sınırlı eklenti prototipi. Aynı preset ve girişle desteklenen işlemlerin sonucu tekrar üretilebilir olmalıdır. |

## Teslim ve ajan kabul ölçütleri

| Konu | Doğrulama |
| --- | --- |
| Ortak komut | Aynı örnek belge, aynı parametreler ve aynı kapsam ile GUI, JSONL ve MCP yolundan çalıştırılır. Belge özellikleri kıyaslanır. GPU işlemlerinde belirlenmiş piksel toleransı kullanılır. |
| Şema ve keşif | Her yeni işlemde kararlı komut kimliği, varsayılanlar, birimler, kapsam, limit ve hata örneği belgelenir. Ajan etkin belgeyi, seçili katmanları, maskeyi ve desteklenen işlemleri okuyabilir. |
| Onay, geri alma ve hata | Canlı ajan taslağında önce/sonra ve değişiklik kapsamı görünür. Onay tek undo kaydı ekler. Reddetme, iptal, geçersiz parametre ve revizyon çakışmasında belge değişmez. |
| Uzun iş ve toplu otomasyon | İlerleme, iptal, sonuç, kısmi başarı ve dosya hatası yapılandırılmış biçimde döner. Kesilen kayıt önceki dosyayı korur. Dış servis kullanımı, gönderilecek içerik ve kapsam çalıştırmadan önce kullanıcıya gösterilir. |
| Masaüstü erişimi | Komut araması, klavye, odak, sayısal giriş, hata görünürlüğü ve semantik etiketler üzerinden aynı iş tamamlanabilir. |
| Sürüm kanıtı | Eski GSP örnekleri, yeni kayıt gidiş dönüşü, PNG kompozit örneği ve ilgili platform koşusu linklenir. Ölçüm raporu donanım, sürüm, belge ve senaryoyu içerir. |

## Doğrulama ve 4K başlangıç ölçümü

- Linux Release ve Debug derlemeleri, çekirdek ve OpenGL testleri ve JSONL/MCP sınamaları.
- Aynı 180 × 120 görüntüye masaüstü ve CLI üzerinden Levels ve dikdörtgen maske uygulandı. PNG dosyaları byte düzeyinde eşleşti. Pikseller yalnızca maske içinde değişti.
- 3840 × 2160, 8 tam tuval RGBA katman ve 6 küçük fırça darbesi. Linux Mesa yazılım renderında medyan komut süresi **1,6 ms**, 256 px kompozit önizleme yanıtı **203,4 ms**, tepe süreç RSS **927,6 MiB**. Önceki sürümde önizleme tam tuvali GPU’dan geri okudu. RTX 3060 gecikmesi ve VRAM ayrı ölçülecek.

- Boş katman optimizasyonu ve GPU önizleme ölçeklemesinden sonra aynı Mesa senaryosu medyan **79,2 ms** önizleme ve **705,1 MiB** tepe RSS ölçtü. Sekiz katmanın altısı tamamen şeffaftı. Editör boş katman geçişlerini atlıyor ve küçük önizlemeyi GPU’da ölçekliyor. Sonuç bu iş yüküne aittir.

## Canlı editör doğrulaması

- Testler, doğrudan ajan yazımının reddedilmesini, taslağın katmanları korumasını, değişen seçimle önerinin geçersiz kalmasını, onayı, reddi ve tek adımda geri almayı kapsar.
- Linux masaüstünde canlı bir ajan önerisi ekranda onaylandı ve Ctrl+Z ile geri alındı. Ayrı bir çalıştırmada süreç sonlandırıldı ve kaydedilmemiş iki katmanlı proje yeniden açılışta kurtarıldı.
- GSP turu Curves noktalarını, Black & White ağırlıklarını ve PPI değerini korur. PNG için 300 PPI fiziksel yoğunluk alanı doğrulandı.

## Katman organizasyonu doğrulaması

- GSP v5 iç içe grubu, aktif katmanı, çoklu seçimi, kırpmayı ve PPI değerini yeniden açar. Döngü oluşturan grup taşıması reddedilir.
- OpenGL testi yarı saydam tabanın alfa kapsamını, grup maskesini ve opaklığını piksel düzeyinde doğrular. Ajan testi grup işlemlerini, hatalı işlemin tüm adımları geri almasını ve undo davranışını kapsar.
- Kırpılmış katman geçerli bir taban olmadan görünmez. Gruplar kendi kompozitlerini oluşturur. Grubu çözmek grup seviyesindeki maskeyi ve opaklığı kaldırır. Dolu gruplar, alt ağaç korunarak kopyalanabilir ya da güvenli koşullarda silinebilir. Grup ve kırpma içeren belgelerde birleştirme A04 kapsamındadır.

## A01 · Tahribatsız kırpma doğrulaması

- Linux Release + Mesa yazılım OpenGL: çekirdek, piksel/kompozit ve ajan protokolü test grupları geçti. Testler gizli kaynak piksellerini, GSP v6 turunu, PNG sınırını ve canlı öneride bağımsız önce/sonra oranını doğrular.
- Masaüstü GUI: komut aramasından önizleme açıldı ve Esc ile iptal edildi. Sürükle ve uygula ile 200 × 120 px belge 81 × 50 px olarak dışa aktarıldı. Geri alma ve Reveal source canvas kaynak boyutuna döndü.

## A02 · Katman dönüşümü doğrulaması

- Linux Release + Mesa yazılım OpenGL: çekirdek, kompozit ve ajan protokolü test grupları geçti. GSP v7 turunda özgün veri, kırpma ve affine parametreleri korundu. Asimetrik örnekte 90° dönüşüm, fırça ve maske hizası GPU üzerinde doğrulandı.
- Masaüstü GUI: Ctrl+T ile merkez pivot seçildi; yatay yansıma önizlemesi, Esc ile iptal, uygulama ve tek adımda geri alma görüntü pikselleriyle karşılaştırıldı. 850 × 550 pencerede kırpma ve dönüşüm girişleri ile uygulama/iptal eylemleri görünür.
- Windows, fiziksel GPU ve yüksek DPI ayrıca doğrulanmadı.

## A03 · Dolu grup yaşam döngüsü doğrulaması

- Linux Release ve Mesa yazılım OpenGL: çekirdek, OpenGL ve ajan protokolü test gruplarının üçü de geçti. Genişletilmiş JSONL/MCP GPU doğrulaması da geçti.
- Masaüstünde maskeli bir grup kopyalandı, silindi ve tek adımda geri alındı. Ctrl ile seçilen taban ve kırpılmış katman Alt-sürükleme ile başka gruba birlikte taşındı. Her durumun GSP kaydı yeniden açılarak çocuk sırası, maske ve kırpma ilişkisi kontrol edildi.
- Testler kilitli çocuk, döngü, katman sayısı, yuvalama sınırı, son katman ve kırpma zinciri korumasını; ayrıca izole grup kopyasının GPU piksel eşitliğini kapsar. Windows, RTX 3060 ve yüksek DPI bu koşuda doğrulanmadı.
