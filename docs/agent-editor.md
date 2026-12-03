# Graphite Studio CLI ve MCP

[Sürümlü GUI ve ajan sözleşmesi](editor-command-contract.md) · Başlamadan önce `get_editor_contract` ile kapsamı ve hata kodlarını keşfedin.

[Seçimi doldurma, renk geçişi ve eğri fırça yolu](paint-tools.md) ortak komutlar olarak kullanılabilir.

`graphite-agent` tek belge açık tutan yerel bir düzenleme oturumudur. Masaüstü uygulamasıyla aynı belge modelini, fırça motorunu, geçmişi ve BGFX kompozitini kullanır. Bağımsız oturuma ek olarak ajan, aşağıdaki canlı bağlantıyla masaüstünde açık olan belgeyi de kullanabilir.

## Çalıştırma

CMake varsayılan olarak `graphite-agent` hedefini üretir. Sadece masaüstünü derlemek için `-DGRAPHITE_BUILD_AGENT=OFF` verilebilir. Belge işlemleri pencere ve grafik bağlamı açmadan çalışır. Önizleme, damlalık, katman birleştirme ve dışa aktarma BGFX gerektirir. Arka uç ve platform desteği için [grafik altyapısına](gpu_subsystem.md) bakın.

```sh
./build/graphite-agent --jsonl /absolute/path/to/images
```

Her girdi ve çıktı bir JSON satırıdır. Uygulama aynı süreçte sonraki istekleri bekler. Komutları, parametreleri ve toplu düzenleme türlerini keşfetmek için ilk satır olarak `{"tool":"list_tools"}` gönderilebilir.

```jsonl
{"tool":"open_document","arguments":{"path":"reference.jpg"}}
{"tool":"edit_document","arguments":{"document_id":1,"expected_revision":1,"label":"Maskeli ton","operations":[{"op":"layer.add","kind":"levels"},{"op":"layer.update","black_point":0.12,"white_point":0.92,"gamma":1.2},{"op":"selection.rectangle","x":0,"y":0,"width":512,"height":512},{"op":"mask.add"}]}}
{"tool":"save_document","arguments":{"document_id":1,"expected_revision":2,"path":"reference-edit.gsp"}}
{"tool":"export_image","arguments":{"document_id":1,"expected_revision":2,"path":"reference-edit.png"}}
```

`document_id` ve `revision` değerlerini önceki yanıttan alın. Başarılı düzenleme, undo ve redo oturum revizyonunu ilerletir. Eski revizyona verilen işlem hata döner. İşlem dizisindeki bir adım geçersizse katmanlar, düzenleme hedefi, seçim ve undo geçmişi korunur. Dosya kaydetme ve export ayrı araçlardır. Hedef kontrolü çalışma dizinine göre yapılır ve var olan dosyayı değiştirmek için `overwrite: true` gerekir. Süreç yerel dosyalara kendi OS izinleriyle erişir.

Katman hedefi için `layer_id` belirtilebilir. Boş bırakılırsa seçili katman kullanılır. Yeni eklenen katman seçilir. Fırça noktaları tuvalin sol üstünden piksel cinsindendir; her nokta `[x,y]` veya `[x,y,pressure]` biçimindedir. Üçüncü değer 0–1 aralığındadır ve verilmezse 1 kabul edilir. `layer.select` veya `brush.stroke` içindeki `target: "mask"` maske dokusuna yönelir. `sample_pixel` kompozit pikselini RGBA byte olarak döndürür.

**Fırça dinamikleri:** `brush.stroke` için `tip` (`round`, `square`, `diamond`), `flow` (0–1), `spacing` (çapın 0,02–2,0 katı), `smoothing` (0–1), `pressure_size` ve `pressure_opacity` isteğe bağlıdır. Varsayılanlar yuvarlak uç, akış 1, aralık 0,12, yumuşatma 0 ve her iki basınç ayarı açık. Eski `[x,y]` noktaları aynı tam basınçla çalışır. Basınç ara damgalara doğrusal örneklenir. Düşük akış tek damgadaki birikimi azaltır; örtüşen damgalar yine birikebilir. Yumuşatılmış çizgi bittiğinde son noktaya yerleşir.

