#include <ArduinoIoTCloud.h>
#include <Arduino_ConnectionHandler.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <DHTesp.h>
#include <esp_system.h>
#include <time.h>
#include <string.h>
#include "secrets.h"
#include "firebase_ca.h"

const char* STATION = "ESP32-DHT22-01";
const char* DB = "https://estacion-meteorologica-i-68576-default-rtdb.firebaseio.com";
const unsigned long INTERVALO = 10000;
float temperatura = 0, humedad = 0;
DHTesp dht;
WiFiConnectionHandler connection("Wokwi-GUEST", "");
struct Muestra { float t, h; uint32_t n; char id[40]; };
QueueHandle_t cola;
bool syncOK = false;
unsigned long anterior = 0;
uint32_t secuencia = 0, sesionA, sesionB;

void onSync() { syncOK = true; Serial.println("Arduino Cloud: sincronizado"); }
void onDisconnect() { syncOK = false; Serial.println("Arduino Cloud: desconectado"); }

// Token de usuario obtenido localmente; nunca publicar secrets.h.
const char* token = FB_ID_TOKEN;

int request(const String& url, const String& body) {
  WiFiClientSecure client;
  client.setCACert(FIREBASE_CA);
  client.setHandshakeTimeout(25);
  HTTPClient http;
  http.setConnectTimeout(25000);
  http.setTimeout(15000);
  http.setReuse(false);
  if (!http.begin(client, url)) return -100;
  http.addHeader("Content-Type", "application/json");
  int status = http.PATCH(body);
  if (status < 0) {
    char detalle[160] = {};
    int tls = client.lastError(detalle, sizeof(detalle));
    Serial.printf("Firebase transporte | HTTP %d | TLS %d | %s\n", status, tls, detalle);
  }
  http.end();
  return status;
}

void llenarLectura(JsonObject obj, const Muestra& m) {
  obj["id_sensor"] = STATION;
  obj["temperatura"] = m.t;
  obj["humedad"] = m.h;
  obj["timestamp"][".sv"] = "timestamp";
}

void firebaseTask(void*) {
  Muestra m;
  uint32_t exitos = 0;
  for (;;) {
    if (xQueueReceive(cola, &m, portMAX_DELAY) != pdTRUE) continue;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.printf("Firebase ERROR | muestra %lu | WiFi no conectado\n", (unsigned long)m.n);
      continue;
    }
    JsonDocument doc;
    llenarLectura(doc["ultima_lectura"].to<JsonObject>(), m);
    String path = String("historial/") + m.id;
    llenarLectura(doc[path].to<JsonObject>(), m);
    String body;
    serializeJson(doc, body);
    int status = request(String(DB) + "/estaciones/" + STATION + ".json?auth=" + token, body);
    if (status == 200) {
      exitos++;
      Serial.printf("Firebase OK | muestra %lu | HTTP 200 | historial=%lu | id=%s\n", (unsigned long)m.n, (unsigned long)exitos, m.id);
    } else {
      if (status == 401 || status == 403) Serial.println("Revisar vigencia del token y reglas/UID.");
      Serial.printf("Firebase ERROR | muestra %lu | HTTP %d\n", (unsigned long)m.n, status);
    }
  }
}

bool leer(float& t, float& h) {
  TempAndHumidity m = dht.getTempAndHumidity();
  t = m.temperature; h = m.humidity;
  return isfinite(t) && isfinite(h) && t >= -40 && t <= 80 && h >= 0 && h <= 100;
}

void setup() {
  Serial.begin(115200);
  if (strlen(token) < 100 || strchr(token, '.') == nullptr) {
    Serial.println("ERROR: configura FB_ID_TOKEN en secrets.h");
    for (;;) delay(1000);
  }
  dht.setup(15, DHTesp::DHT22);
  sesionA = esp_random(); sesionB = esp_random();
  cola = xQueueCreate(4, sizeof(Muestra));
  if (!cola || xTaskCreate(firebaseTask, "firebase", 16384, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("ERROR: no se pudo iniciar tarea Firebase");
    for (;;) delay(1000);
  }
  delay(2000); // estabilizacion inicial del sensor antes de conectar
  leer(temperatura, humedad);
  ArduinoCloud.setBoardId(DEVICE_ID);
  ArduinoCloud.setSecretDeviceKey(DEVICE_KEY);
  ArduinoCloud.addProperty(temperatura, READ, 20 * SECONDS, NULL);
  ArduinoCloud.addProperty(humedad, READ, 20 * SECONDS, NULL);
  ArduinoCloud.addCallback(ArduinoIoTCloudEvent::SYNC, onSync);
  ArduinoCloud.addCallback(ArduinoIoTCloudEvent::DISCONNECT, onDisconnect);
  ArduinoCloud.begin(connection);
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();
  Serial.println("SEM4 | ESP32-DHT22-01 | Arduino Cloud + Firebase con ID token temporal");
}

void loop() {
  ArduinoCloud.update();
  // Esperar conexion, sincronizacion y hora valida para TLS.
  static bool ntpStarted = false;
  if (WiFi.status() == WL_CONNECTED && !ntpStarted) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    ntpStarted = true;
  }
  if (!syncOK || !ArduinoCloud.connected() || time(nullptr) < 1700000000) { delay(1); return; }
  if (secuencia && millis() - anterior < INTERVALO) { delay(1); return; }
  anterior = millis();
  Muestra m;
  if (!leer(m.t, m.h)) { Serial.println("DHT22 ERROR: lectura invalida"); delay(1); return; }
  m.n = ++secuencia;
  snprintf(m.id, sizeof(m.id), "%08lx%08lx-%lu", (unsigned long)sesionA, (unsigned long)sesionB, (unsigned long)m.n);
  temperatura = m.t; humedad = m.h;
  Serial.printf("Muestra %lu | %.2f C | %.2f %% | Arduino Cloud: variables actualizadas (sin ACK por muestra)\n", (unsigned long)m.n, m.t, m.h);
  if (xQueueSend(cola, &m, 0) != pdTRUE) Serial.println("Firebase ERROR: cola llena; muestra no enviada");
  delay(1);
}
