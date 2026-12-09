<p align="center">
  <a href="README.md"><img src="data/countryflags/GB.png" width="40" height="20" alt="English"> <strong>English</strong></a>
  &nbsp;&nbsp;
  <a href="README_TR.md"><img src="data/countryflags/TR.png" width="40" height="20" alt="Türkçe"> <strong>Türkçe</strong></a>
  &nbsp;&nbsp;
  <a href="README_RU.md"><img src="data/countryflags/RU.png" width="40" height="20" alt="Русский"> <strong>Русский</strong></a>
</p>

<div align="center">

# Null

**Matematikten gerçek zamanlı kararlara.**

DDNet üzerinde fizik simülasyonu, sayısal yöntemler, hareket planlama ve öğrenme deneyleri.

**C++20 · Ayrık zamanlı simülasyon · Hesaplamalı geometri · Kısıtlı optimizasyon · Pekiştirmeli öğrenme**

[İndir](https://nullclient.fun) · [Projenin hikâyesi](docs/PROJECT_STORY_TR.md) · [Matematik ve mimari](#matematik-ve-mimari) · [Derleme](#derleme) · [Doğrulama](#doğrulama-ve-sınırlar) · [Köken ve lisans](#köken-katkılar-ve-lisans)

<br>

<a href="https://nullclient.fun"><img src="https://img.shields.io/badge/NULL_4.2_%C4%B0ND%C4%B0R-nullclient.fun-10B981?style=for-the-badge&logo=windows&logoColor=white&labelColor=0F172A" alt="Null Client 4.2 İndir — nullclient.fun" height="38"></a>

</div>

<table align="center">
<tr>
<td align="center" width="33%"><strong>MODELLE</strong><br><sub>Vektör geometrisi<br>Ayrık dinamikler</sub></td>
<td align="center" width="33%"><strong>PLANLA</strong><br><sub>Kısıtlı arama<br>Öğrenme deneyleri</sub></td>
<td align="center" width="33%"><strong>DOĞRULA</strong><br><sub>Tekrarlanabilir testler<br>Gerçek zaman bütçesi</sub></td>
</tr>
</table>


---

Bir matematik öğrencisi olarak bu projede ilgilendiğim soru, bir formülü yazabilmekten biraz daha ilerideydi: **Fiziksel bir sistemin bir sonraki durumunu hesaplayabilir, birden fazla olası geleceği karşılaştırabilir ve bunu kullanıcı beklemeden yapabilir miyim?**

Null, bu soruyu iki boyutlu, ayrık zamanlı bir oyun dünyasında araştırdığım kişisel bir mühendislik projesi. Derslerde öğrendiğim vektörleri, doğrusal dönüşümleri, olasılığı ve optimizasyon düşüncesini; belleği, işlem süresini, sayısal hataları ve kullanıcı etkileşimini de hesaba katan bir uygulamada bir araya getirmeye çalıştım.

Bu depo sıfırdan yazılmış bir oyun motoru değildir. **DDNet/Teeworlds tabanlı değiştirilmiş bir istemcidir ve resmî DDNet projesi değildir.** Hareket otomasyonu, hedefe yönelik yönlendirme ve oyuncu etkileşimlerini etkileyebilen karar bileşenleri içerir. Bunlar rekabetçi ortamda adil dengeyi değiştirebilir. Eğitim amacı, bu etkiyi veya sunucu kurallarını ortadan kaldırmaz; deneyler kendi haritalarında, yerel ortamlarda veya açıkça izin verilen sunucularda yapılmalıdır.

## Bu depoda ne incelenebilir?

| Çalışma alanı | Temel soru | Kullanılan yaklaşım |
| --- | --- | --- |
| Durum öngörüsü | Bir hareket dizisi birkaç tick sonra nerede sonlanır? | Motorun fizik kurallarıyla ilerletilen, canlı durumdan ayrılmış dünya kopyaları |
| Hareket planlama | Güvenlik, ilerleme ve kullanıcı niyeti birlikte nasıl değerlendirilir? | Aday eylem dizileri, sınırlı ufuklu simülasyon, ağırlıklı maliyetler ve güvenlik koşulları |
| Geometrik çözümleme | Bir doğrultu gerçekten açık mı, bir yörünge hedefe ulaşabilir mi? | Vektör işlemleri, kesişim testleri, ikinci derece denklemler ve uç durum ayrımları |
| Rota arama | En kısa görünen yol gerçekten uygulanabilir mi? | Maliyetli harita grafiği, A* araması ve köşeden geçiş kontrolleri |
| Öğrenme deneyleri | Deneyimden politika öğrenmek ile rastgele başarı nasıl ayrılır? | Kategorik actor–critic, PPO-clip, Adam, ayrı değerlendirme koşuları ve checkpointler |
| Gerçek zamanlı çalışma | Aynı hesap daha az gereksiz iş yapılarak üretilebilir mi? | Durum yeniden kullanımı, sınırlandırılmış işler, aktif veri seçimi ve SIMD |
| İncelenebilirlik | Bir karar neden verildi? | Tekrar oynatma araçları, tanı kayıtları ve aday yolların görselleştirilmesi |

Bunların her biri mevcut kodda karşılığı olan bir çalışma alanıdır. Bir yöntemin uygulanmış olması; bütün haritalarda doğru, küresel olarak optimal veya insan performansından üstün olduğunun kanıtı değildir.

## Matematik ve mimari

### 1. Dünya durumu bir ekran görüntüsünden fazlasıdır

Konum ve hız bir başlangıçtır; ancak tek başına yeterli değildir. Karakterin temas durumu, hareket girdisi, bağlantı durumu, çevredeki varlıklar, zamanlayıcılar ve sunucunun fizik parametreleri de bir sonraki adımı etkiler.

Bu düşünceyi şu geçiş modeli özetler:

$$
{\Large \mathbf{s}_{t+1}=F(\mathbf{s}_t,\mathbf{u}_t,\mathcal{M},\boldsymbol{\theta}).}
$$

Burada $\mathbf{s}_t$ durum, $\mathbf{u}_t$ girdi, $\mathcal{M}$ harita ve $\boldsymbol{\theta}$ fizik parametreleridir. Bu ifade motorun tek bir satırının kopyası değil, simülasyon katmanının matematiksel tarifidir. Çarpışma ve durum değişimleri nedeniyle $F$ genel olarak doğrusal değildir.

Dolayısıyla projeyi yalnızca “karmaşık matris işlemleri” olarak tanımlamak eksik olur. Ağırlık; **vektör geometrisi, parçalı davranan dinamikler, sayısal kararlılık ve zaman kısıtlı karar verme** üzerindedir. Matris–vektör çarpımları ise özellikle öğrenme modülünde doğrudan görünür.

### 2. Tahmin ile karar aynı işlem değildir

Bir aday hareketin sonucunu hesaplamak, onun uygulanması gereken hareket olduğunu göstermez. Hedefe yaklaşmak, yüksek hızla tehlikeye yönelmekten farklıdır. Sıfır hız güvenli görünebilir ama kullanıcının ilerlemesini tamamen durdurabilir. Kısa ufkun sonunda hayatta olmak da bir sonraki tickte kaçınılmaz bir çarpışma olmayacağını garanti etmez.

Planlayıcı bu ayrımları ayrı terimlerle ele alır: son konum hatası, son hızın yönü, tehlikeli bölgede geçirilen süre, kaynak tüketimi, hareketin kullanıcı girdisinden sapması ve plan sonrası devam edilebilirlik. Maliyet karşılaştırması, güvenlik koşullarının yerine geçmez.

```mermaid
flowchart LR
    A[Canlı durum] --> B[Ayrılmış simülasyon durumu]
    B --> C[Aday hareket dizileri]
    C --> D[Fizik ile ileri yürütme]
    D --> E[Risk ve devam edilebilirlik]
    E --> F[Maliyet karşılaştırması]
    F --> G[Seçilen kısa eylem]
    G --> A
```

Akış, her adımda yeni bilgiyle tekrar değerlendirilen sınırlı ufuklu planlamadır. Tüm geleceği bildiğini veya her olasılığı taradığını iddia etmez.

### 3. Analitik çözüm, uç durumlarıyla birlikte anlamlıdır

Yörünge hesaplarında ikinci derece denklemler, doğrultu seçiminde iç çarpım ve açı ilişkileri kullanılır. Negatif diskriminant, seçilen modelde çözüm olmadığını söyler; hedefin yatay uzaklığının sıfıra yaklaşması ise alışılmış bölme işlemini geçersiz kılabilir. Eğriliğin sıfıra yaklaşması da ayrı bir doğrusal duruma dönüşür.

Bu yüzden yalnızca formülün genel hâlini kodlamak yeterli değildir. Dikey doğrultu, sıfıra yakın eğrilik, pozitif uçuş zamanı ve birbirine yakın sayıların çıkarılmasıyla oluşan hassasiyet kaybı ayrı ele alınır. Bazı kök ifadelerinin rasyonelleştirilmesi, matematiksel olarak eşdeğer iki ifadenin bilgisayarda aynı sayısal güvenilirliği taşımadığının pratik bir örneğidir.

Analitik olarak ulaşılabilir görünen bir sonuç ayrıca harita geometrisi ve motor simülasyonuyla sınanmalıdır. Denklem, aradaki duvarı kendi başına ortadan kaldırmaz.

### 4. Rota, fiziksel uygulanabilirlikten ayrı düşünülemez

Harita grafiğindeki bir kenarın maliyeti yalnızca Öklid uzaklığı değildir. Aşağı doğru hareket, yukarı çıkma ve bağlantı kurarak ilerleme farklı maliyetlere sahip olabilir. A* araması bu maliyetlerle birlikte bir sezgisel alt sınır kullanır; karakterin geçemeyeceği köşeleri çapraz kesmek de engellenir.

Bu yaklaşım bir yol önerir. Her rota parçasının gerçek hareket dinamikleriyle uygulanabilir olması ayrıca değerlendirilir. **Geometrik olarak bağlı olmak, fiziksel olarak ulaşılabilir olmakla aynı şey değildir.**

### 5. Öğrenme modülünde lineer cebir somut hâle gelir

Mevcut deneysel politika; 132 bileşenli gözlem, 24 nöronlu gizli katman ve ayrı karar/değer hesapları kullanır. Gizli katmanın temel işlemi:

$$
{\Large \mathbf{h}=\tanh(W_1\mathbf{x}+\mathbf{b}_1).}
$$

Sonraki katmanlar bu temsili eylem dağılımlarına ve durum değerine dönüştürür. Kodda matrisler düz dizilerde tutulur; bu gösterim matematiksel yapıyı değiştirmez, bellek yerleşimini açık hâle getirir.

Öğrenme tarafında PPO-clip, Adam, gradyan kontrolleri ve değerlendirme ayrımı bulunur. Eğitim deneyimleriyle değerlendirme koşuları aynı şey değildir. Tekrar tekrar “en iyi” kayda dönmek de öğrenmenin devam etmesiyle aynı şey değildir: devam kaydı optimizasyon durumunu, en iyi kayıt ise seçilmiş değerlendirme başarısını temsil eder.

Bu bölüm deneysel bir altyapıdır. Genellenebilir, uzun parkurlarda tutarlı veya insanlardan hızlı tamamlayan bir model elde edildiği iddia edilmemektedir.

## Gerçek zamanlı mühendislik

Bir yöntemin doğruluğu kadar hesaplandığı an da önemlidir. Girdi artık geçerli değilken gelen doğru karar, kullanıcı açısından yeterince doğru değildir.

Performans çalışmasında yalnızca aday sayısını azaltmak yerine tekrar edilen işin nedenine bakılır. Dünya kopyalarının birbirine yazmasını önlemek, hazırlanan durumları yeniden kullanmak, etkin olmayan zamanlayıcılara gereksiz işlem uygulamamak ve uygun veri üzerinde SIMD kullanmak bu yaklaşımın örnekleridir. Zamanlayıcı güncellemelerinde işlem yapılmayan şeritleri atlamak ile gerçek durum geçişlerini atlamak arasındaki fark özellikle korunur.

Bunlar otomatik olarak her donanımda belirli bir FPS artışı vaat etmez. Karar kalitesi, gecikme ve toplam maliyet birlikte ölçülmelidir. Evrensel hız yüzdesi, kusursuz koruma veya sıfır hatalı karar iddiası yoktur.

## İndirme

<p>
  <a href="https://nullclient.fun">
    <img src="https://img.shields.io/badge/NULL_4.2_%C4%B0ND%C4%B0R-nullclient.fun-10B981?style=for-the-badge&logo=windows&logoColor=white&labelColor=0F172A" alt="Null Client 4.2 İndir — nullclient.fun" height="36">
  </a>
</p>

Hazır Windows x64 sürümleri resmî web sitesi üzerinden sunulur: **[nullclient.fun](https://nullclient.fun)**. Ücretsiz bir hesap oluşturup giriş yaptıktan sonra üye panelinden en güncel açık kaynak sürümü indirebilirsiniz (lisans anahtarı veya ücret gerekmez).

İstemciyi doğrudan kaynak koddan kendiniz derlemek isterseniz aşağıdaki adımları izleyebilirsiniz.

## Derleme

Gerekli temel araçlar: C++20 derleyicisi, CMake, Ninja, Python 3 ve projeye uygun Rust araç zinciri. Ayrıntılı platform ve bağımlılık bilgileri [derleme rehberinde](docs/BUILDING.md), DDNet'in özgün açıklamaları [upstream README'de](UPSTREAM_README.md) bulunur.

Depo klonlandıktan sonra kök dizinde:

```sh
git clone --recurse-submodules https://github.com/NullOpenSource/NullClient.git
cd NullClient
git submodule update --init --recursive
cmake -S . -B build/open-source -G Ninja -DCMAKE_BUILD_TYPE=Release -DNULL_OPEN_SOURCE=ON -DNULL_TIER=elite -DNULL_EDITION=full -DDOWNLOAD_GTEST=OFF -DAUTOUPDATE=OFF -DVULKAN=OFF
cmake --build build/open-source --target game-client
```

Windows'ta komutlar Visual Studio geliştirici terminalinden çalıştırılmalıdır. Çıktı `build/open-source/DDNet.exe` olur; ihtiyaç duyulan çalışma zamanı dosyaları ve oyun verileri de dağıtımda korunmalıdır. Diğer platformlarda çıktı adı ve bağımlılık kurulumu farklı olabilir; bu hazırlıkta Windows Release derlemesi doğrulanmıştır.

`NULL_OPEN_SOURCE=ON`, mevcut kodu kökten silmeden bütün oyun modüllerini hesap gerektirmeden kullanabilen bağımsız varyantı seçer. Eski paketleme yollarını korumak için seçeneğin varsayılanı OFF'tur; bu nedenle komutta açıkça ON verilmiştir. Bağımsız varyantta lisans hizmetinin yanıtı oynama koşulu değildir.

## Sorumlu kullanım

İlk kullanımda ve her ana sunucu bağlantısından önce kısa bir kullanım uyarısı gösterilir. Türkçe, İngilizce ve Rusça aynı ekrandan seçilebilir; seçim istemcinin arayüz dilini de değiştirir. Bağlantı isteği, sunucu parolası dahil korunur ve yalnızca açık onaydan sonra sürdürülür. Vazgeçmek sunucuya bağlanmaz. Bu uyarı, sunucu kurallarının yerine geçen bir izin veya güvenlik garantisi değildir.

## Kullanım bildirimi ve sunucu sınırı

Bağımsız istemci açıkken yaklaşık iki dakikada bir temel kullanım bildirimi gönderebilir. İstek; protokol sürümü ve etkin çalışma bayrağı taşır. Hesap adı, parola, cihaz kimliği, oyun sunucusu adresi, harita veya hareket girdileri gönderilmez. Ağ bağlantısının kaynak IP'si ise hizmet tarafından teknik olarak görülebilir.

Tanı menüsündeki **temel kullanım istatistiklerini paylaş** seçeneği veya `null_usage_stats 0` ile kapatılabilir. Sunucunun ulaşılamaması, hata yanıtı ya da bildirimin kapatılması oynama ve hesaplamaları engellemez.

Bildirim hizmeti ve web uygulaması bu deponun parçası değildir; özel kalır. Hizmetten dönen sayaç, kısa zaman aralığında bildirim yapan ağların tahminidir. Gerçek kişi, doğrulanmış hesap veya değiştirilmemiş program kanıtı değildir. Kaynak koduna gömülen bir sır, açık kaynak istemciyi güvenilir bir ölçüm cihazına dönüştürmez.

## Doğrulama ve sınırlar

- Bağımsız Windows Release istemcisi derlenmiştir; girişsiz izinler, yerel fizik ayarları ve lisans yaşam döngüsünden bağımsızlık için küçük bir C++ probe bulunur: [test kaynağı](scripts/tests/null_offline_checks.cpp).
- [Bağlantı uyarısı testi](scripts/tests/null_usage_notice_checks.cpp), ilk kullanım, tekrar bağlantı, iptal, parola koruma ve tek kullanımlık devam durumlarını denetler.
- [Daha geniş regresyon kaynakları](scripts/tests/), fizik ve karar senaryolarını incelemek için depodadır. Kaynağın depoda bulunması, her derlemede bütün testlerin çalıştırıldığı anlamına gelmez.
- Canlı sunucu öngörüsü; yerel model, eldeki durum ve fizik parametreleri kadar güvenilirdir. Gecikme, bilinmeyen girdiler ve sunucuya özgü davranışlar belirsizlik oluşturur.
- Sonlu arama bütçesi küresel en iyi çözümü garanti etmez. Öğrenilmiş politika da sabit bir testteki başarısından daha geniş genelleme iddiası taşımaz.
- Bu sürüm hazırlığında bütün modüllerin oyun içi/PvP davranışı yeniden test edilmemiştir.

Bir hata raporunda derleme seçeneği, harita/yerel senaryo, yeniden üretim adımları ve beklenen–gözlenen farkın bulunması, “bazen çalışmıyor” ifadesinden çok daha değerlidir. Parola, gerçek hesap kimliği veya kişisel kayıtlar rapora eklenmemelidir.

## Köken, katkılar ve lisans

Bu çalışmanın temelindeki oyun motoru ve ekosistem DDNet, DDRace ve Teeworlds geliştiricilerine aittir. Burada sunduğum şey bu temelin üzerine yaptığım eklemeler, deneyler ve entegrasyonlardır; tabanın tamamını kendim yazdığımı iddia etmiyorum.

Projenin geliştiricisi **[Jorse](https://github.com/aliumutidiz)**'dir. Kod ve belge hazırlığında yapay zekâ destekli araçlardan da yararlanılmıştır. Bu nedenle projeyi bütünüyle yardımsız üretilmiş bir çalışma olarak sunmuyorum; yöntemlerin anlaşılabilirliği, test edilebilirliği ve açıkça belirtilmiş sınırları değerlendirilmelidir.

Null Avoid / God Mode / Never Die / Hands-Off koruma ve hayatta kalma motoru GNU GPLv3+ ([LICENSE_GPLv3.txt](LICENSE_GPLv3.txt)), geri kalan tüm özgün Null eklemeleri ise zlib Lisansı ile lisanslanmıştır (dosya bazlı tam ayrım için [LICENSE_NULL.txt](LICENSE_NULL.txt); koruma motorunu içeren derlenmiş tam ikili dosyaların dağıtımı GPLv3 şartlarına tabidir). Üst proje telif ve dağıtım koşulları [license.txt](license.txt) içinde korunur. Veri dosyaları, fontlar, görseller ve üçüncü taraf bileşenlerin ayrıca lisans koşulları olabilir. Bu değiştirilmiş dağıtım, resmî DDNet istemcisi olarak sunulmamalıdır. Bağımsız varyantın ücretsiz olması, bu bildirimleri kaldırma hakkı vermez.