`inspect_document`, `selected_layer_ids` listesini ve her katman için `parent_id` ile `clipped` alanlarını döndürür. `layer.select_many` bir `layer_ids` listesi alır. Listedeki son katman aktif hedef olur. `layer.group` aynı gruptaki seçili katmanları isteğe bağlı bir `name` ile yeni bir gruba taşır. `layer.ungroup` doğrudan çocukları grup sırasına geri çıkarır. `layer.reparent` bir `parent_id` alır. Kök seviye için `0` kullanılır. `layer.set_clipping` için `clipped` değerini verin. Kırpma, aşağıdaki en yakın kırpılmamış raster veya grubun alfa kapsamını kullanır.

`layer.duplicate` ve `layer.delete` bir `layer_id` alabilir; verilmezse etkin katmanı kullanır. Hedef grupsa işlem çocuklar ve iç içe gruplar dahil tüm alt ağaca uygulanır. Kopyada yeni kimlikler kullanılır; pikseller, maskeler, dönüşümler ve iç kırpma ilişkileri korunur. Kilitli katman/alt ağaç silinmez veya taşınmaz. Kopyalanan bir alt katmanın kilidi kopyada da kalır.

`layer.move_many` atomik taşıma ve sıralama için isteğe bağlı `layer_ids`, zorunlu `target_id` ve `placement` (`above`, `below`, `into`) alır. Kimlikler verilmezse katman seçimi kullanılır; seçili bir grubun çocukları ayrıca taşınmaz ve seçim görsel yığın sırasını korur. `above` ve `below` hedef katmanın kardeş grubuna, `into` doğrudan hedef grubun üstüne yerleştirir. `into` ile hedef `0` kök yığındır. Döngü, yuvalama sınırı, kilit, geçersiz hedef veya kırpma tabanı değişikliği bütün işlemi reddeder. Kırpma ilişkisini taşımak için tabanı ve ona kırpılan katmanları birlikte seçin.

`layer.merge_down` etkin katmanı (veya `layer_id` hedefini) aynı ebeveyndeki alt kardeşiyle birleştirir. `layer.merge_visible` görünür kompoziti tek kök raster olarak kaydeder, bağımsız gizli kökleri korur. `layer.rasterize_group` bir `layer_id` alabilir; maskeyi, opaklığı ve grup içeriğini rastere işler, dış karışım ve kırpmayı korur. Kilitli kaynaklar, gizli alt ağaçlar ve güvenli biçimde korunamayan kırpma sınırları reddedilir. Düzenleme grubu tek geri alma adımıdır.

`layer.ungroup`, grup maskesi/opaklığı/izolasyonu gibi etkileri kaldırıyorsa `discard_group_effects: true` ister. Bu seçeneği önce `preview_edit` veya canlı `propose_edit` ile inceleyin. Etkileri düşürmeyi onaylamak bir kilit veya dış kırpma zinciri engelini kaldırmaz.

`document.crop_canvas` kaynak görüntünün sol üstüne göre `x`, `y`, `width`, `height` tam sayılarını alır. Kutu boş olamaz ve kaynak sınırları içinde kalır. `document.reset_canvas_crop` alanları tekrar görünür yapar. `inspect_document` içindeki `width` ve `height` kaynak boyutları, `canvas_bounds` ise geçerli görünür kutudur. Kaynak koordinatları mevcut fırça, seçim ve damlalık komutları için değişmez. Önizleme, histogram ve export görünür alanla sınırlıdır. GSP v6 ve sonrası kaynak pikselleri ve kırpma sınırlarını birlikte saklar. Dönüşüm ve kırpma yoksa kayıt, belgenin içeriğine uygun eski biçimi kullanır.

`layer.transform`, yalnızca görünür, kilitsiz bir raster katmanı için `x`, `y`, `scale_x`, `scale_y`, `rotation`, `pivot_x` ve `pivot_y` alanlarından gönderilenleri değiştirir. `x/y` kaynak tuvale göre tam piksel; pivot katman uzayında; açı −180…180 derece (saat yönü +); ölçek mutlak değeri 0,1…10 (negatif değer yansıtır). `inspect_document` bu alanları döndürür. Tuvaldeki fırça noktaları ters dönüşümle katmana eşlenir; fırça çapı katman uzayında ölçülür. Bu işlem özgün raster ve maskeyi yeniden örnekleyerek yazmaz; GSP v7 dönüşüm parametrelerini saklar.

