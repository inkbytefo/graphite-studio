# A09 · Büyük belge yolu

## Sınırlı kompozit geçici belleği

Bir kompozitör varsayılan en çok **512 MiB** RGBA8 çalışma yüzeyi ayırır. İki hedefli kompozit yüzeylerinde piksel başına 8 bayt, ölçeklendirilmiş önizleme dokusunda piksel başına 4 bayt sayılır. Kaynak katman dokuları, geçmiş ve sürücü içi bellek bu bütçeye dahil değildir. Boyut değiştiğinde eski ara yüzeyler önce bırakılır; önizleme, gerekli kompozit yüzeylerinin önüne geçmez.

Bütçe veya OpenGL yüzeyi hatasında belge ve geçmiş değiştirilmez; tuvalde hata gösterilir. Export ve ajan önizlemesi de hatayı bildirir. Bu sınır büyük/gruplu belgelerde erken ve görünür hata vermek içindir. Karo tabanlı kompozit motorunun veya fiziksel GPU ölçümünün yerine geçmez.

Doğrulama: `editor-opengl` düşük bütçeli bir grup kompozitini güvenle reddeder, kaynağın ve geçmişin değişmediğini doğrular, sonra aynı kompozitörle daha küçük bir belgeyi oluşturur. A08 karşılaştırması için Windows/RTX sonuçları ayrı kaydedilmelidir.
