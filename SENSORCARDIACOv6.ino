//------------------------------------------------------------------------------------------------
// ECG Monitor Simplificado - COM ALERTAS A CADA 30 SEGUNDOS
//------------------------------------------------------------------------------------------------

#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <HTTPClient.h>

//-------------------------------------
// Definições dos pinos
//-------------------------------------

#define Output_Pin          A0
#define loPlus_LAYellow_Pin 25
#define loMinus_RARed_Pin   26
#define sdn_Pin             27
#define led_Beat_Pin        14
#define Boot_Pin            0

//-------------------------------------
// Variáveis globais
//-------------------------------------

WebServer server(80);
WiFiManager wm;

// Configurações
String telegramToken = "8229616108:AAGuDtpTj3iJmKbGvlfUyzRYJTKjoNwjxFM";
String chatID = "5699539307";
int gatilhoPico = 2000;
int peakTime = 600;
int bpmMinLimit = 60;
int bpmMaxLimit = 100;

// Variáveis do ECG
bool sensorActive = false;
float BPM = 0;
unsigned long lastPeakTime = 0;
float beats[5] = {0};
int beatIndex = 0;
float totalMovel = 0;

// Variáveis para controle de alertas
unsigned long lastAlertTime = 0;
bool alertActive = false;
float lastAlertBPM = 0;

//-------------------------------------
// HTML Simplificado
//-------------------------------------

