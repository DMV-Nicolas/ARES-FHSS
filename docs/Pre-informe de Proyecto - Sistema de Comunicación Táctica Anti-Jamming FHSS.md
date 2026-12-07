# Sistema de Comunicación Táctica Anti-Jamming mediante Espectro Ensanchado por Salto de Frecuencia (FHSS)

**Pre-informe de Proyecto — Teoría de la Información y Sistemas de Comunicaciones**

- **Asignatura:** Teoría de la Información y Sistemas de Comunicaciones
- **Fecha:** 2 de diciembre de 2026
- **Integrantes:** [Nombre Integrante 1], [Nombre Integrante 2], [Nombre Integrante 3]
- **Plataforma:** ESP32 + Transceptores nRF24L01+

## 1. Planteamiento del Problema y Justificación

En escenarios de comunicación táctica, navegación autónoma y operaciones en entornos hostiles, los enlaces inalámbricos convencionales de frecuencia fija son altamente vulnerables a ataques de denegación de servicio en capa física conocidos como _jamming_ (interferencia electromagnética intencional). Un adversario que concentre potencia de transmisión sobre la frecuencia portadora de un enlace convencional degrada abruptamente la relación señal a interferencia más ruido (SINR), reduciendo la capacidad efectiva del canal a cero.

El presente proyecto propone el diseño, implementación y validación experimental de un enlace inalámbrico resiliente basado en Espectro Ensanchado por Salto de Frecuencia (FHSS, _Frequency-Hopping Spread Spectrum_). A diferencia de las simulaciones puramente teóricas, la implementación sobre hardware real de radiofrecuencia (2.4 GHz) permite observar fenómenos físicos críticos como el desvanecimiento por multitrayecto, la deriva de reloj entre osciladores independientes y el impacto real de la interferencia de banda estrecha sobre la tasa de error de bit (BER).

## 2. Objetivos

### 2.1 Objetivo General

Implementar y evaluar experimentalmente un sistema de comunicación inalámbrica táctica de tres nodos (Transmisor, Receptor y Atacante/Jammer) basado en salto de frecuencia pseudoaleatorio (FHSS) sobre microcontroladores ESP32 y transceptores nRF24L01+, cuantificando su resiliencia frente a interferencia intencional mediante métricas de Teoría de la Información.

### 2.2 Objetivos Específicos

- Diseñar e implementar un generador de secuencias pseudoaleatorias basado en registros de desplazamiento con retroalimentación lineal (LFSR) para gobernar los saltos entre canales ortogonales en la banda ISM de 2.4 GHz.
- Desarrollar un protocolo de sincronización inicial (_Rendezvous_) y corrección continua de deriva de reloj (_Clock Drift Tracking_) entre el nodo transmisor y el nodo receptor sin canal de control dedicado.
- Implementar esquemas de codificación de canal (detección y corrección de errores mediante código Hamming (7,4) o CRC) y evaluar su desempeño ante colisiones parciales de frecuencia.
- Comparar experimentalmente el desempeño de un enlace de canal fijo frente al enlace FHSS ante distintos patrones de ataque (_jamming_ fijo y de barrido), midiendo la tasa de entrega de paquetes (PDR), tasa de error de bit (BER) y tasa de transferencia efectiva.

## 3. Marco Teórico y Fundamentación Matemática

De acuerdo con el teorema de Shannon-Hartley, la capacidad máxima $C$ (en bits por segundo) de un canal continuo perturbado por ruido blanco gaussiano aditivo (AWGN) e interferencia de potencia $J$ está acotada por:

$$C = B \cdot \log_2\left(1 + \frac{S}{N_0 \cdot B + J}\right)$$

donde $B$ es el ancho de banda instantáneo del canal (1 MHz por canal en nRF24L01+), $S$ es la potencia de la señal útil recibida y $N_0$ es la densidad espectral de potencia del ruido térmico.

Cuando un _jammer_ de banda estrecha concentra toda su potencia $J$ sobre un canal fijo, el término $S / (N_0 \cdot B + J)$ tiende a cero y el enlace colapsa. Al distribuir la transmisión pseudoaleatoriamente sobre $M$ canales independientes de ancho $B$, el sistema expande su ancho de banda ocupado efectivo a $W_{ss} = M \cdot B$. La inmunidad adquirida frente a un atacante que desconoce la semilla del generador LFSR se cuantifica mediante la Ganancia de Procesamiento ($G_p$):

$$G_p = \frac{W_{ss}}{B} = M \quad \Rightarrow \quad G_p(\text{dB}) = 10 \cdot \log_{10}(M)$$

