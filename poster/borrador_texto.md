# Borrador de texto — Poster FHSS (A1 vertical)

Fuente: pre-informe + backlog. Viñetas cortas para lectura a 1.5–2 m.
Marcas: `[FOTO]` `[GRÁFICA]` `[DATO]` `[PENDIENTE]` = hueco por llenar.

## Encabezado

**Título:** Enlace táctico anti-jamming mediante salto de frecuencia pseudoaleatorio (FHSS)
**Subtítulo:** Implementación experimental sobre ESP32 + nRF24L01+ en la banda ISM de 2.4 GHz
**Datos:** Carlos Javier Cuervo Baracaldo · Nicolas David Moreno Villanueva — Teoría de la Información y Sistemas de Comunicaciones — Oswaldo Rojas Camacho · Logo UNAL (`assets/unal.png`)

## 1. Introducción / Planteamiento del problema

- Un enlace inalámbrico de frecuencia fija colapsa ante *jamming*: el atacante concentra potencia $J$ sobre la portadora y la SINR → 0; la capacidad efectiva del canal cae a cero.
- **Objetivo:** implementar y evaluar experimentalmente un enlace FHSS resiliente de 3 nodos (TX, RX, jammer) sobre ESP32 + nRF24L01+, cuantificando PDR, BER y throughput.
- Aporte: validación sobre radio real de 2.4 GHz (deriva de reloj entre osciladores, coexistencia Wi-Fi en ISM), no simulación.

## 2. Marco teórico

- Capacidad bajo interferencia (Shannon-Hartley): $C = B \cdot \log_2\!\left(1 + \frac{S}{N_0 B + J}\right)$
- Ensanchamiento sobre $M$ canales: $W_{ss} = M \cdot B$ → **Ganancia de procesamiento** $G_p(\text{dB}) = 10 \cdot \log_{10}(M)$
- Con $M = 64$ canales: $G_p = 18.06$ dB y probabilidad de colisión instantánea $P_{col} = 1/M \approx 1.56\%$
- [GRÁFICA/DIAGRAMA: diagrama de bloques del sistema — `assets/diagrama_sistema.svg`]

## 3. Metodología / Implementación

- **Hardware:** ESP32 DevKit V1 + nRF24L01+ (GFSK 1 Mbps, +0 dBm, conmutación PLL en 130 µs); regulador 3.3 V dedicado con desacoplo por *brownouts*.
- **FHSS:** LFSR con semilla precompartida (PSK), $M = 64$ canales (2.400–2.525 GHz), $T_{hop} = 25$ ms, Auto-ACK desactivado.
- **Sincronización sin canal de control:** *rendezvous* inicial + corrección de deriva de reloj en cada trama válida (campo `HOP_IDX`).
- **FEC:** Hamming (7,4) + CRC en cada trama para colisiones parciales de frecuencia.
- **Trama de 32 bytes:**

| Bytes | Campo | Función |
| --- | --- | --- |
| 0–1 | SYNC_ID | Filtro de red (descarta ruido térmico) |
| 2–3 | SEQ_NUM | Cuantificación exacta de pérdidas (PDR) |
| 4 | HOP_IDX | Verificación/corrección de alineación TX–RX |
| 5–28 | PAYLOAD | Texto táctico o PRBS (benchmark de BER) |
| 29–31 | FEC/CRC | Detección y corrección de errores |

- **Protocolo de pruebas:** 2 m interior, 2000 paquetes por escenario, backend Python + dashboard web con métricas en vivo.

## 4. Resultados

Gráficas PDR y BER por escenario (ejes etiquetados, líneas ≥ 2 pt):

1. **Línea base** — canal fijo, sin jammer → [GRÁFICA] [DATO]
2. **Canal fijo + jammer puntual** — colapso del enlace → [GRÁFICA] [DATO]
3. **FHSS + jammer puntual** — recuperación ≈ $1 - 1/M$ del enlace → [GRÁFICA] [DATO]
4. **FHSS + jammer de barrido** — efecto de $T_{hop}$ → [GRÁFICA] [DATO]

Tabla comparativa: PDR / BER / throughput por escenario → [PENDIENTE al tener datos]

[FOTO] módulos armados · [FOTO/SCREENSHOT] dashboard web de métricas

## 5. Conclusiones (borrador; confirmar con datos)

- El canal fijo cae a PDR ≈ 0 ante jamming puntual; FHSS mantiene el enlace con pérdida acotada por $P_{col} = 1/M$.
- El rendezvous y la corrección de deriva de reloj logran sincronización sin canal de control dedicado.
- [PENDIENTE: hallazgo del efecto de T_hop frente a jamming de barrido]
- [PENDIENTE: cierre con el desempeño medido]

## 6. Referencias + contacto

- C. E. Shannon, "A Mathematical Theory of Communication", *Bell Syst. Tech. J.*, 1948.
- D. Tse, P. Viswanath, *Fundamentals of Wireless Communication*, Cambridge Univ. Press, 2005.
- Nordic Semiconductor, *nRF24L01+ Product Specification*.
- QR al repositorio: `assets/qr_repo.png` → https://github.com/DMV-Nicolas/ARES-FHSS · [PENDIENTE: email de contacto]

## Pendientes fuera del texto

1. [PENDIENTE] Nombres de integrantes, docente y logo.
2. [PENDIENTE] Datos de los 4 escenarios (el nodo jammer del compañero aún no está integrado).
3. [PENDIENTE] Fotos de hardware y screenshot del dashboard.
4. [PENDIENTE] URL del repo para el QR.
