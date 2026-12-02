# Graphite Studio sanat yönü: Silent Orbit

Bu belge Graphite Studio'nun görsel sözleşmesidir. Referans, `feature/layer-organization` dalındaki `f8a1277` karşılama ekranı ve mevcut Silent Orbit illüstrasyonudur. Amaç bu görünümü korumak, ekranlar arasında aynı kuralları uygulamak ve tema değişikliklerini gözden geçirilebilir kılmaktır.

## Görsel kimlik

**Sessiz atölye.** Sıcak grafit yüzeyler, kâğıt tonunda metin, ince ayraçlar ve ölçülü metalik altın. Uygulama çerçevesi geri çekilir; kullanıcının görseli odakta kalır. Karşılama ekranı editoryal ve ferah, düzenleyici ise yoğun ve işlevseldir.

- Altın, birincil eylemi, klavye odağını veya seçimi belirtir. Her sekmeyi, aracı ve panel başlığını altına boyamayın. Hata durumu metinle belirtilir; altın bir hata rengi değildir.
- Bakır vurguyu splash'teki kâğıt yüzeye ve Silent Orbit'in kendi renklerine bırakın. İllüstrasyondaki mavi veya turuncuyu editör panellerine taşımayın.
- Düz yüzey, ince çizgi, küçük köşe yarıçapı. Neon, parlama, panel gradyanı ve dekoratif büyük gölge yok. Karşılama ekranının ferahlığını editör panellerine taşımayın.
- Temanın tuval çevresini değiştirmesi belge piksellerini, renk seçiciyi, saydamlık göstergesini veya çıktı dosyasını değiştirmemeli. Önizleme renkleri ve belge sinyalleri marka renklerinden ayrı rollerdir.

## Yüzeyler ve hiyerarşi

| Yüzey | Korunacak düzen |
| --- | --- |
| Açılış (splash) | Solda kâğıt panel, işaret ve Graphite Studio başlığı; sağda orantılı Silent Orbit. İnce bakır çizgi ve ilerleme şeridi. Mevcut bekleme yaklaşık 1,35 sn; kısa geçiş ve `Esc` ile atlama korunur. |
| Karşılama: boş | Solda **Start in Graphite** ve geniş Silent Orbit. Açıklama görselin üzerine doğrudan değil, altındaki opak koyu yüzeye oturur. Sağda **New document** tek dolu altın eylem; **Open file**, **A4 print** ve **Square** ikincildir. |
| Karşılama: son projeler | Ana alan kullanıcının son belgelerine aittir: en yeni proje büyük, diğerleri küçük kartlar. Önizlemeyi esnetmeyin, dosya adını okunur tutun. Silent Orbit sağ sütunda küçük destek görseline dönüşür. |
| Düzenleyici | Tuval en büyük ve en sakin alan. Menü, dock ve paneller grafit tonlarıyla ayrılır. Altın etkin araç, seçim sınırı ve klavye odağı içindir. Pasif ikon ve bilgi, etkin kontrollerden daha düşük ağırlıktadır. |
| Diyalog ve yeni roadmap ekranları | Adlandırılmış tema rollerini devralır. Birincil eylem, güvenli çıkış ve işlem sonucu metinle ayırt edilir. Önce/sonra ve baskı önizlemesinde görseli temaya uydurmak için renklendirmeyin. |

## Tema rolleri

Adlandırılmış renk rollerinin kaynağı [ThemeTokens.h](../apps/editor/include/gui/ThemeTokens.h): `gui::theme::Editor`, `Welcome` ve `Splash`. [Theme.cpp](../apps/editor/src/design/Theme.cpp), editör rollerini `ApplyGraphiteTheme()` üzerinden ImGui stiline bağlar; [Theme.h](../apps/editor/include/gui/Theme.h) mevcut editör çağrıları için uyumluluk adlarını sunar. Aşağıdaki swatch'lar referans commit'teki sRGB değerleridir. Ondalıklı ImGui değerlerinin 8 bit karşılıkları en yakın değere yuvarlanmıştır.

| Aile | Rol | Referans |
| --- | --- | --- |
| Editör | Tuval kuyusu (`CanvasColor`) · panel · girdi | `#1A1A17` · `#252421` · `#1A1917` |
| Editör | İnce ayraç · hover · seçili yüzey | `#3A3832` · `#413C32` · `#504433` |
| Editör | Ana metin · ikincil metin (`Muted`) · etkileşim (`Gold`) | `#E8E3D6` · `#9E998C` · `#D1B587` |
| Karşılama | Koyu altyazı zemini · kâğıt başlık · ikincil metin · ayraç | `#191714` · `#EDE0C8` · `#B1A38F` · `#504538` |
| Karşılama | Birincil dolgu · hover · active · üzerindeki metin | `#E0C291` · `#F5D6A6` · `#C9A673` · `#211A12` |
| Açılış | Kâğıt · mürekkep · ikincil mürekkep · bakır · çizgi | `#E7D7B8` · `#211D18` · `#5F4A36` · `#9B4E29` · `#A99372` |

