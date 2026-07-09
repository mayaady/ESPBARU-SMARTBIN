#include <TinyGPS++.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <PubSubClient.h>

#define MQTT_MAX_PACKET_SIZE 512

// ================== BROKER SETUP ==================
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;


// ================== MQTT CLIENT ==================
WiFiClient espClient;
PubSubClient client(espClient);

// ================== WIFI SETUP ==================
const char* ssid = "Kost Reika Bawah";
const char* password = "wifireika75";

void connectWifi() { //menghubungkan esp ke wifi
  Serial.println("Connecting to WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true); // memutus jaringan sebelumnya
  delay(2000);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) { // loop sampai dapat koneksi
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nConnected!"); // tampilan serial monitor jika terhubung
  Serial.print("Status: ");
  Serial.println(WiFi.status());

  Serial.println("Scanning WiFi...");
  int n = WiFi.scanNetworks();

  for (int i = 0; i < n; i++) {
    Serial.println(WiFi.SSID(i));
  }
}

// ================== PIN SETUP ==================
#define TRIG_PIN 5 
#define ECHO_PIN 18
#define LED_PIN 2   // LED MERAH

// ================== GPS ========================
TinyGPSPlus gps;
HardwareSerial SerialGPS(1);

// ================= PARAMETER SAMPAH =============
float tinggiBak = 26.0;   // cm
int batasPersen = 92;  // LED menyala jika sampah >=  6 cm
float jarakMin = 6.0;   // jarak saat dianggap penuh (sensor ke sampah)
float jarakPenuh = 2.0;  // jarak minimum saat dianggap 100%

// ================= MOCK GPS PURWOKERTO ==========
//float fakeLat = -7.4306361;     // Koordinat Purwokerto
//float fakeLng = 109.249886;    // Koordinat Purwokerto


// ================= NOTIFIKASI, WIFI ==================
bool notifSent = false;   // cek apakah notifikasi sudah dikirim

void setup() {
  Serial.begin(115200);
  connectWifi();
  client.setServer(mqtt_server, mqtt_port);


  // GPS UART1
  SerialGPS.begin(9600, SERIAL_8N1, 16, 17);

  // Ultrasonic
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // LED
  pinMode(LED_PIN, OUTPUT);

  Serial.println("Sistem Monitoring Sampah + GPS Mock Purwokerto");
}

// ================= RECONNECT MQTT ==================
void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");
    if (client.connect("smartbin_bin3")) {  // harus diganti per bin
      Serial.println("Connected!");
    } else {
      Serial.print("Failed, rc=");
      Serial.print(client.state());
      Serial.println(" retrying in 5 seconds...");
      delay(5000);
    }
  }
}