`selection.rectangle`, `selection.ellipse`, `selection.polygon` ve `selection.color_range` için isteğe bağlı `mode`: `replace` (varsayılan), `add`, `subtract`, `intersect`. Bileşim 8 bit kapsamı korur: birleştirme maksimum, çıkarma sıfırda sınırlı fark, kesişim minimumdur. `selection.invert` görünür tuvalde mevcut kapsamı 255'ten çıkarır; `selection.expand` ve `selection.contract` 1–128 px yarıçaplı kare komşuluk kullanır. Boş bileşim, ters çevirme veya daraltma sonucu seçimi kaldırır. Eşleşme bulmayan Replace renk aralığı mevcut seçimi korur. Seçim ve Feather görünür tuvali aşmaz; `mask.add` sonucu katmanın yerel kapsamına dönüştürür.

`preview_document` güncel kompoziti PNG olarak verir. `preview_edit`, `edit_document` ile aynı işlemleri alır, değişiklikleri önizler ve geri sarar. Aynı revizyonu kullanarak `edit_document` çağırınca değişiklikler uygulanır. CLI PNG’yi `image_base64` alanında, MCP `image/png` içerik bloğunda döndürür.

## MCP istemcisi

Yerel istemcinin stdio sunucu yapılandırmasına çalıştırılabilir dosya ve açık bir çalışma dizini ekleyin.

```json
{
  "mcpServers": {
    "graphite": {
      "command": "/absolute/path/to/graphite-agent",
      "args": ["--mcp", "/absolute/path/to/images"]
    }
  }
}
```

MCP girişinde `initialize`, `ping`, `tools/list` ve `tools/call` kullanılır. Bir oturumda en fazla bir belge açıktır. Hassas dosyalarla çalışırken seçtiğiniz çalışma dizinini buna göre belirleyin. Ağ sunucusu açılmaz.

## Test

`ctest` çekirdek, OpenGL ve ajan protokolünü çalıştırır. Grafik bağlamı bulunan ortamda daha kapsamlı MCP/CLI PNG karşılaştırması için aşağıdaki komutu çalıştırın.

```sh
python3 tests/AgentTests.py build/graphite-agent --gpu
```

## Canlı belge ve masaüstü onayı

Aynı yerel hesapta, yeni bir oturum diziniyle masaüstünü başlatın. Dizin, yerel dosya sisteminde mevcut bir üst dizin altında olmalıdır. Linux’ta uygulama dizin erişimini oluşturucu hesapla sınırlar. Windows’ta üst dizinin erişim izinleri kullanılır.

```sh
./build/GraphiteStudio --agent-session /absolute/path/to/new-session reference.gsp
./build/graphite-agent --jsonl-live /absolute/path/to/new-session
```

Bir MCP istemcisi için aynı dizinle `--mcp-live` kullanın. Canlı bağlantı ağ dinleyicisi açmaz ve masaüstünün açık olduğu sürece çalışır. Canlı oturum araçları

| Araç | Davranış |
| --- | --- |
| `inspect_document` | Aktif belge kimliğini, revizyonu, seçim ve katman bilgilerini verir |
| `preview_document`, `sample_pixel`, `inspect_histogram` | Görünür kompoziti okur |
| `propose_edit` | İşlem grubunu geçici olarak uygular, PNG taslağı alır ve değişiklikleri geri sarar |
| `proposal_status` | Önerinin beklediğini, onaylandığını, reddedildiğini veya eskidiğini belirtir |

`propose_edit`, bağımsız oturumdaki `edit_document` ile aynı parametreleri alır. Masaüstünde **Agent review** önce/sonra görüntüsünü gösterir. **Approve** işlemi tek bir geçmiş adımı olarak uygular. **Decline** belgeyi korur. Onayı beklerken katman, seçim veya belge değişirse ajan güncel revizyonu okuyup yeni öneri hazırlamalıdır. Kaydetme ve dışa aktarma masaüstü komutlarıyla veya bağımsız ajan oturumunda yapılır.

Argümanlar `list_tools` veya MCP `tools/list` ile keşfedilebilir. Aşağıdaki renk ayarları bağımsız JSONL/MCP'de ve aynı çekirdek komutlarla canlı oturum önerilerinde kullanılabilir:

