#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "";
const char* password = "";

const int ledPin = 2;

// Unidad de tiempo del codigo morse (ms). Un punto dura 1 unidad,
// una raya 3 unidades, etc. Sube/baja este valor para ver el LED mejor o peor.
const int UNIT = 150;

WebServer server(80);

// Tabla morse: A-Z (indices 0-25) y 0-9 (indices 26-35)
const char* const MORSE[] = {
    ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---",   // A-J
    "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-",     // K-T
    "..-", "...-", ".--", "-..-", "-.--", "--..",                           // U-Z
    "-----", ".----", "..---", "...--", "....-", ".....",                   // 0-5
    "-....", "--...", "---..", "----."                                      // 6-9
};

// Devuelve el indice en la tabla MORSE para un caracter, o -1 si no existe
int morseIndex(char c) {
    c = toupper(c);
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + (c - '0');
    return -1;
}

// Escapa caracteres HTML para poder mostrar el texto enviado sin riesgos
String htmlEscape(const String& s) {
    String out = "";
    for (unsigned int i = 0; i < s.length(); i++) {
        char c = s.charAt(i);
        if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

// Prende el LED durante una unidad (punto) o tres (raya), y lo apaga
// dejando 1 unidad de silencio entre simbolos
void blinkSymbol(bool isDash) {
    digitalWrite(ledPin, HIGH);
    delay(isDash ? 3 * UNIT : UNIT);
    digitalWrite(ledPin, LOW);
    delay(UNIT);  // separacion entre simbolos del mismo caracter
}

// Transmite un caracter completo: sus simbolos seguidos de
// silencio extra para separar del siguiente caracter
void blinkMorseChar(char c) {
    int idx = morseIndex(c);
    if (idx < 0) return;  // caracter sin representacion morse: se omite

    const char* symbols = MORSE[idx];
    for (int i = 0; symbols[i] != '\0'; i++) {
        blinkSymbol(symbols[i] == '-');
    }
    delay(2 * UNIT);  // + la unidad del ultimo blinkSymbol = 3 unidades entre caracteres
}

// Transmite el texto completo. Un espacio genera pausa de palabra
// (7 unidades en total)
void transmitMorse(const String& text) {
    Serial.println(">>> Transmitiendo: " + text);

    for (unsigned int i = 0; i < text.length(); i++) {
        char c = text.charAt(i);
        if (c == ' ') {
            delay(5 * UNIT);  // + 3 unidades de fin de caracter = 7 de palabra
        } else {
            blinkMorseChar(c);
        }
    }

    Serial.println(">>> Transmision terminada");
}

void handleRoot() {
    String html = R"(
        <html>
            <head>
                <title>ESP32 Morse</title>
            </head>
            <body>
                <h1>ESP32 LED en codigo Morse</h1>
                <form action="/morse" method="GET">
                    <input type="text" name="text" placeholder="Escribe tu mensaje" required>
                    <button type="submit">Transmitir</button>
                </form>
                <p style="margin-top: 40px;">
                    <a href="/shutdown"><button>Desconectar ESP32</button></a>
                </p>
            </body>
        </html>
    )";

    server.send(200, "text/html", html);
}

void handleMorse() {
    // Acota el texto para no bloquear al ESP32 demasiado tiempo
    String text = server.arg("text");
    if (text.length() > 60) text = text.substring(0, 60);

    // Se responde al navegador primero; la transmision del LED
    // corre justo despues, mientras la pagina ya se esta mostrando
    String html = "<html><body>"
                  "<h1>Transmitiendo: \"" + htmlEscape(text) + "\"</h1>"
                  "<p>Mira el LED...</p>"
                  "<a href=\"/\"><button>Volver</button></a>"
                  "</body></html>";
    server.send(200, "text/html", html);

    transmitMorse(text);
}

void handleShutdown() {
    String html = "<html><body>"
                  "<h1>ESP32 desconectado</h1>"
                  "<p>El WiFi ya esta apagado. Ya puedes desconectar el cable USB.</p>"
                  "</body></html>";
    server.send(200, "text/html", html);

    delay(500);  // da tiempo a que la respuesta llegue al navegador antes de cerrar

    // Apagado ordenado: LED apagado, servidor cerrado, radio apagada
    digitalWrite(ledPin, LOW);
    server.stop();
    WiFi.disconnect(true);  // true = tambien borra la config guardada en la flash
    WiFi.mode(WIFI_OFF);
}

void setup() {
    Serial.begin(115200);

    pinMode(ledPin, OUTPUT);
    digitalWrite(ledPin, LOW);

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.println("Connecting...");
    }

    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    server.on("/", handleRoot);
    server.on("/morse", handleMorse);
    server.on("/shutdown", handleShutdown);

    server.begin();
}

void loop() {
    server.handleClient();
}
