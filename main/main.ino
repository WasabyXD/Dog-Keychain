#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <TFT_eSPI.h>
#include "dog_sprites.h" // Deve estar na mesma pasta do main.ino

// ============================================================================
//  CHAVEIRO DOS CACHORROS
//  O chaveiro fica com ELA. Ele só "escuta" o celular DELE (anúncio BLE com
//  nome) e mede a força do sinal (RSSI). Quanto mais tempo longe, mais saudade.
// ============================================================================

// ================= OBJETOS GLOBAIS =================
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite faceSprite = TFT_eSprite(&tft);
WebServer server(80);
Preferences prefs;

// ================= PARÂMETROS CONFIGURÁVEIS (SALVOS NA NVS) =================
String targetName = "Eduardo-S24";   // Nome Bluetooth do celular dele
int rssiNearThreshold = -72;         // Mais forte que -72 dBm = "perto"
unsigned long sadAfterMin   = 15;    // Minutos longe para ficar triste
unsigned long sleepAfterMin = 60;    // Minutos longe para dormir

// ================= AJUSTES FINOS (FIXOS) =================
const int RSSI_HYST                   = 4;       // dB de folga para não ficar alternando perto/longe
const int RSSI_VERY_CLOSE_DELTA       = 12;      // limite + 12 dB = "coladinhos" (LOVE)
const unsigned long SEEN_TIMEOUT_MS   = 15000;   // 15 s sem ouvir o celular = sumiu
const unsigned long NEAR_HOLD_MS      = 20000;   // tolera 20 s de leituras ruins (bolso, corpo)
const unsigned long TOGETHER_EVERY_MS = 10UL * 60000UL; // a cada 10 min juntos...
const unsigned long TOGETHER_SHOW_MS  = 15000;          // ...mostra os dois cachorros por 15 s

// ================= ESTADO DO BLUETOOTH =================
volatile unsigned long lastSeen = 0;   // última vez que ouviu o celular (qualquer força)
volatile float rssiSmooth = -100.0;    // RSSI filtrado

// ================= ESTADO DE PROXIMIDADE =================
bool rawNear = false;           // perto agora (com histerese)
bool rawVeryClose = false;      // coladinhos agora (com histerese)
unsigned long lastNear = 0;     // última vez que esteve PERTO (base do tempo de saudade)
bool wasNear = false;
unsigned long nearSince = 0;    // desde quando está perto sem interrupção

// ================= CONTROLE DO WI-FI SOB DEMANDA =================
#define BOOT_BUTTON_PIN 0
bool wifiPortalActive = false;
unsigned long wifiStartTime = 0;
const unsigned long WIFI_TIMEOUT_MS = 120000; // 2 minutos ligado ao iniciar
bool wifiStopPending = false;                 // desliga o Wi-Fi fora do handler da página
unsigned long wifiStopAt = 0;

// ================= ANIMAÇÕES (11 LINHAS DO SPRITESHEET) =================
enum DogAnim {
  ANIM_IDLE     = 0,  // Linha 1: Parada, abanando o rabo
  ANIM_WALK     = 1,  // Linha 2: Andando
  ANIM_RUN      = 2,  // Linha 3: Correndo
  ANIM_SIT      = 3,  // Linha 4: Sentada
  ANIM_SLEEP    = 4,  // Linha 5: Dormindo (zz)
  ANIM_JUMP     = 5,  // Linha 6: Pulando
  ANIM_PLAY     = 6,  // Linha 7: Brincando com a bolinha
  ANIM_STRETCH  = 7,  // Linha 8: Espreguiçando
  ANIM_LOVE     = 8,  // Linha 9: Apaixonada (corações)
  ANIM_SAD      = 9,  // Linha 10: Triste / chorando
  ANIM_TOGETHER = 10  // Linha 11: Com o cachorro preto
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

DogAnim currentAnim = ANIM_IDLE;
DogAnim previousSteadyAnim = ANIM_IDLE;
uint8_t currentFrame = 0;
unsigned long lastAnimFrame = 0;

// ---- Sequência de reações (ex.: voltou depois de muito tempo: espreguiça -> pula -> juntos)
struct AnimStep { DogAnim anim; unsigned long ms; };
AnimStep seqSteps[4];
uint8_t seqLen = 0, seqIdx = 0;
unsigned long seqStepEnd = 0;

// ---- Humor enquanto estão perto (sorteia parada / sentada / brincando)
DogAnim idleMood = ANIM_IDLE;
unsigned long idleMoodUntil = 0;

// ================= CALLBACK DE SCAN BLE =================
class MyAdvertisedDeviceCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* advertisedDevice) override {
    if (!advertisedDevice->haveName()) return;
    if (String(advertisedDevice->getName().c_str()) != targetName) return;

