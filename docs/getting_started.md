# Graphite Studio ile başlama

## Derleme

C++20 derleyicisi, CMake 3.20+, Git, Python 3 ve Python ortamında Jinja2 gerekir. Grafik sürücüsü OpenGL 4.5 Core sağlamalıdır. Windows’ta Visual Studio C++ masaüstü araçları kullanılabilir. Linux’ta GLFW için masaüstü geliştirme başlıkları gerekir. Debian ve Ubuntu’da X11 derlemesi için `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev` paketleriyle `-DGLFW_BUILD_WAYLAND=OFF` kullanın.

```sh
python3 -m pip install Jinja2
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux’ta `./build/GraphiteStudio` ile çalıştırın. Visual Studio jeneratörü kullanıldığında uygulama `build/Release/GraphiteStudio.exe` yoluna çıkar. Windows kaynak dosyaları UTF-8 olarak derlenir. GPU testi çalışan bir OpenGL 4.5 bağlamı gerektirir.

## Düzenleme

| İşlem | Kısayol veya yüzey |
| --- | --- |
| Yeni belge / aç | Ctrl+N / Ctrl+O. Ayrıca pencereye dosya bırakılabilir |
| Projeyi kaydet / farklı kaydet | Ctrl+S / Ctrl+Shift+S |
| Kompoziti görüntü olarak aktar | Ctrl+Alt+S |
| Komut araması | Ctrl+K |
| Fırça / silgi / damlalık | B / E / I |
| Dikdörtgen seçim / tümü / bırak | M / Ctrl+A / Ctrl+D |
| Seçimden maske | Katmanlar panelindeki **+ Mask** veya seçim araç çubuğundaki **Make mask** |
| Taşı / el / yakınlaştır | V / H / Z. Orta tuş veya Space ile geçici pan |
| Sığdır / %100 | Ctrl+0 / Ctrl+1 |
| Geri al / ileri al | Ctrl+Z / Ctrl+Shift+Z |
| Tuvale odaklan | F11 |
| Katman oluştur / çoğalt | Ctrl+Shift+N / Ctrl+J |

Katmanlar listesinde piksel veya maske minyatürüne tıklayarak fırça hedefini seçin. Siyah bir maske fırçası katmanı gizler, beyaz gösterir. **+ Tone** ile parlaklık/kontrast ekleyip değerleri Properties panelinden ayarlayın. **Workspace** menüsünden panel görünürlüğünü ve varsayılan yerleşimi yönetebilirsiniz.
