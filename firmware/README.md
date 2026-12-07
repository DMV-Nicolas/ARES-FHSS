# Firmware ARES-FHSS

Proyecto PlatformIO con varios entornos. Cada placa tiene sus pines: no se copian entre sí.

```
pio run -e s3_receptor              # receptor Morse con WiFi y display (Carlos)
pio run -e ares_atacante            # atacante: portadora o inyeccion
pio run -e display_test_bs         # display 5161BS: recorre segmentos
pio run -e display_bs_cuenta       # display 5161BS: cuenta 0-9
pio run -e c3_nodo                 # nodo C3
pio run -e wokwi                   # simulacion
```

## Conexion del nRF24L01+

El orden de pines del modulo es el estandar: en una cabecera de 8, GND y VCC van
enfrentados, y el resto por columnas.

| nRF24L01+ | ESP32-S3 DevKitC-1 (Carlos) | ESP32 DevKit V1 (Nicolas) |
| --- | --- | --- |
| VCC | 3V3 | 3V3 |
| GND | GND | GND |
| CE | GPIO 39 | GPIO 4 |
| CSN | GPIO 40 | GPIO 5 |
| SCK | GPIO 12 | GPIO 18 |
| MOSI | GPIO 21 | GPIO 23 |
| MISO | GPIO 13 | GPIO 19 |
| IRQ | sin conectar | sin conectar |

En el S3 el bus SPI se declara con `SPI.begin(12, 13, 21, 40)` porque los pines
por defecto del core (SCK 12, MISO 13, MOSI 11, SS 10) chocan con el display de
7 segmentos, que usa 4-11.

Desacoplo obligatorio junto al modulo: 20-100 uF electrolitico + 100 nF
ceramico entre VCC y GND. Sin el, los picos de TX reinician el ESP.

## Display 5161 (AS/BS)

| Segmento | Pata | GPIO |
| --- | --- | --- |
| a | 7 | 4 |
| b | 6 | 5 |
| c | 4 | 6 |
| d | 2 | 7 |
| e | 1 | 8 |
| f | 9 | 9 |
| g | 10 | 10 |
| dp | 5 | 11 |
| COM | 3 y 8 | GND en AS / 3V3 en BS |

Cada segmento con su resistencia (100-330 ohmios). El COM nunca lleva
resistencia.

## Entradas

| Componente | GPIO |
| --- | --- |
| Boton 1 (`hola`) | 15 |
| Boton 2 (`sos`) | 16 |
| Boton 3 (`ok`) | 17 |
| Boton 4 (`123`) | 18 |
| Interruptor (modo automatico) | 14 |

## Secretos

`src/secrets.h` no se versiona. Copia `src/secrets.example.h` y pon tus datos.

## Protocolo

Ver `docs/protocolo_ares.md`.