void loop() {

  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();


  // ================== BACA ULTRASONIK ==================
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long durasi = pulseIn(ECHO_PIN, HIGH, 30000); // timeout 30ms
  float jarak = durasi * 0.034 / 2.0;

// Jika pembacaan tidak valid, anggap tempat sampah kosong
  if (jarak > 26 || jarak <= 0)
    jarak = 26;

  float tinggiSampah = tinggiBak - jarak;

  if (tinggiSampah < 0) {
    tinggiSampah = 0;
  }

  if (tinggiSampah > tinggiBak) {
    tinggiSampah = tinggiBak;
  }

  int persen;

  // Kondisi kosong
  if (jarak >= tinggiBak) {
    persen = 0;
  }

  // Rentang normal:
  // 26 cm (0%) sampai 6 cm (92%)
  else if (jarak >= jarakMin) {

    persen = round(
      ((tinggiBak - jarak) / (tinggiBak - jarakMin)) * batasPersen
    );

  }

  // 6 cm (92%) sampai 2 cm (100%)
  else if (jarak >= jarakPenuh) {

    persen = round(
      batasPersen +
      ((jarakMin - jarak) / (jarakMin - jarakPenuh)) *
      (100 - batasPersen)
    );

  }

  // Jika jarak <= 2 cm
  else {

    persen = 100;

  }

  // ================= OUTPUT STATUS ==================

  if (persen >= batasPersen) {
    digitalWrite(LED_PIN, HIGH);   // Tempat sampah hampir penuh
  }
  else {
    digitalWrite(LED_PIN, LOW);    // Kondisi normal
  }

  // ================== GPS ========================
  while (SerialGPS.available()) {
    gps.encode(SerialGPS.read());
  }

  float lat = gps.location.isValid() ? gps.location.lat() : 0;
  float lng = gps.location.isValid() ? gps.location.lng() : 0;

  int year   = gps.date.isValid() ? gps.date.year() : 0;
  int month  = gps.date.isValid() ? gps.date.month() : 0;
  int day    = gps.date.isValid() ? gps.date.day() : 0;

  int hour   = gps.time.isValid() ? gps.time.hour() + 7 : 0; // WIB
  int minute = gps.time.isValid() ? gps.time.minute() : 0;
  int second = gps.time.isValid() ? gps.time.second() : 0;

  if (hour >= 24) hour -= 24;

  if (!gps.location.isValid()) {
    Serial.println("GPS belum dapat sinyal...");
  }

  // ================== RECONNECT WIFI =============
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi reconnecting...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
  }

  // ================== LED MERAH ==================
  if (persen >= batasPersen) {
    digitalWrite(LED_PIN, HIGH);
    // Kirim notifikasi sekali
    if(!notifSent){
      Serial.println("NOTIFIKASI TERKIRIM: Tempat sampah sudah penuh!");
      notifSent = true;
    }
  } else {
    digitalWrite(LED_PIN, LOW);
    notifSent = false; // reset notifikasi jika sampah turun
  }

  // ================== GPS (dibaca tapi tidak dipakai) ==================
  while (SerialGPS.available()) gps.encode(SerialGPS.read());

  // ================== OUTPUT ==================
  Serial.println("====================================");

  Serial.print("Jarak Ultrasonik: ");
  Serial.print(jarak);
  Serial.println(" cm");

  Serial.print("Ketinggian Sampah: ");
  Serial.print(tinggiSampah);
  Serial.println(" cm");

  Serial.print("Persentase Kepenuhan: ");
  Serial.print(persen);
  Serial.println("%");

  Serial.print("LED Status: ");
  if (persen >= batasPersen) Serial.println("MENYALA (Penuh)");
  else Serial.println("MATI");

  // ========== OUTPUT MOCK GPS PURWOKERTO ==========
  Serial.print("GPS Location (Mock): ");
  Serial.print(lat, 6);
  Serial.print(", ");
  Serial.println(lng, 6);

  Serial.print("GPS Date & Time (Real): ");
  
  if (gps.date.isValid() && gps.time.isValid()) {
    Serial.print(year);
    Serial.print("-");
    Serial.print(month);
    Serial.print("-");
    Serial.print(day);
    Serial.print(" ");

    Serial.print(hour);
    Serial.print(":");
    Serial.print(minute);
    Serial.print(":");
    Serial.println(second);
  } else {
    Serial.println("Belum tersedia");
  }

  Serial.println("====================================\n");

  // ================== PUBLISH KE MQTT ==================

  // Konversi LED status
  const char* ledStatus = (persen >= batasPersen) ? "ON" : "OFF";

  // Buffer diperbesar agar payload tidak truncated
  char payload[300];
  snprintf(payload, sizeof(payload),
        "{\"distance\":%.2f, \"height\":%.2f, \"percent\":%d, \"led\":\"%s\", \"lat\":%.6f, \"lon\":%.6f}",
        jarak, tinggiSampah, persen, ledStatus, lat, lng);

  // Gunakan publish dengan QoS 0, retained false (default)
  boolean ok = client.publish("smartbin/bin3/data", payload); //diganti topik yang berbeda tiap bin

  if (ok) {
      Serial.println("MQTT publish sukses");
  } else {
      Serial.println("MQTT publish gagal");
  }

  Serial.print("MQTT Sent: ");
  Serial.println(payload);

  if (!ok) {
    Serial.println("⚠ WARNING: MQTT publish FAILED (payload terlalu besar?)");
  }

  for(int i = 0; i < 50; i++) {
    client.loop();
    delay(100);
  }

}