    int rssi = advertisedDevice->getRSSI();
    // Filtro: 70% do valor antigo + 30% da leitura nova
    rssiSmooth = (rssiSmooth < -95) ? rssi : (0.7 * rssiSmooth + 0.3 * rssi);
    lastSeen = millis();
  }
};

// ================= MEMÓRIA PERMANENTE (NVS) =================
void loadSettings() {
  prefs.begin("chaveiro", true);
  targetName        = prefs.getString("p1", "Eduardo-S24");
  rssiNearThreshold = prefs.getInt("rssi", -72);
  sadAfterMin       = prefs.getULong("sad", 15);
  sleepAfterMin     = prefs.getULong("sleep", 60);
  prefs.end();
}

void saveSettings() {
  prefs.begin("chaveiro", false);
  prefs.putString("p1", targetName);
  prefs.putInt("rssi", rssiNearThreshold);
  prefs.putULong("sad", sadAfterMin);
  prefs.putULong("sleep", sleepAfterMin);
  prefs.end();
}

// Tempo desde a última vez que ouviu o celular
// (protege contra o BLE atualizar lastSeen no meio da conta)
unsigned long msSinceSeen(unsigned long now) {
  unsigned long ls = lastSeen;
  if (ls == 0) return 0xFFFFFFFFUL;
  return ((long)(now - ls) < 0) ? 0 : (now - ls);
}

// ================= PÁGINA WEB DE CONFIGURAÇÃO =================
void handleRoot() {
  unsigned long seenAgo = msSinceSeen(millis());
  String seenTxt = (seenAgo == 0xFFFFFFFFUL) ? String("nunca") : (String(seenAgo / 1000) + " s atrás");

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
  <div class="info">
    <b>Leitura atual</b> (recarregue a página para atualizar):<br>
    Celular dele: )rawliteral" + String((int)rssiSmooth) + R"rawliteral( dBm<br>
    Ouvido pela última vez: )rawliteral" + seenTxt + R"rawliteral(
  </div>
  <form action="/save" method="POST">
    <label>Nome Bluetooth do celular dele:</label>
    <input type="text" name="p1" value=")rawliteral" + targetName + R"rawliteral(">
    <label>Limite de proximidade RSSI (ex: -72):</label>
    <input type="number" name="rssi" value=")rawliteral" + String(rssiNearThreshold) + R"rawliteral(">
    <label>Minutos longe para ficar triste:</label>
    <input type="number" name="sad" value=")rawliteral" + String(sadAfterMin) + R"rawliteral(">
    <label>Minutos longe para dormir:</label>
    <input type="number" name="sleep" value=")rawliteral" + String(sleepAfterMin) + R"rawliteral(">
    <button type="submit">Salvar e Fechar Wi-Fi</button>
  </form>
  </body></html>)rawliteral";

  server.send(200, "text/html", html);
}

