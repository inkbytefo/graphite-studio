# Graphite Studio BGFX 2D geçişi

Kapsam yalnız `work/bgfx-2d-rhi`. Faz A, ana dal, tema, belge biçimi ve 3D editör değiştirilmez. `5ca6476` ilk eşlik deneyi olarak geçmişte kalır. Bu dalın ürününde eski OpenGL motoru geri dönüş yolu değildir: desteklenen OpenGL seçeneği de BGFX üzerinden çalışır.

[Mimari, kaynak sahipliği ve grafik ayarı](gpu_subsystem.md) · [Derleme ve kullanım](getting_started.md)

## Kabul kapıları

- Temiz taşınabilir çekirdek ve GSP testleri.
- Eski grafik kodunun veya GLAD/ImGui OpenGL backend’inin yeniden girmediğini doğrulayan kaynak kapısı.
- Linux’ta iki BGFX arka ucunda aynı kompozitör paketi: yön ve alfa, fırça sonrası yükleme, kırpma, affine, gruplar, klip zinciri, ton, karolu/bütçeli çıktı, PNG ve staging readback.
- Gerçek masaüstünde iki renderer ile açılış, belge ve grafik ayarı; bağımsız ajan iş akışı.
- Native Windows/D3D12, macOS/Metal ve fiziksel cihaz kabulü ayrıca. GitHub hesap kilidi yüzünden ertelenen hosted CI, yerel test sonucu olarak raporlanmaz.

`GRAPHITE_BGFX_HOST_SHADERC` yalnız aynı sabitlenmiş kaynaklardan önceden derlenmiş araçla tekrar derlemeyi hızlandırır. Varsayılan derleme BGFX ve shaderc’yi kaynaktan alır. Hazır upstream Linux kütüphanesi bu bulut ortamında başlatma sırasında çöktüğü için kullanılmaz.

## Doğrulama kaydı

- **Linux Debian 13 / X11, Mesa 25.0.7:** Release CTest 13/13, atlama yok. Doğrudan eski GL çağrılarını ve OpenGL ImGui backend’ini denetleyen kaynak kapısı da geçti.
- **BGFX OpenGL ve Vulkan:** Maske, affine, iç içe gruplar, modlar, klip zinciri ve ton içeren 67 × 45 sahnenin 3.015 RGBA8 pikseli iki backend’de tam eşleşti. Her iki backend’de ayrı belge, tile, PNG, readback ve canlı ajan testleri geçti.
- **Uygulama:** İki backend ile pencere ve New Document ekranı açıldı. Workspace → Graphics settings’te OpenGL’den Vulkan’a tercih kaydedildi; sonraki açılışta etkin backend Vulkan oldu. Desteklenmeyen kayıtlı tercih BGFX Auto ile açıldı. Vulkan üzerinde gerçek AT-SPI ağacı, odak, aktivasyon ve belge aktivitesi geçti.
- **Bağımsız ajan:** İki backend ile JSONL/MCP GPU sözleşmesi, asenkron görüntü işi ve iptal testleri geçti.
- **Platform sınırı:** D3D12/DXIL ve Metal shader derlemesi geçti. Windows ve macOS uygulamaları native işletim sistemlerinde çalıştırılmadı; fiziksel GPU/performans sonucu ve hosted CI başarısı iddia edilmez.
