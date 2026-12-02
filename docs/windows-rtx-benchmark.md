# A08 · Windows ve RTX 3060 kabul ölçümü

Bu ölçüm Linux yazılım renderı ile gerçek RTX donanımını birbirine karıştırmaz. Linux sonuçları tekrar üretim referansıdır; A08, temiz Windows koşusu ve RTX 3060 ölçümü alınmadan tamamlanmış sayılmaz.

## Kurulum ve ölçüm

Windows x64, MSVC C++20, Python + Jinja2 ve NVIDIA OpenGL 4.5 sürücüsü ile temiz derleme:

```powershell
cmake -S . -B build-bench -A x64 -DGRAPHITE_BUILD_BENCHMARKS=ON
cmake --build build-bench --config Release --parallel
ctest --test-dir build-bench -C Release --output-on-failure
.\build-bench\Release\graphite-benchmark.exe 4k8
.\build-bench\Release\graphite-benchmark.exe 4k-dense
.\build-bench\Release\graphite-benchmark.exe 8k-dense
```

Komutların çıktısını commit, işlemci, RAM, Windows sürümü, ekran kartı/VRAM, sürücü, ekran ölçeği ve güç ayarıyla beraber sakla. Benchmark gerçek GL renderer, soğuk kompozit, fırça CPU, GPU bitişi beklenen fırça karesi, 256 px önizleme ve tepe süreç RSS değerini yazar. `4k8` sekiz katmanı (yedi seyrek), `4k-dense` sekiz dolu katmanı, `8k-dense` depolama sınırına sığan iki dolu katmanı kullanır. NVIDIA uzantısı varsa cihaz genelindeki serbest VRAM örneklenir; bu değer uygulama başına VRAM tepesi değildir. Donanım koşusunda uygulama başına/tepe VRAM için ayrı NVIDIA profil kaydını iliştir.

Temiz Windows masaüstü kabulü: Editörü çalıştır, bir PNG aç, yeni katman ve fırça darbesi oluştur, GSP olarak kaydet ve tekrar aç, PNG dışa aktar, kaydedilmemiş değişiklik yap ve kurtarma anlık görüntüsünden bir kopya aç. Yeniden açılan katmanları ve dışa aktarılan çözünürlüğü kontrol et. Donanım/işletim sistemi kaydını eklemeden bu listeyi geçti olarak işaretleme.

Linux eşdeğeri: aynı CMake seçeneği, `-DGLFW_BUILD_WAYLAND=OFF` ve `./build-bench/graphite-benchmark`; başsız ortamda Xvfb/Mesa kullanılabilir. `smoke` senaryosu yalnız işlevsel kontrol içindir.

## İlk Linux referansı (2026-12-02)

Release, Mesa 25.0.7 llvmpipe, OpenGL 4.5; senaryo başına yedi fırça örneği. Değerler tek bulut koşusudur ve RTX performansı değildir.

| Senaryo | Fırça CPU medyan/p95 | GPU bitişli kare medyan/p95 | 256 px hazır kompozit okuma medyan/p95 | Tepe RSS |
| --- | --- | --- | --- | --- |
| 4K / 8, seyrek | 2,80 / 4,39 ms | 498,55 / 645,82 ms | 0,50 / 35,77 ms | 899,21 MiB |
| 4K / 8, dolu | 4,47 / 4,73 ms | 518,92 / 563,53 ms | 4,20 / 29,21 ms | 894,87 MiB |
| 8K / 2, dolu | 5,02 / 9,47 ms | 462,28 / 525,98 ms | 4,06 / 26,84 ms | 1088,12 MiB |

Hazır kompozit okuması sadece küçültme/okuma aşamasını ayrı ölçer; yeni ve soğuk bir belge önizlemesi değildir. Yazılım renderında VRAM sonucu özellikle boş bırakılır.
