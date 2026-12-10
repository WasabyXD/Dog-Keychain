#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <TFT_eSPI.h>
#include "cat_sprites.h" // Deve estar na mesma pasta do main.ino

// ================= OBJETOS GLOBAIS =================
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite faceSprite = TFT_eSprite(&tft);
WebServer server(80);
Preferences prefs;

// ================= PARÂMETROS CONFIGURÁVEIS (SALVOS NA NVS) =================
String p1TargetName = "phone_GnF";
String p2TargetName = "phone_gmq";
int rssiNearThreshold = -72;      // Mais próximo que -72 dBm = "Perto"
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

// ================= ESTADOS E ANIMAÇÕES (11 LINHAS DO SPRITESHEET) =================
enum CatAnim {
  ANIM_IDLE     = 0,  // Linha 1: Parado e piscando
  ANIM_WALK     = 1,  // Linha 2: Andando
  ANIM_RUN      = 2,  // Linha 3: Correndo
  ANIM_SIT      = 3,  // Linha 4: Sentado
  ANIM_SLEEP    = 4,  // Linha 5: Dormindo (Zzz)
  ANIM_JUMP     = 5,  // Linha 6: Pulando
  ANIM_PLAY     = 6,  // Linha 7: Brincando com as patinhas
  ANIM_STRETCH  = 7,  // Linha 8: Espreguiçando
  ANIM_LOVE     = 8,  // Linha 9: Apaixonado (olhos de coração)
  ANIM_SAD      = 9,  // Linha 10: Triste / chorando
  ANIM_TOGETHER = 10  // Linha 11: Com o gatinho cinza
};

// Velocidade de cada animação em ms por quadro
const uint16_t ANIM_SPEED_MS[11] = {
  280, // 0: Idle
  140, // 1: Walk
  95,  // 2: Run
  320, // 3: Sit
  450, // 4: Sleep
  130, // 5: Jump
  160, // 6: Play
  240, // 7: Stretch
  200, // 8: Love
  260, // 9: Sad
  240  // 10: Together
};

CatAnim currentAnim = ANIM_IDLE;
CatAnim previousSteadyAnim = ANIM_IDLE;
uint8_t currentFrame = 0;
unsigned long lastAnimFrame = 0;

// Controle de animações transitórias (pulo ao chegar, espreguiçar ao acordar)
CatAnim transientAnim = ANIM_IDLE;
unsigned long transientUntil = 0;

// ================= CALLBACK DE SCAN BLE =================
class MyAdvertisedDeviceCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* advertisedDevice) override {
    if (!advertisedDevice->haveName()) return;

    String devName = advertisedDevice->getName().c_str();
    int rssi = advertisedDevice->getRSSI();

    if (devName == p1TargetName) {
      lastSeenP1 = millis();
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
  p1TargetName      = prefs.getString("p1", "phone_GnF");
  p2TargetName      = prefs.getString("p2", "phone_gmq");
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

// ================= CONTROLE E DESENHO DOS SPRITES =================
void setCatAnim(CatAnim newAnim) {
  if (currentAnim != newAnim) {
    currentAnim = newAnim;
    currentFrame = 0;
    lastAnimFrame = 0;
  }
}

void triggerTransientAnim(CatAnim anim, unsigned long durationMs) {
  transientAnim = anim;
  transientUntil = millis() + durationMs;
  setCatAnim(anim);
}

void drawCatSpriteFrame(CatAnim anim, uint8_t frame, bool showWifiOverlay) {
  faceSprite.fillSprite(TFT_BLACK);

  int16_t posX = (240 - SPRITE_W) / 2;
  int16_t posY = showWifiOverlay ? 36 : ((240 - SPRITE_H) / 2);

  // Lê os pixels da Flash (PROGMEM) e desenha no buffer ignorando o CHROMA_KEY
  const uint16_t* spriteData = CAT_ANIMS[anim][frame];
  for (int16_t y = 0; y < SPRITE_H; y++) {
    for (int16_t x = 0; x < SPRITE_W; x++) {
      uint16_t color = pgm_read_word(&spriteData[y * SPRITE_W + x]);
      if (color != CHROMA_KEY) {
        faceSprite.drawPixel(posX + x, posY + y, color);
      }
    }
  }

  // Exibe os dados do Wi-Fi abaixo do gatinho apenas enquanto o portal estiver ativo
  if (showWifiOverlay) {
    faceSprite.setTextColor(TFT_CYAN, TFT_BLACK);
    faceSprite.drawCentreString("Wi-Fi: Chaveiro-Gatinho", 120, 162, 2);
    faceSprite.drawCentreString("IP: 192.168.4.1", 120, 182, 2);
  }

  faceSprite.pushSprite(0, 0);
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  loadSettings();

  // Inicializa Display e Sprite em RAM/PSRAM
  tft.init();
  tft.setRotation(0);
  tft.setSwapBytes(true); // Necessário para enviar RGB565 do buffer para o GC9A01
  tft.fillScreen(TFT_BLACK);

  faceSprite.setColorDepth(16);
  faceSprite.createSprite(240, 240);

  // Inicia Wi-Fi de configuração nos primeiros 2 minutos
  startWifiPortal();

  // Inicia BLE Scan contínuo
  NimBLEDevice::init("");
  NimBLEScan* pScan = NimBLEDevice::getScan();
  pScan->setScanCallbacks(new MyAdvertisedDeviceCallbacks(), true);
  pScan->setActiveScan(true);
  pScan->setInterval(100);
  pScan->setWindow(80);
  pScan->start(0, false);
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
    if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
      startWifiPortal();
    }
  }

