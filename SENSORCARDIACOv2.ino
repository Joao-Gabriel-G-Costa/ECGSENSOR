//------------------------------------------------------------------------------------------------
// Monitor Cardíaco com ECG AD8232 + Telegram + ESP32 Dev Module
//------------------------------------------------------------------------------------------------

#include <WiFi.h>
#include <AsyncTCP.h>
#include <FS.h>
#include <SPIFFS.h>
#include <WiFiManager.h>
#include <ESPAsyncWebServer.h>
#include <time.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>

//-------------------------------------
// Configuração Telegram
//-------------------------------------

#define BOT_TOKEN "8229616108:AAGuDtpTj3iJmKbGvlfUyzRYJTKjoNwjxFM"   // Token do BotFather
#define CHAT_ID "5699539307"       // Chat ID do @userinfobot
#define BPM_MINIMO 60                    // Limite mínimo
#define BPM_MAXIMO 100                   // Limite máximo

WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

bool alertaEnviado = false;
unsigned long ultimoAlerta = 0;
const unsigned long INTERVALO_ALERTA = 30000;

//-------------------------------------
// Definições de Pinagem ESP32 Dev Module
//-------------------------------------

#define Output_Pin          A0         // Pino analógico do ECG (VP)
#define loPlus_LAYellow_Pin 25         // Pino LO+
#define loMinus_RARed_Pin   26         // Pino LO-
#define sdn_Pin             27         // Pino SDN
#define Wifi_Pin            2          // LED interno WiFi
#define Boot_Pin            0          // Botão BOOT para reset WiFi
#define defaultDNSNAME      "ecg"
#define TEMPO_CLEANUP       15000
#define MAX_PONTOS_GRAF     200
#define GATILHO_PICO        2000
#define ATIVAR              HIGH
#define DESATIVAR           LOW
#define MEDIA_MOVEL_SIZE    10
#define VARREDURA           25
#define INTERVALOPEAKTIME   600

//-------------------------------------
// Variáveis Globais
//-------------------------------------

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
bool sensorActive = false;
unsigned long lastCleanup = 0;
int sensorValue = 0;
float ecgXValue = 0.0;
int loPlusState = 0;
int loMinusState = 0;
float BPM = 0;
int nBPM = 0;
bool mute = true;
unsigned long currentMillis = 0;
unsigned long lastMillis = 0;
unsigned long lastVarredura = 0;
unsigned long lastPeakTime = 0;
volatile bool buttonState = false;
JsonDocument dbParm;

float beats[MEDIA_MOVEL_SIZE];
int beatIndex = 0;
float totalMovel = 0;

const char* NTP_SERVER = "a.st1.ntp.br";
const char* TZ_INFO = "<-03>3";

WiFiManager wm;
bool shouldSaveConfig = false;
char dnsName[31] = "ecg";
int gatilhoPico = 2000;
int peakTime = 700;
int maxPontos = 200;

