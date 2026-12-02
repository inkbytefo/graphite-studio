# OpenGL kompozit ve tuval

Graphite Studio OpenGL 4.5 Core ve doğrudan durum erişimi kullanır. İki RGBA8 hedefindeki kompozit, katmanları alttan üste işler. Maske ayrı bir R8 dokusudur. Boyama ve taşıma sırasında aynı tuval koordinat sistemi kullanılır. Doku ve proje satırı 0, görüntünün üst satırıdır. PNG dışa aktarılırken GPU verisi bu sırayla okunur.

Kayıt ve export farklıdır. Kayıt kaynak rasterleri, maskeleri ve editör parametrelerini yazar. Export görünür katman ve ayarlamalardan tek görüntü üretir. Merge Visible da aynı kompozitten yararlanır ve gizli katmanları saklar. Merge Down, alttaki katmanlarla etkileşimi korumak için görünür, kilitsiz, Normal karışımlı iki raster katmanda kullanılabilir.

CPU fırça motoru bir darbenin değişen dikdörtgenini işaretler. GPU rasteri gerektiğinde bu dikdörtgen kadar yüklenir. Geçmiş pikselleri CPU üzerinde paylaşılan bloklar halinde saklar, böylece GPU’dan piksel geri okuma fırça çizim yolunda yer almaz. Kompozit görüntüsü belge revizyonu değişene kadar yeniden kullanılır.

GPU testleri kaynak satır yönünü, PNG gidiş dönüşünü, ofseti, şeffaf zeminde alfa karışımını, maskeli ayarlamayı, görünür katman birleştirmesini ve OpenGL hata durumunu kontrol eder.