  // 2. Avalia proximidade e tempo longe dos 2 celulares
  unsigned long elapsedP1 = (lastSeenP1 == 0) ? 99999999UL : (now - lastSeenP1);
  unsigned long elapsedP2 = (lastSeenP2 == 0) ? 99999999UL : (now - lastSeenP2);

  bool p1Present = (elapsedP1 < 15000);
  bool p2Present = (elapsedP2 < 15000);

  bool p1Near = p1Present && (rssiP1 >= rssiNearThreshold);
  bool p2Near = p2Present && (rssiP2 >= rssiNearThreshold);
  bool veryClose = (p1Present && rssiP1 >= (rssiNearThreshold + 12)) ||
                   (p2Present && rssiP2 >= (rssiNearThreshold + 12));

  unsigned long minAbsentTime = min(elapsedP1, elapsedP2);

  // Determina o estado base desejado
  CatAnim desiredAnim = ANIM_IDLE;

  if (wifiPortalActive) {
    desiredAnim = ANIM_PLAY;
  } else if (p1Near && p2Near) {
    desiredAnim = ANIM_TOGETHER;
  } else if (veryClose) {
    desiredAnim = ANIM_LOVE;
  } else if (p1Near || p2Near) {
    desiredAnim = ((now / 8000) % 2 == 0) ? ANIM_IDLE : ANIM_SIT;
  } else if (p1Present || p2Present) {
    desiredAnim = ANIM_WALK;
  } else if (minAbsentTime >= sleepAfterMin * 60000UL) {
    desiredAnim = ANIM_SLEEP;
  } else if (minAbsentTime >= sadAfterMin * 60000UL) {
    desiredAnim = ANIM_SAD;
  } else {
    desiredAnim = ANIM_SIT;
  }

  // Dispara reações especiais na transição de estado
  if (!wifiPortalActive && desiredAnim != previousSteadyAnim) {
    if (previousSteadyAnim == ANIM_SLEEP && (p1Present || p2Present)) {
      triggerTransientAnim(ANIM_STRETCH, 2400);
    } else if (previousSteadyAnim == ANIM_SAD && (p1Near || p2Near)) {
      triggerTransientAnim(ANIM_JUMP, 2000);
    }
    previousSteadyAnim = desiredAnim;
  }

  // Usa a animação transitória se ainda estiver dentro do tempo dela
  if (now < transientUntil) {
    setCatAnim(transientAnim);
  } else {
    setCatAnim(desiredAnim);
  }

  // 3. Atualiza o quadro da animação no tempo específico da linha atual
  if (now - lastAnimFrame >= ANIM_SPEED_MS[currentAnim]) {
    lastAnimFrame = now;
    drawCatSpriteFrame(currentAnim, currentFrame, wifiPortalActive);
    currentFrame = (currentFrame + 1) % 4;
  }
}