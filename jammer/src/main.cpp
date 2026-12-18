#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Preferences.h>
#include "secrets.h"

static const char *DEFAULT_TARGET = "https://e18c-181-59-2-124.ngrok-free.app/morse";
WebServer server(80);
Preferences prefs;

static String target;
static uint32_t lastSeq = 0;
static String lastText = "";
static int lastCode = 0;

// Un boton por mensaje: pin entre GPIO y GND (INPUT_PULLUP).
struct Cmd {
  uint8_t pin;
  const char *text;
};
static Cmd CMDS[] = {
    {15, "hola"},
    {16, "sos"},
    {17, "ok"},
    {18, "123"},
};
static const uint8_t NCMDS = sizeof(CMDS) / sizeof(CMDS[0]);
static uint32_t lastPress[NCMDS] = {0};
static bool ultimo[NCMDS];

// Interruptor de dos patas entre GPIO 14 y GND: cerrado = modo automatico
static const uint8_t PIN_MODO = 14;
static uint32_t lastAuto = 0;

static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="es"><head><meta charset="utf-8"><title>ESP32 Morse</title>
<style>
 body{font-family:system-ui,sans-serif;max-width:40rem;margin:3rem auto;padding:0 1rem}
 input{font-size:1.05rem;padding:.45rem;width:70%}
 button{font-size:1.05rem;padding:.45rem .9rem}
 #out,#cfg{margin-top:1.2rem;padding:.8rem;border:1px solid #ccc;border-radius:6px;min-height:2.5rem;white-space:pre-wrap}
 .err{border-color:#c00}
</style></head><body>
<h1>ESP32 Morse</h1>
<form id="f"><input id="t" placeholder="texto a transmitir" required autofocus>
<button>Transmitir</button></form>
<div id="out">Sin enviar nada todavia.</div>

<h3 style="margin-top:2rem">Destino</h3>
<form id="g"><input id="u" placeholder="https://.../morse" required>
<button>Guardar</button></form>
<div id="cfg">cargando...</div>

<script>
const o=document.getElementById('out'),c=document.getElementById('cfg');
async function estado(){
 try{const r=await fetch('status');c.textContent=await r.text();}catch(e){c.textContent='sin conexion';}
}
document.getElementById('f').onsubmit=async e=>{
 e.preventDefault();
 o.classList.remove('err');o.textContent='Enviando...';
 try{
  const r=await fetch('send?text='+encodeURIComponent(document.getElementById('t').value));
  const txt=await r.text();
  if(!r.ok)o.classList.add('err');
  o.textContent=txt.trim()||('HTTP '+r.status);
 }catch(err){o.classList.add('err');o.textContent='Error: '+err.message}
 estado();
};
document.getElementById('g').onsubmit=async e=>{
 e.preventDefault();
 const u=document.getElementById('u').value.trim();
 const r=await fetch('set?url='+encodeURIComponent(u));
 c.textContent=await r.text();
};
estado();setInterval(estado,5000);
</script></body></html>)HTML";

