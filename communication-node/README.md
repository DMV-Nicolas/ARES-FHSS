# communication-node

Backend (FastAPI + pyserial) de un nodo transceptor: recibe pedidos de envío
por HTTP, los pasa al módulo ESP32 por serial (una línea JSON por mensaje) y
difunde el estado por WebSocket. Una instancia por módulo.

## Instalación

```bash
cd communication-node/backend
python -m venv .venv
.venv/bin/pip install -r requirements.txt
# para correr los tests también:
.venv/bin/pip install pytest httpx
```

## Correr una instancia

```bash
cd communication-node/backend
python main.py --serial-device /dev/ttyUSB0 --web-port 8000
```

(o `.venv/bin/python main.py --serial-device ...` sin activar el venv)

- `--serial-device` (obligatorio): puerto serial del módulo ESP32 (115200 baud).
- `--web-port` (default 8000): puerto HTTP/WS de esta instancia.
- `--host` (default 127.0.0.1): interfaz de escucha.

Con dos módulos, dos instancias en puertos distintos (ej. 8000 y 8001).

## API

- `POST /api/send` `{"text": "hola"}` →
  - `200 {"status": "ok"}` si el módulo confirmó (`{"t":"ok"}` por serial)
  - `422` texto inválido (máx. 11 bytes UTF-8: trama de 16 bytes − 5 de encabezado)
  - `502` el módulo rechazó o respondió basura
  - `503` error de serial
  - `504` el módulo no respondió (timeout 2 s)
- `WS /ws` → difunde `{"t":"send_status","status":"ok"}` tras cada envío confirmado.

## Tests

```bash
cd communication-node/backend
.venv/bin/python -m pytest
```

## Firmware

`trx_node/trx_node.ino` (compilado con arduino-cli; ver header del sketch).

**Nota empírica (bench):** con módulos nRF24L01+ clonados, `EN_AA` debe
coincidir en ambos extremos: un TX con `setAutoAck(false)` no es recibido por
un receptor con Auto-ACK activado (el sketch de pruebas lo tiene activado por
default). Verificado: con Auto-ACK activado en TX, todo llega. `trx_node` queda
con Auto-ACK desactivado porque el receptor propio de la historia #2 tendrá
`EN_AA = 0` en ambos lados.
