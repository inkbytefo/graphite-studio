# A12 · GUI ve ajan komut sözleşmesi

JSONL ve MCP istemcileri belge açmadan `get_editor_contract` ile şema sürümünü, ortamı ve onay davranışını keşfeder. Tekil komutların parametreleri ve zorunlu alanları JSONL `list_tools` veya MCP `tools/list` içinde keşfedilir. İstemci ihtiyacı olan işlemin şemasını sorgular; bilinmeyen alan veya işlemi tahmin etmez.

## Kapsam

| İş | Masaüstü | Bağımsız JSONL / MCP | Canlı masaüstü | Ortak davranış |
| --- | --- | --- | --- | --- |
| Belgeyi incele ve önizle | Tuval, katman ve geçmiş paneli | `inspect_document`, `preview_document`, `sample_pixel`, `inspect_histogram` | Aynı inceleme araçları | Sonuç etkin belge ve revizyonuna bağlı. |
| Kırpma, raster dönüşümü, katman işlemleri, maskeler ve [çizim araçları](paint-tools.md) | Menü, araç veya panel | `preview_edit` ve `edit_document` | `propose_edit`, masaüstü onayı | Ortak çekirdek komutlar; bir başarılı grup tek geri alma adımı. |
| Geri al/yinele | Masaüstü kısayolu veya geçmiş | `undo_document`, `redo_document` | Doğrudan yazma yok; masaüstünde | Çekirdek belge geçmişi. |
| Yeni, aç, kaydet, kapat, dışa aktar | Dosya menüsü | Workspace ile sınırlı belge araçları | Canlı protokol dosya yönetimine açılmaz | Proje ve dışa aktarım motoru ortak; yetki ve çıktı yolları farklı. |
| Dock/panel konumu, tema, pencere ve kurtarma seçicisi | Masaüstü | Yok | Yok | Belge mutasyonu değildir. |

## Sürüm 1

- Belge ve fırça noktaları sol üstten başlayan kaynak tuval piksel uzayındadır. Görünür çıktı `canvas_bounds`; dönüşüm pivotu katman yerel pikselleridir.
- `document_id` oturum, `layer_id` belge, `proposal_id` canlı oturum kapsamındadır. Bir belgeyi değiştirmeden önce `document_id` ve `expected_revision` verilir. Stale sonucu tekrar denemeden önce inceleyip yeni taslak üret.
- Bağımsız önizleme belgeyi ve geçmişi değiştirmez. Canlı taslak onay gelene dek uygulanmaz. Belge, revizyon veya hedef değişirse eski taslak uygulanamaz. Reddetme tek başına değişiklik oluşturmaz.
- JSONL hata zarfı eski `error` metnini korur ve `error_code` ekler. MCP araç hatasında aynı alanlar `structuredContent`; insan mesajı ayrıca `content` içindedir. Geçersiz işlem grubu her iki protokolde de 1 tabanlı `operation_index` içerir.
- Yönlendirici protokol hataları MCP’nin kendi JSON-RPC kodlarını korur. Düzenleyici kodları keşif çıktısında listelenir. İstemci bilinmeyen hata kodunu güvenli başarısızlık olarak ele alır; otomatik uygulama veya yeniden deneme yapmaz.

## Kanıt

`agent-contract` şema keşfini, belgesiz/silinmiş hedef hatalarını, revizyon çakışmasını, toplu işlem geri sarmasını ve MCP hata zarfını doğrular. `editor-bgfx-opengl` gerçek canlı öneri, onay, reddetme ve geçersizleşmeyi sınar. `agent-protocol` bağımsız operasyonları, `AgentTests.py --gpu` önizleme ve görüntü sonuçlarını genişletir. Sonuçlar [görev listesine](editor-task-list.md) işlenir.
