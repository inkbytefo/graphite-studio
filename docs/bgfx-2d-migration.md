# BGFX 2D geçişi: uygulama ve kabul planı

Dal: `work/bgfx-2d-rhi`. Başlangıç: Faz A kapanışı `ca1903d`. Ana dal veya Faz A dalının renderer davranışı değişmez. Silent Orbit tema ve sanat yönü ile GSP biçimi korunur. 3D boyama ve Faz B kapsam dışı.

| Adım | Teslim ve kabul |
| --- | --- |
| P0 · Piksel deneyi | Mevcut Graphite OpenGL kompozitörünü ayrı süreçte BGFX OpenGL ve Vulkan ile karşılaştır. Asimetrik, tam ve yarı saydam, maskeli/ötelemeli iki katman. Etkin API istenen API olmalı; sessiz yedekleme ve atlama kabul edilmez. |
| P1 · Ortak 2D bileşim | Grafik API’sinden bağımsız piksel yükleme ve çizim komutları; mevcut OpenGL referansı ve BGFX uygulaması aynı katman ağacını işler. Kırpma/dönüşüm, grubun maskesi, klip zinciri, tüm ton/karışım modları, kısmi karo, sınır örnekleme, stitch ve PNG karşılaştırması. |
| P2 · Editör ve ajan | Tuval, küçük resimler, marka ve ImGui için tipli texture kimliği; belge/undo/GSP ve dışa aktarma değişmez. Tek cihaz sahibi, ayrı test edilen çıkış ve kayıp cihaz sırası. Mevcut OpenGL geri dönüş yolu kalır. |
| P3 · Grafik ayarı | Otomatik ve makinede kullanılabilir API’ler. İstenen ve etkin API ayrı görünür; kaydedilmemiş belgeler korunarak yeniden başlatılır. Başlatma başarısızlığında son çalışan API ve kullanıcıya açık neden. Canlı grafik API değişimi yok. |
| P4 · Platform kabulü | Linux: Vulkan/OpenGL; Windows: D3D12/Vulkan/OpenGL; macOS: Metal. D3D11 ancak ayrı doğrulama sonrası. Test edilmemiş API’yi kullanıcıya desteklenmiş olarak gösterme. Donanım, sistem, sürücü ve özellik sınırlarını kaydet. |

Yeni platformlarda native duman ve piksel testi gereklidir; Linux llvmpipe/lavapipe bulguları fiziksel GPU veya başka işletim sistemi kabulü değildir. 2D için ihtiyaç duyulmayan 3D/compute API’leri eklenmez.

## P0’ı tekrar çalıştır

Linux X11 ve OpenGL geliştirme başlıkları (Debian/Ubuntu: `libx11-dev libgl-dev libglx-dev`, [normal Graphite gereksinimlerine](ci-quality.md) ek), çalışma zamanı Xvfb, Mesa OpenGL ve Vulkan sürücüleri gerekir. Yazılımsal Vulkan için `mesa-vulkan-drivers` kullan. Varsayılan derlemede BGFX indirilmez veya bağlanmaz.

```sh
cmake -S . -B build/bgfx -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGLFW_BUILD_WAYLAND=OFF -DBUILD_TESTING=ON -DGRAPHITE_BUILD_BGFX_PARITY=ON
cmake --build build/bgfx --target graphite-bgfx-parity --parallel
xvfb-run -a -s '-screen 0 1024x768x24 +extension GLX' \
  ctest --test-dir build/bgfx -R '^parity-bgfx-' --output-on-failure --no-tests=error
```

BGFX kaynak zinciri CMake commit’iyle sabittir ve gölgelendiricileri host `shaderc` ile derler. Aynı sabitlenmiş kaynaklardan zaten derlenmiş bir host derleyicisi varsa `-DGRAPHITE_BGFX_HOST_SHADERC=/absolute/path/to/shaderc` ile tekrar kullanılabilir. Hazır Linux SDK kütüphanesi bu makinede başlatma sırasında çöktüğü için kullanılmaz. Hedef çıktı RGBA8, straight alpha, ilk satır üstte, renk dönüşümsüz, kanal başına tam eşliktir. Deney yalnızca test çalıştırılabilir dosyasına aittir; editörde henüz BGFX veya yeni ayar yoktur.

## P0 kabul kaydı

2 Aralık 2026: Debian 13, X11/Xvfb ve Mesa 25.0.7 (OpenGL llvmpipe, Vulkan lavapipe). Paketlenmiş runtime iki API'de de başlamadı; aynı pinlerden Linux'ta derlenen runtime ile aşağıdaki 7 × 5 piksel vakaları geçti. Etkin backend doğrulandı; tolerans veya atlama yok.

| Vaka | BGFX OpenGL / Graphite OpenGL | BGFX Vulkan / Graphite OpenGL |
| --- | --- | --- |
| Tam opak, asimetrik yön ve kanal dizilimi | 35/35 | 35/35 |
| Saydam/yarı saydam katmanlar, normal karışım | 35/35 | 35/35 |
| Maske, opaklık, eksi Y ötelemesi, Multiply | 35/35 | 35/35 |

Bu sonuç editörün BGFX’e taşındığı anlamına gelmez. Gruplar, klip zincirleri, ton ayarları, karo sınırları, PNG ve GUI/ajan entegrasyonu henüz bu deneye dahil değildir.

## Sonraki kontrol noktası (P1)

1. Raster piksel verisini ve kirli dikdörtgeni grafik nesnesinden ayır; OpenGL yükleyicisinin kısmi güncelleme davranışını referans testle koru.
2. Var olan katman sıralama, klip zinciri ve tile hesaplarını iki ayrı renderer'a kopyalama. Bir ortak çizim planı çıkar, önce mevcut OpenGL üzerinde davranış değişmediğini test et.
3. BGFX’e önce raster ve maskeli katman geçişlerini, sonra grup izolasyonunu ve ton geçişlerini bağla. BGFX OpenGL ve Vulkan karşılaştırmasına 512 piksel karo sınırını geçen asimetrik PNG senaryosu ekle.
4. P1 kabulü tamamlanana kadar backend seçimini editör ayarlarına açma.