Por ejemplo, al utilizar $M = 64$ canales libres de interferencia Wi-Fi dentro del espectro disponible del nRF24L01+ (2.400 GHz a 2.525 GHz), se obtiene una ganancia teórica de procesamiento de 18.06 dB, reduciendo la probabilidad de colisión instantánea con un interferidor monocanal a $P_{col} = 1/M \approx 1{,}56\%$.

## 4. Arquitectura del Sistema y Diseño de Hardware

El prototipo físico consta de tres nodos autónomos basados en microcontroladores ESP32 DevKit V1 acoplados por interfaz SPI de alta velocidad a transceptores nRF24L01+ (modulación GFSK a 1 Mbps, potencia máxima de +0 dBm, conmutación de sintetizador PLL en 130 µs).

- **Nodo 1 — Transmisor Táctico (TX):** Opera en dos modos seleccionables: _Modo Texto Táctico_ (fragmentación y envío de mensajes alfanuméricos) y _Modo Benchmark PRBS_ (transmisión continua de secuencias binarias conocidas para cálculo exacto de BER). Desactiva las retransmisiones automáticas (Auto-ACK) para evitar bloqueos temporales sobre canales atacados y conmuta de frecuencia cada $T_{hop}$ = 25 ms.
- **Nodo 2 — Receptor Sincronizado (RX):** Ejecuta una réplica determinista del generador LFSR inicializada con la misma clave precompartida (PSK). Tras capturar la trama de sincronización inicial, ajusta su temporizador interno (`micros()`) con cada recepción válida y reporta métricas por puerto serial a una estación base en PC.
- **Nodo 3 — Nodo Atacante (Jammer):** Explota el modo nativo de onda portadora continua (bit `CONT_WAVE` del registro `RF_SETUP`) o ráfagas de paquetes sin pausa a máxima potencia. Permite configurar tres perfiles de ataque:
  - **Jamming Puntual** (1 canal fijo),
  - **Jamming de Barrido** (_Sweep_),
  - **Jamming Multi-canal**.

**Consideración de Integridad Eléctrica:** Dado que los picos transitorios de corriente durante la conmutación rápida de transmisión del nRF24L01+ provocan caídas de tensión (_brownouts_) que reinician sus registros internos, cada módulo de radio se alimentará mediante un regulador dedicado de 3.3 V (adaptador AMS1117 con capacitores de desacoplo) conectado a la línea de 5 V del ESP32.

## 5. Estructura de la Trama de Comunicación

Cada intervalo de permanencia (_dwell time_) transmite un paquete binario de longitud fija de 32 bytes (capacidad máxima del buffer FIFO del transceptor), estructurado según la Tabla 1 para permitir la sincronización y evaluación estadística en tiempo real.

**Tabla 1.** Estructura de la trama de 32 bytes

| Bytes | Campo           | Descripción y Función Teórica                                                                    |
| ----- | --------------- | ------------------------------------------------------------------------------------------------ |
| 0–1   | SYNC_ID (2 B)   | Identificador fijo de red para filtrar falsos positivos generados por ruido térmico aleatorio.   |
| 2–3   | SEQ_NUM (2 B)   | Contador secuencial de paquetes enviados; permite cuantificar exactamente las pérdidas (PDR).    |
| 4     | HOP_IDX (1 B)   | Índice actual de la tabla LFSR para verificar y corregir la alineación temporal entre TX y RX.   |
| 5–28  | PAYLOAD (24 B)  | Carga útil: fragmentos de texto táctico codificado o secuencia binaria pseudoaleatoria (PRBS).   |
| 29–31 | FEC / CRC (3 B) | Bits de paridad (Hamming / suma de verificación) para cuantificar errores de bit y recuperación. |

## 6. Metodología Experimental y Métricas de Evaluación

Para validar el sistema se ejecutará un protocolo de pruebas controladas a una distancia fija de 2 metros entre nodos en ambiente interior, registrando 2.000 paquetes por escenario:

1. **Línea Base (Canal Fijo sin Jamming):** Evaluación de la pérdida natural de paquetes del entorno ISM 2.4 GHz en un canal libre de tráfico Wi-Fi (ej. canal 85, 2.485 GHz).
2. **Colapso de Canal Fijo (Canal Fijo + Jammer Puntual):** Activación del Nodo 3 sobre la misma frecuencia portadora para evidenciar la caída del enlace y medir la degradación de PDR y BER.
3. **Resiliencia FHSS (Salto de Frecuencia + Jammer Puntual):** Activación del algoritmo LFSR sobre $M = 64$ canales con el jammer activo en un canal fijo, verificando la recuperación del $1 - (1/M)$ del enlace y contrastando el PDR experimental contra la probabilidad teórica y la corrección de errores FEC.
4. **Estrés por Barrido (FHSS + Jammer Sweep):** Evaluación del sistema frente a un atacante que barre múltiples canales por segundo, analizando el impacto del tiempo de permanencia ($T_{hop}$).
