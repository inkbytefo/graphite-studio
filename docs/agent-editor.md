# Graphite Studio CLI ve MCP

`graphite-agent` tek belge açık tutan yerel bir düzenleme oturumudur. Masaüstü uygulamasıyla aynı belge modelini, fırça motorunu, geçmişi ve OpenGL kompozitini kullanır. Ajan, masaüstünde zaten açık olan bellekteki belgeye bu sürümde bağlanmaz. Bir dosya açabilir ve sonucu ikinci bir GSP olarak kaydedip masaüstünde açabilir.

## Çalıştırma

CMake varsayılan olarak `graphite-agent` hedefini üretir. Sadece masaüstünü derlemek için `-DGRAPHITE_BUILD_AGENT=OFF` verilebilir. Belge işlemleri pencere ve grafik bağlamı açmadan çalışır. Önizleme, damlalık, katman birleştirme ve görüntü exportu için OpenGL 4.5 gerekir. Linux’ta `libosmesa6` mevcutsa bu işlemler ekran sunucusu olmadan çalışabilir. Aksi halde uygulama masaüstü oturumunda görünmeyen bir OpenGL bağlamı açmayı dener.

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

Katman hedefi için `layer_id` belirtilebilir. Boş bırakılırsa seçili katman kullanılır. Yeni eklenen katman seçilir. Fırça noktaları tuvalin sol üstünden piksel cinsindendir. `layer.select` veya `brush.stroke` içindeki `target: "mask"` maske dokusuna yönelir. `sample_pixel` kompozit pikselini RGBA byte olarak döndürür.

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
