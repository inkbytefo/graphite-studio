# A09 · Büyük belge yolu

## Karo tabanlı kompozit ve sınırlı GPU belleği

Kompozitör 512 × 512 piksele kadar karo işler. Katman grubu, maske ve kırpma zinciri için gereken ping-pong yüzeyleri karo boyutunda kalır ve sonraki karoda yeniden kullanılır. Canvas, histogram, önizleme ve export için yine tek bir tam çözünürlüklü RGBA8 çıktı tutulur. Tek karoya sığan belgede ek çıktı dokusu ayrılmaz. Kenar karoları yalnızca kalan alanı kopyalar. Katman ve maske örneklemesi mutlak kaynak koordinatlarını, grup ve kırpma tamponları karo içi koordinatları kullanır.

Varsayılan **512 MiB** bütçe, etkin iki hedefli yüzeyleri (karo pikseli başına 8 bayt), birleştirilmiş çıktı dokusunu (tuval pikseli başına 4 bayt), ölçeklendirilmiş önizlemeyi ve PBO'yu içerir. Kaynak katman dokuları, geçmiş ve sürücü içi bellek bu bütçeye dahil değildir. Yeni boyutta kullanılmayan ara yüzeyler bırakılır; aynı boyutta daha düz bir bileşim tamamlandığında kullanılmayan derinlik tamponları bırakılır. Bütçe ya da OpenGL yüzeyi hatasında belge ve geçmiş değiştirilmez; tuval, export ve ajan önizlemesi hatayı bildirir.

`editor-opengl`, tek karo referansı ile çok karolu sonucu bayt düzeyinde karşılaştırır: 67 × 45 ve 16 px karo; iç içe gruplar, kırpma zinciri, katman ve grup maskeleri, kaydırma, yansıtma/döndürme, kırpma, doğrusal küçültme, PBO, Merge Down ve grup rasterleştirme. 1025 × 769 iki iç içe grup örneğinde varsayılan 512 px karolarla üç etkin yüzey çifti ve tek çıktı **9,01 MiB** sayılır; eski tam boyut yaklaşımı aynı üç çift için **18,04 MiB** gerektirir ve 11 MiB test bütçesinde reddedilir. Bu sayılar algoritmik yüzey boyutudur, sürücü/VRAM veya kare hızı ölçümü değildir.

Ek ölçek denemesi: `./build/graphite_tests --tile-metrics` komutunu çalışan OpenGL bağlamında çalıştırın. Linux llvmpipe (LLVM 19.1.7) üzerinde bir raster ve iki iç içe grup, kaynak yüklemesi dahil ilk kompozit ve son piksel kontrolü:

| Tuval | Sayılan kompozit belleği | İlk kompozit |
| --- | ---: | ---: |
| 3840 × 2160 | 39.469.056 bayt (37,64 MiB) | 272 ms |
| 7680 × 4320 | 139.001.856 bayt (132,56 MiB) | 1.361 ms |

Bu tek bir yazılım renderı koşusudur; 4K/8K üretim belgesi, fırça gecikmesi veya RTX/Windows performansı değildir. Prototip her belge revizyonunda tüm görünümü yeniden birleştirir; kaba karo belleği sınırı, yalnızca kirli karoları kompoze ettiğimiz anlamına gelmez.

## Asenkron önizleme prototipi

`BeginAsyncPreview` kırpılmış ve gerekiyorsa küçük önizleme dokusundan bir PBO'ya piksel kopyası sıraya alır. `PollAsyncPreview` çiti sıfır beklemeyle kontrol eder ve ancak tamamlanan veriyi CPU'ya kopyalar. Yalnızca bir PBO işi aynı anda etkin olabilir, belleği aynı bütçededir. İptal sonucu atar ve çit tamamlanmadan yeni iş kabul etmez. İş, belgeye işaretçi tutmaz; çağıran taraf düzenleme veya belge değişiminde bekleyen sonucu atabilir. İşlemler aynı GL bağlamı üzerinde yapılır; sahneyi yeniden kompoze etmek veya sürücünün komut kuyruğunu hazırlamak yine zaman alabilir.

Mevcut istemcilerin eşzamanlı önizlemesi aynı hazırlama yolunu kullanır. OpenGL testi kırpma/ölçekleme için eşzamanlı ve PBO sonuçlarını bayt düzeyinde karşılaştırır; iptali sınar ve kuyruk/sonuç zamanlarını örnekler. Küçük yazılım GPU örneği hız artışı veya donanımsal gecikme hedefi değildir.

## Arka planda kayıt ve export

Masaüstünde aynı anda tek dosya işi çalışır. Kayıt, belge ve geçmişe dokunmadan değişmez raster/maske karolarını yakalar. İşçi GSP biçimini değiştirmeden karoları 64 satırlık şeritlerden yazar; en geniş RGBA belgesinde şerit en çok **2 MiB**'dır. Export, PBO üzerinden görünen alanı ana GL bağlamında okur ve piksel verisini kodlayıcı işçiye taşır. İlerleme ve İptal, dosya işi penceresinde gösterilir. PNG/JPEG kodlayıcısı kesilmez; iptal, kodlama bitse dahi yayından önce uygulanır. İşçi aşamasında hiçbir yeni yazı mevcut dosyaya yönelmez: tamamlanan geçici dosya atomik yayımlanır. Yeni hedef, sonradan oluşmuş olsa bile açık onay yoksa üzerine yazılmaz. Daha yeni düzenleme varsa eski revizyonun kaydı belgeyi temiz saymaz. Kaydet ve Kapat işlemi yalnızca ilgili kaydın sonucuyla kapanır.

`editor-core` tek ve artık kenar karoları olan RGBA ve maskeyi tekrar açar, kayıt sırasında ve yayından hemen önce iptali dener, eski dosyayı/staging temizliğini ve yeni revizyonun kirli kalmasını doğrular. Linux masaüstünde kısayollar ile yeni GSP kaydı ve 1024 × 768 PNG çıktısı ayrıca sınandı.

## Kurtarma ve ajan dosya işlemleri

Otomatik kurtarma değişmez belge karolarını arka planda seri hale getirir. Bitmiş geçici kayıt, yalnızca kaynak sekme halen açık ve kirliyse görünür kontrol noktasına atomik olarak çevrilir. Kaydetme veya kapatma bekleyen kaydı atar. Ani kapanma bitmiş önceki kontrol noktasını korur; henüz yayımlanmamış iş bir kurtarma kopyası olarak görünmez.

Bağımsız JSONL/MCP oturumları [dosya işi başlatma, durum ve iptal araçlarını](agent-editor.md#arka-planda-dosya-işleri) sunar. İş beklerken başlangıç revizyonu korunur. Eşzamanlı eski komutlar korunur ve canlı masaüstü ajanına yeni yazma yetkisi açılmaz.

**Ertelendi:** A08 temiz Windows/RTX 3060 temel ölçümleri ve donanımda 4K/8K gecikme/VRAM karşılaştırması. PBO çıkışı geçici GPU bütçesine tabidir; çok büyük veya çok iç içe belge bu sınırda görünür biçimde hata verebilir.
