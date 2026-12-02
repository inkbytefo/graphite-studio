# Faz A: kırpma, dönüşüm ve Silent Orbit

Başlangıç: `feature/layer-organization` dalındaki `f8a1277`.
Kabul sözleşmesi: [editör görev listesi](../../editor-task-list.md).

| Sıra | İş | Teslim kapısı |
| --- | --- | --- |
| 1 | A01 · Tahribatsız kırpma | Kırpma kaynak pikselleri ve katman konumlarını değiştirmez. Uygula/iptal, serbest ve sabit oran, geri alma, GSP turu ve PNG sınırı doğrulanır. GUI ile ajan, aynı çekirdek komutu kullanır. |
| 2 | A02 · Katman dönüşümü | Konum, açı, ölçek, yansıma ve pivot aynı piksel koordinat sözleşmesini kullanır. Maske ve seçim dönüşümle tutarlıdır. Tek onay tek undo kaydıdır. Tekrar dönüşüm ilk kaynaktan hesaplanır, GSP turunda korunur. |
| 3 | A03/A04 · Grup işlemleri | A03 alt ağaç kopyasını bağımsız kimlikler, maskeler ve kırpma sırasıyla sınar. A04 ancak A03 kabulünden sonra grup birleştirmesi ve piksel karşılaştırmasına geçer. |
| Paralel | Silent Orbit · Görsel dil | Mevcut illüstrasyon ve karşılama korunur. Renk ve ölçü rolleri tek adlandırılmış kaynakta tutulur. Önce/sonra açılış görselleri aynı çözünürlük ve durumla karşılaştırılır. |

## Doğrulama sırası

1. İlgili çekirdek ve protokol vakasını ekle, davranışın değişiklikten önce doğrulanmadığını göster.
2. Çekirdek ile UI/ajan bağlantısını uygula. Yeni proje verisini kaydetmeden önce eski GSP örneklerinin açılışını kontrol et.
3. Linux Release derlemesinde `ctest --test-dir build -C Release --output-on-failure` çalıştır. OpenGL testi atlandıysa geçti sayma.
4. Yerel uygulamayı aç, yol haritasındaki kullanıcı akışını GUI üzerinden dene ve sonucu kaydet.
5. Yalnızca doğrulanan kabul ölçütlerini tamamlandı olarak işaretle. Windows, gerçek GPU ve ekran okuyucu kontrolünü ayrı raporla.

Görsel çalışma, onaylanmış arayüzü yeniden tasarlamaz. GitHub'a gönderme veya ana dala birleştirme bu çalışma planına dahil değildir.
