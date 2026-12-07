# ARES-FHSS: protocolo y plan de ataque

Propuesta de Carlos para acordar con Nicolás. El repo ya tiene README, pre-informe
y documentación de hardware; esto propone el protocolo del enlace y los ataques.

## Reparto

| Papel | Placa | Módulo |
|---|---|---|
| Atacante (Carlos) | ESP32-S3 N16R8 | 1 × nRF24L01+ |
| Defensa (Nicolás) | 2 nodos (ESP32 DevKit V1, según su doc de hardware) | 1 × nRF24L01+ cada uno |

## Protocolo propuesto (a acordar)

### Radio

| Parámetro | Valor | Motivo |
|---|---|---|
| Canal base | 2400 MHz | dentro de la banda del nRF24 |
| Canales usados | 8, separados 10 MHz dentro de 2405-2475 | que un barrido lento no los cubra todos |
| Salto | cada 25 ms | alineado con el README del repo: 40 saltos/s |
| Secuencia | LFSR con semilla compartida (la lista de abajo es el caso mínimo de 8 canales) | reproducible y verificable en clase |
| Data rate | 2 Mbps | ventana corta por paquete, menos expuesto |
| Potencia | PA_LOW en defensa | la demo no necesita alcance |

Lista de canales propuesta (nRF, número de canal = MHz − 2400):

```
5, 15, 25, 35, 45, 55, 65, 75
```

Todos dentro del ISM de 2400-2483,5 MHz. **Se solapan con WiFi a
propósito**: cada canal WiFi ocupa 20 MHz, así que dentro de esta banda es
imposible evitarlos (y por encima de 2483,5 se sale de la banda ISM). La
consecuencia se declara en la demo: el ataque también degrada el WiFi del
salón, que es exactamente lo que se está demostrando.

### Paquete

16 bytes antes de cifrar:

| Bytes | Campo |
|---|---|
| 0 | versión del protocolo |
| 1 | número de secuencia (mod 256) |
| 2 | tipo: `M` mensaje, `A` ack, `B` baliza |
| 3 | longitud del texto (0-12) |
| 4-15 | texto, relleno con ceros |

### Cifrado

El nRF24L01+ **no cifra**: solo hace CRC y data whitening. El cifrado va en el
ESP32 antes de `radio.write()`.

| Opción | Coste | Nota |
|---|---|---|
| AES-128 (mbedtls, ya en el core) | ~2 KB flash | recomendado: es lo que justifica el nombre ARES |
| XOR con keystream de LFSR | 20 líneas | suficiente para la demo, no para llamarlo seguro |

La clave va en `secrets.h`, nunca en el repo.

### Sincronización

Ambos extremos derivan el canal del reloj: `canal = lista[(millis() / 25) % 8]`.
No hace falta mandar el canal en el paquete, pero sí tolerar ±1 posición de
desfase en la recepción.

## Ataques a demostrar

| Modo | Qué hace | Qué se ve |
|---|---|---|
| Portadora | `startConstCarrier(PA_MAX, canal)` | El receptor pierde paquetes; sube la tasa de error |
| Barrido | portadora cambiando de canal cada 2 ms | El atacante persigue el salto |
| Inyección | hablar el mismo pipe y canal con texto basura | El receptor recibe algo que nadie quería |

Con cifrado activo, la inyección deja de funcionar (el receptor descarta por
MAC/CRC del texto): eso es justo lo que hace presentable el proyecto.

## Medición honesta

No decir "lo bloqueé". Medir en el receptor:

- paquetes esperados vs recibidos por segundo (secuencia);
- tasa de pérdida con ataque apagado, con portadora y con barrido.

## Riesgos

- Inhibir 2,4 GHz afecta WiFi y Bluetooth del entorno y **está regulado**:
  demo en recinto cerrado, potencia baja, segundos.
- nRF24 sin desacople (100 µF + 100 nF) resetea el ESP en cada TX.
- Los pines SPI por defecto del S3 son 12/13/11/10 y el display ocupa 10 y 11:
  se declara `SPI.begin(12, 13, 21, 40)`.