//-------------------------------------
// HTML da Interface Web - CORRIGIDO
//-------------------------------------

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang='pt-br'>
<head>
  <title>Heart Beat Monitor</title>
  <meta charset='UTF-8'>
  <meta http-equiv='X-UA-Compatible' content='IE=edge'>
  <meta name='viewport' content='width=device-width, initial-scale=1.0, user-scalable=no'>
  <style>
    * {
      box-sizing: border-box;
      margin: 0;
      padding: 0;
    }
    
    body {
      font-family: 'Segoe UI', Arial, sans-serif;
      background-color: #f0f2f5;
      color: #333;
      line-height: 1.6;
      overflow-x: hidden;
      min-height: 100vh;
      display: flex;
      flex-direction: column;
    }
    
    header {
      background-color: #2d3436;
      color: #fff;
      text-align: center;
      padding: 15px 10px;
      font-size: 18px;
      box-shadow: 0 2px 10px rgba(0,0,0,0.1);
    }
    
    .container {
      max-width: 1000px;
      margin: 20px auto;
      padding: 0 15px;
      flex: 1;
      width: 100%;
    }
    
    .main-content {
      display: flex;
      flex-direction: column;
      gap: 20px;
    }
    
    .chart-container {
      background: white;
      border-radius: 10px;
      padding: 15px;
      box-shadow: 0 2px 10px rgba(0,0,0,0.05);
    }
    
    canvas {
      width: 100%;
      height: 250px;
    }
    
    .heart-container {
      display: flex;
      flex-direction: column;
      align-items: center;
      justify-content: center;
      margin: 10px 0;
    }
    
    .heart {
      width: 120px;
      height: 120px;
      background-color: #e74c3c;
      border-radius: 50%;
      display: flex;
      align-items: center;
      justify-content: center;
      color: white;
      font-weight: bold;
      font-size: 24px;
      margin-bottom: 10px;
      box-shadow: 0 4px 10px rgba(231, 76, 60, 0.3);
      transition: all 0.3s ease;
    }
    
    .heart.beating {
      animation: pulse 1s infinite;
    }
    
    @keyframes pulse {
      0% { transform: scale(1); }
      50% { transform: scale(1.05); }
      100% { transform: scale(1); }
    }
    
    .alert {
      color: #e74c3c;
      font-weight: bold;
      text-align: center;
      margin: 10px 0;
      padding: 10px;
      background-color: #ffeaea;
      border-radius: 5px;
      border-left: 4px solid #e74c3c;
    }
    
    .controls {
      display: flex;
      justify-content: center;
      flex-wrap: wrap;
      gap: 10px;
      margin: 15px 0;
    }
    
    button {
      padding: 12px 20px;
      font-size: 16px;
      border: none;
      border-radius: 5px;
      cursor: pointer;
      transition: all 0.3s ease;
      min-width: 140px;
    }
    
    .btn-toggle {
      background-color: #27ae60;
      color: white;
    }
    
    .btn-toggle.active {
      background-color: #e74c3c;
    }
    
    .btn-update {
      background-color: #3498db;
      color: white;
    }
    
    .btn-export {
      background-color: #9b59b6;
      color: white;
    }
    
    button:hover {
      opacity: 0.9;
      transform: translateY(-2px);
    }
    
    .data-table-container {
      background: white;
      border-radius: 10px;
      padding: 15px;
      box-shadow: 0 2px 10px rgba(0,0,0,0.05);
      margin-top: 10px;
    }
    
    .scroll-table {
      max-height: 200px;
      overflow-y: auto;
      border: 1px solid #ddd;
      border-radius: 5px;
    }
    
    table {
      width: 100%;
      border-collapse: collapse;
    }
    
    th, td {
      border: 1px solid #ddd;
      padding: 10px;
      text-align: center;
    }
    
    th {
      background-color: #f2f2f2;
      position: sticky;
      top: 0;
    }
    
    tbody tr:nth-child(even) {
      background-color: #f9f9f9;
    }
    
    footer {
      text-align: center;
      padding: 15px;
      margin-top: 20px;
      background-color: #2d3436;
      color: #fff;
      font-size: 14px;
    }
    
    @media (max-width: 768px) {
      .container {
        padding: 0 10px;
      }
      
      .heart {
        width: 100px;
        height: 100px;
        font-size: 20px;
      }
      
      button {
        min-width: 120px;
        padding: 10px 15px;
        font-size: 14px;
      }
      
      .scroll-table {
        max-height: 150px;
      }
    }
    
    @media (max-width: 480px) {
      .controls {
        flex-direction: column;
        align-items: center;
      }
      
      button {
        width: 100%;
        max-width: 250px;
      }
    }
  </style>
  <script src='https://cdn.jsdelivr.net/npm/chart.js'></script>
  <script src='https://cdn.jsdelivr.net/npm/chartjs-plugin-annotation@1.0.2'></script>
