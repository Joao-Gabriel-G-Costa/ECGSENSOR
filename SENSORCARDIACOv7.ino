//------------------------------------------------------------------------------------------------
// ECG Monitor Simplificado - REDE LOCAL SEM INTERNET
//------------------------------------------------------------------------------------------------

#include <WiFi.h>
#include <WebServer.h>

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

// Configurações da rede local
const char* ssid = "ECG_Monitor_Local";
const char* password = "12345678";

// Configurações do ECG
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
  <title>ECG Monitor - Rede Local</title>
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
    .info {
      background: #e6f7ff;
      padding: 10px;
      border-radius: 5px;
      margin: 10px 0;
      font-size: 14px;
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>ECG Monitor - Rede Local</h1>
    <div class="info">
      Conectado em: ECG_Monitor_Local<br>
      Acesse: 192.168.4.1
    </div>
    
    <div class="bpm" id="bpm">-- BPM</div>
    
    <button id="toggleBtn" class="btn-on" onclick="toggleECG()">ECG ON</button>
    <button class="btn-config" onclick="location.href='/config'">Config</button>
    
    <div id="alert"></div>
    <div id="electrodeAlert"></div>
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
        
        // Verificar alertas locais
        if(bpm !== '0.0') {
          const bpmValue = parseFloat(bpm);
          if(bpmValue < 60 || bpmValue > 100) {
            document.getElementById('alert').innerHTML = 'ALERTA: BPM ' + (bpmValue < 60 ? 'BAIXO' : 'ALTO') + ' - ' + bpm + ' BPM';
          } else {
            document.getElementById('alert').innerHTML = '';
          }
        }
        
        if(document.getElementById('toggleBtn').innerHTML === 'ECG OFF') {
          setTimeout(updateBPM, 1000);
        }
      });
    }

    // Verificar estado dos eletrodos a cada 3 segundos
    setInterval(() => {
      fetch('/electrodes').then(r => r.text()).then(state => {
        document.getElementById('electrodeAlert').innerHTML = state;
      });
    }, 3000);

    // Iniciar atualização do BPM se estiver ativo
    setTimeout(() => {
      if(document.getElementById('toggleBtn').innerHTML === 'ECG OFF') {
        updateBPM();
      }
    }, 1000);
  </script>
</body>
</html>
)rawliteral";

