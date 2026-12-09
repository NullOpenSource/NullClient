<p align="center">
  <a href="PROJECT_STORY_EN.md"><img src="../data/countryflags/GB.png" width="40" height="20" alt="English"> <strong>English</strong></a>
  &nbsp;&nbsp;
  <a href="PROJECT_STORY_TR.md"><img src="../data/countryflags/TR.png" width="40" height="20" alt="Türkçe"> <strong>Türkçe</strong></a>
  &nbsp;&nbsp;
  <a href="PROJECT_STORY_RU.md"><img src="../data/countryflags/RU.png" width="40" height="20" alt="Русский"> <strong>Русский</strong></a>
</p>

# Bu projeyi neden yaptım?

Matematik okurken kendime sık sorduğum bir soru var: Bir konuyu sınavda kullanabiliyor olmam, onu gerçekten anladığım anlamına geliyor mu? Bir vektörün ne olduğunu tanımlayabiliyorum, türev alabiliyorum, bir matris çarpımını hesaplayabiliyorum. Peki bu araçlar, karşımda sürekli değişen bir sistem olduğunda ne kadar işe yarıyor? Hata payı olan, beklemeyen, bazen modelime uymayan bir dünyada bunlarla bir şey kurabilir miyim?

Bu projede peşinden gitmek istediğim şey buydu. Hazır bir matematik probleminin sonuna ulaşmak yerine, problemin kendisini de tanımlamak zorunda olduğum bir ortam istedim. İki boyutlu bir oyun bunun için bana çok somut bir çalışma alanı verdi. Ekranda bir karakter, birkaç yüzey ve basit görünen hareketler var. Ama “biraz sonra ne olacak?” diye sormaya başladığımda bu basit görüntünün arkasından oldukça ilginç problemler çıktı.

Burada kendi oyun motorumu sıfırdan yazmadım. DDNet ve onun dayandığı projelerin sunduğu fizik ve yazılım altyapısını kullandım. Bu ayrımı özellikle önemsiyorum. Benim öğrenme çalışmam; mevcut bir sistemi anlamak, ona ek hesaplama katmanları eklemek ve bu katmanların gerçek zamanlı bir uygulamayla nasıl birlikte yaşayacağını araştırmak üzerine kurulu. Temeli sağlayan geliştiricilerin emeğini kendi katkımla karıştırmak istemiyorum.

## Formülden davranışa geçmek

İlk bakışta bir karakterin gelecekteki konumunu bulmak basit görünüyor: konumuna hızını ekle, hıza da ivmeyi ekle. Bir noktaya kadar gerçekten böyle. Fakat sonra bir yüzeye temas ediyorsun, bir bağlantı geriliyor, hareket durumu değişiyor ya da başka bir nesne devreye giriyor. Sistemin farklı parçaları farklı kurallara göre davranmaya başlıyor.

Burada öğrendiğim önemli şeylerden biri, her problemi tek bir düzgün fonksiyon gibi düşünmemek oldu. Bu dünya ayrık zamanlı ve durum geçişleri içeriyor. Bir tick önce doğru olan ifade bir tick sonra farklı bir dalın içine girebiliyor. Çarpışmalar ve temaslar, yalnızca konumdan oluşan bir modelin yeterli olmadığını gösteriyor. Hangi durumda olduğumu bilmeden bir sonraki durumu güvenilir biçimde hesaplayamıyorum.

Bu yüzden projemi sadece “lineer cebir uygulaması” diye anlatmak da doğru olmaz. Lineer cebirin çok somut yerleri var; ancak aynı derecede önemli olan hesaplamalı geometri, nümerik yöntemler, graf arama ve kısıtlı karar verme. Bazen bir iç çarpım, büyük bir matris hesabından daha belirleyici oluyor. Bazen de sorun matematiksel ifadede değil, o ifadeyi kullandığım modelin eksik olmasında çıkıyor.

