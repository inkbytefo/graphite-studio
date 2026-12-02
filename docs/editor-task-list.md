# Graphite Studio görev listesi

Amaç, insanın ve yerel AI ajanının aynı dosya ve düzenleme işlemlerini kullanabildiği bir görüntü editörü geliştirmek. Her özellik için veri modeli ve komut, ardından masaüstü kontrolü ve gerekiyorsa ajan arayüzü eklenir.

| Öncelik | Durum | Görev | Tamamlanma ölçütü |
| --- | --- | --- | --- |
| P0 | Tamamlandı | Ortak belge komutları | Katman özellikleri, dikdörtgen seçim, maske ve fırça düzenlemeleri çekirdekten çalışır. |
| P0 | Tamamlandı | İşlem grubu ve çakışma denetimi | Birden fazla düzenleme tek undo adımı oluşturur. Hatalı adım katmanları ve seçimi geri yükler. Eski ajan revizyonu yazamaz. |
| P0 | Tamamlandı | CLI ve yerel MCP | Bir ajan projeyi açar, katman hedefini okur, maske ve ton düzenler, önizler, kaydeder ve PNG üretir. |
| P0 | Tamamlandı | Güvenli dışa aktarma ve test | Yazma başarısızsa önceki çıktı korunur. GUI, CLI ve MCP aynı piksel çıktısını verir. |
| P1 | Tamamlandı | Yerel canlı editör bağlantısı | JSONL/MCP istemcisi açık belgeyi, revizyonu, kompoziti ve histogramı okuyabilir. |
| P0 | Tamamlandı | Taslak önizleme | Ajan PNG taslağı üretir ve değişiklikleri geri alır. Uygulama tekrar çağrıldığında aynı revizyon gerekir. |
| P1 | Tamamlandı | Masaüstünde ajan onayı | Önce/sonra gösteriliyor. Onay tek undo adımı oluşturuyor. Katman, seçim veya sekme değişirse öneri eskir. |
| P1 | Tamamlandı | Otomatik kurtarma | Değişen belgelerden atomik GSP kopyaları alınır. Yeniden açılışta kullanıcı kopyayı ayrı belge olarak açabilir. |
| P1 | Kısmen | Performans ve platform | 4K/8 katman Mesa ölçümü ve boş katman optimizasyonu tamamlandı. RTX 3060, Windows dosya akışı ve paket sınaması sırada. |
| P1 | Tamamlandı | Ton araçları | Levels, RGB ana Curves, RGB kanal karışımlı Black & White ve görünür kompozit histogramı. |
| P1 | Tamamlandı | Katman organizasyonu | Grup, çoklu seçim, clipping mask ve iç içe grup kompoziti GSP turunda korunur. |
| P1 | Tamamlandı | Seçim ve baskı | Kement, renk aralığı ve feather maskeye veya fırçaya uygulanıyor. PPI ve fiziksel boyut gösteriliyor. PNG baskı yoğunluğunu taşıyor. |
| P2 | Sırada | Dönüşüm ve biçimler | Tahribatsız crop/rotate/scale, metin ve vektör, katmanlı PSD importu, ICC ve 16 bit. |
| P2 | Planlandı | Rötuş | Ayrı rötuş katmanına Clone Stamp ve Healing, ardından içeriğe duyarlı işlemler. |

## Doğrulama ve 4K başlangıç ölçümü

- Linux Release ve Debug derlemeleri, çekirdek ve OpenGL testleri ve JSONL/MCP sınamaları.
- Aynı 180 × 120 görüntüye masaüstü ve CLI üzerinden Levels ve dikdörtgen maske uygulandı. PNG dosyaları byte düzeyinde eşleşti. Pikseller yalnızca maske içinde değişti.
- 3840 × 2160, 8 tam tuval RGBA katman ve 6 küçük fırça darbesi. Linux Mesa yazılım renderında medyan komut süresi **1,6 ms**, 256 px kompozit önizleme yanıtı **203,4 ms**, tepe süreç RSS **927,6 MiB**. Önceki sürümde önizleme tam tuvali GPU’dan geri okudu. RTX 3060 gecikmesi ve VRAM ayrı ölçülecek.

- Aynı Mesa senaryosu son sürümde medyan **79,2 ms** önizleme ve **705,1 MiB** tepe RSS ölçtü. Sekiz katmanın altısı tamamen şeffaftı. Editör boş katman geçişlerini atlıyor ve küçük önizlemeyi GPU’da ölçekliyor. Sonuç bu iş yüküne aittir.

## Canlı editör doğrulaması

- Testler, doğrudan ajan yazımının reddedilmesini, taslağın katmanları korumasını, değişen seçimle önerinin geçersiz kalmasını, onayı, reddi ve tek adımda geri almayı kapsar.
- Linux masaüstünde canlı bir ajan önerisi ekranda onaylandı ve Ctrl+Z ile geri alındı. Ayrı bir çalıştırmada süreç sonlandırıldı ve kaydedilmemiş iki katmanlı proje yeniden açılışta kurtarıldı.
- GSP turu Curves noktalarını, Black & White ağırlıklarını ve PPI değerini korur. PNG için 300 PPI fiziksel yoğunluk alanı doğrulandı.


## Katman organizasyonu doğrulaması

- GSP v5 iç içe grubu, aktif katmanı, çoklu seçimi, kırpmayı ve PPI değerini yeniden açar. Döngü oluşturan grup taşıması reddedilir.
- OpenGL testi yarı saydam tabanın alfa kapsamını, grup maskesini ve opaklığını piksel düzeyinde doğrular. Ajan testi grup işlemlerini, hatalı işlemin tüm adımları geri almasını ve undo davranışını kapsar.
- Kırpılmış katman geçerli bir taban olmadan görünmez. Gruplar kendi kompozitlerini oluşturur. Grubu çözmek grup seviyesindeki maskeyi ve opaklığı kaldırır. Dolu gruplar, grup çözülmeden silinemez veya çoğaltılamaz. Grup ve kırpma içeren belgelerde birleştirme için ayrıca destek gerekir.
