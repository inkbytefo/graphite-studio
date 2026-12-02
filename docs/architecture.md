# Graphite Studio editör mimarisi

`core::Application` GLFW penceresini ve BGFX/ImGui yaşam döngüsünü yönetir. `gui::Workspace` belge sekmelerini, menüleri, komut aramasını, panel yerleşimini ve dosya diyaloglarını yönetir. `gui::CanvasView` piksel koordinatlarını, kamera görünümünü ve tuval hareketlerini işler. Çekirdek belge ve düzenleme testleri BGFX cihazı kurmadan çalışır; masaüstü ve ajan aynı kompozitör ve GPU kaynak sahipliğini kullanır.

```mermaid
flowchart TD
    W["Çalışma alanı"] --> C["Komutlar"]
    W --> V["Tuval görünümü"]
    C --> D["Belge"]
    V --> B["Fırça ve seçim"]
    B --> D
    D --> H["Katman geçmişi"]
    D --> G["BGFX kompozit"]
    G --> V
    G --> E["Görüntü exportu"]
```

- `Document` tuval ölçüsünü, katman yığınını, geçici seçimi, kayıt yolunu ve geçmiş revizyonunu tutar. Sekme değiştirildiğinde her belgenin zoom ve pan durumu saklanır.
- `LayerStack` katmanları alttan üste sıralar. Kalıcı oturum kimliği panel yeniden sıralaması ve geçmişten geri dönüşte katmanı bulur. Seçili katman ve piksel/maske hedefi belgeye aittir.
- `Raster` CPU piksellerini ve gerektiğinde oluşturulan BGFX kaynak dokusunu tutar. GPU’ya değiştirilmiş alanı yükler. Geçmiş için 64 × 64 değişmez piksel bloklarını paylaşır.
- `HistoryManager` değişmeyen rasterleri ve blokları tekrar kullanır. Her belge 50 durum ve 256 MiB blok depolama ile sınırlanır. Tek durumda katmanlar için de 256 MiB ham raster sınırı vardır. Devam eden fare sürüklemelerini fırça veya özellik işlemi bitince tek geçmiş kaydı temsil eder.
- `Compositor` görünür katmanları maske, ofset, opaklık ve karışım durumuna göre iki BGFX render hedefi arasında işler. Belge revizyonu değişene kadar son kompoziti kullanır. Dışa aktarma en güncel revizyonu işler.
- Menüler ve panel düğmeleri belgeyi yapısal olarak değiştiren komutları bir sonraki kareye kuyruklar. Böylece ImGui’nin çizeceği minyatür veya tuval dokusu aynı kare içinde yok edilmez.

## Proje biçimi

`.gsp` v1, `GRAPHITE` imzası ve 32 bit little-endian sürüm alanı ile başlar. Başlık tuval genişliğini, yüksekliğini, katman sayısını, seçili katman indeksini ve UTF-8 belge adını içerir. Her katman adı, tür, görünürlük, kilit, maske bayrağı, blend modu, opaklık, X/Y ofseti, parlaklık ve kontrast ile kaydedilir. Raster ve 8 bit maskeler ham ve satır sıralı tutulur. Güncel yazıcı gerekli en düşük GSP sürümünü seçer. v2, siyah nokta, beyaz nokta ve gamma alanlarını ekler. v3, Curves katmanında sıralı nokta çiftleri ve Black & White katmanında RGB ağırlıklarını taşır. v4, belge adından sonra PPI alanını ekler. v5, başlıkta sıralı katman çoklu seçimini, katman kayıtlarında grup üstü indeksini ve kırpma bayrağını taşır. Okuyucu v1–v5 dosyalarını açar. Seçimin piksel kapsamı oturuma aittir, maskeye çevrildiğinde dosyaya yazılır. Sonradan devam eden fırça hareketleri, seçim ve geçmiş oturuma aittir.

Kaydetme geçici dosyayı hedefle aynı dizin ağacında tamamlar ve dosya kapatıldıktan sonra hedefi değiştirir. Başarılı kayıt, belge revizyonunu kaydedildi olarak işaretler. Okuyucu dosya sürümünü, boyut sınırlarını, sıra ve özellik alanlarını doğrular. Yüklenen belge başarılı doğrulamanın ardından çalışma alanına eklenir.

[ArmorPaint 1.1 kaynak incelemesi](armorpaint-1.1-editor-analysis.md)

## Ajan oturumu

Masaüstü, CLI ve MCP ortak belge, katman, maske ve fırça fonksiyonlarını kullanır. Ajan oturumu bir düzenleme grubunu tek undo girdisine toplar ve hazırlanan belgenin revizyonunu kontrol eder. Önizleme PNG ürettikten sonra değişiklikleri geri alır. [CLI ve MCP kullanımı](agent-editor.md)

## Kurtarma

Masaüstü, hareket bittikten sonra değişmiş belgeler için yaklaşık 20 saniyelik aralıkla bir GSP kopyası yazar. Kopyanın yazılması asıl belgeyi kaydedildi olarak işaretlemez. Kaydı bitirmek veya belgeyi bilinçli olarak kapatmak oturumun kendi kopyasını kaldırır. Yeniden başlatıldığında **Recover documents** geçerli anlık görüntüleri kaydedilmemiş bağımsız kopya olarak açar.
