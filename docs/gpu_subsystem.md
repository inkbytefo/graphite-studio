# OpenGL kompozit ve tuval

Graphite Studio OpenGL 4.5 Core ve doğrudan durum erişimi kullanır. Kompozit katmanları alttan üste işler. Ana kompozit iki RGBA8 hedefi arasında geçiş yapar. İç içe gruplar ve kırpma zincirleri için aynı düzeni kullanan ara yüzeyler gerektiğinde ayrılır. Grup maskesi ve opaklığı çocuk kompozitine uygulanır. Kırpılan katmanlar tabanın alfa kapsamını korur. Maske ayrı bir R8 dokusudur. Boyama ve taşıma sırasında aynı tuval koordinat sistemi kullanılır. Doku ve proje satırı 0, görüntünün üst satırıdır. PNG dışa aktarılırken GPU verisi bu sırayla okunur.

Kayıt ve export farklıdır. Kayıt kaynak rasterleri, maskeleri ve editör parametrelerini yazar. Export görünür katman ve ayarlamalardan tek görüntü üretir. Düz katman yığınında Merge Visible aynı kompozitten yararlanır ve gizli katmanları saklar. Merge Down görünür, kilitsiz, Normal karışımlı iki raster katmanda kullanılabilir. Grup ve kırpma bulunan yığınlarda birleştirme şu anda devre dışıdır.

CPU fırça motoru bir darbenin değişen dikdörtgenini işaretler. GPU rasteri gerektiğinde bu dikdörtgen kadar yüklenir. Geçmiş pikselleri CPU üzerinde paylaşılan bloklar halinde saklar, böylece GPU’dan piksel geri okuma fırça çizim yolunda yer almaz. Kompozit görüntüsü belge revizyonu değişene kadar yeniden kullanılır.

GPU testleri kaynak satır yönünü, PNG gidiş dönüşünü, ofseti, şeffaf zeminde alfa karışımını, maskeli ayarlamayı, görünür katman birleştirmesini, iç içe grupları, kırpma alfa kapsamını ve OpenGL hata durumunu kontrol eder.
