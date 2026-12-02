# Faz A kabul ve devir kaydı

Geliştirme dalı: [work/phase-a-silent-orbit](https://github.com/inkbytefo/graphite-studio/tree/work/phase-a-silent-orbit). Bu kayıt, yazılım sınamasını platform ve fiziksel donanım kabulünden ayrı tutar. Ana dal birleştirilmedi. **Faz A kapatıldı:** yerel Linux kabulü tamamlandı; GitHub Actions ve belirtilen donanım kabulü ertelendi.

| İş | Doğrulanan | Açık kabul |
| --- | --- | --- |
| A01–A03 | Kırpma, raster dönüşümü, dolu grup yaşam döngüsü. Linux GUI ve GSP, OpenGL, JSONL/MCP. | Önceki teslim; ayrıntı [görev listesinde](editor-task-list.md). |
| A04 | Güvenli Merge Down / Visible, grup rasterleştirme, kırpma sınırı ve kilit koruması. OpenGL piksel karşılaştırması, görsel ungroup önizleme/iptal. | Desteklenmeyen bileşimler açık gerekçeyle reddedilir. |
| A05 | Birleşim/çıkarma/kesişim/ters çevirme, büyütme/daraltma, elips ve çokgen; yarı saydam seçim maskeye taşınır. Masaüstünde elips ve çokgen PNG alfa örneği. | — |
| A06 | Hue/Saturation, RGB kanal eğrileri ve histogram, önayar, GSP v8 ve eski GSP. Masaüstü Desaturate / undo ve OpenGL piksel karşılaştırması. | — |
| A07 | Fırça ucu, aralık, akış, yumuşatma, önayar, basınçla boyut/opaklık. Linux fare+undo, otomatik JSONL/MCP basınç tekrar oynatımı; Windows Ink ve XInput2 yolları derlendi; üretim XInput2 adaptörü basınç aralığı, stale/focus, pen/hover/tuş ve piksel etkisi testlerini geçti. [Linux tablet kanıtı](linux-tablet-validation.md). | Fiziksel kalemle Windows Ink / XInput2 doğrulaması. Wayland için yerel basınç yolu yok. |
| A08 | Tekrarlanabilir 4K/8 katman ve 8K ölçümleri Linux Mesa üzerinde; Windows x64 çapraz derleme. | Temiz Windows GUI aç/kaydet/kurtar/export ile gerçek RTX 3060 gecikme, RAM ve VRAM ölçümü. [Prosedür](windows-rtx-benchmark.md). |
| A09 | Karolu GPU kompoziti/PBO ile tek karo referansı piksel düzeyinde eşleşti. Masaüstü 4K dışa aktarma iptali dosya bırakmadı ve arka plan kontrol noktasından kurtarma açıldı. Bağımsız JSONL/MCP kaydet/export işleri ilerleme ve iptal testinden geçti. [Detay](a09-performance.md). | RTX donanım karşılaştırması ertelendi. |
| A10 | Linux/Windows GitHub Actions tanımı, eylem lint'i, Linux Release + zorunlu OpenGL, bozuk proje ve kesilen kayıttan kurtarma testleri. | [0d4411d GitHub koşusu](https://github.com/inkbytefo/graphite-studio/actions/runs/46934500373#annotations) işleri faturalandırma kilidi nedeniyle başlatmadı. Linux ve Windows hosted kabulü ertelendi. |
| A11 | Linux AT-SPI ile gerçek kontrol ağacı, roller, ekran sınırları, odak, aktivasyon ve belge/palet akışı çalıştı. Orca 48.1 aynı oturumda Graphite olaylarını işledi ve konuşma metni üretti. Klavye ve %135 ölçek smoke geçti. | Fiziksel ses çıkışı sınanmadı; Windows UIA/NVDA ertelendi. [Prosedür](desktop-accessibility.md). |
| A12 | [Sürüm 1 sözleşmesi](editor-command-contract.md), şema/hata kodu, koordinatlar, atomik işlem ve revizyon çatışması, canlı onay/ret ve önizleme. | — |

Doğrulama sırasında Linux yazılım renderı, gerçek GPU ve Windows çalışma zamanı birbirinin yerine sayılmaz. Yerel Linux kapsamı ile GitHub Actions sunucu kabulü ayrı kaydedilir; açık sunucu kabulü veya ertelenmiş platform işleri başarı olarak sayılmaz.

## Karar: Faz A kapanışı ve ertelenen kabul

2 Aralık 2026: Linux’ta çalıştırılabilen Faz A geliştirme ve testleri şimdi tamamlanacak. Windows çalışma zamanı, Windows Ink/fiziksel kalem, RTX 3060 ölçümleri, Windows CI ve Windows UIA/NVDA kabulü ayrı turda ele alınacak. Fiziksel XInput2 cihazı bulunmadığında Linux kayıtları yazılım/adaptör kanıtı olarak kalır; gerçek kalem testi yerine geçmez. Aynı gün GitHub Actions kabulünün de ertelenmesi onaylandı; Faz A yerel doğrulamayla kapatıldı. GitHub hesabı açıldığında Faz A dalındaki Linux işini yeniden çalıştır ve sonucu ayrı kaydet. BGFX 2D çalışması yalnızca ayrı `work/bgfx-2d-rhi` dalında ilerler. Faz B bu çalışmanın kapsamında değildir ve başlatılmayacak.

## Birleşik doğrulama

Linux Release ve zorunlu Mesa OpenGL: 10/10 birleşik CTest (erişilebilirlik ayarları, çekirdek, OpenGL, proje bütünlüğü, ajan protokolü, ajan sözleşmesi, XInput2 adaptörü, kurtarma işçisi ve ajan çıktı işleri) ve ayrıca `AgentTests.py --gpu`. Birleşik masaüstünde 135% klavyeyle belge oluşturma, yeniden eşlenen kısayol, panel turu ve Save diyalogu çalıştı. Arka plan GUI kaydıyla 1024 × 768 GSP yeniden açıldı; GUI PNG çıktısı referansla piksel piksel eşleşti. Üzerine yazma ve iptal sınırları çekirdek testlerinde kontrol edildi; ayrıca gerçek 4K GUI export sırasında Esc sonrasında yayımlanmış çıktı kalmadı. Yerel AT-SPI/Orca koşusu birleşik Linux yürütülebilir dosyası ile tekrar geçti. Son birleşik ağaçtan Windows x64 editör, ajan, benchmark ve test yürütülebilirleri bağlandı; Windows üzerinde çalıştırılmadı.

### A09 önizleme ölçümü

Mesa 25.0.7 llvmpipe, hazır kompozitten 256 px okuma, senaryo başına yedi örnek. Eşzamanlı ve PBO görüntüleri her örnekte byte düzeyinde eşleşti. Sütunlar medyan ms; tek yazılım koşusudur, hızlanma garantisi ya da RTX sonucu değildir.

| Belge | Eşzamanlı okuma | PBO gönderim | PBO hazır |
| --- | --- | --- | --- |
| 4K / 8 seyrek | 1,05 | 0,62 | 0,66 |
| 4K / 8 dolu | 8,48 | 0,56 | 0,60 |
| 8K / 2 dolu | 5,30 | 1,11 | 1,18 |