void handleSave() {
  if (server.hasArg("p1"))    targetName = server.arg("p1");
  if (server.hasArg("rssi"))  rssiNearThreshold = server.arg("rssi").toInt();
  if (server.hasArg("sad"))   sadAfterMin = server.arg("sad").toInt();
  if (server.hasArg("sleep")) sleepAfterMin = server.arg("sleep").toInt();

  saveSettings();
  server.send(200, "text/html", "<body style='background:#121212;color:#fff;font-family:sans-serif;text-align:center;padding:40px;'><h2>Salvo com sucesso!</h2><p>Desligando Wi-Fi para economizar bateria...</p></body>");
  // Não desliga aqui dentro: dá tempo da resposta chegar e desliga no loop()
  wifiStopPending = true;
  wifiStopAt = millis() + 1500;
}

void startWifiPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Chaveiro-Cachorrinho", "12345678");
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  wifiPortalActive = true;
  wifiStopPending = false;
  wifiStartTime = millis();
}

void stopWifiPortal() {
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiPortalActive = false;
  wifiStopPending = false;
}

// ================= CONTROLE DAS ANIMAÇÕES =================
void setDogAnim(DogAnim newAnim) {
  if (currentAnim != newAnim) {
    currentAnim = newAnim;
    currentFrame = 0;
    lastAnimFrame = 0;
  }
}

void startSequence(const AnimStep* steps, uint8_t n) {
  seqLen = (n > 4) ? 4 : n;
  for (uint8_t i = 0; i < seqLen; i++) seqSteps[i] = steps[i];
  seqIdx = 0;
  seqStepEnd = millis() + seqSteps[0].ms;
}

// true enquanto ainda há um passo da sequência para mostrar
bool sequenceRunning(unsigned long now) {
  while (seqIdx < seqLen && (long)(now - seqStepEnd) >= 0) {
    seqIdx++;
    if (seqIdx < seqLen) seqStepEnd = now + seqSteps[seqIdx].ms;
  }
  return seqIdx < seqLen;
}

// Sorteia o que ela fica fazendo quando ele está perto
DogAnim pickIdleMood(unsigned long now) {
  if ((long)(now - idleMoodUntil) >= 0) {
    uint32_t r = esp_random() % 100;
    if (r < 45)      idleMood = ANIM_IDLE;   // 45%
    else if (r < 85) idleMood = ANIM_SIT;    // 40%
    else             idleMood = ANIM_PLAY;   // 15%
    idleMoodUntil = now + 6000 + (esp_random() % 8000); // troca a cada 6 a 14 s
  }
  return idleMood;
}

void drawDogSpriteFrame(DogAnim anim, uint8_t frame, bool showWifiOverlay) {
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

  if (showWifiOverlay) {
    faceSprite.setTextColor(TFT_CYAN, TFT_BLACK);
    faceSprite.drawCentreString("Wi-Fi: Chaveiro-Cachorrinho", 120, 162, 2);
    faceSprite.drawCentreString("IP: 192.168.4.1", 120, 182, 2);
  }

  faceSprite.pushSprite(0, 0);
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  loadSettings();

  tft.init();
  tft.setRotation(0);
  tft.setSwapBytes(true); // Necessário para enviar RGB565 do buffer para o GC9A01
  tft.fillScreen(TFT_BLACK);

  faceSprite.setColorDepth(16);
  faceSprite.createSprite(240, 240);

  // Wi-Fi de configuração nos primeiros 2 minutos
  startWifiPortal();

  // Scan BLE contínuo, mas escutando só 1/3 do tempo (antes eram 80%): economiza bateria.
  // Com o celular anunciando a cada ~250 ms, ainda chegam várias leituras por segundo.
  NimBLEDevice::init("");
  NimBLEScan* pScan = NimBLEDevice::getScan();
  pScan->setScanCallbacks(new MyAdvertisedDeviceCallbacks(), true); // true = aceita leituras repetidas
  pScan->setActiveScan(true);
  pScan->setInterval(300);
  pScan->setWindow(100);
  pScan->start(0, false);
}