## Bir konumdan çok, birden fazla olası gelecek

Beni asıl düşündüren soru, bir hareketin sonucunu bulduktan sonra ortaya çıktı: Başka bir hareket yapsaydım ne olurdu?

Bu soruya yanıt verebilmek için mevcut dünya durumundan ayrılmış simülasyonlar üzerinde aday hareket dizilerini ilerletmek gerekiyor. Her aday, konumun ve hızın farklı bir geleceğini üretiyor. Buradaki önemli ayrıntı, denediğim geleceğin gerçek dünyayı değiştirmemesi. Bir kopyanın başka bir kopyayla farkında olmadan bağ paylaşması, hesapladığım şey doğru görünse bile temel bir güvenilirlik sorunu oluşturuyor. Dünya kopyalarının sahiplik ve bağlantı ilişkileri bu nedenle yalnızca bir C++ ayrıntısı değil; deneyin geçerliliğinin parçası.

Daha sonra bu geleceklere bir değer vermek gerekiyor. Hedefe en çok yaklaşan hareketi seçmek tek başına yeterli değil. O hareket karakteri yüksek hızla tehlikeye götürebilir. En az hareket eden seçenek de güvenli görünebilir ama kullanıcının ilerleme isteğini tamamen silebilir. Dolayısıyla “iyi” davranışın ne olduğunu birden fazla ölçüt üzerinden tanımlamak zorunda kaldım.

Son konum hatası, hızın yönü, riskli bölgede geçirilen süre, kullanılabilen hareket kaynakları ve kullanıcının girdisinden sapma aynı değerlendirmede buluşuyor. Bunların ağırlıklarını değiştirmek davranışı değiştiriyor. Bu bana optimizasyonun sadece minimum aramak olmadığını gösterdi: Hangi niceliği küçülttüğüm, aslında nasıl bir davranış istediğimi söylüyor. Kötü tanımlanmış bir amaç fonksiyonunu çok iyi optimize etmek, yine kötü bir sonuç üretebiliyor.

Bir başka önemli ayrım da planın sonundaki durumdu. Kısa bir simülasyon boyunca sorun yaşamamak, sonrasında hareket alanı kaldığı anlamına gelmiyor. Sistem ufkun hemen ötesinde başarısız olacaksa, yalnızca ufku başarıyla tamamladığını söylemek yanıltıcı. Bu nedenle son durumun devamını ve momentumun karakteri nereye taşıyacağını da düşünmek gerekti. Bu, geleceğin tamamını bilmek değil; sonlu ufkun yarattığı kör noktayı biraz daha dürüst değerlendirmek.

## Aynı matematiksel ifade, farklı sayısal sonuç

Yörünge denklemleri üzerinde çalışmak, kâğıttaki çözüm ile bilgisayardaki çözüm arasındaki farkı çok görünür hâle getirdi. İkinci derece bir denklemin köklerini bulmak tanıdık bir işlem. Fakat çok küçük eğrilikte, neredeyse dikey doğrultuda veya birbirine çok yakın iki sayı çıkarıldığında mesele yalnızca doğru formülü yazmak olmuyor.

Sıfıra yaklaşan bir paydayı genel durumun içinde bırakmak yerine ayrı bir durum olarak ele almak gerekiyor. Negatif diskriminantı yok saymak yerine modelin o noktaya çözüm üretmediğini kabul etmek gerekiyor. Bulunan kökün pozitif bir zaman mı, yoksa fiziksel olarak anlamsız bir sonuç mu olduğunu da kontrol etmek gerekiyor.

Bazı ifadeleri rasyonelleştirmek burada özellikle öğreticiydi. Cebirsel olarak eşdeğer iki yazımdan biri, kayan nokta aritmetiğinde daha güvenilir olabiliyor. Bu, sayısal analizi yalnızca “daha fazla basamak kullanmak” olarak düşünmemem gerektiğini gösterdi. Hesabı nasıl kurduğum da elde ettiğim bilgi kadar önemli.

