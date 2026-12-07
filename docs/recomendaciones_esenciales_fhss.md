# Recomendaciones esenciales de compra — Proyecto FHSS

**Plataforma:** 3 ESP32 + 3 transceptores nRF24L01+  
**Presupuesto máximo:** $200.000 COP

## 1. Componentes que deben comprar

| Componente               |                  Cantidad | Qué verificar                                                           |  Presupuesto |
| ------------------------ | ------------------------: | ----------------------------------------------------------------------- | -----------: |
| ESP32 DevKit V1          |                         3 | ESP-WROOM-32 clásico, 30 pines soldados y USB de datos (CP2102 o CH340) |      $84.000 |
| nRF24L01+ estándar       |                         3 | Antena PCB, interfaz SPI y alimentación de 3.3 V                        |      $30.000 |
| Adaptador para nRF24L01+ |                         3 | Regulador de 3.3 V y condensadores; no solo adaptador de pines          |      $15.000 |
| Cables Dupont            |                     1 kit | Macho-hembra y macho-macho                                              |      $15.000 |
| Protoboard               |                         3 | Una por nodo                                                            |      $12.000 |
| Condensadores            | 3 de 100 µF y 3 de 100 nF | Para estabilizar la alimentación de cada radio                          |       $5.000 |
| **Total estimado**       |                           |                                                                         | **$161.000** |

Quedarían aproximadamente **$39.000 COP**. Los precios son estimados y no incluyen necesariamente envío.

## 2. Qué versión de radio comprar

Compren el **nRF24L01+ estándar con antena PCB**.

No necesitan la versión PA+LNA con antena externa: consume más corriente y no aporta una ventaja necesaria para pruebas a dos metros.

Si encuentran módulos del mismo modelo a buen precio, consideren comprar uno adicional de repuesto. Verifiquen que sean realmente compatibles con nRF24L01+.

## 3. Alimentación: punto crítico

- El nRF24L01+ debe recibir **3.3 V**, nunca 5 V directamente.
- Utilicen un adaptador con regulador de 3.3 V y condensadores.
- Añadan un condensador de 47–100 µF y uno cerámico de 100 nF cerca de cada radio.
- Compartan GND entre ESP32 y transceptor.
- Comprueben con multímetro que la tensión se mantenga estable durante la transmisión.

Una alimentación inestable puede causar desconexiones, paquetes perdidos y reinicios.

## 4. Correcciones importantes al diseño

1. **Canales:** el canal 85 corresponde a 2485 MHz, por encima de 2483.5 MHz. No lo usen como canal de prueba. Verifiquen la regulación colombiana y seleccionen canales permitidos dentro de la banda.
2. **64 canales libres:** no asuman que existen. Primero caractericen el entorno y definan una tabla de canales adecuada.
3. **Trama y Hamming:** codificar 24 bytes con Hamming (7,4) requiere 42 bytes; no cabe en la carga útil máxima de 32 bytes del nRF24L01+. Deben reducir el payload o fragmentarlo.
4. **CRC y FEC:** CRC detecta errores; Hamming puede corregir ciertos errores. No son equivalentes.
5. **BER:** contar paquetes recibidos no permite calcular BER. Usen una secuencia PRBS conocida y comparen los bits recibidos con los transmitidos. Registren también los paquetes descartados por CRC.

Midan por separado:

- **PDR:** proporción de paquetes recibidos correctamente.
- **PER:** proporción de paquetes erróneos o descartados, según la definición del ensayo.
- **BER:** proporción de bits incorrectos.
- **Throughput:** bits útiles recibidos por segundo.
- **Latencia:** tiempo entre envío y recepción.

## 5. Pruebas de interferencia y regulación

No transmitan interferencia intencional al aire libre ni afecten redes de terceros. Que 2.4 GHz sea una banda de uso libre no autoriza a bloquear comunicaciones.

Realicen las pruebas de interferencia únicamente en un entorno de RF debidamente blindado o mediante métodos de laboratorio conducidos y apropiados. Para otros escenarios, utilicen simulación. Revisen la regulación colombiana vigente.