</head>
<body>
  <header>
    <h2>Eletrocardiograma Web</h2>
  </header>
  
  <div class="container">
    <div class="main-content">
      <div class="chart-container">
        <canvas id='ecgChart'></canvas>
      </div>
      
      <div class="heart-container">
        <div class="heart" id="heartDisplay">-- BPM</div>
        <div id='alert' class="alert"></div>
      </div>
      
      <div class="controls">
        <button id='toggleButton' class='btn-toggle'>ECG ON</button>
        <button id='configButton' onclick="acaoBotao('/config')" class='btn-update'>Configurações</button>
        <button id='updateButton' onclick="acaoBotao('/update')" class='btn-update'>Atualizar</button>
        <button id='exportCSV' class='btn-export'>Exportar CSV</button>
      </div>
      
      <div class="data-table-container">
        <div class="scroll-table">
          <table id="dataTable">
            <thead>
              <tr>
                <th>Tempo (s)</th>
                <th>Valor Lido</th>
              </tr>
            </thead>
            <tbody id="table-body"></tbody>
          </table>
        </div>
      </div>
    </div>
  </div>
  
  <footer>
    Sistema de Monitoramento Cardíaco - ECG AD8232 + ESP32 | Versão 2.0
  </footer>
  
  <script>
    var MAX_PONTOS = 200; // Valor fixo - pode ser ajustado
    let db;

    // Função para limpar o Grid/Tbody
    function clearGrid() {
      var tbody = document.getElementById('table-body');
      while (tbody.firstChild) {
        tbody.removeChild(tbody.firstChild);
      }
    }

    // Insere o ponto (x,y) no LocalStorage
    function savePointToLocalStorage(time, value) {
      let ecgData = JSON.parse(localStorage.getItem('ecgData')) || [];
      ecgData.push({ time: parseFloat(time), value: parseFloat(value) });
      localStorage.setItem('ecgData', JSON.stringify(ecgData));
    }

    // Recupera os pontos do gráfico salvos no LocalStorage
    function getPointsFromLocalStorage() {
      let ecgData = JSON.parse(localStorage.getItem('ecgData')) || [];
      return ecgData;
    }

    // Limpa o LocalStorage
    function clearLocalStorage() {
      localStorage.removeItem('ecgData');
    }

    // Exibe os pontos em uma tabela
    function addRowToTable(time, value) {
      let tableBody = document.querySelector("#dataTable tbody");
      let row = document.createElement("tr");
      row.innerHTML = `<td>${time.toFixed(2)}</td><td>${value.toFixed(2)}</td>`;
      tableBody.appendChild(row);
      
      // Mantém a tabela com no máximo 50 linhas visíveis
      if (tableBody.children.length > 50) {
        tableBody.removeChild(tableBody.firstChild);
      }
    }

    // Exporta os pontos armazenados no LocalStorage para um CSV
    function exportToCSV() {
      let ecgData = getPointsFromLocalStorage();
      
      if (ecgData.length === 0) {
        alert("Nenhum dado disponível para exportação.");
        return;
      }
      
      let csvContent = "Tempo (s);Valor Lido\n";
      
      ecgData.forEach(function(row) {
        if (row.time !== undefined && row.value !== undefined) {
          csvContent += row.time.toFixed(2).replace('.', ',') + ";" + row.value.toFixed(2).replace('.', ',') + "\n";
        }
      });
      
      let fileName = prompt("Digite o nome do arquivo CSV:", "ecg_data.csv");
      if (fileName) {
        let encodedUri = encodeURI("data:text/csv;charset=utf-8," + csvContent);
        let link = document.createElement("a");
        link.setAttribute("href", encodedUri);
        link.setAttribute("download", fileName);
        document.body.appendChild(link);
        link.click();
        document.body.removeChild(link);
      }
    }

    var ws;
    var sensorActive = false;
    var audioCtx = new (window.AudioContext || window.webkitAudioContext)();
    var beepTimeout;
    var isMuted = true; // Valor padrão - pode ser ajustado

    // Função para configurar o gráfico
    var ctx = document.getElementById('ecgChart').getContext('2d');
    var ecgChart = new Chart(ctx, {
      type: 'line',
      data: {
        labels: [],
        datasets: [{
          label: 'ECG',
          data: [],
          borderColor: '#e74c3c',
          backgroundColor: 'rgba(231, 76, 60, 0.1)',
          borderWidth: 2,
          pointRadius: 0,
          fill: true
        }]
      },
      options: {
        responsive: true,
        maintainAspectRatio: false,
        animation: {
          duration: 0
        },
        scales: {
          x: {
            display: true,
            type: 'linear',
            position: 'bottom',
            title: {
              display: true,
              text: 'Tempo (segundos)'
            },
            ticks: {
              stepSize: 1
            }
          },
          y: {
            beginAtZero: false,
            title: {
              display: true,
              text: 'Tensão (ADC)'
            },
            min: 0,
            max: 4095
          }
        },
        plugins: {
          annotation: {
            annotations: {
              line1: {
                type: 'line',
                yMin: 2000, // Valor padrão
                yMax: 2000,
                borderColor: 'rgb(255, 99, 132)',
                borderWidth: 2
              }
            }
          }
        }
      }
    });

    // Função para tratar a inicialização do WebSocket
    function initWebSocket() {
      var protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
      var host = window.location.hostname + (window.location.port ? ':' + window.location.port : '');
      ws = new WebSocket(protocol + '//' + host + '/ws');
      
      ws.onopen = function() {
        ws.send(JSON.stringify({ command: 'ON' }));
        console.log('WebSocket conectado');
        clearLocalStorage();
      };
      
      ws.onmessage = function(event) {
        var data = JSON.parse(event.data);
        if (data.command) {
          if (data.command === "OFF") {
            manuallyStop();
          }
        } else {
          handleECGData(data);
        }
      };

      ws.onerror = function(event) {
        console.error('Erro no WebSocket:', event);
      };
      
      ws.onclose = function(event) {
        console.log('WebSocket fechado:', event);
        if (sensorActive) {
          setTimeout(initWebSocket, 2000); // Tentar reconectar
        }
      };
    }

    // Função para controlar o número de pontos máximo do gráfico
    function handleECGData(data) {
      if (parseInt(data.loPlusState) == 1 || parseInt(data.loMinusState) == 1) {
        updateAlert(parseInt(data.loPlusState), parseInt(data.loMinusState));
        return;
      }
      
      if (sensorActive) {
        if (ecgChart.data.labels.length >= MAX_PONTOS) {
          ecgChart.data.labels.shift();
          ecgChart.data.datasets[0].data.shift();
        }
        
        ecgChart.data.labels.push(data.ecgXValue.toFixed(2));
        ecgChart.data.datasets[0].data.push({
          x: parseFloat(data.ecgXValue),
          y: parseFloat(data.ecgValue)
        });
        
        ecgChart.update('none');
        addRowToTable(parseFloat(data.ecgXValue), parseFloat(data.ecgValue));
        savePointToLocalStorage(parseFloat(data.ecgXValue), parseFloat(data.ecgValue));
        
        if (data.heartBeat > 0) {
          document.getElementById('heartDisplay').textContent = data.heartBeat.toFixed(0) + ' BPM';
          
          // Destaque visual baseado no BPM
          var heart = document.getElementById('heartDisplay');
          if (data.heartBeat < 60 || data.heartBeat > 100) {
            heart.style.backgroundColor = '#e74c3c';
          } else {
            heart.style.backgroundColor = '#27ae60';
          }
          
          if (!isMuted) {
            clearTimeout(beepTimeout);
            playBeep(data.heartBeat);
          }
        }
      }
    }

    // Função para parar manualmente a coleta de dados
    function manuallyStop() {
      setTimeout(function() {
        var btn = document.getElementById('toggleButton');
        btn.innerHTML = 'ECG ON';
        btn.classList.remove('active');
        sensorActive = false;
        
        var heart = document.getElementById('heartDisplay');
        heart.classList.remove('beating');
        heart.style.backgroundColor = '#e74c3c';
        heart.textContent = '-- BPM';
        
        if (ws) ws.close();
        console.log('Sensor parado');
      }, 0);
    }

    // Função para tratar a atualização da mensagem sobre os eletrodos
    function updateAlert(loPlusState, loMinusState) {
      var alertDiv = document.getElementById('alert');
      alertDiv.innerHTML = '';
      
      if (loPlusState === 1 && loMinusState === 1) {
        alertDiv.innerHTML = 'LO+ e LO- estão desconectados';
      } else if (loPlusState === 1) {
        alertDiv.innerHTML = 'Eletrodo LO+ desconectado';
      } else if (loMinusState === 1) {
        alertDiv.innerHTML = 'Eletrodo LO- desconectado';
      }
    }

    // Função para tocar o BEEP a partir do BPM
    function playBeep(bpm) {
      if (isMuted) return;
      
      if (audioCtx.state === 'suspended') {
        audioCtx.resume();
      }
  
      var oscillator = audioCtx.createOscillator();
      oscillator.type = 'sine';
      oscillator.frequency.setValueAtTime(440, audioCtx.currentTime);
  
      var gainNode = audioCtx.createGain();
      gainNode.gain.setValueAtTime(0, audioCtx.currentTime);
      gainNode.gain.linearRampToValueAtTime(1, audioCtx.currentTime + 0.01);
      gainNode.gain.linearRampToValueAtTime(0, audioCtx.currentTime + 0.2);
  
      oscillator.connect(gainNode);
      gainNode.connect(audioCtx.destination);
  
      oscillator.start();
      oscillator.stop(audioCtx.currentTime + 0.2);
  
      var interval = 60 / bpm * 1000;
      beepTimeout = setTimeout(function() {
        playBeep(bpm);
      }, interval);
    }

    // Função para tratar a ação de botões
    function acaoBotao(acao) {
      if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({ command: 'OFF' }));
      }
      manuallyStop();
      window.location.href = acao;
    }

    // Adicionando event listener para o botão toggleButton
    document.getElementById('toggleButton').addEventListener('click', function() {
      sensorActive = !sensorActive;
      
      if (sensorActive) {
        initWebSocket();
        document.getElementById('heartDisplay').classList.add('beating');
        this.innerHTML = 'ECG OFF';
        this.classList.add('active');
        
        // Limpa dados anteriores
        ecgChart.data.labels = [];
        ecgChart.data.datasets[0].data = [];
        ecgChart.update();
        clearGrid();
        clearLocalStorage();
      } else {
        if (ws && ws.readyState === WebSocket.OPEN) {
          ws.send(JSON.stringify({ command: 'OFF' }));
        }
        manuallyStop();
      }
    });

    // Adicionando event listener para o botão ExportCSV
    document.getElementById("exportCSV").addEventListener("click", function() {
      exportToCSV();
    });

    // Adicionando event para o Load da Página
    window.onload = function() {
      clearLocalStorage();
      document.getElementById('toggleButton').innerHTML = 'ECG ON';
      document.getElementById('toggleButton').classList.remove('active');
    };

    // Adicionando event para a desativação da página
    window.addEventListener('beforeunload', function() {
      if (ws) ws.close();
    });
  </script>