- Yeni UI kodunda yüzey veya durum için yerel RGB sabiti açmak yerine adlandırılmış tema rolü kullanın. ImGui widget'larında stil yuvasını, özel çizimde aynı temadaki rolü kullanın. Geçici stil değişikliklerini ilgili kontrolle sınırlayın.
- Görsel benzerlik rollerin eşdeğer olduğu anlamına gelmez. Örneğin karşılama düğmesinin dolgusu, editörün altın seçim çizgisi ve splash'in bakır ilerleme şeridi ayrı kalır. Temizlik sırasında mevcut renkleri görsel gerekçesiz değiştirmeyin.
- İkon aktifi, devre dışı, odak ve hata renkleri etkileşim durumudur; maske, kompozit ve şeffaflık görseli ise belge bilgisidir. Yeni rol bu ayrımı bozmaz.

## Tipografi, yoğunluk ve erişilebilirlik

- Mevcut uygulama tabanı 15 px: Windows'ta Segoe UI, Linux'ta DejaVu Sans, bulunamadığında ImGui varsayılanı. Karşılamada 36 px ana başlık, 23 px eylem başlığı ve 20 px boş durum başlığı kullanılır. Editör panelinde kademeler küçük kalır; yeni font, harf aralığı efekti veya tümü büyük harf stilini varsayılan yapmayın.
- Editör tabanı: pencere iç boşluğu 12 × 11, kontrol dolgusu 9 × 6, öğe aralığı 8 × 7 mantıksal px. Kontrol ve sekmede 3 px, popup'ta 5 px köşe yarıçapı; dock pencereleri düz. Karşılamada birincil/ikincil ana eylemler 42 px, presetler 36 px yüksekliktedir. Yoğunluk artarken etiketi veya tıklama alanını sıkıştırmak yerine panelin ikincil içeriğini düzenleyin.
- Yeni tasarımlarda normal metin için en az **4,5:1**, büyük metin ve etkileşimi anlamak için gerekli odak/işaret için en az **3:1** kontrast hedefleyin. Referansta panel ana metni yaklaşık **12,1:1**, boş durum ikincil metni **6,6:1**, altın birincil düğme metni **10,1:1**. Bunlar seçili örneklerin renk hesabıdır; tüm ekranların erişilebilirlik sertifikası değildir. Dekoratif ayraçları tek odak veya durum göstergesi olarak kullanmayın.
- Eylemler klavyeden erişilebilir olmalı. Görünür odak, metin/ikon ve gerekli yerde durum etiketi birlikte çalışmalı; seçili, kilitli, gizli, hata ve devre dışı durumlarını yalnız renkle ayırmayın. Yalnız ikon içeren eylemlerde açıklayıcı tooltip veya görünen etiket sağlayın.
- Küçük pencerede görsel öncelikten önce işlemler erişilebilir kalmalı. `850 × 550` minimum pencere, `1440 × 900` normal pencere ve desteklenen yüksek DPI'da kontrol edin. Uzun dosya adları eylemi itmemeli; kırpılan ad için tam yol erişilebilir olmalı.

## Varlıklar ve değişiklik denetimi

- [Silent Orbit orijinali](../resources/artwork/silent-orbit-original.png) **1536 × 1024 PNG** olarak saklanır; kırpma veya yeniden sıkıştırma için üzerine yazılmaz. [Uygulama türevi](../resources/startup-study.jpg) **1200 × 800 JPEG**; splash ve karşılama aynı gömülü varlığı kullanır. Kadraj gerektiğinde orantılı kırpın, görseli esnetmeyin.
- [Kelime işareti](../resources/graphite_logo.svg), [uygulama işareti](../resources/logo2.svg) ve [ikon kataloğu](../resources/icons/catalog.inc) ayrı kaynaklardır. İkon SVG'lerini değiştirirseniz [varlık üretim aracını](../tools/render_brand_assets.py) kullanarak atlası yenileyin. Elle üretilmiş ikinci bir logo ya da paralel ikon seti eklemeyin.
- Renk, tipografi, kadraj veya hiyerarşi değişiyorsa bu sözleşmeyi aynı değişiklikte güncelleyin. İncelemeye önce/sonra ekran görüntüsü ve değişikliğin hangi görsel sorunu çözdüğü eklenir. Sırf kod taşınması veya rol adlandırması, görünümü değiştirmek için gerekçe değildir.

### Görsel inceleme listesi

- [ ] Açılışta markanın, illüstrasyonun, geçişin ve `Esc` ile atlamanın görsel/işlevsel bütünlüğü korunuyor.
- [ ] Boş karşılama ve 1 ile 3 son proje durumunda hiyerarşi doğru; hazır eylemler görünür, uzun adlar kesilse de açılabiliyor, eksik önizleme anlaşılır.
- [ ] Düzenleyicide açık belgeyle aktif ve pasif araç, klavye odağı, seçili/gizli/kilitli katman, dock ve diyalog durumları ayırt ediliyor.
- [ ] Minimum ve normal pencere boyutlarında, ayrıca mevcutsa yüksek DPI'da metin ya da eylem kırpılmıyor. Erişilemeyen sistem/ölçek birleşimleri inceleme notunda açıkça yazılıyor.
- [ ] Tamamen tema değişikliğinde belge renkleri, saydamlık ve çıktı değişmiyor. Yeni UI, mevcut tema rollerine bağlı; doküman ve ekran görüntüsü aynı sürümü anlatıyor.
