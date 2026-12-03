# Graphite Studio

C++20, Dear ImGui ve BGFX ile geliştirilen yerel, katmanlı görüntü düzenleyici.

- Sekmeli belgeler, sürüklenebilir paneller, fırçaya ve seçime göre değişen araç seçenekleri, Ctrl+K komut araması ve F11 tuval odağı.
- Fırça, silgi, damlalık, dikdörtgen seçim, katman taşıma, pan, zoom ve piksel ızgarası.
- Raster katmanlar, görünürlük, kilit, opaklık, altı karışım modu, boyanabilir maskeler ve tahribatsız parlaklık/kontrast katmanı.
- Belge başına katman geçmişi, katmanlı `.gsp` kayıt ve PNG/JPEG/BMP/TGA görüntü aktarımı.
- Yerel ajan süreçleri için JSONL CLI ve MCP. Canlı belgeye bağlanma, masaüstünde önce/sonra onayı ve ortak katman, maske, fırça ve ton düzenlemeleri.

## Başlangıç

[Derleme ve kullanım](docs/getting_started.md) · [Editör mimarisi](docs/architecture.md) · [Sanat yönü ve tema](docs/art-direction.md) · [Geliştirme devri](docs/development-handoff.md) · [BGFX grafik altyapısı](docs/gpu_subsystem.md) · [ArmorPaint 1.1 kaynak incelemesi](docs/armorpaint-1.1-editor-analysis.md) · [CLI ve MCP](docs/agent-editor.md) · [Yol haritası](ROADMAP.md) · [Görevler ve kabul ölçütleri](docs/editor-task-list.md)

## Geçerli kapsam

Düzenleyici 8 bit RGBA çalışır. Windows’ta yerel dosya diyalogları, Linux’ta uygulama içi dosya yolu alanı ve sürükle bırak vardır. PSD açma desteği stb_image’ın düzleştirilmiş raster okumasıyla sınırlıdır. Katmanlı proje için `.gsp` kullanılır.

## Project architecture

See [the repository layout, dependency boundaries and worktree workflow](docs/architecture.md).

[Doldurma, geçiş ve eğri fırça yolu kullanımı](docs/paint-tools.md).

[Live paint previews, Smudge and the reference panel](docs/studio-paint-workflow.md).

[4K paint preview measurements, visible-layer Smudge and textured tips](docs/4k-paint-preview.md).

[Brush Studio, presets, and .gbrush files](docs/brush-studio.md).
