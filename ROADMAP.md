# Graphite Studio yol haritası

2 Aralık 2026 · Doğrulanan geliştirme dalı: `work/phase-a-silent-orbit`. [Yayın ve devam akışı](docs/development-handoff.md) · [Faz A kabul kaydı](docs/phase-a-validation.md).

Graphite Studio, katmanlı 2D düzenleme, fotoğraf rötuşu ve baskı hazırlığı için yerel bir masaüstü editörü. Çalışma alanı sıcak grafit tonlarını, bağlamsal araç kontrollerini ve tuval odağını kullanıyor. Kullanıcı ve AI ajanı aynı belge modelini, işlem geçmişini ve kompozit motorunu paylaşıyor.

## Bugün çalışanlar

- Belge sekmeleri, dock panelleri, komut araması, tuval odağı ve bağlamsal araç seçenekleri.
- Fırça, silgi, damlalık, dikdörtgen seçim, kement, renk aralığı ve feather.
- Katman grupları, çoklu seçim, dolu grup kopyalama ve silme, toplu taşıma, kırpma maskeleri ve iç içe grup kompoziti.
- Brightness/Contrast, Levels, ana RGB Curves, RGB ağırlıklı Black & White ve kompozit histogramı.
- Tahribatsız tuval kırpma ve önizlemeli raster katman dönüşümü; kaynak piksel ve maskeler korunur.
- Geri alma ve yineleme, otomatik kurtarma, GSP v1–v8 okuma, fiziksel baskı boyutu ve PNG yoğunluk bilgisi.
- Yerel JSONL/MCP ile belge düzenleme ve önizleme. Canlı oturumda ajan önerisi, masaüstünde önce/sonra inceleme ve onay.

## Geliştirme sırası

| Aşama | Teslim | Çıkış ölçütü |
| --- | --- | --- |
| **A · Düzenleme temeli** | Tahribatsız tuval kırpma ve katman dönüşümü, dolu grup işlemleri, seçim bileştirme, kanal eğrileri, fırça ve tablet iyileştirmeleri | Kırpılan alan geri getirilebilir. Dönüşüm ve grup işlemleri tek adımda geri alınır. Aynı belge GUI ve ajan üzerinden düzenlendiğinde aynı sonucu verir. |
| **B · Üretim araçları** | Clone Stamp ve Healing, gelişmiş maske kenarı, düzenlenebilir metin ve vektör, hizalama, varlık panosu, filtreler, eylemler ve ajan taslaklarının A/B karşılaştırması | Rötuş ayrı katmanda kalır. Metin, yollar ve filtre parametreleri proje yeniden açıldığında düzenlenebilir. Onaylanan ajan taslağı tek geri alma adımıdır. |
| **C · Dosya, baskı ve sürüm** | ICC, 16 bit raster hattı, katmanlı PSD içe ve dışa aktarma, çıktı önayarları, stencil çalışma alanı ve Windows paketi | Profil ve bit derinliği kalibrasyon dosyalarıyla ölçülür. PSD destek tablosu test dosyalarıyla doğrulanır. Stencil 1:1 baskı ölçüsünde doğrulanır. Windows ve RTX 3060 sonuçları kaydedilir. |
| **D · Akıllı iş akışları** | Nesne seçimi, yerel kaldırma, maske tabanlı üretken düzenleme, varyantlar, büyütme ve yeniden kadraj | Üretilen sonuç ayrı katman olarak incelenir. Sağlayıcı, veri aktarımı ve işlemin durumu kullanıcıya görünür. |

Ajan sözleşmesi, erişilebilirlik, performans ve CI her aşamada ilerler. Windows paketleme ve RTX ölçümü A aşamasında başlar. Sürüm numaraları ve teslim tarihleri, kabul ölçütleri doğrulandıktan sonra belirlenir.

## İnsan ve ajan için ortak beklenti

- Belgeyi değiştiren her desteklenen işlem, GUI ve ajan arayüzünde aynı çekirdek komuta ulaşır. Komutun parametreleri, hedefi, önkoşulları ve hata sonucu keşfedilebilir olmalıdır.
- Kullanıcı bir aracı klavyeyle bulup çalıştırabilmeli, odağı ve işlem durumunu görebilmeli, sonucu klavye ile onaylayabilmelidir. Masaüstü otomasyonu için semantik kontrol adları ve ekran okuyucu denemeleri sürüm ölçütlerine girer.
- Ajan belgeyi ve kapsamı inceleyebilmeli, parametreli taslak hazırlayabilmeli ve revizyon çatışmasını anlayabilmelidir. Canlı belgeye yazma masaüstü onayıyla uygulanır. Bağımsız oturumun desteklediği kaydetme ve dışa aktarma araçları ayrıca doğrulanır.
- Uzun işlemlerin ilerleme ve iptal durumu iki arayüzde de görünür. İptal, hata ve geçersiz revizyon yarım bir düzenleme ya da çıktı bırakmamalıdır.

## Ürün referansları

| Referans | Graphite Studio için karşılığı |
| --- | --- |
| ArmorPaint 1.1 | Dock düzeni, bağlamsal araç seçenekleri, varlık önizlemesi ve komut araması. [Kaynak kodu incelemesi](docs/armorpaint-1.1-editor-analysis.md) |
| Photoshop 2026 LTS, 27.11.1 | Tahribatsız kırpma, kaynak koruyan dönüşüm, maskelenebilir filtreler, rötuş katmanları ve tekrar kullanılabilir eylemler. [Adobe sürüm notları](https://helpx.adobe.com/photoshop/desktop/whats-new/photoshop-on-desktop-release-notes.html) · [Tahribatsız düzenleme](https://helpx.adobe.com/photoshop/desktop/create-manage-layers/create-layer-compositions/non-destructive-editing-techniques.html) |
| Kasım 2026 masaüstü sürümü, 28.0 | Bölünmüş önce/sonra görünümü, üretken düzenleme varyantları, büyütme ve yeniden kadraj. [Adobe yenilikleri](https://helpx.adobe.com/photoshop/desktop/whats-new/whats-new-in-adobe-photoshop-on-desktop.html) |

[Görevler, bağımlılıklar ve kabul ölçütleri](docs/editor-task-list.md) · [Mevcut CLI ve MCP kullanımı](docs/agent-editor.md) · [Editör mimarisi](docs/architecture.md) · [Sanat yönü ve tema](docs/art-direction.md)
