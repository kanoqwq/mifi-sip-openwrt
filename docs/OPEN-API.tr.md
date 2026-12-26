# Açık API v1

**Hizmetler → SIP ağ geçidi → Açık API** sayfasını açın. Önce ağ geçidini
başlatın; yalnızca API kullanmak için Linphone hesabı gerekmez. API varsayılan
olarak kapalıdır. Erişim cihazın mevcut HTTPS hizmeti ve özel Unix soketi
üzerinden sağlanır. Anahtar yönetimi yalnızca LuCI/rpcd oturumunda yapılır.

Her uygulama için ayrı anahtar oluşturun; **yuva 0 (IMEI1)** ve/veya
**yuva 1 (IMEI2)**, izinler ve isteğe bağlı son kullanma tarihi seçin. Tam
anahtar bir kez gösterilir, yalnızca SHA-256 özeti kaydedilir. Anahtarı URL,
model istemi veya günlüklerde saklamayın. Sayfadan OpenAPI şemasını ve Python
standart kitaplığı istemcisini indirin. Kendi cihazınızın sertifikasına güvenin;
istemci TLS doğrulamasını kapatmaz.

`/cgi-bin/e5-sip-api/v1` isteklerine `Authorization: Bearer ANAHTAR` ekleyin.
Şema 26 yolun tüm parametrelerini, izinlerini, yanıtlarını ve olaylarını içerir.
`events.read` tek başına veri erişimi sağlamaz; ilgili okuma izni de gerekir.
Yuvalar listelerde, ses indirmelerinde ve yeniden oynatılan olaylarda da süzülür.

SMS ve arama işlemlerinde JSON içinde `request_id` zorunludur. Aynı niyeti
yeniden denemek için aynı kimliği ve içeriği koruyun; yeni niyet için yeni bir
kimlik kullanın. Çakışma 409 döndürür. HTTP 202, kabul edildiğini belirtir;
operatör teslimi veya aramanın bağlandığı anlamına gelmez. Sonucu
`GET /operations/{id}` veya `operation.completed` ile izleyin. Belirsiz sonucu
yeni kimlikle otomatik tekrarlamayın. Yeniden başlatma sonrası tamamlanmamış
niyetler belirsiz olarak işaretlenir, modeme yeniden gönderilmez.

Tamamlanan niyetler yedi gün tutulur; belirsiz olanlar otomatik silinmez.
En fazla 16 işlem bekleyebilir ve 4096 kayıt saklanabilir. Kabul edilen SMS,
anahtar iptal edildikten sonra da tamamlanabilir; operatöre gönderim geri alınamaz.

`GET /events` SSE kullanır: anahtar başına bir, cihaz başına en fazla iki akış.
Boştayken 25. saniyede bir bağlantı koruma yorumu gönderilir; mevcut CGI
sınırlarına uymak için 40. saniyede yeniden bağlanılır. Devam etmek için sorguda
`last_event_id` kullanın; anahtar her zaman Authorization başlığında kalır.
512 olaylık RAM geçmişi aynı süreçte devam etmeyi sağlar. `reset` gelirse güncel
gelen kutusu/arama durumunu alın. İptal veya süre dolumu akışı hemen kapatır.
AT, durum veya dosya sorgulama döngüsü eklenmez.

Olaylar: `ready`, `calls.changed`, `sms.received`, `operation.completed`,
`mailbox.*`, `recordings.*`, `reset`, `reconnect`, `revoked`. Kayıt bitişi başarı,
kesinti veya hata olabilir; son durumu kimliğiyle okuyun.

Arama sesi için PCMU/8000 tek kanallı WebRTC ses izi ve `e5sip-control` adlı
sıralı veri kanalı oluşturun. `/media/sessions` yoluna `{slot,sdp}` gönderin,
dönen yanıtı uygulayıp `media.ready` bekleyin. Ses göndermeye başlayın; sessizlik
yeterlidir. Ardından `/calls/dial` yoluna `{request_id,session_id,number}` veya
`/calls/answer` yoluna yerel gelen arama kimliği gönderin. Hangup, DTMF ve
record_start için `operation.result.id` içindeki köprü arama kimliğini,
record_stop için de aynı köprü arama kimliğini kullanın; kayıt dosyası kimliğini
kullanmayın. `result.recording`, kayıt yönetimi/indirme içindir. Yalnızca bu oturumun aramaları
denetlenebilir. Veri kanalı komutları da aynı anahtar izinlerine tabidir.

Sesli mesaj ayarları diğer yuvaları korur. Mesajlar ve arama kayıtları
listeleme/okuma/düzenleme/silme ve yetkili ses indirmeyi destekler. Karşılama
sesi parçaları sıralıdır ve tek işlemle değiştirilir. Orijinal dosya aynen
korunur; telefon kopyası en fazla 30 saniye PCM16 tek kanallı 8000 Hz WAV olmalıdır.
Python `upload_greeting()` yardımcısı ZIP_STORED paketini hazırlar.

```python
import os
from e5_sip_client import Client
c = Client('https://192.168.77.1/cgi-bin/e5-sip-api/v1', os.environ['E5_API_KEY'], 'device-ca.pem')
print(c.request('GET', '/status'))
for event in c.events():
    print(event)
```

Çevrimdışı testler sahte veriler ve yerel WebRTC kullanır. Gerçek operatör
araması veya SMS göndermez; yeni API için donanım doğrulaması sayılmaz.

Tarayıcı istekleri cihazın HTTPS kaynağından gelmelidir; siteler arası CORS
açık değildir. Yerel uygulamalar ve sunucudaki AI istemcileri doğrudan HTTPS
Bearer kimlik doğrulaması kullanır. `operation.completed`, `events.read` ve
özgün işlemin yazma iznini gerektirir; ilgisiz okuma izinleri gerekmez.
