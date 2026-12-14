# ARES-FHSS

Sistema de comunicación inalámbrica resistente a interferencias (_Anti-Jamming_), basado en la técnica FHSS (Frequency Hopping Spread Spectrum), utilizando microcontroladores ESP32 y módulos transceptores nRF24L01+.

## Descripción

El sistema constará de **tres nodos autónomos**:

| Nodo | Rol                   | Función                                                                                                |
| ---- | --------------------- | ------------------------------------------------------------------------------------------------------ |
| 1    | **Transmisor (TX)**   | Envío de mensajes alfanuméricos o secuencias PRBS para cálculo de BER; salto de canal cada 25 ms       |
| 2    | **Receptor (RX)**     | Réplica determinista del generador LFSR (misma semilla precompartida) y reporte de métricas por serial |
| 3    | **Atacante (Jammer)** | Interferencia configurable: puntual (1 canal), de barrido (_sweep_) o multicanal                       |

El objetivo es comparar experimentalmente un enlace de **canal fijo** frente a un enlace **FHSS** bajo ataque, midiendo **PDR** (tasa de entrega de paquetes), **BER** (tasa de error de bit), _throughput_ y latencia, y contrastar los resultados con la teoría (teorema de Shannon-Hartley, ganancia de procesamiento $G_p = 10 \cdot \log_{10}(M)$).

## Estructura del repositorio

```
ARES-FHSS/
├── communication-node/
│   ├── backend/                                # Backend FastAPI + pyserial del transceptor
│   ├── trx_node/trx_node.ino                   # Firmware ESP32 + nRF24L01+ (RF24)
│   └── README.md                               # Instalación, API y nota de banco (EN_AA)
├── docs/
│   ├── Pre-informe de Proyecto ... FHSS.md   # Planteamiento, marco teórico, metodología
│   ├── recomendaciones_esenciales_fhss.md    # Lista de compras, puntos críticos de hardware
│   └── hardware_y_conexiones.md              # Componentes, conexiones SPI y alimentación
├── tests-esp32/
│   ├── hello-world/hello-world.ino           # Hello world en ESP-32
│   ├── wifi-led/wifi-led.ino                 # Servidor web local para encender/apagar un LED
│   ├── wifi-morse-led/wifi-morse-led.ino     # Servidor web que transmite texto en código Morse por LED
│   ├── temporal.ino                          # Borrador para pruebas (vacío)
│   ├── proxy_local.py                        # Proxy inverso HTTP local
│   └── docs/upload.md                        # Guía de compilación y subida con arduino-cli
└── README.md
```

## Hardware

El detalle completo de componentes, tabla de conexiones ESP32 ↔ nRF24L01+ y las reglas de alimentación están en [`docs/hardware_y_conexiones.md`](docs/hardware_y_conexiones.md).

## Pruebas experimentales

Protocolo a 2 metros, ambiente interior, **2.000 paquetes por escenario**:

1. **Línea base**: canal fijo, sin jamming.
2. **Colapso**: canal fijo + jammer puntual → degradación de PDR/BER.
3. **Resiliencia FHSS**: salto LFSR + jammer puntual → recuperación ≈ `1 − 1/M`.
4. **Estrés por barrido**: FHSS + jammer _sweep_ → impacto del _dwell time_.

**Consideraciones de regulación y ética:** no se transmite interferencia intencional al aire libre. Las pruebas de jamming se realizan solo en entornos de RF controlados/blindados o mediante métodos de laboratorio conducidos; para el resto de escenarios se usa simulación. Se respetan los canales permitidos dentro de la banda ISM 2.4 GHz según la regulación colombiana vigente (evitando el canal 85, 2485 MHz, fuera de la banda).