Üstelik analitik çözüm bulmak yolun tamamı değil. Bir yörüngenin denkleme göre hedefe ulaşması, aradaki geometriden geçebileceği anlamına gelmiyor. Harita üzerinde kesişim ve çarpışma kontrolleriyle modelin sonucunu bir araya getirmek gerekiyor. Böylece ayrı ayrı doğru olan hesapların birlikte de anlamlı olup olmadığını sınamış oluyorum.

## En kısa yol ile uygulanabilir yol arasındaki fark

Bir rota arama algoritması eklemek de başlangıçta basit görünen ama ayrıntıları önemli olan işlerden biriydi. Harita üzerinde komşu hücreleri bağlayıp hedefe gitmek mümkün. Fakat bir karakterin hareketi, ızgara üzerinde serbestçe kayan bir noktanın hareketi değil. Bazı yönlere ilerlemek daha kolay, bazı geçişler daha maliyetli ve bazı çapraz bağlantılar karakterin boyutu nedeniyle gerçekte mümkün değil.

Bu yüzden rota maliyetine yalnızca mesafeyi koymak yeterli olmuyor. Grafın kenarlarının fiziksel anlamını da düşünmek gerekiyor. A* aramasında kullandığım sezgisel tahminin, maliyet modelimle tutarlı olması gerekiyor. Haritada birbirine komşu iki boşluğun köşesinden geçmek, karakterin gerçekten sığabileceğini göstermiyor.

Burada bulduğum çözümü benzersiz bir buluş gibi sunmuyorum. A*, maliyet fonksiyonları ve geometrik kontroller bilinen yöntemler. Benim için değerli olan, bunları bir araya getirirken varsayımlarını koruyabilmek ve karşılaştığım somut hataları hangi varsayımın ürettiğini bulabilmekti. Bir yöntemin adını bilmek ile onu hareketli bir sistemin içine yerleştirmek aynı deneyim değil.

## Öğrenen bir sistem kurmaya çalışmak

Projenin öğrenme tarafı, bir sonraki adımı kurallarla hesaplamaktan farklı bir soruyu ele alıyor: Bir politika, deneyimden işe yarayan davranışlar öğrenebilir mi?

Burada lineer cebir doğrudan hesaplamanın içinde. Gözlem vektörü ağırlıklarla çarpılıyor, bias ekleniyor, doğrusal olmayan aktivasyondan geçiyor ve farklı karar başlıklarına aktarılıyor. Mevcut küçük ağda 132 gözlem girdisi ve 24 nöronlu bir gizli katman var. Bu sayılar büyük bir model iddiasından çok, hesap maliyeti ile temsil kapasitesi arasında kurulmuş deneysel bir tercih.

Ancak ağırlıkları güncelleyen bir kod yazmak, öğrenmenin düzgün çalıştığı anlamına gelmiyor. Ödülün ne zaman verildiği, cezanın nasıl tanımlandığı, keşif davranışı ve değerlendirme koşulları sonucu değiştiriyor. Çok kez tesadüfen hedefe ulaşmak, aynı görevi tutarlı biçimde öğrendiğinin kanıtı değil. Bir kez iyi sonuç veren kayda sürekli dönmek de daha iyi öğrenme anlamına gelmeyebiliyor; optimizasyonun birikmiş durumunu tekrar tekrar geri almak ilerlemeyi kesebiliyor.

Bu nedenle son eğitim kaydı ile değerlendirmede en iyi seçilmiş kaydın anlamlarını ayırmak önemli. Değerlendirme koşularının yeniden gradyan üretmemesi de aynı düşüncenin bir parçası. Eğitimde gördüğüm başarıyı değerlendirmeye sızdırırsam, kendime olduğundan iyi görünen bir sonuç sunmuş olurum.