- `layer.add` için `curves`, `black_white` veya `hue_saturation`.
- `layer.update` için `curve_points` birleşik RGB eğrisidir. İsteğe bağlı `curve_channels` nesnesi `red`, `green`, `blue` anahtarlarından yalnızca gönderilenleri değiştirir. Her eğri 2–16 sıralı `[x,y]` çifti içerir; iki eksen 0…1, ilk x=0, son x=1 ve x aralığı en az 0,001. Birleşik eğri kanal eğrisinden önce uygulanır.
- `hue_saturation` türünde `layer.update` için `hue` −180…180 derece, `saturation` −1…1 oranıdır. `black_white` türünde `channel_mix` üç RGB ağırlığını alır.
- `layer.apply_tone_preset` işleminde `preset` adı zorunludur. `inspect_document` her katmanın mevcut değerlerini ve ona uygulanabilir `tone_presets` kimliklerini döndürür. Preset katman adını, opaklığını, maskesini ve konumunu değiştirmez.
- `inspect_histogram` 256 örnek aralıklı `bins` (parlaklık), `red`, `green` ve `blue` dizilerini döndürür. Kaynak, görünür kırpılmış kompozitin en çok 512 px'lik önizlemesidir; tamamen şeffaf örnekler sayılmaz.

Hue / Saturation veya değiştirilmiş ayrı kanal eğrileri GSP v8 gerektirir; yalnız ana eğrisi olan eski projeler eski biçimlerini korur.


## Oturum kapsamı

| İş | Masaüstü | Bağımsız ajan | Canlı ajan |
| --- | --- | --- | --- |
| Belgeyi aç, kaydet, görüntü aktar | Dosya menüsü | Dosya araçları | Açık belge üzerinde inceleme ve öneri |
| Katman, maske, ton ve seçim düzenle | Araç, katman ve özellik panelleri | `edit_document` | `propose_edit` ve masaüstü onayı |
| Önizleme | Tuval ve Agent review paneli | `preview_document`, `preview_edit` | `preview_document` ve öneri önizlemesi |
| Geri al ve yinele | Düzenleme menüsü ve kısayollar | `undo_document`, `redo_document` | Masaüstü geçmişi |

Planlanan komut kapsamı, ortak GUI ve ajan kabul ölçütleri ile erişilebilirlik çalışmaları [görev listesinde](editor-task-list.md#teslim-ve-ajan-kabul-ölçütleri) yer alır.

## Arka planda dosya işleri

Bağımsız JSONL ve MCP oturumlarında `start_output_job`, `output_job_status` ve `cancel_output_job` desteklenir:

1. `start_output_job` için `kind` (`save` veya `export`), çalışma alanına göre `path`, `document_id` ve `expected_revision` ver. Mevcut dosya için açıkça `overwrite: true` gerekir. Çağrı o revizyonun verisini yakalar ve `queued` ile `job_id` döner. Export için GPU okuma emri bu noktada verilse de henüz dosya yazılmaz.
2. `output_job_status` ile aynı `job_id`'yi sorgula. İlk sorgu işçiyi çalıştırmaya izin verir; sonraki sorgular sonucu ilerletir ve `progress_percent` ile durumu verir. GPU okuması için sorgulamaya devam et. Terminal durumlar `completed`, `cancelled` ve `failed`'dir. `failed` sonucunda `error_code` ve mesaj bulunur.
3. Aktif iş yayın aşamasına ulaşmadan `cancel_output_job` ile iptal edilebilir. İşçi/GL okuması sürüyorsa `cancelling` dönebilir; terminal durum için sorgulamaya devam et. `publishing` aşamasındaki atomik dosya değişimi artık geri alınamaz. Yeni yol seçilirken yoksa, daha sonra oluşan dosya açık izin olmadan üzerine yazılmaz.

Aynı anda tek iş etkin olabilir; son işin sonucu bir sonraki iş başlayana kadar tutulur. Kayıt eski revizyonu yazdıysa yeni düzenlemeler kaydedilmiş sayılmaz. Bağlantı kapanırsa yayıma başlamamış bir iş iptal edilir. `save_document` ve `export_image` eşzamanlı kalır ve etkin bir iş yokken önceki sözleşmeyi korur. Canlı masaüstü ajanı bu araçlara erişemez; masaüstü onayı sözleşmesi değişmez.
