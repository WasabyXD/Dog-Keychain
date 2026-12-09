#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <TFT_eSPI.h>

// ================= OBJETOS GLOBAIS =================
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite faceSprite = TFT_eSprite(&tft);
WebServer server(80);
Preferences prefs;

// ================= PARÂMETROS CONFIGURÁVEIS (SALVOS NA NVS) =================
String p1TargetName = "CELULAR_1";
String p2TargetName = "CELULAR_2";
int rssiNearThreshold = -72;   // Mais próximo que -72 dBm = "Perto"
unsigned long sadAfterMin   = 15; // Minutos longe para ficar triste
unsigned long sleepAfterMin = 60; // Minutos longe para dormir

// ================= ESTADO DO BLUETOOTH E PROXIMIDADE =================
volatile unsigned long lastSeenP1 = 0;
volatile unsigned long lastSeenP2 = 0;
volatile float rssiP1 = -100.0;
volatile float rssiP2 = -100.0;

// ================= CONTROLE DO WI-FI SOB DEMANDA =================
#define BOOT_BUTTON_PIN 0
bool wifiPortalActive = false;
unsigned long wifiStartTime = 0;
const unsigned long WIFI_TIMEOUT_MS = 120000; // 2 minutos ligado ao iniciar

// ================= ESTADOS DO GATINHO =================
enum CatMood {
  MOOD_BOTH_TOGETHER, // Os dois celulares perto!
  MOOD_HAPPY_ONE,     // Um celular bem perto
  MOOD_IDLE,          // Perto, mas em repouso
  MOOD_SAD,           // Longe há algum tempo
  MOOD_SLEEP,         // Longe há muito tempo
  MOOD_WIFI_CONFIG    // Modo configuração Wi-Fi ativo
};

CatMood currentMood = MOOD_IDLE;
unsigned long lastAnimFrame = 0;
int animStep = 0;

// ================= CALLBACK DE SCAN BLE =================
class MyAdvertisedDeviceCallbacks : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* advertisedDevice) override {
    if (!advertisedDevice->haveName()) return;

    String devName = advertisedDevice->getName().c_str();
    int rssi = advertisedDevice->getRSSI();

    if (devName == p1TargetName) {
      lastSeenP1 = millis();
      // Filtro exponencial (EMA) para suavizar oscilações de sinal
      rssiP1 = (rssiP1 < -95) ? rssi : (0.7 * rssiP1 + 0.3 * rssi);
    } 
    else if (devName == p2TargetName) {
      lastSeenP2 = millis();
      rssiP2 = (rssiP2 < -95) ? rssi : (0.7 * rssiP2 + 0.3 * rssi);
    }
  }
};

// ================= MEMÓRIA PERMANENTE (NVS) =================
void loadSettings() {
  prefs.begin("chaveiro", true);
  p1TargetName      = prefs.getString("p1", "CELULAR_1");
  p2TargetName      = prefs.getString("p2", "CELULAR_2");
  rssiNearThreshold = prefs.getInt("rssi", -72);
  sadAfterMin       = prefs.getULong("sad", 15);
  sleepAfterMin     = prefs.getULong("sleep", 60);
  prefs.end();
}

void saveSettings() {
  prefs.begin("chaveiro", false);
  prefs.putString("p1", p1TargetName);
  prefs.putString("p2", p2TargetName);
  prefs.putInt("rssi", rssiNearThreshold);
  prefs.putULong("sad", sadAfterMin);
  prefs.putULong("sleep", sleepAfterMin);
  prefs.end();
}

