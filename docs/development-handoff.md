# Graphite Studio geliştirme devri

BGFX dalında güncel devir: [BGFX grafik geçişi ve kabul kapıları](bgfx-2d-migration.md). Aşağıdaki Faz A kaydı tarihsel bağlamdır; BGFX değişiklikleri yalnız `work/bgfx-2d-rhi` dalına gönderilir.

## Çalışma dalı ve yayın kuralı

- Faz A geliştirme dalı: [`work/phase-a-silent-orbit`](https://github.com/inkbytefo/graphite-studio/tree/work/phase-a-silent-orbit). Taban: `feature/layer-organization`, `f8a1277`.
- Her tamamlanan görev için önce kapsam ve kabul kanıtını kaydet, ardından normal fast-forward güncellemeyle aynı GitHub dalını güncelle. Uzak dalın commit'ini doğrula. Ana dala birleştirme, force-push veya sürüm yayımlama bu iş akışına dahil değil.
- Oturum ya da kullanım limiti yaklaşırsa yapılan işi küçük bir kontrol noktasına ayır. Son doğrulanmış commit'i, değişen dosyaları, çalışan veya başarısız testleri ve ilk yapılacak komutu kaydet. Denenmemiş işi tamamlandı olarak işaretleme. Doğrulanmış dalı bozmadan devam et.
- Devam ederken önce `git fetch origin` ve `git status -sb` ile uzak dalı ve yerel farkları kontrol et; başkasının commit'lerini ezme.

## Doğrulanmış başlangıç

- A01 / A02: GitHub dayanağı `2bc03ca`. Tahribatsız kırpma, raster katman dönüşümü, GSP v6/v7 ve Silent Orbit tema sözleşmesi.
- A03: Maskeli ve iç içe grupları kopyalama, silme ve toplu taşıma, klip zinciri ve kilit koruması. GSP düzeni değişmedi. Masaüstü kopyala/sil/taşı/geri al ve kaydet/aç sınandı.
- Açılış ve düzenleyici Linux Release + Mesa yazılım OpenGL ile doğrulandı. Windows, RTX 3060 ve yüksek DPI ayrı iş.
- [Sanat yönü](art-direction.md) · [Görev listesi](editor-task-list.md) · [Kurulum ve kullanım](getting_started.md)

## Kapsam kararı

Faz A’da Linux üzerinde tamamlanabilen işler öne alındı. Windows/RTX 3060 ve bunlara bağlı fiziksel cihaz ve erişilebilirlik kabulü ertelendi; çalışan çapraz derleme bunun yerine geçmez. Kullanıcı yeni yön vermeden Faz B’ye başlanmaz. Faz A yerel Linux kabulüyle kapatıldı; GitHub Actions hesap kilidi nedeniyle ertelendi. BGFX 2D refaktörü ayrı `work/bgfx-2d-rhi` dalında ilerler. Açık platform ölçütleri [Faz A kabul kaydında](phase-a-validation.md).

## Tekrar doğrulama

X11 geliştirme bağımlılıkları ve masaüstü/OpenGL 4.5 bağlamı kurulu Linux üzerinde:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGLFW_BUILD_WAYLAND=OFF
cmake --build build --parallel
ctest --test-dir build -C Release --output-on-failure
python3 tests/AgentTests.py ./build/graphite-agent --gpu
```

Ekran yoksa OpenGL bağlamı sağlayan bir sanal ekran kullan. OpenGL testinde `Skipped` sonucu başarı sayılmaz.

## Faz A kabul ve sonraki işler

Güncel doğrulamalar, platform sınırları ve açık işler [Faz A kabul kaydında](phase-a-validation.md). Eski A03 sonrası sıralama, geçmişteki planın dayanağı olarak aşağıdadır.

| Öncelik | Görev | Not |
| --- | --- | --- |
| 1 | A04 · Grup birleştirme ve kırpma zincirleri | A03 doğrulandıktan sonra. Merge Down / Merge Visible, grup rasterleştirme ve yarı saydam örneklerin piksel karşılaştırması. |
| 2 | A05 · Seçim bileştirme | Ekleme, çıkarma, kesişim, ters çevirme, kapsam ve maske eşlemesi. |
| 3 | A06 · Renk ve ton | Hue/Saturation, kanal eğrileri, RGB histogramı ve önayarlar. |
| 4 | A07 · Fırça ve tablet | Basınç, uç, akış, aralık ve yumuşatma. |
| Paralel | A08 · Windows / RTX 3060 ölçümü | Temiz Windows kurulumu; 4K/8K performans ve bellek. A09 bundan sonra. |
| Paralel | A10 · Kalite hattı ve A12 · GUI/ajan uyumu | İki platformda CI ve komut kapsamı/şema/önizleme/parite. |
| Aşama içinde | A11 · Masaüstü erişilebilirliği | Klavye, görünür odak, DPI ve ekran okuyucu denemeleri. |

Ayrıntılı kapsam ve bağımlılıklar [görev listesinde](editor-task-list.md) kayıtlıdır.