const String MAIN_HTML = R"rawliteral(
<!DOCTYPE HTML>
<html>
<head>
  <title>ECG Monitor</title>
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <style>
    body { 
      font-family: Arial; 
      text-align: center; 
      margin: 20px;
      background: #f0f0f0;
    }
    .container {
      max-width: 400px;
      margin: 0 auto;
      background: white;
      padding: 20px;
      border-radius: 10px;
      box-shadow: 0 2px 10px rgba(0,0,0,0.1);
    }
    .bpm {
      font-size: 48px; 
      color: red; 
      margin: 20px 0;
      font-weight: bold;
    }
    button {
      padding: 15px 25px;
      margin: 10px;
      font-size: 16px;
      border: none;
      border-radius: 5px;
      cursor: pointer;
    }
    .btn-on { background: #4CAF50; color: white; }
    .btn-off { background: #f44336; color: white; }
    .btn-config { background: #0074E4; color: white; }
    .alert {
      color: red;
      font-weight: bold;
      margin: 15px 0;
      padding: 10px;
      background: #ffe6e6;
      border-radius: 5px;
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>ECG Monitor</h1>
    <div class="bpm" id="bpm">-- BPM</div>
    
    <button id="toggleBtn" class="btn-on" onclick="toggleECG()">ECG ON</button>
    <button class="btn-config" onclick="location.href='/config'">Config</button>
    
    <div id="alert"></div>
  </div>

  <script>
    function toggleECG() {
      var btn = document.getElementById('toggleBtn');
      if(btn.innerHTML === 'ECG ON') {
        fetch('/start').then(() => {
          btn.innerHTML = 'ECG OFF';
          btn.className = 'btn-off';
          updateBPM();
        });
      } else {
        fetch('/stop').then(() => {
          btn.innerHTML = 'ECG ON';
          btn.className = 'btn-on';
          document.getElementById('bpm').innerHTML = '-- BPM';
        });
      }
    }

    function updateBPM() {
      fetch('/bpm').then(r => r.text()).then(bpm => {
        document.getElementById('bpm').innerHTML = bpm + ' BPM';
        if(document.getElementById('toggleBtn').innerHTML === 'ECG OFF') {
          setTimeout(updateBPM, 1000);
        }
      });
    }

    setInterval(() => {
      fetch('/electrodes').then(r => r.text()).then(state => {
        document.getElementById('alert').innerHTML = state;
      });
    }, 3000);
  </script>
</body>
</html>
)rawliteral";

const String CONFIG_HTML = R"rawliteral(
<!DOCTYPE HTML>
<html>
<head>
  <title>Configuracoes ECG</title>
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <style>
    body { font-family: Arial; margin: 20px; }
    .container { max-width: 400px; margin: 0 auto; }
    h2 { text-align: center; }
    .form-group { margin: 15px 0; }
    label { display: block; margin-bottom: 5px; font-weight: bold; }
    input { width: 100%; padding: 10px; margin: 5px 0; }
    button { 
      width: 100%; padding: 12px; margin: 5px 0; 
      background: #4CAF50; color: white; border: none; 
      border-radius: 5px; cursor: pointer; 
    }
    .back { background: #666; }
  </style>
</head>
<body>
  <div class="container">
    <h2>Configurações ECG</h2>
    <form action='/save' method='POST'>
      <div class="form-group">
        <label>Gatilho do Sensor:</label>
        <input type="number" name="gatilho" value="%GATILHO%" min="1000" max="4000" required>
      </div>
      <div class="form-group">
        <label>Intervalo Picos (ms):</label>
        <input type="number" name="peaktime" value="%PEAKTIME%" min="200" max="1000" required>
      </div>
      <div class="form-group">
        <label>BPM Minimo:</label>
        <input type="number" name="bpmmin" value="%BPMMIN%" min="40" max="120" required>
      </div>
      <div class="form-group">
        <label>BPM Maximo:</label>
        <input type="number" name="bpmmax" value="%BPMMAX%" min="80" max="200" required>
      </div>
      <button type="submit">Salvar</button>
    </form>
    <button class="back" onclick="location.href='/'">Voltar</button>
  </div>
</body>
</html>
)rawliteral";

//-------------------------------------
// Funções do Telegram - COM LAÇO DE REPETIÇÃO
//-------------------------------------

void sendTelegram(String message) {
  if(telegramToken == "" || chatID == "") {
    Serial.println("Telegram não configurado");
    return;
  }
  
  HTTPClient http;
  String url = "https://api.telegram.org/bot" + telegramToken + "/sendMessage";
  
  Serial.println("Enviando Telegram: " + url);
  
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  
  // Corrigir caracteres especiais na mensagem
  message.replace("\n", "\\n");
  String payload = "{\"chat_id\":\"" + chatID + "\",\"text\":\"" + message + "\"}";
  
  Serial.println("Payload: " + payload);
  
  int httpCode = http.POST(payload);
  Serial.print("Código HTTP Telegram: ");
  Serial.println(httpCode);
  
  if(httpCode > 0) {
    String response = http.getString();
    Serial.println("Resposta: " + response);
  } else {
    Serial.println("Erro no Telegram");
  }
  
  http.end();
}

void checkBPMAlert(float bpm) {
  if (!sensorActive) return;
  
  // Verificar se o BPM está fora dos limites
  bool needsAlert = (bpm < bpmMinLimit && bpm > 20) || (bpm > bpmMaxLimit);
  
  if (needsAlert) {
    // Se é a primeira vez que detecta o alerta ou se já passaram 30 segundos do último alerta
    if (!alertActive || (millis() - lastAlertTime >= 30000)) {
      
      String alert = "";
      if (bpm < bpmMinLimit) {
        alert = "⚠️ BPM BAIXO DETECTADO!\nBPM: " + String(bpm, 1) + 
                "\nLimite: " + String(bpmMinLimit) + " BPM";
      } else if (bpm > bpmMaxLimit) {
        alert = "⚠️ BPM ALTO DETECTADO!\nBPM: " + String(bpm, 1) + 
                "\nLimite: " + String(bpmMaxLimit) + " BPM";
      }
      
      if (alert != "") {
        Serial.println("Enviando alerta: " + alert);
        sendTelegram(alert);
        lastAlertTime = millis();
        alertActive = true;
        lastAlertBPM = bpm;
      }
    }
  } else {
    // BPM voltou ao normal, resetar o alerta
    if (alertActive) {
      Serial.println("BPM voltou ao normal: " + String(bpm, 1));
      alertActive = false;
    }
  }
}

// LAÇO DE REPETIÇÃO PARA VERIFICAR ALERTAS A CADA 30 SEGUNDOS
void checkAlertLoop() {
  if (!sensorActive || !alertActive) return;
  
  // Verificar se já passaram 30 segundos desde o último alerta
  if (millis() - lastAlertTime >= 30000) {
    
    String alert = "";
    if (lastAlertBPM < bpmMinLimit) {
      alert = "🔄 BPM AINDA BAIXO!\nBPM: " + String(BPM, 1) + 
              "\nLimite: " + String(bpmMinLimit) + " BPM" +
              "\nTempo: " + String((millis() - lastAlertTime) / 1000) + " segundos";
    } else if (lastAlertBPM > bpmMaxLimit) {
      alert = "🔄 BPM AINDA ALTO!\nBPM: " + String(BPM, 1) + 
              "\nLimite: " + String(bpmMaxLimit) + " BPM" +
              "\nTempo: " + String((millis() - lastAlertTime) / 1000) + " segundos";
    }
    
    if (alert != "") {
      Serial.println("Enviando alerta periódico: " + alert);
      sendTelegram(alert);
      lastAlertTime = millis();
    }
  }
}

//-------------------------------------
// Funções do ECG
//-------------------------------------

float movelBPM(float bpm) {
  totalMovel -= beats[beatIndex];
  beats[beatIndex] = bpm;
  totalMovel += bpm;
  beatIndex = (beatIndex + 1) % 5;
  return totalMovel / 5;
}

void lerSensor() {
  if (!sensorActive) return;
  
  int sensorValue = analogRead(Output_Pin);
  analogWrite(led_Beat_Pin, map(sensorValue, 0, 4095, 0, 255));

  if (sensorValue > gatilhoPico) {
    unsigned long now = millis();
    if (now - lastPeakTime > peakTime) {
      float currentBPM = 60000.0 / (now - lastPeakTime);
      
      // Filtrar BPMs muito altos ou baixos (ruído)
      if (currentBPM > 40 && currentBPM < 200) {
        BPM = movelBPM(currentBPM);
        Serial.print("BPM: ");
        Serial.println(BPM);
        
        // Verificar alertas
        checkBPMAlert(BPM);
      }
      
      lastPeakTime = now;
    }
  }
}

//-------------------------------------
// Rotas Web
//-------------------------------------

void handleRoot() {
  server.send(200, "text/html", MAIN_HTML);
}

void handleConfig() {
  String html = CONFIG_HTML;
  html.replace("%GATILHO%", String(gatilhoPico));
  html.replace("%PEAKTIME%", String(peakTime));
  html.replace("%BPMMIN%", String(bpmMinLimit));
  html.replace("%BPMMAX%", String(bpmMaxLimit));
  server.send(200, "text/html", html);
}

void handleSave() {
  if (server.hasArg("gatilho")) gatilhoPico = server.arg("gatilho").toInt();
  if (server.hasArg("peaktime")) peakTime = server.arg("peaktime").toInt();
  if (server.hasArg("bpmmin")) bpmMinLimit = server.arg("bpmmin").toInt();
  if (server.hasArg("bpmmax")) bpmMaxLimit = server.arg("bpmmax").toInt();
  
  server.send(200, "text/html", 
    "<html><body style='font-family: Arial; text-align: center;'>"
    "<h2>Configuracoes Salvas!</h2>"
    "<p>BPM Min: " + String(bpmMinLimit) + "</p>"
    "<p>BPM Max: " + String(bpmMaxLimit) + "</p>"
    "<a href='/'>Voltar</a>"
    "</body></html>");
}

void handleStart() {
  sensorActive = true;
  digitalWrite(sdn_Pin, HIGH);
  memset(beats, 0, sizeof(beats));
  beatIndex = totalMovel = 0;
  BPM = 0;
  lastPeakTime = millis();
  alertActive = false; // Reset alertas ao iniciar
  server.send(200, "text/plain", "OK");
}

void handleStop() {
  sensorActive = false;
  digitalWrite(sdn_Pin, LOW);
  digitalWrite(led_Beat_Pin, LOW);
  alertActive = false; // Parar alertas
  server.send(200, "text/plain", "OK");
}

void handleBPM() {
  server.send(200, "text/plain", String(BPM, 1));
}

void handleElectrodes() {
  int loPlus = digitalRead(loPlus_LAYellow_Pin);
  int loMinus = digitalRead(loMinus_RARed_Pin);
  String state = "";
  
  if (loPlus == 1 && loMinus == 1) state = "❌ Eletrodos desconectados!";
  else if (loPlus == 1) state = "⚠️ LO+ desconectado";
  else if (loMinus == 1) state = "⚠️ LO- desconectado";
  else state = "✅ Eletrodos OK";
  
  server.send(200, "text/plain", state);
}

//-------------------------------------
// WiFi Manager
//-------------------------------------

void setupWiFiManager() {
  WiFi.mode(WIFI_STA);
  
  Serial.println("Iniciando WiFiManager...");
  
  // Configurar timeout
  wm.setConfigPortalTimeout(180);
  
  if (!wm.autoConnect("ECG_Config", "12345678")) {
    Serial.println("Falha na conexão - Modo AP ativo");
    Serial.println("Conecte no WiFi: ECG_Config");
    Serial.println("Senha: 12345678");
    Serial.println("Acesse: 192.168.4.1");
  } else {
    Serial.println("Conectado ao WiFi!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  }
}

//-------------------------------------
// Setup e Loop
//-------------------------------------

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("🫀 Iniciando ECG Monitor...");
  
  // Configurar pinos
  pinMode(loPlus_LAYellow_Pin, INPUT);
  pinMode(loMinus_RARed_Pin, INPUT);
  pinMode(sdn_Pin, OUTPUT);
  pinMode(led_Beat_Pin, OUTPUT);
  pinMode(Boot_Pin, INPUT_PULLUP);

  digitalWrite(sdn_Pin, LOW);
  digitalWrite(led_Beat_Pin, LOW);

  // Configurar WiFi
  setupWiFiManager();

  // Configurar rotas do servidor
  server.on("/", handleRoot);
  server.on("/config", handleConfig);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/start", handleStart);
  server.on("/stop", handleStop);
  server.on("/bpm", handleBPM);
  server.on("/electrodes", handleElectrodes);

  server.begin();
  Serial.println("Servidor web iniciado!");

  // Mensagem inicial do Telegram
  sendTelegram("🫀 ECG Monitor Iniciado!\nIP: " + WiFi.localIP().toString() +
               "\nLimites: " + String(bpmMinLimit) + "-" + String(bpmMaxLimit) + " BPM");
}

void loop() {
  server.handleClient();
  
  // Ler sensor a cada 25ms
  static unsigned long lastRead = 0;
  if (millis() - lastRead > 25) {
    lerSensor();
    lastRead = millis();
  }

  // LAÇO DE REPETIÇÃO - Verificar alertas a cada segundo
  static unsigned long lastAlertCheck = 0;
  if (millis() - lastAlertCheck > 1000) {
    checkAlertLoop();
    lastAlertCheck = millis();
  }

  // Botão para reset WiFi
  if (digitalRead(Boot_Pin) == LOW) {
    delay(1000);
    if (digitalRead(Boot_Pin) == LOW) {
      Serial.println("Resetando WiFi...");
      wm.resetSettings();
      ESP.restart();
    }
  }
}