// ================= PÁGINA WEB DE CONFIGURAÇÃO =================
void handleRoot() {
  String html = R"rawliteral(
  <!DOCTYPE html><html><head><meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Configurar Chaveiro</title>
  <style>
    body { font-family: sans-serif; background: #121212; color: #fff; padding: 20px; max-width: 400px; margin: auto; }
    h2 { color: #ff80ab; text-align: center; }
    label { display: block; margin-top: 12px; font-size: 14px; color: #ccc; }
    input { width: 100%; padding: 10px; margin-top: 5px; border-radius: 8px; border: none; background: #222; color: #fff; box-sizing: border-box; }
    button { width: 100%; padding: 12px; margin-top: 20px; border-radius: 8px; border: none; background: #ff4081; color: #fff; font-weight: bold; font-size: 16px; }
    .info { background: #1e1e1e; padding: 10px; border-radius: 8px; font-size: 13px; margin-top: 15px; }
  </style></head><body>
  <h2>Configuração do Chaveiro</h2>
  <form action="/save" method="POST">
    <label>Nome BLE Celular 1:</label>
    <input type="text" name="p1" value=")rawliteral" + p1TargetName + R"rawliteral(">
    <label>Nome BLE Celular 2:</label>
    <input type="text" name="p2" value=")rawliteral" + p2TargetName + R"rawliteral(">
    <label>Limite de Proximidade RSSI (ex: -72):</label>
    <input type="number" name="rssi" value=")rawliteral" + String(rssiNearThreshold) + R"rawliteral(">
    <label>Minutos longe para ficar triste:</label>
    <input type="number" name="sad" value=")rawliteral" + String(sadAfterMin) + R"rawliteral(">
    <label>Minutos longe para dormir:</label>
    <input type="number" name="sleep" value=")rawliteral" + String(sleepAfterMin) + R"rawliteral(">
    <button type="submit">Salvar e Fechar Wi-Fi</button>
  </form>
  <div class="info">
    <b>Leitura Atual:</b><br>
    Celular 1 RSSI: )rawliteral" + String((int)rssiP1) + R"rawliteral( dBm<br>
    Celular 2 RSSI: )rawliteral" + String((int)rssiP2) + R"rawliteral( dBm
  </div>
  </body></html>)rawliteral";

  server.send(200, "text/html", html);
}

void handleSave() {
  if (server.hasArg("p1"))    p1TargetName = server.arg("p1");
  if (server.hasArg("p2"))    p2TargetName = server.arg("p2");
  if (server.hasArg("rssi"))  rssiNearThreshold = server.arg("rssi").toInt();
  if (server.hasArg("sad"))   sadAfterMin = server.arg("sad").toInt();
  if (server.hasArg("sleep")) sleepAfterMin = server.arg("sleep").toInt();

  saveSettings();
  server.send(200, "text/html", "<body style='background:#121212;color:#fff;font-family:sans-serif;text-align:center;padding:40px;'><h2>Salvo com sucesso!</h2><p>Desligando Wi-Fi para economizar bateria...</p></body>");
  delay(1500);
  stopWifiPortal();
}

void startWifiPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Chaveiro-Gatinho", "12345678");
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  wifiPortalActive = true;
  wifiStartTime = millis();
}

void stopWifiPortal() {
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiPortalActive = false;
}

// ================= DESENHO DAS EXPRESSÕES NO SPRITE =================
void drawCatFrame(CatMood mood, int step) {
  faceSprite.fillSprite(TFT_BLACK);

  // Orelhas base
  faceSprite.fillTriangle(45, 75, 70, 25, 95, 65, TFT_WHITE);
  faceSprite.fillTriangle(195, 75, 170, 25, 145, 65, TFT_WHITE);
  faceSprite.fillTriangle(55, 70, 72, 35, 88, 65, TFT_PINK);
  faceSprite.fillTriangle(185, 70, 168, 35, 152, 65, TFT_PINK);

  // Bigodes
  faceSprite.drawLine(25, 130, 65, 135, TFT_LIGHTGREY);
  faceSprite.drawLine(25, 145, 65, 145, TFT_LIGHTGREY);
  faceSprite.drawLine(175, 135, 215, 130, TFT_LIGHTGREY);
  faceSprite.drawLine(175, 145, 215, 145, TFT_LIGHTGREY);

  // Focinho
  faceSprite.fillTriangle(114, 135, 126, 135, 120, 143, TFT_PINK);

  int bounce = (step % 2 == 0) ? 0 : -4; // Pequeno movimento de respiração

  if (mood == MOOD_WIFI_CONFIG) {
    // Olhos piscando em azul + texto de IP
    faceSprite.fillCircle(80, 105, 14, TFT_CYAN);
    faceSprite.fillCircle(160, 105, 14, TFT_CYAN);
    faceSprite.setTextColor(TFT_CYAN, TFT_BLACK);
    faceSprite.drawCentreString("Wi-Fi: Chaveiro-Gatinho", 120, 170, 2);
    faceSprite.drawCentreString("IP: 192.168.4.1", 120, 190, 2);
  }
  else if (mood == MOOD_BOTH_TOGETHER) {
    // Olhos de coração pulsando!
    int r = (step % 2 == 0) ? 10 : 13;
    faceSprite.fillCircle(74, 100 + bounce, r, TFT_RED);
    faceSprite.fillCircle(88, 100 + bounce, r, TFT_RED);
    faceSprite.fillTriangle(64, 104 + bounce, 98, 104 + bounce, 81, 124 + bounce, TFT_RED);

    faceSprite.fillCircle(152, 100 + bounce, r, TFT_RED);
    faceSprite.fillCircle(166, 100 + bounce, r, TFT_RED);
    faceSprite.fillTriangle(142, 104 + bounce, 176, 104 + bounce, 159, 124 + bounce, TFT_RED);

    // Sorriso ':3'
    faceSprite.drawCircle(113, 148 + bounce, 7, TFT_WHITE);
    faceSprite.drawCircle(127, 148 + bounce, 7, TFT_WHITE);
    faceSprite.fillRect(105, 140 + bounce, 30, 8, TFT_BLACK);
  }
  else if (mood == MOOD_HAPPY_ONE) {
    // Olhos arqueados felizes (^ ^)
    faceSprite.fillCircle(80, 110 + bounce, 16, TFT_WHITE);
    faceSprite.fillCircle(80, 116 + bounce, 16, TFT_BLACK);
    faceSprite.fillCircle(160, 110 + bounce, 16, TFT_WHITE);
    faceSprite.fillCircle(160, 116 + bounce, 16, TFT_BLACK);

    faceSprite.drawCircle(113, 148 + bounce, 7, TFT_WHITE);
    faceSprite.drawCircle(127, 148 + bounce, 7, TFT_WHITE);
    faceSprite.fillRect(105, 140 + bounce, 30, 8, TFT_BLACK);
  }
  else if (mood == MOOD_IDLE) {
    // Olhos abertos piscando ocasionalmente
    if (step % 8 == 0) {
      faceSprite.fillRect(65, 105, 30, 4, TFT_WHITE);
      faceSprite.fillRect(145, 105, 30, 4, TFT_WHITE);
    } else {
      faceSprite.fillCircle(80, 105 + bounce, 15, TFT_WHITE);
      faceSprite.fillCircle(82, 105 + bounce, 7, TFT_BLACK);
      faceSprite.fillCircle(160, 105 + bounce, 15, TFT_WHITE);
      faceSprite.fillCircle(162, 105 + bounce, 7, TFT_BLACK);
    }
    faceSprite.drawLine(112, 152, 128, 152, TFT_WHITE);
  }
  else if (mood == MOOD_SAD) {
    // Sobrancelhas caídas + lágrima animada
    faceSprite.fillCircle(80, 110, 14, TFT_WHITE);
    faceSprite.fillCircle(80, 113, 7, TFT_BLACK);
    faceSprite.fillTriangle(60, 90, 100, 90, 60, 105, TFT_BLACK);

    faceSprite.fillCircle(160, 110, 14, TFT_WHITE);
    faceSprite.fillCircle(160, 113, 7, TFT_BLACK);
    faceSprite.fillTriangle(140, 90, 180, 90, 180, 105, TFT_BLACK);

    // Lágrima caindo
    int tearY = 122 + (step % 4) * 8;
    faceSprite.fillCircle(65, tearY, 4, TFT_CYAN);

    // Boquinha triste
    faceSprite.drawCircle(120, 162, 10, TFT_WHITE);
    faceSprite.fillRect(108, 162, 24, 12, TFT_BLACK);
  }
  else if (mood == MOOD_SLEEP) {
    // Olhos fechados + "Zzz" flutuando
    faceSprite.drawLine(65, 110, 95, 110, TFT_WHITE);
    faceSprite.drawLine(145, 110, 175, 110, TFT_WHITE);
    faceSprite.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    int zOffset = (step % 3) * 6;
    faceSprite.drawString("z", 175, 80 - zOffset, 2);
    faceSprite.drawString("Z", 188, 65 - zOffset, 4);
  }

  faceSprite.pushSprite(0, 0);
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  loadSettings();

  // Inicializa Display e Sprite em RAM/PSRAM (elimina flickering)
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  faceSprite.setColorDepth(16);
  faceSprite.createSprite(240, 240);

  // Inicia Wi-Fi de configuração nos primeiros 2 minutos
  startWifiPortal();

  // Inicia BLE Scan contínuo
  NimBLEDevice::init("");
  NimBLEScan* pScan = NimBLEDevice::getScan();
  pScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks(), true);
  pScan->setActiveScan(true);
  pScan->setInterval(100);
  pScan->setWindow(80);
  pScan->start(0, nullptr, false); // Scan contínuo em segundo plano
}

// ================= LOOP PRINCIPAL =================
void loop() {
  unsigned long now = millis();

  // 1. Gerencia Portal Wi-Fi
  if (wifiPortalActive) {
    server.handleClient();
    if (now - wifiStartTime > WIFI_TIMEOUT_MS) {
      stopWifiPortal();
    }
  } else {
    // Se apertar o botão BOOT da placa, reativa o Wi-Fi por 2 minutos
    if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
      startWifiPortal();
    }
  }

  // 2. Avalia proximidade e tempo longe dos 2 celulares
  unsigned long elapsedP1 = (lastSeenP1 == 0) ? 99999999UL : (now - lastSeenP1);
  unsigned long elapsedP2 = (lastSeenP2 == 0) ? 99999999UL : (now - lastSeenP2);

  bool p1Present = (elapsedP1 < 15000); // Visto nos últimos 15s
  bool p2Present = (elapsedP2 < 15000);

  bool p1Near = p1Present && (rssiP1 >= rssiNearThreshold);
  bool p2Near = p2Present && (rssiP2 >= rssiNearThreshold);

  unsigned long minAbsentTime = min(elapsedP1, elapsedP2);

  if (wifiPortalActive) {
    currentMood = MOOD_WIFI_CONFIG;
  } else if (p1Near && p2Near) {
    currentMood = MOOD_BOTH_TOGETHER;
  } else if (p1Near || p2Near) {
    currentMood = MOOD_HAPPY_ONE;
  } else if (p1Present || p2Present) {
    currentMood = MOOD_IDLE;
  } else if (minAbsentTime >= sleepAfterMin * 60000UL) {
    currentMood = MOOD_SLEEP;
  } else if (minAbsentTime >= sadAfterMin * 60000UL) {
    currentMood = MOOD_SAD;
  } else {
    currentMood = MOOD_IDLE;
  }

  // 3. Atualiza animação da tela a cada 350 ms
  if (now - lastAnimFrame >= 350) {
    lastAnimFrame = now;
    drawCatFrame(currentMood, animStep++);
  }
}