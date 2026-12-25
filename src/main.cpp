#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// ================= CONFIGURAÇÃO DO WI-FI =================
// No simulador Wokwi use "Wokwi-GUEST" e senha "".
// Na placa física real, troque pelo nome e senha do seu Wi-Fi 2.4GHz.
const char *WIFI_SSID = "Wokwi-GUEST";
const char *WIFI_PASS = "";

// ================= API EM PRODUÇÃO (RAILWAY) =============
const char *API_HOST = "alerta-domestico-api-production.up.railway.app";

// ================= PINOS DO CIRCUITO =====================
const int PIN_BOTAO = 14;     // Botão SOS (entre GPIO 14 e GND)
const int PIN_BUZZER = 25;    // Buzzer sonoro
const int PIN_LED_RED = 26;   // LED Vermelho (Chamando / Aguardando)
const int PIN_LED_GREEN = 27; // LED Verde (Atendimento Confirmado)

String deviceMac = "";
String activeAlertId = "";
unsigned long lastPollTime = 0;
unsigned long alertStartTime = 0;

String extrairAlertId(const String &json)
{
    int idx = json.indexOf("\"alertId\":\"");
    if (idx < 0)
        return "";
    int start = idx + 11;
    int end = json.indexOf("\"", start);
    if (end < 0)
        return "";
    return json.substring(start, end);
}

void tocarBipe(int frequencia, int duracaoMs)
{
    tone(PIN_BUZZER, frequencia, duracaoMs);
    delay(duracaoMs + 30);
    noTone(PIN_BUZZER);
}

void conectarWifi()
{
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("Conectando ao Wi-Fi");

    while (WiFi.status() != WL_CONNECTED)
    {
        digitalWrite(PIN_LED_RED, !digitalRead(PIN_LED_RED));
        delay(300);
        Serial.print(".");
    }

    digitalWrite(PIN_LED_RED, LOW);
    deviceMac = WiFi.macAddress();
    deviceMac.toUpperCase();

    Serial.println("\n✅ Wi-Fi conectado!");
    Serial.println("=========================================");
    Serial.print("📟 MAC DESTE DISPOSITIVO: ");
    Serial.println(deviceMac);
    Serial.println("👉 Cadastre esse MAC no seu Painel Vercel!");
    Serial.println("=========================================");
}

void dispararEmergencia()
{
    if (WiFi.status() != WL_CONNECTED)
    {
        conectarWifi();
    }

    Serial.println("\n🚨 BOTÃO SOS ACIONADO! Enviando alerta para a nuvem...");
    digitalWrite(PIN_LED_RED, HIGH);
    digitalWrite(PIN_LED_GREEN, LOW);
    tocarBipe(1200, 200);

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    String url = String("https://") + API_HOST + "/api/alerts";

    if (http.begin(client, url))
    {
        http.addHeader("Content-Type", "application/json");
        String payload = "{\"macAddress\":\"" + deviceMac + "\"}";

        int httpCode = http.POST(payload);
        String response = http.getString();
        Serial.printf("HTTP %d -> %s\n", httpCode, response.c_str());

        if (httpCode == 200)
        {
            activeAlertId = extrairAlertId(response);
            alertStartTime = millis();
            lastPollTime = 0;
            Serial.println("⏳ Aguardando familiar confirmar no celular...");
        }
        else
        {
            Serial.println("⚠️ MAC ainda não cadastrado no Painel Admin!");
            for (int i = 0; i < 4; i++)
            {
                digitalWrite(PIN_LED_RED, !digitalRead(PIN_LED_RED));
                tocarBipe(400, 120);
            }
            digitalWrite(PIN_LED_RED, LOW);
        }
        http.end();
    }
}

void verificarConfirmacao()
{
    if (activeAlertId == "")
        return;

    if (millis() - alertStartTime > 180000UL)
    {
        Serial.println("⌛ Tempo limite de monitoramento encerrado.");
        activeAlertId = "";
        digitalWrite(PIN_LED_RED, LOW);
        return;
    }

    // Pisca LED vermelho enquanto aguarda resposta
    digitalWrite(PIN_LED_RED, (millis() / 200) % 2);

    if (millis() - lastPollTime < 3000UL)
        return;
    lastPollTime = millis();

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    String url = String("https://") + API_HOST + "/api/alerts/" + activeAlertId + "/status";

    if (http.begin(client, url))
    {
        int httpCode = http.GET();
        if (httpCode == 200)
        {
            String response = http.getString();
            if (response.indexOf("\"ACKNOWLEDGED\"") >= 0)
            {
                Serial.println("✅ ATENDIMENTO CONFIRMADO PELO FAMILIAR!");
                activeAlertId = "";
                digitalWrite(PIN_LED_RED, LOW);
                digitalWrite(PIN_LED_GREEN, HIGH);
                tocarBipe(1500, 150);
                tocarBipe(2000, 250);
                delay(5000);
                digitalWrite(PIN_LED_GREEN, LOW);
            }
        }
        http.end();
    }
}

void setup()
{
    Serial.begin(115200);
    pinMode(PIN_BOTAO, INPUT_PULLUP);
    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_LED_RED, OUTPUT);
    pinMode(PIN_LED_GREEN, OUTPUT);

    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_LED_GREEN, LOW);

    delay(500);
    conectarWifi();
}

void loop()
{
    if (digitalRead(PIN_BOTAO) == LOW && activeAlertId == "")
    {
        delay(60);
        if (digitalRead(PIN_BOTAO) == LOW)
        {
            dispararEmergencia();
            while (digitalRead(PIN_BOTAO) == LOW)
            {
                delay(10);
            }
        }
    }

    verificarConfirmacao();
    delay(20);
}