</body>
</html>
)rawliteral";

//---------------------------------------------------
// Função para Alertas Telegram
//---------------------------------------------------

void enviarAlertaTelegram(float bpm) {
  if (millis() - ultimoAlerta < INTERVALO_ALERTA && alertaEnviado) return;
  
  String mensagem = "🚨 ALERTA DE FREQUÊNCIA CARDÍACA 🚨\n\n";
  mensagem += "Paciente: " + String(dnsName) + "\n";
  mensagem += "Batimentos: " + String(bpm, 0) + " BPM\n";
  
  if (bpm < BPM_MINIMO) {
    mensagem += "⚠️ ABAIXO do limite normal (" + String(BPM_MINIMO) + " BPM)\n";
  } else {
    mensagem += "⚠️ ACIMA do limite normal (" + String(BPM_MAXIMO) + " BPM)\n";
  }
  
  mensagem += "Horário: " + String(millis()/1000) + " segundos\n";
  mensagem += "IP: " + WiFi.localIP().toString();

  if (bot.sendMessage(CHAT_ID, mensagem, "")) {
    Serial.println("Alerta Telegram enviado: " + String(bpm) + " BPM");
    alertaEnviado = true;
    ultimoAlerta = millis();
  } else {
    Serial.println("Erro ao enviar alerta Telegram");
  }
}

