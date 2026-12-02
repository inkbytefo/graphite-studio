# Graphite Studio görev listesi

Amaç, insanın ve yerel AI ajanının aynı dosya ve düzenleme işlemlerini kullanabildiği bir görüntü editörü geliştirmek. Her özellik için veri modeli ve komut, ardından masaüstü kontrolü ve gerekiyorsa ajan arayüzü eklenir.

| Öncelik | Durum | Görev | Tamamlanma ölçütü |
| --- | --- | --- | --- |
| P0 | Tamamlandı | Ortak belge komutları | Katman özellikleri, dikdörtgen seçim, maske ve fırça düzenlemeleri çekirdekten çalışır. |
| P0 | Tamamlandı | İşlem grubu ve çakışma denetimi | Birden fazla düzenleme tek undo adımı oluşturur. Hatalı adım katmanları ve seçimi geri yükler. Eski ajan revizyonu yazamaz. |
| P0 | Tamamlandı | CLI ve yerel MCP | Bir ajan projeyi açar, katman hedefini okur, maske ve ton düzenler, önizler, kaydeder ve PNG üretir. |
| P0 | Tamamlandı | Güvenli dışa aktarma ve test | Yazma başarısızsa önceki çıktı korunur. GUI, CLI ve MCP aynı piksel çıktısını verir. |
| P1 | Sırada | Yerel canlı editör bağlantısı | Ajan açık masaüstü belgesine bağlanır. UI üzerinde ajan işlemi görülebilir ve kullanıcı tarafından geri alınabilir. |
| P0 | Tamamlandı | Taslak önizleme | Ajan PNG taslağı üretir ve değişiklikleri geri alır. Uygulama tekrar çağrıldığında aynı revizyon gerekir. |
| P1 | Sırada | Masaüstünde ajan onayı | Kullanıcı masaüstünde önce/sonra görür ve ajan değişikliğini onaylar. |
| P1 | Sırada | Kaydetme ve performans | Otomatik kurtarma, 4K/8 katman performans ölçümü, Windows dosya akışı ve paket sınamaları tamamlanır. |
| P1 | Kısmen | Ton araçları | Maskeli Levels, masaüstü ve ajan üzerinden çalışıyor. Histogram, Curves ve Black & White sırada. |
| P1 | Sırada | Katman organizasyonu | Grup, çoklu seçim, clipping mask ve iç içe grup kompoziti GSP turunda korunur. |
| P1 | Sırada | Seçim ve baskı | Renk aralığı, serbest seçim, feather, fiziksel baskı boyutu ve PPI uygulanır. |
| P2 | Planlandı | Dönüşüm ve biçimler | Tahribatsız crop/rotate/scale, metin ve vektör, katmanlı PSD importu, ICC ve 16 bit. |
| P2 | Planlandı | Rötuş | Ayrı rötuş katmanına Clone Stamp ve Healing, ardından içeriğe duyarlı işlemler. |

## Doğrulama ve 4K başlangıç ölçümü

- Linux Release ve Debug derlemeleri, çekirdek ve OpenGL testleri ve JSONL/MCP sınamaları.
- Aynı 180 × 120 görüntüye masaüstü ve CLI üzerinden Levels ve dikdörtgen maske uygulandı. PNG dosyaları byte düzeyinde eşleşti. Pikseller yalnızca maske içinde değişti.
- 3840 × 2160, 8 tam tuval RGBA katman ve 6 küçük fırça darbesi. Linux Mesa yazılım renderında medyan komut süresi **1,6 ms**, 256 px kompozit önizleme yanıtı **203,4 ms**, tepe süreç RSS **927,6 MiB**. Önizleme tam tuvali işliyor ve GPU geri okuması içeriyor. RTX 3060 gecikmesi ve VRAM ayrı ölçülecek.
