# Hardware y conexiones — Proyecto FHSS

Guía de montaje físico del sistema: componentes, conexiones ESP32 ↔ nRF24L01+ y puntos críticos de alimentación.

## Componentes

| Componente | Cantidad | Notas |
| --- | --- | --- |
| ESP32 DevKit V1 (30 pines) | 3 | ESP-WROOM-32, USB de datos (CP2102 o CH340) |
| nRF24L01+ (antena PCB) | 3 | 3.3 V; **nunca conectar VCC a 5 V** |
| Adaptador regulador 3.3 V | 3 | Con condensadores, no solo adaptador de pines |
| Condensadores 100 µF + 100 nF | 3 + 3 | Desacoplo cerca de cada radio |
| Protoboard + cables Dupont | 3 + 1 kit | Cables de alimentación lo más cortos posible |

Presupuesto estimado: $161.000 COP (ver `recomendaciones_esenciales_fhss.md`).

## Conexión ESP32 ↔ nRF24L01+

| nRF24L01+ | ESP32 DevKit V1 | Nota |
| --- | --- | --- |
| VCC | 3V3 | ⚠️ Nunca a 5 V / VIN |
| GND | GND | Directo, cable corto |
| CE | GPIO 4 | Cualquier GPIO de salida sirve |
| CSN | GPIO 5 | Cualquier GPIO de salida sirve |
| SCK | GPIO 18 | Bus SPI nativo (VSPI): fijo |
| MOSI | GPIO 23 | Bus SPI nativo (VSPI): fijo |
| MISO | GPIO 19 | Bus SPI nativo (VSPI): fijo |
| IRQ | Sin conectar | Opcional; la librería RF24 no lo usa por defecto |

**Verificaciones antes de energizar:**

1. Confirmar en la serigrafía del módulo el orden de pines (hay clones con el orden espejado; conectarlo invertido lo calienta y puede dañarlo).
2. Colocar el módulo con los pines hacia arriba, antena lejos de la protoboard, para evitar cortos del header contra los rieles metálicos.
3. Usar los cables Dupont más cortos disponibles, especialmente VCC y GND.
4. La conexión es idéntica en los tres nodos (TX, RX, Jammer); solo cambia el sketch.

## Alimentación — punto crítico

Los picos transitorios de corriente durante la conmutación de transmisión del nRF24L01+ provocan caídas de tensión (*brownouts*) que reinician sus registros internos. Reglas:

- La radio recibe **3.3 V siempre** (del regulador dedicado del adaptador o del pin 3V3 del ESP32 en pruebas).
- Condensadores de desacoplo **cerca del modulo**: uno electrolitico de 47-100 µF y uno ceramico de 100 nF entre VCC y GND.
  Montaje real del nodo atacante de Carlos (2026-12-09): 2 x 10 µF + 1 x 100 nF en el modulo nRF, version estandar con antena PCB integrada (sin PA+LNA ni antena externa SMA).
- GND compartido entre ESP32 y transceptor.
- Comprobar con multímetro que la tensión se mantenga estable durante la transmisión.

### ¿Qué pasa si falta el desacoplo?

- `radio.begin()` falla o `isChipConnected()` devuelve falso.
- Paquetes corruptos, pérdida del primer paquete tras cada salto de canal, reinicios del ESP32.

Los registros del radio son **volátiles**: una desconfiguración por brownout no daña el hardware y se recupera reiniciando (`radio.begin()` o ciclo de alimentación). El daño real es a la medición: los paquetes perdidos invalidan la muestra de PDR/BER en curso.

Con un LED conectado a un GPIO conviene una resistencia de 220 Ω en serie (límite recomendado del pin: ~12–20 mA).

## Instrumentación adicional (opcional)

El ADC integrado del ESP32 (12 bits, pines GPIO 32–39 = ADC1) permite construir un voltímetro simple para registrar la estabilidad del riel de 3.3 V **mientras se transmite**, evidenciando los brownouts para el informe. Nota: los pines de ADC2 (GPIO 0, 2, 4, 12–15, 25–27) dejan de funcionar como ADC cuando el Wi-Fi está activo; usar siempre ADC1.

## Referencias

- `recomendaciones_esenciales_fhss.md` — criterios de compra y presupuesto detallado.
- `Pre-informe de Proyecto — Sistema de Comunicación Táctica Anti-Jamming FHSS.md` — consideración de integridad eléctrica (sección 4).