//---------------------------------------------------
// Função de Média Móvel
//---------------------------------------------------

float movelBPM(float bpm) {
  totalMovel -= beats[beatIndex];
  beats[beatIndex] = bpm;
  totalMovel += bpm;
  beatIndex = (beatIndex + 1) % MEDIA_MOVEL_SIZE;
  return totalMovel / MEDIA_MOVEL_SIZE;
}

//---------------------------------------------------
// Setup - CORRIGIDO
//---------------------------------------------------

void setup() {
  Serial.begin(115200);
  
  // Configuração de pinos
  pinMode(loPlus_LAYellow_Pin, INPUT);
  pinMode(loMinus_RARed_Pin, INPUT);
  pinMode(sdn_Pin, OUTPUT);
  pinMode(Wifi_Pin, OUTPUT);
  pinMode(Boot_Pin, INPUT_PULLUP);
  
  digitalWrite(sdn_Pin, DESATIVAR);
  digitalWrite(Wifi_Pin, LOW);

  // WiFiManager
  WiFi.mode(WIFI_STA);
  wm.setConfigPortalTimeout(180);
  
  if (!wm.autoConnect("ECG_Config", "12345678")) {
    Serial.println("Falha na conexão WiFi - Reiniciando...");
    ESP.restart();
  }

  Serial.println("WiFi conectado! IP: " + WiFi.localIP().toString());

  // Configuração de tempo
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", TZ_INFO, 1);

  // Telegram
  client.setInsecure();

  // Servidor Web - ROTAS CORRIGIDAS
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = String(index_html);
    request->send(200, "text/html", html);
  });

  server.on("/config", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = "<html><body><h1>Configurações</h1>";
    html += "<form action='/setConfig' method='POST'>";
    html += "Gatilho: <input type='number' name='gatilho' value='" + String(gatilhoPico) + "'><br>";
    html += "Peak Time: <input type='number' name='peaktime' value='" + String(peakTime) + "'><br>";
    html += "<input type='submit' value='Salvar'>";
    html += "</form></body></html>";
    request->send(200, "text/html", html);
  });

  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/html", "<html><body><h1>Atualização</h1><p>Página de atualização do firmware.</p></body></html>");
  });

  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request){
    JsonDocument doc;
    doc["ip"] = WiFi.localIP().toString();
    doc["status"] = sensorActive ? "ativo" : "inativo";
    doc["bpm"] = BPM;
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });

  server.on("/setConfig", HTTP_POST, [](AsyncWebServerRequest *request){
    if (request->hasParam("gatilho", true) && request->hasParam("peaktime", true)) {
      gatilhoPico = request->getParam("gatilho", true)->value().toInt();
      peakTime = request->getParam("peaktime", true)->value().toInt();
      
      Serial.println("Configurações salvas - Gatilho: " + String(gatilhoPico) + 
                    ", PeakTime: " + String(peakTime));
      
      request->send(200, "text/plain", "Configurações salvas com sucesso!");
    } else {
      request->send(400, "text/plain", "Parâmetros inválidos");
    }
  });

  // WebSocket
  ws.onEvent([](AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, 
                void *arg, uint8_t *data, size_t len) {
    if (type == WS_EVT_CONNECT) {
      Serial.println("Cliente WebSocket conectado");
    } else if (type == WS_EVT_DISCONNECT) {
      Serial.println("Cliente WebSocket desconectado");
    } else if (type == WS_EVT_DATA) {
      String msg = String((char*)data).substring(0, len);
      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, msg);
      
      if (!error) {
        if (doc["command"] == "ON") {
          memset(beats, 0, sizeof(beats));
          beatIndex = 0;
          totalMovel = 0;
          ecgXValue = 0;
          lastMillis = 0;
          sensorActive = true;
          digitalWrite(sdn_Pin, ATIVAR);
          Serial.println("Sensor ativado");
        } else if (doc["command"] == "OFF") {
          sensorActive = false;
          digitalWrite(sdn_Pin, DESATIVAR);
          Serial.println("Sensor desativado");
        }
      }
    }
  });

  server.addHandler(&ws);
  server.begin();

  // MDNS
  if (MDNS.begin("ecg")) {
    Serial.println("MDNS iniciado: http://ecg.local");
  }

  Serial.println("Sistema ECG iniciado com sucesso!");
}

