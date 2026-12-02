# BGFX grafik altyapısı

`work/bgfx-2d-rhi` dalında GLFW pencere ve giriş sağlar. Tek grafik cihazı BGFX’tir; Graphite’ın eski OpenGL çizicisi, GLAD ve ImGui’nin OpenGL backend’i derlenmez. Arayüz ve bağımsız ajan BGFX kompozitörünü kullanır.

| Bileşen | Sorumluluk |
| --- | --- |
| `gfx::Device` | Native pencere/cihaz yaşam döngüsü, katı API seçimi, çerçeve ve sıralı pass kimlikleri. |
| `gfx::Texture`, `gfx::Surface` | Kullanımına göre biçimlenen R8/RGBA8 kaynaklar, piksel aktarımı, RAII ve staging readback. |
| `Compositor` | Katman sırası, klip zincirleri, grup izolasyonu, 512 px karolar, bütçe ve çıktı önizlemesi. |
| `CompositePass` | Çizim, ölçekleme ve maske/ton/karışım gölgelendiricileri. |
| `gfx::ImGuiRenderer` | ImGui indeksli çizimleri, scissor ve dinamik font dokuları. |

İşlem sözleşmesi straight-alpha RGBA8, ilk satır üstte, örtücü katman kompoziti ve ayrı R8 maske. 2D gölgelendiriciler sabit BGFX kaynaklarıyla derlenip çalıştırılabilir dosyaya gömülür. Kompozit pass, 8 bit paketlemeyi açıkça yapar ve kayan nokta eşiklerinde sabit bir eşitlik kuralı uygular. Çıktı PNG/JPEG yazıcısı ve GSP proje biçimi değişmez. BGFX görüntü okuması çerçeve numarasına bağlı staging doku kullanır; iptal edilen asenkron çıktı belleği aktarım tamamlanmadan serbest bırakılmaz.

## Backend seçimi

Workspace → Graphics settings üzerinden bir sonraki açılışta kullanılacak arka ucu seç. Etkin renderer ayrı gösterilir. Normal kapatma ve yeniden açma gerekir; açık belge varken cihaz yerinde değiştirilmez. Kayıtlı seçim açılamazsa BGFX Auto yeniden denenir ve ayarlarda uyarı gösterilir. Komut satırı/sınama için `GRAPHITE_BACKEND=opengl` veya `GRAPHITE_BACKEND=vulkan` katı seçimdir.

Linux X11: Vulkan ve OpenGL. Windows hedefi: Direct3D 12, Vulkan ve OpenGL. macOS hedefi: Metal. Native Windows ve macOS sonucu Linux’taki yazılım GPU testiyle doğrulanmış sayılmaz. Wayland’ın yerel pencere yolu bu dalda yoktur; Linux masaüstü X11/XWayland ister. 3D boyama kapsam dışıdır.
