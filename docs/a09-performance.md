# A09 · Büyük belge yolu

## Sınırlı kompozit geçici belleği

Bir kompozitör varsayılan en çok **512 MiB** RGBA8 çalışma yüzeyi ayırır. İki hedefli kompozit yüzeylerinde piksel başına 8 bayt, ölçeklendirilmiş önizleme dokusunda piksel başına 4 bayt sayılır. Kaynak katman dokuları, geçmiş ve sürücü içi bellek bu bütçeye dahil değildir. Boyut değiştiğinde eski ara yüzeyler önce bırakılır; önizleme, gerekli kompozit yüzeylerinin önüne geçmez.

Bütçe veya OpenGL yüzeyi hatasında belge ve geçmiş değiştirilmez; tuvalde hata gösterilir. Export ve ajan önizlemesi de hatayı bildirir. Bu sınır büyük/gruplu belgelerde erken ve görünür hata vermek içindir. Karo tabanlı kompozit motorunun veya fiziksel GPU ölçümünün yerine geçmez.

Doğrulama: `editor-opengl` düşük bütçeli bir grup kompozitini güvenle reddeder, kaynağın ve geçmişin değişmediğini doğrular, sonra aynı kompozitörle daha küçük bir belgeyi oluşturur. A08 karşılaştırması için Windows/RTX sonuçları ayrı kaydedilmelidir.

## Asenkron önizleme prototipi

`BeginAsyncPreview` kırpılmış ve gerekiyorsa küçük önizleme dokusundan bir PBO'ya piksel kopyası sıraya alır. `PollAsyncPreview` çiti sıfır beklemeyle kontrol eder ve ancak tamamlanan veriyi CPU'ya kopyalar. Yalnızca bir PBO işi aynı anda etkin olabilir, belleği aynı bütçededir. İptal sonucu atar ve çit tamamlanmadan yeni iş kabul etmez. İş, belgeye işaretçi tutmaz; çağıran taraf düzenleme veya belge değişiminde bekleyen sonucu atabilir. İşlemler aynı GL bağlamı üzerinde yapılır; sahneyi yeniden kompoze etmek veya sürücünün komut kuyruğunu hazırlamak yine zaman alabilir.

Mevcut istemcilerin eşzamanlı önizlemesi aynı hazırlama yolunu kullanır. OpenGL testi kırpma/ölçekleme için eşzamanlı ve PBO sonuçlarını bayt düzeyinde karşılaştırır; iptali sınar ve kuyruk/sonuç zamanlarını örnekler. Küçük yazılım GPU örneği hız artışı veya donanımsal gecikme hedefi değildir.