//---------------------------------------------------
// Loop Principal
//---------------------------------------------------

void loop() {
  // Limpeza de clientes WebSocket
  if (millis() - lastCleanup > TEMPO_CLEANUP) {
    ws.cleanupClients();
    if (ws.count() == 0) sensorActive = false;
    lastCleanup = millis();
  }

  // Leitura do sensor
  if (sensorActive && (millis() - lastVarredura > VARREDURA)) {
    currentMillis = millis();
    sensorValue = analogRead(Output_Pin);
    
    if (lastMillis == 0) lastMillis = currentMillis;
    ecgXValue += float(currentMillis - lastMillis) / 1000.0;
    lastMillis = currentMillis;

    loPlusState = digitalRead(loPlus_LAYellow_Pin);
    loMinusState = digitalRead(loMinus_RARed_Pin);

    // Detecção de picos e cálculo do BPM
    if (sensorValue > gatilhoPico) {
      if (currentMillis - lastPeakTime > peakTime) {
        unsigned long peakInterval = currentMillis - lastPeakTime;
        lastPeakTime = currentMillis;
        
        if (peakInterval > 0) {
          float novoBPM = 60000.0 / peakInterval;
          if (novoBPM > 30 && novoBPM < 200) { // Filtro de valores plausíveis
            BPM = movelBPM(novoBPM);
            
            // Verificar alertas
            if (BPM > 0 && (BPM < BPM_MINIMO || BPM > BPM_MAXIMO)) {
              enviarAlertaTelegram(BPM);
            }
          }
        }
      }
    }

    // Enviar dados via WebSocket
    JsonDocument doc;
    doc["ecgXValue"] = ecgXValue;
    doc["ecgValue"] = sensorValue;
    doc["loPlusState"] = loPlusState;
    doc["loMinusState"] = loMinusState;
    if (BPM > 0) doc["heartBeat"] = BPM;
    
    String output;
    serializeJson(doc, output);
    ws.textAll(output);

    lastVarredura = millis();
  }

  // Verificar botão de reset WiFi
  if (digitalRead(Boot_Pin) == LOW) {
    delay(50); // Debounce
    if (digitalRead(Boot_Pin) == LOW) {
      Serial.println("Botão BOOT pressionado - Resetando WiFi...");
      wm.resetSettings();
      ESP.restart();
    }
    while (digitalRead(Boot_Pin) == LOW) delay(10);
  }

  delay(10);
}