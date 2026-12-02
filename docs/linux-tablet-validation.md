# A07 Linux XInput2 doğrulaması

Bu kayıt yazılım kabulünü fiziksel kalem kabulünden ayırır. X11 yolundaki üretim adaptörü `apps/editor/src/input/X11TabletState.cpp`; GLFW işaretçi olayları ve X sunucusundaki abonelik `apps/editor/src/input/TabletInput.cpp` dosyasındadır. Wayland için yerel kalem arka ucu yoktur.

## Linux uygulama davranışı

- XInput2, etkin pen aygıtlarının `Abs Pressure` veya `Pressure` etiketli mutlak eksenlerini arar. Dokunmatik, ana işaretçi ve göreli eksen kalem olarak alınmaz. Okunan sayı aygıtın kendi sonlu minimum ve maksimumuna göre 0–1 aralığına çevrilir.
- Uygulama yalnız odaktayken ve uygun aygıt varken pasif ham XInput2 bildirimlerini dinler. Bu abonelik GLFW’nin normal fare hareketini ve tıklamayı elinden almaz. Basınç yalnız ilgili kalem temasında, işaretçinin yakınında ve geçerli örnekten en çok 250 ms sonra alınır. Yalnız konum bildiren olaylar basınç örneğini yenilemez. Odak kaybı, temasın kalkması ve aygıtın ayrılması önceki örneği temizler.
- Kalem algılanmazsa **Brush…** penceresi bunu söyler. Normal fare yeni darbeye her zamanki tam basınçla başlar. Önceden yakalanan basınç, yalnız sürmekte olan kalem darbesi içinde eksik bir örnek sırasında korunabilir; sonraki fare darbesine taşınmaz.

## Tekrarlanabilir yazılım kontrolü

```sh
ctest --test-dir build -R 'editor-x11-tablet-adapter|editor-core|agent-protocol' --output-on-failure
python3 tests/AgentTests.py ./build/graphite-agent --gpu
```

İlk test, gerçek üretim adaptörüne XInput2 aygıt sınıfları ve paketli ham olay örnekleri verir. Fiziksel cihaza sahip olduğunu varsaymaz. Sıfırdan başlamayan eksen ile 16 bit eksen, iki baytlık seyrek değer maskesi, alt/üst sınır, basınç alanı olmayan konum hareketi, odak, kaldırma, aygıt kaybı ve gerçek fareye geçiş kontrol edilir. Adaptörden gelen %25 basıncın gerçek fırça motorunda düşük alfa ve dar iz, fare geri dönüşünün tam alfa ve tam çap ürettiği piksel düzeyinde doğrulanır. İkinci komut OpenGL 4.5 bağlamı ister ve JSONL/MCP'nin eski `[x,y]` ile yeni `[x,y,pressure]` noktalarını ayrıca doğrular.

Cihazsız bir Linux X11/Xvfb masaüstünde **Brush…** penceresinin cihaz bulunmadığını söylemesi, fareyle tuvalde iz bırakılması ve tek `Ctrl+Z` ile aynı tuval pikselinin geri dönmesi ayrıca kontrol edilir.

Fiziksel kalem geldiğinde X11 oturumunda farklı kuvvetlerle kısa tıklama ve uzun çizgi, boyut ve opaklık seçenekleri ayrı ayrı, ardından aygıt çıkarma ve fareye dönüş sınanmalıdır. Bu aşama ve Windows Ink çalışma zamanı doğrulaması donanım yokken yapılmış sayılmaz.