const String CONFIG_HTML = R"rawliteral(
<!DOCTYPE HTML>
<html>
<head>
  <title>Configuracoes ECG - Rede Local</title>
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <style>
    body { font-family: Arial; margin: 20px; background: #f0f0f0; }
    .container { 
      max-width: 400px; 
      margin: 0 auto; 
      background: white;
      padding: 20px;
      border-radius: 10px;
      box-shadow: 0 2px 10px rgba(0,0,0,0.1);
    }
    h2 { text-align: center; color: #333; }
    .form-group { margin: 15px 0; }
    label { display: block; margin-bottom: 5px; font-weight: bold; color: #555; }
    input { 
      width: 100%; 
      padding: 10px; 
      margin: 5px 0; 
      border: 1px solid #ddd;
      border-radius: 5px;
      box-sizing: border-box;
    }
    button { 
      width: 100%; 
      padding: 12px; 
      margin: 5px 0; 
      background: #4CAF50; 
      color: white; 
      border: none; 
      border-radius: 5px; 
      cursor: pointer; 
      font-size: 16px;
    }
    .back { background: #666; }
    .info {
      background: #e6f7ff;
      padding: 10px;
      border-radius: 5px;
      margin: 10px 0;
      font-size: 14px;
      text-align: center;
    }
  </style>
</head>
<body>
  <div class="container">
    <h2>Configuracoes ECG</h2>
    <div class="info">
      Modo: Rede Local<br>
      WiFi: ECG_Monitor_Local
    </div>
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
      <button type="submit">Salvar Configuracoes</button>
    </form>
    <button class="back" onclick="location.href='/'">Voltar para Monitor</button>
  </div>
</body>
</html>
)rawliteral";

//-------------------------------------
// Funções de Alerta Local
//-------------------------------------

void checkBPMAlert(float bpm) {
  if (!sensorActive) return;
  
  // Verificar se o BPM está fora dos limites
  bool needsAlert = (bpm < bpmMinLimit && bpm > 20) || (bpm > bpmMaxLimit);
  
  if (needsAlert) {
    // Se é a primeira vez que detecta o alerta ou se já passaram 30 segundos do último alerta
    if (!alertActive || (millis() - lastAlertTime >= 30000)) {
      
      String alert = "";
      if (bpm < bpmMinLimit) {
        alert = "BPM BAIXO DETECTADO! BPM: " + String(bpm, 1) + 
                " | Limite: " + String(bpmMinLimit) + " BPM";
      } else if (bpm > bpmMaxLimit) {
        alert = "⚠️ BPM ALTO DETECTADO! BPM: " + String(bpm, 1) + 
                " | Limite: " + String(bpmMaxLimit) + " BPM";
      }
      
      if (alert != "") {
        Serial.println("ALERTA: " + alert);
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

// Verificar alertas periodicamente
void checkAlertLoop() {
  if (!sensorActive || !alertActive) return;
  
  // Verificar se já passaram 30 segundos desde o último alerta
  if (millis() - lastAlertTime >= 30000) {
    
    String alert = "";
    if (lastAlertBPM < bpmMinLimit) {
      alert = "⏰ BPM AINDA BAIXO! BPM: " + String(BPM, 1) + 
              " | Limite: " + String(bpmMinLimit) + " BPM" +
              " | Tempo: " + String((millis() - lastAlertTime) / 1000) + " segundos";
    } else if (lastAlertBPM > bpmMaxLimit) {
      alert = "⏰ BPM AINDA ALTO! BPM: " + String(BPM, 1) + 
              " | Limite: " + String(bpmMaxLimit) + " BPM" +
              " | Tempo: " + String((millis() - lastAlertTime) / 1000) + " segundos";
    }
    
    if (alert != "") {
      Serial.println("ALERTA PERIÓDICO: " + alert);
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
    "<html><body style='font-family: Arial; text-align: center; background: #f0f0f0;'>"
    "<div style='max-width: 400px; margin: 50px auto; background: white; padding: 20px; border-radius: 10px; box-shadow: 0 2px 10px rgba(0,0,0,0.1);'>"
    "<h2 style='color: #4CAF50;'>Configuracoes Salvas!</h2>"
    "<div style='text-align: left; margin: 20px 0;'>"
    "<p><strong>Gatilho:</strong> " + String(gatilhoPico) + "</p>"
    "<p><strong>Intervalo Picos:</strong> " + String(peakTime) + " ms</p>"
    "<p><strong>BPM Mínimo:</strong> " + String(bpmMinLimit) + "</p>"
    "<p><strong>BPM Máximo:</strong> " + String(bpmMaxLimit) + "</p>"
    "</div>"
    "<button onclick=\"location.href='/'\"" 
    "style='width: 100%; padding: 12px; background: #0074E4; color: white; border: none; border-radius: 5px; cursor: pointer;'>"
    "Voltar ao Monitor</button>"
    "</div></body></html>");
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
// Setup da Rede Local
//-------------------------------------

void setupWiFiAP() {
  Serial.println("Iniciando Access Point...");
  
  // Configurar como Access Point
  WiFi.softAP(ssid, password);
  
  Serial.println("Access Point criado!");
  Serial.print("SSID: ");
  Serial.println(ssid);
  Serial.print("Senha: ");
  Serial.println(password);
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());
}

//-------------------------------------
// Setup e Loop
//-------------------------------------

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("🫀 Iniciando ECG Monitor - Rede Local...");
  
  // Configurar pinos
  pinMode(loPlus_LAYellow_Pin, INPUT);
  pinMode(loMinus_RARed_Pin, INPUT);
  pinMode(sdn_Pin, OUTPUT);
  pinMode(led_Beat_Pin, OUTPUT);
  pinMode(Boot_Pin, INPUT_PULLUP);

  digitalWrite(sdn_Pin, LOW);
  digitalWrite(led_Beat_Pin, LOW);

  // Configurar Access Point
  setupWiFiAP();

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
  Serial.println("Conecte-se ao WiFi: ECG_Monitor_Local");
  Serial.println("Acesse: http://192.168.4.1");
}

void loop() {
  server.handleClient();
  
  // Ler sensor a cada 25ms
  static unsigned long lastRead = 0;
  if (millis() - lastRead > 25) {
    lerSensor();
    lastRead = millis();
  }

  // Verificar alertas a cada segundo
  static unsigned long lastAlertCheck = 0;
  if (millis() - lastAlertCheck > 1000) {
    checkAlertLoop();
    lastAlertCheck = millis();
  }

  // Botão para reset (mantido por segurança)
  if (digitalRead(Boot_Pin) == LOW) {
    delay(1000);
    if (digitalRead(Boot_Pin) == LOW) {
      Serial.println("Reiniciando dispositivo...");
      ESP.restart();
    }
  }
}