// ================= LOOP PRINCIPAL =================
void loop() {
  unsigned long now = millis();

  // 1. Portal Wi-Fi
  if (wifiPortalActive) {
    server.handleClient();
    if (now - wifiStartTime > WIFI_TIMEOUT_MS ||
        (wifiStopPending && (long)(now - wifiStopAt) >= 0)) {
      stopWifiPortal();
    }
  } else if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
    startWifiPortal();
  }

  // 2. Proximidade do celular dele
  unsigned long seenAgo = msSinceSeen(now);
  bool present = seenAgo < SEEN_TIMEOUT_MS;
  float rssi = rssiSmooth;

  // Histerese: entra em "perto" no limite, só sai 4 dB abaixo dele
  if (!present)                                              rawNear = false;
  else if (!rawNear && rssi >= rssiNearThreshold)            rawNear = true;
  else if (rawNear && rssi < rssiNearThreshold - RSSI_HYST)  rawNear = false;

  if (rawNear) lastNear = now;
  bool nearNow = rawNear || (lastNear != 0 && now - lastNear < NEAR_HOLD_MS);
  // Mesma folga para o "coladinhos", senão fica trocando LOVE <-> parada sem parar
  int veryCloseLimit = rssiNearThreshold + RSSI_VERY_CLOSE_DELTA;
  if (!present)                                                rawVeryClose = false;
  else if (!rawVeryClose && rssi >= veryCloseLimit)            rawVeryClose = true;
  else if (rawVeryClose && rssi < veryCloseLimit - RSSI_HYST)  rawVeryClose = false;
  bool veryClose = rawVeryClose;

  // Tempo de saudade = desde a última vez que esteve PERTO (não só "ouvido")
  unsigned long awayMs = nearNow ? 0 : ((lastNear == 0) ? now : now - lastNear);

  if (nearNow && !wasNear) nearSince = now;
  wasNear = nearNow;
  unsigned long togetherMs = nearNow ? now - nearSince : 0;
  bool togetherWindow = togetherMs >= TOGETHER_EVERY_MS &&
                        (togetherMs % TOGETHER_EVERY_MS) < TOGETHER_SHOW_MS;

  // 3. Estado desejado
  DogAnim desiredAnim;
  if (wifiPortalActive)                          desiredAnim = ANIM_PLAY;
  else if (nearNow && togetherWindow)            desiredAnim = ANIM_TOGETHER; // easter egg
  else if (nearNow && veryClose)                 desiredAnim = ANIM_LOVE;
  else if (nearNow)                              desiredAnim = pickIdleMood(now);
  else if (awayMs >= sleepAfterMin * 60000UL)    desiredAnim = ANIM_SLEEP;
  else if (awayMs >= sadAfterMin * 60000UL)      desiredAnim = ANIM_SAD;
  else if (present)                              desiredAnim = ANIM_WALK; // ouve ele longe: procurando
  else                                           desiredAnim = ANIM_SIT;  // esperando

  // 4. Reação quando ele volta depois de muito tempo
  bool steadyChanged = (desiredAnim != previousSteadyAnim);
  if (!wifiPortalActive && steadyChanged && nearNow) {
    if (previousSteadyAnim == ANIM_SLEEP) {
      const AnimStep s[] = { {ANIM_STRETCH, 2400}, {ANIM_JUMP, 2000}, {ANIM_TOGETHER, 8000} };
      startSequence(s, 3);
    } else if (previousSteadyAnim == ANIM_SAD) {
      const AnimStep s[] = { {ANIM_JUMP, 2000}, {ANIM_TOGETHER, 8000} };
      startSequence(s, 2);
    }
  }
  if (steadyChanged) previousSteadyAnim = desiredAnim;

  if (!wifiPortalActive && sequenceRunning(now)) {
    setDogAnim(seqSteps[seqIdx].anim);
  } else {
    setDogAnim(desiredAnim);
  }

  // 5. Próximo quadro da animação
  if (now - lastAnimFrame >= ANIM_SPEED_MS[currentAnim]) {
    lastAnimFrame = now;
    drawDogSpriteFrame(currentAnim, currentFrame, wifiPortalActive);
    currentFrame = (currentFrame + 1) % FRAMES_PER_STATE;
  }
}
