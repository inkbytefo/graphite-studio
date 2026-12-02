# Graphite Studio ile başlama

## Derleme

C++20 derleyicisi, CMake 3.21+, Git ve testler için Python 3 gerekir. Grafik motoru BGFX’tir. Windows’ta Visual Studio C++ masaüstü araçları kullanılabilir. Linux’ta GLFW için masaüstü geliştirme başlıkları gerekir. Debian ve Ubuntu’da X11 derlemesi için `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev libglx-dev` paketleriyle `-DGLFW_BUILD_WAYLAND=OFF` kullanın.

```sh
python3 -m pip install Jinja2
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux’ta `./build/GraphiteStudio` ile çalıştırın. Visual Studio jeneratörü kullanıldığında uygulama `build/Release/GraphiteStudio.exe` yoluna çıkar. Windows kaynak dosyaları UTF-8 olarak derlenir. Linux GPU testleri BGFX OpenGL ve Vulkan’ı ayrı çalıştırır.

Açılış ekranından yumuşak bir geçişle editöre geçilir. Esc açılışı atlar. Bir dosya ile başlatırsanız belge doğrudan açılır. Boş açılışta yeni belge oluşturabilir, dosya açabilir veya son üç belgeden birini önizlemesiyle seçebilirsiniz.

## Düzenleme

Yeni belge kartları tuval oranını gösterir. Bir önayar seçtiğinizde genişlik, yükseklik ve PPI doldurulur. Bu değerleri elle değiştirebilirsiniz.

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
| Katman dönüşümü | Ctrl+T / **Layer → Transform layer** |
| Katman oluştur / çoğalt | Ctrl+Shift+N / Ctrl+J |
| Birden çok katman seç | Ctrl+tıklama ile tekil seçim, Shift+tıklama ile aralık |
| Katmanları grupla / grubu çöz | Ctrl+G / Ctrl+Shift+G |

Katmanlar listesinde piksel veya maske minyatürüne tıklayarak fırça hedefini seçin. Siyah bir maske fırçası katmanı gizler, beyaz gösterir. **+ Tone** ile parlaklık/kontrast ekleyip değerleri Properties panelinden ayarlayın. **Workspace** menüsünden panel görünürlüğünü ve varsayılan yerleşimi yönetebilirsiniz.

**+ Group** yeni grup oluşturur. Grubun yanındaki ok, çocuk katmanları açar veya kapatır. **Duplicate** ve **Delete**, etkin grup doluysa maskeleri ve çocukları dahil tüm alt ağacı işler. Kilitli bir çocuk, grubun silinmesini veya taşınmasını engeller. Kopya ayrı kimlik ve piksel verisi kullanır; kaynak değişmez.

Ctrl veya Shift ile birden çok satır seçin ve seçili satırlardan birini sürükleyin. Diğer satırların üst yarısına bırakmak seçim bloğunu hedefin üstüne, alt yarısına bırakmak altına taşır. Bir grubun içine taşımak için bırakırken Alt tutun. Altın çizgi veya çerçeve hedefi gösterir; geçersiz hedefte uyarı çıkar ve belge değişmez. **Up** ve **Down** aynı seviyedeki seçim bloğunu taşır. Her başarılı işlem tek geri alma adımıdır.

Kırpma maskesini Layer menüsünden veya katman bağlam menüsünden oluşturabilirsiniz. Geçerli taban katmanı kırpılan katmanın altındaki aynı seviyede bulunur. Taşıma taban ilişkisini bozacaksa kırpılan katmanları tabanlarıyla birlikte seçin.

### Grup görünümünü koruma ve birleştirme

- **Layer → Merge down**, aynı gruptaki bitişik normal karışımlı rasterları ve grupları tek katmana indirir. Alt katman kesintisiz kırpma çiftinin tabanıysa üstteki kırpılmış katman da bu çifte dahil edilebilir. Dışarıda kırpılmış takipçi kalırsa işlem reddedilir.
- **Layer → Merge visible**, görünür kök katmanlar ve grupları görünür kompozitle değiştirir; bağımsız gizli kök katmanlar aynen kalır. Hiçbir birleştirme veya rasterleştirme kilitli kaynağı ya da görünür bir grubun içinde gizli çocuğu sessizce kaldırmaz. İşlem geçersizse gerekçe alt çubukta görünür.
- **Layer → Rasterize group**, grup maskesini, opaklığını ve çocukların kompozitini tek piksel katmanına işler. Grubun dış karışım ve kırpma ilişkisi korunur.
- **Layer → Ungroup layers** görünüme etki eden bir grup için Önce/Sonra önizlemesi sunar. **Ungroup and discard effects** çocukları düzenlenebilir bırakır, ancak grup maskesini, opaklığını, görünürlüğünü, karışımını veya izolasyonunu kaldırabilir. **Rasterize group** görünümü korur; **Cancel** hiçbir değişiklik yapmaz. Grup haricî bir kırpma zincirine bağlıysa grup çözme yerine rasterleştirin.

### Tahribatsız tuval kırpma

**Edit → Crop canvas** ile kaynak tuval üzerinde bir kutu çizin veya konumu ve boyutu piksel olarak girin. Oran menüsünden serbest ya da sabit oran seçebilirsiniz. Gölgelenen alan değişiklik onaylanana kadar yalnızca önizlemedir. **Apply crop** ile uygulayın; **Cancel crop** veya Esc belgeyi değiştirmeden çıkar. Uygulanan kırpma tek adımda geri alınır. **Edit → Reveal source canvas** görüntüyü tekrar kaynak boyutuna getirir. Export görünür kutuyu 0,0 başlangıcından yazarken GSP v6 gizlenen pikselleri ve kutuyu birlikte saklar.

Katman dönüşümü bir rasterin özgün piksel ve maske verisini korur. **Layer → Transform layer** veya **Properties → Transform layer…** ile konum, ölçek, dönüş, yansıma ve pivotu tuval üzerinde önizleyin. **Lock proportions** var olan ölçek oranını korur. **Apply transform** tek bir geri alma adımı ekler; **Cancel transform** veya **Esc** belgeyi değiştirmez. Pivot katmanın yerel piksel koordinatındadır; saat yönünde dönüş pozitiftir. Yeniden ölçekleme ve dönüş özgün piksellerden, en yakın piksel ile hesaplanır. Fırça çapı katman uzayındadır ve katmanla birlikte ölçeklenir. Dönüşüm metadatası GSP v7 ile kaydedilir; eski proje sürümleri açılmaya devam eder.

## Fırça ve kalem

Fırça veya Silgi seçiliyken üst şeritteki **Brush…** düğmesi uç, akış, aralık, yumuşatma, basınç ve hazır ayarları açar. Dört hazır ayar (**Default**, **Fine ink**, **Soft shade**, **Square marker**) ön plan rengini değiştirmez. Aralık fırça çapına göre ölçülür. Akış, her damgada biriken miktarı azaltır; yumuşatma sürükleme boyunca çizgiyi dengeler ve bırakıldığında son konuma yetişir.

Fare tam basınçla çalışır. X11'de uygulama bir XInput2 mutlak basınç ekseni görüyor mu bildirir. Windows'ta Windows Ink doğrulaması geçerli bir kalem basıncı örneği alındıktan sonra gösterilir. Basınç bulunamadığında veya platform yolu desteklenmediğinde fare çalışmaya devam eder. Wayland'a özel yerel tablet yolu yoktur. Fiziksel kalem doğrulaması için üretim Windows/X11 sürümünde hafiften kuvvetliye doğru bir çizgi çekip boyut ve opaklığı ayrı ayrı kontrol edin.

## İkonlar ve uygulama logosu

**Workspace → Icon library** bütün ikonları gösterir. Soluk çizilenler yol haritasındaki araçlara aittir. Araç şeridindeki renk düğmeleri ön ve arka rengi değiştirir veya varsayılan renklere döner. **Workspace → Window** pencere işlemlerine erişim sağlar.

İkon ve logo kaynakları `resources` altında SVG olarak bulunur. Kaynakları düzenledikten sonra Inkscape kurulu bir ortamda `python3 tools/render_brand_assets.py` ile PNG çıktılarını yenileyin. CMake hazır PNG dosyalarını uygulamaya gömer ve normal derleme sırasında Inkscape gerekmez.

[Silent Orbit orijinali](../resources/artwork/silent-orbit-original.png) 1536 × 1024 PNG olarak depoda bulunur. Açılış ve karşılama ekranları, birlikte kullandıkları `resources/startup-study.jpg` dosyasını uygulamaya gömer.


Seçim araç şeridinde **Marquee → Rectangle / Ellipse** ve **Lasso → Freehand / Polygon** biçimleri bulunur. Poligonda köşeleri tıklayın; çift tıklama veya Enter ile bitirin, Esc ile iptal edin. **Replace, Add, Subtract, Intersect** modlarını araç şeridinden seçin; sürükleme veya ilk köşe sırasında Shift, Alt ve Shift+Alt sırasıyla ekleme, çıkarma ve kesişim sağlar. **Select** menüsünde Invert, Expand, Contract ve Feather bulunur. **Make mask** yumuşak kapsamı koruyarak seçimi katman maskesine aktarır. Bu işlemler mevcut kırpmanın görünür sınırlarına bağlıdır.

## Renk ve ton

**Layer → Hue / Saturation** özgün katmanı değiştirmeden tonu −180°…180° döndürür ve doygunluğu −100%…+100% ayarlar. **Curves → Curve channel** ile RGB ana eğrisini ya da tek bir kırmızı, yeşil veya mavi kanalı düzenleyin. Önce ana eğri, sonra kanal eğrisi uygulanır. **Reset channel** yalnızca o kanalı sıfırlar.

**Properties → Preset** seçilen ayarlama katmanına hazır bir başlangıç verir. Uygulanan değerler düzenlenebilir ve tek adımda geri alınır. **Histogram** bölümündeki kanal menüsü parlaklık, kırmızı, yeşil ve mavi dağılımlarını gösterir; tamamen şeffaf pikseller sayılmaz. GSP v8 Hue / Saturation ve ayrı kanal eğrilerini saklar. Eski projelerde kanal eğrileri varsayılan olarak düz kalır.

## Klavye ve erişilebilirlik

**Workspace → Accessibility…** (`Ctrl+Shift+F6`) arayüzü büyütür, görünür klavye odağını ayarlar ve komut/araç kısayollarını değiştirir. `Ctrl+F6` editör panelleri arasında dolaşır. Kısayol ve ekran okuyucu doğrulama sınırları [masaüstü erişilebilirlik belgesinde](desktop-accessibility.md) kayıtlıdır.

### Linux CI ile aynı doğrulama

GitHub'daki **Linux · Release · BGFX OpenGL and Vulkan** işinin derleme ve test kapıları yerelde de aynıdır. Yukarıdaki derleme bağımlılıklarına `ninja-build`, `libgl1-mesa-dri`, `mesa-vulkan-drivers`, `mesa-utils`, `xvfb` ve `xauth` ekleyin. CTest JUnit raporu için CI çalıştırıcısında CMake 3.21 veya üstü gerekir.

```sh
python -m pip install --requirement ci/requirements.txt
bash ci/linux.sh build
bash ci/linux.sh test
```

Test komutu bir ekran yoksa Xvfb açar; mevcut bir X11 ekranı varsa onu kullanır. Mesa llvmpipe ve lavapipe kullanılabilir. Çekirdek, belge bütünlüğü, BGFX OpenGL/Vulkan, erişilebilirlik ayarları ve iki ajan protokol testi açıkça beklenir. Eksik veya atlanan test başarı sayılmaz.
