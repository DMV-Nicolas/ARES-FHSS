# ARES-FHSS

Sistema de comunicación inalámbrica resistente a interferencias (_Anti-Jamming_), basado en la técnica FHSS (Frequency Hopping Spread Spectrum), utilizando microcontroladores ESP32 y módulos transceptores nRF24L01+.

## Descripción

El sistema consta de **tres nodos autónomos**:

| Nodo | Rol                   | Función                                                                                                                  |
| ---- | --------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| 1    | **Transceptor A**     | Escucha continua; transmite mensajes alfanuméricos o secuencias PRBS para cálculo de BER; salto de canal cada `T_hop` ms |
| 2    | **Transceptor B**     | Réplica determinista del generador LFSR (misma semilla precompartida) y reporte de métricas por serial                   |
| 3    | **Atacante (Jammer)** | Interferencia configurable: puntual (1 canal), de barrido (_sweep_) o multicanal                                         |

Los dos transceptores son simétricos: cada nodo escucha continuamente y puede transmitir. El objetivo es comparar experimentalmente un enlace de **canal fijo** frente a un enlace **FHSS** bajo ataque, midiendo **PDR** (tasa de entrega de paquetes), **BER** (tasa de error de bit), _throughput_ y latencia, y contrastar los resultados con la teoría (teorema de Shannon-Hartley, ganancia de procesamiento $G_p = 10 \cdot \log_{10}(M)$).

## Estructura del repositorio

```
ARES-FHSS/
├── communication-node/
│   ├── backend/                                # Backend FastAPI + pyserial del transceptor (HTTP + WebSocket)
│   ├── trx_node/trx_node.ino                   # Firmware ESP32 + nRF24L01+ (RF24): FHSS, FEC, PRBS
│   └── README.md                               # Instalación, API y nota de banco (EN_AA)
├── jammer/                                     # Atacante (jammer) y otras placas: proyecto PlatformIO multi-entorno
├── poster/                                     # Póster académico del proyecto (HTML/CSS + PDF)
├── docs/
│   ├── Pre-informe de Proyecto ... FHSS.md   # Planteamiento, marco teórico, metodología
│   ├── hardware_y_conexiones.md              # Componentes, conexiones SPI y alimentación
│   ├── trama.md                              # Formato de trama del enlace aire (27 bytes)
│   ├── metricas.md                           # Definición de métricas (PDR, BER, throughput, latencia)
│   └── resultados.md                         # Resultados experimentales registrados
├── tests-esp32/
│   ├── hello-world/hello-world.ino           # Hello world en ESP-32
│   ├── wifi-led/wifi-led.ino                 # Servidor web local para encender/apagar un LED
│   ├── wifi-morse-led/wifi-morse-led.ino     # Servidor web que transmite texto en código Morse por LED
│   ├── esp32-nRF24L01+/esp32-nRF24L01+.ino   # Sketch de banco: prueba básica del transceptor
│   ├── proxy_local.py                        # Proxy inverso HTTP local
│   └── docs/upload.md                        # Guía de compilación y subida con arduino-cli
└── README.md
```

## Inicio rápido

### 1. Firmware (uno por transceptor)

Cada nodo corre el mismo sketch simétrico (`communication-node/trx_node/trx_node.ino`), compilado con `arduino-cli` (FQBN `esp32:esp32:esp32`):

```bash
cd communication-node/trx_node
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload  --fqbn esp32:esp32:esp32 -p /dev/ttyUSB0 .
arduino-cli upload  --fqbn esp32:esp32:esp32 -p /dev/ttyUSB1 .
```

Parámetros de radio idénticos en ambos nodos (canal inicial, 250 kbps, dirección `"NODO1"`), con Auto-ACK desactivado. **Convención de banco:** con módulos clonados, `EN_AA` debe coincidir en ambos extremos; ver la nota en [`communication-node/README.md`](communication-node/README.md).

### 2. Backend (una instancia por módulo)

```bash
cd communication-node/backend
python -m venv .venv
.venv/bin/pip install -r requirements.txt

# instancia por módulo, en puertos distintos
.venv/bin/python main.py --serial-device /dev/ttyUSB0 --web-port 8000
.venv/bin/python main.py --serial-device /dev/ttyUSB1 --web-port 8001
```

Cada instancia expone `POST /api/send` para enviar mensajes por radio y `WS /ws` con el estado en vivo (la web estática se sirve desde `communication-node/backend/web/index.html`). Detalle completo de la API y códigos de error en [`communication-node/README.md`](communication-node/README.md).

### 3. Atacante (jammer)

El nodo atacante corre en un ESP32-S3 DevKitC-1 y se construye con **PlatformIO** (entorno `ares_atacante`):

```bash
# instalar PlatformIO si no está: pip install platformio
cd jammer
pio run -e ares_atacante                  # compilar
pio run -e ares_atacante -t upload       # subir a la placa
```

Antes de compilar, copia `jammer/src/secrets.example.h` a `jammer/src/secrets.h` con tus credenciales Wi-Fi. La tabla de conexiones del jammer (pines S3: CE 39, CSN 40, SCK 12, MOSI 21, MISO 13), los botones de ataque y el protocolo están en [`jammer/README.md`](jammer/README.md) y [`jammer/docs/protocolo_ares.md`](jammer/docs/protocolo_ares.md).

> **Ética:** el jammer es para los experimentos controlados del proyecto (ver "Pruebas experimentales" más abajo); no se usa para interferir enlaces ajenos.

### 4. Tests

```bash
# backend (se necesita pytest + httpx en el venv)
cd communication-node/backend && .venv/bin/python -m pytest

# módulos C++ del firmware (fec.h, prbs.h)
cd communication-node/trx_node/tests
```

## Hardware

El detalle completo de componentes, tabla de conexiones ESP32 ↔ nRF24L01+ y las reglas de alimentación están en [`docs/hardware_y_conexiones.md`](docs/hardware_y_conexiones.md).

## Pruebas experimentales

Protocolo a 2 metros, ambiente interior, **2.000 paquetes por escenario**:

1. **Línea base**: canal fijo, sin jamming.
2. **Colapso**: canal fijo + jammer puntual → degradación de PDR/BER.
3. **Resiliencia FHSS**: salto LFSR + jammer puntual → recuperación ≈ `1 − 1/M`.
4. **Estrés por barrido**: FHSS + jammer _sweep_ → impacto del _dwell time_.

Los registros de mediciones están en [`docs/resultados.md`](docs/resultados.md) y la definición de cada métrica en [`docs/metricas.md`](docs/metricas.md).

**Consideraciones de regulación y ética:** no se transmite interferencia intencional al aire libre. Las pruebas de jamming se realizan solo en entornos de RF controlados/blindados o mediante métodos de laboratorio conducidos; para el resto de escenarios se usa simulación. Se respetan los canales permitidos dentro de la banda ISM 2.4 GHz según la regulación colombiana vigente (evitando el canal 85, 2485 MHz, fuera de la banda).

## Licencia

[MIT](LICENSE)