static String urlEncode(const String &in) {
  static const char hex[] = "0123456789ABCDEF";
  String out;
  out.reserve(in.length() * 3);
  for (size_t i = 0; i < in.length(); i++) {
    uint8_t c = (uint8_t)in[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

static int sendMorse(const String &text, String &body) {
  WiFiClient plain;
  WiFiClientSecure tls;
  HTTPClient http;
  String url = target + "?text=" + urlEncode(text);
  Serial.printf("GET %s\n", url.c_str());
  bool started;
  if (target.startsWith("https")) {
    tls.setInsecure();
    started = http.begin(tls, url);
  } else {
    started = http.begin(plain, url);
  }
  if (!started) return -1;
  http.addHeader("ngrok-skip-browser-warning", "true");
  int code = http.GET();
  body = (code > 0) ? http.getString() : String();
  http.end();
  lastCode = code;
  if (code > 0) {
    lastSeq++;
    lastText = text;
  }
  Serial.printf("respuesta %d, %u bytes\n", code, (unsigned)body.length());
  return code;
}

// Display 5161BS (anodo comun) en GPIO 4-11: muestra lo ultimo que paso.
static const uint8_t SEG_PINES[8] = {4, 5, 6, 7, 8, 9, 10, 11};

static void display_bits(uint8_t bits) {
  for (uint8_t i = 0; i < 8; i++) {
    bool on = (bits >> (7 - i)) & 1;
    digitalWrite(SEG_PINES[i], on ? LOW : HIGH);   // anodo comun: LOW enciende
  }
}

static void display_digito(uint8_t n) {
  static const uint8_t D[10] = {0b11111100, 0b01100000, 0b11011010, 0b11110010,
                                0b01100110, 0b10110110, 0b10111110, 0b11100000,
                                0b11111110, 0b11110110};
  if (n < 10) display_bits(D[n]);
}

static void display_letra(char c) {
  switch (c) {
    case 'A': display_bits(0b11101110); break;   // modo automatico
    case 'E': display_bits(0b10011110); break;   // error de envio
    case 'o': display_bits(0b00110110); break;   // enviado
    default:  display_bits(0); break;            // apagado
  }
}

static void display_init() {
  for (uint8_t pin : SEG_PINES) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
}

// Tras cada envio: 200 se marca con 'o', cualquier fallo con 'E'
static void display_resultado(int code) {
  if (code > 0) display_letra('o'); else display_letra('E');
}

// El RGB del devkit es un WS2812 en GPIO48 (v1.0) o GPIO38 (v1.1): con la
// linea en bajo no recibe datos y se queda apagado en vez de titilar por ruido.
static void apagar_led_rgb() {
  pinMode(48, OUTPUT);
  digitalWrite(48, LOW);
  pinMode(38, OUTPUT);
  digitalWrite(38, LOW);
}

void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);   // solo existe en el CDC del USB
#endif
  delay(1200);

  prefs.begin("morse", false);
  target = prefs.getString("url", DEFAULT_TARGET);
  Serial.printf("destino: %s\n", target.c_str());


  apagar_led_rgb();
  display_init();
  for (uint8_t i = 0; i < NCMDS; i++) {
    pinMode(CMDS[i].pin, INPUT_PULLUP);
    ultimo[i] = HIGH;
  }
  pinMode(PIN_MODO, INPUT_PULLUP);

  Serial.printf("wifi: %s\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("sin wifi: revisa secrets.h");
    return;
  }
  Serial.printf("ip=%s rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/send", []() {
    String text = server.arg("text");
    text.trim();
    if (text.isEmpty()) {
      server.send(400, "text/plain; charset=utf-8", "falta el parametro text");
      return;
    }
    String body;
    int code = sendMorse(text, body);
    if (code <= 0) {
      server.send(502, "text/plain; charset=utf-8", "error al hablar con el destino");
      return;
    }
    server.send(200, "text/html; charset=utf-8", body);
  });
  server.on("/set", []() {
    String url = server.arg("url");
    url.trim();
    if (!url.startsWith("http")) {
      server.send(400, "text/plain; charset=utf-8", "la URL debe empezar por http");
      return;
    }
    target = url;
    prefs.putString("url", target);
    Serial.printf("nuevo destino: %s\n", target.c_str());
    server.send(200, "text/plain; charset=utf-8", "guardado: " + target);
  });
  server.on("/status", []() {
    server.send(200, "text/plain; charset=utf-8",
                "destino: " + target + "\nultimo envio: " + String(lastSeq) + " (" +
                    lastText + ")\nultimo codigo: " + String(lastCode));
  });
  server.on("/last", []() {
    server.send(200, "text/plain; charset=utf-8", String(lastSeq) + "|" + lastText);
  });
  server.onNotFound([]() { server.send(404, "text/plain", "ruta desconocida"); });
  server.begin();
  Serial.println("web lista en http://" + WiFi.localIP().toString() + "/");
}

void loop() {
  server.handleClient();

  if (digitalRead(PIN_MODO) == LOW && millis() - lastAuto > 10000) {
    lastAuto = millis();
    Serial.println("modo automatico: sos");
    display_letra('A');
    String body;
    display_resultado(sendMorse("sos", body));
  }

  for (uint8_t i = 0; i < NCMDS; i++) {
    bool ahora = digitalRead(CMDS[i].pin);
    if (ahora != ultimo[i]) {
      ultimo[i] = ahora;
      if (ahora == LOW && millis() - lastPress[i] > 50) {
        lastPress[i] = millis();
        Serial.printf("boton %u: %s\n", i + 1, CMDS[i].text);
        display_digito(i + 1);
        String body;
        display_resultado(sendMorse(CMDS[i].text, body));
      }
    }
  }
  delay(10);
}