Bu alan hâlâ deneysel. Uzun ve daha önce görülmemiş parkurlarda tutarlılık, görevler arasında genelleme ve öğrenmenin maliyeti tamamlanmış problemler değil. Projenin içinde öğrenme kodu bulunmasını, genel bir oyun oynama problemini çözmüş olmakla eşitlemiyorum.

## Hesabı zamanında bitirmek de problemin parçası

Bu projede performansı yalnızca “FPS yüksek olsun” diye düşünmedim. Karar sisteminin geç kalması, hesapladığı sonucun geçerliliğini azaltabiliyor. Yani süre, matematiksel modelin dışında kalan bir süs değil; uygulamanın işe yarayıp yaramadığını belirleyen bir koşul.

Bunun için her yavaşlamada ilk tepkinin daha az aday denemek olmaması gerektiğini gördüm. Önce tekrar eden işi aramak daha anlamlı. Aynı durum gereksiz yere tekrar mı hazırlanıyor? Etkin olmayan bir zamanlayıcı için de aynı pahalı yol mu izleniyor? Önceden hazırlanmış bir sonuç yeniden kullanılabilir mi? Veriler birlikte işlenmeye uygun mu?

Bazı durumlarda SIMD ile birkaç veri öğesini birlikte karşılaştırmak yardımcı oluyor. Fakat burada da önemli olan, iş yapılmayan öğeleri atlamak ile gerekli bir durum geçişini atlamak arasındaki fark. Hızlanırken sistemi farkında olmadan başka bir sisteme dönüştürmemek gerekiyor. Bu yüzden “daha hızlı” gözlemini, “aynı soruyu hâlâ doğru yanıtlıyor mu?” sorusundan ayırmamaya çalışıyorum.

## Bu çalışmayı nasıl paylaşmak istiyorum?

Projenin otomasyon ve oyuncu etkileşimlerini etkileyen parçaları var. Bunların rekabetçi oyunda başkalarının deneyimini değiştirebileceğinin farkındayım. Matematik öğrenmek için geliştirmiş olmam, her kullanım biçimini kendiliğinden uygun hâle getirmiyor. Bu yüzden çalışmayı resmî istemci gibi sunmak veya teknik bir açıklamayla etkisini görünmez kılmak istemiyorum. Deneylerin yapılacağı ortamın kuralları ve diğer insanların rızası önemli.

Açık kaynak paylaşımında göstermek istediğim şey, “ben kusursuz bir sistem yaptım” iddiası değil. Hangi problemi nasıl modellediğimi, hangi bilgiyi kullandığımı, nerede yaklaşık düşündüğümü ve hangi sınırları aşamadığımı göstermek istiyorum. Bir inceleyen kişi sonuca katılmayabilir; ama hangi yoldan geldiğimi okuyabilmeli ve iddiayı kodla karşılaştırabilmeli.

Bu geliştirme sürecinde hazır kütüphanelerden, mevcut açık kaynak projelerden ve yapay zekâ destekli araçlardan yararlandım. Bu katkıları yokmuş gibi anlatmak yerine, kendi çalışma alanımı açıkça ayırmak istiyorum. Ortaya çıkan sistemi değerlendirmek için en anlamlı ölçütün de büyük kelimeler değil; açıklanabilir yöntemler, tekrar üretilebilir testler ve sınırları açıkça belirtilmiş sonuçlar olduğunu düşünüyorum.

Bir matematik öğrencisi olarak bu projeden beklediğim en değerli şey, bildiğimi sandığım konuların gerçek bir uygulamanın içinde nasıl davrandığını görebilmekti. Bazen sonuç bir formül oldu, bazen bir veri yapısı, bazen de daha önce doğru sandığım bir varsayımı bırakmak. Benim için matematik ile yazılımın birleştiği yer tam olarak burası: soyut bir fikri çalışır hâle getirirken, onu hangi koşullarda savunabileceğimi de öğrenmek.
