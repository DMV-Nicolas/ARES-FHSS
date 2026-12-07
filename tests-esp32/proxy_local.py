#!/usr/bin/env python3
"""
Proxy inverso HTTP local.

Escucha en http://localhost:8000 y redirige todo el trafico HTTP que recibe
hacia el servidor destino (192.168.40.47), devolviendo al navegador la
respuesta tal cual. El navegador solo habla con este proxy.

Uso:
    python3 proxy_local.py
    # o con otros valores:
    python3 proxy_local.py --listen-port 8000 --target 192.168.40.47 --target-port 80
"""

import argparse
import sys
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

# configuracion
LISTEN_PORT = 8000
TARGET_HOST = "192.168.40.47"
TARGET_PORT = 80  # puerto del servidor al que se reenvia el trafico

# Cabeceras "hop-by-hop" que no deben copiarse entre cliente y servidor
HOP_BY_HOP = {
    "connection",
    "keep-alive",
    "proxy-authenticate",
    "proxy-authorization",
    "te",
    "trailers",
    "transfer-encoding",
    "upgrade",
    "host",
}


class ProxyInverso(BaseHTTPRequestHandler):
    """Reenvia cada peticion recibida al servidor destino."""

    protocol_version = "HTTP/1.1"

    # ---------------------------------------------------------------- utilidades
    def _url_destino(self):
        """Construye la URL final en el servidor destino."""
        return f"http://{TARGET_HOST}:{TARGET_PORT}{self.path}"

    def _cabeceras_envio(self):
        """Copia las cabeceras del cliente descartando las hop-by-hop."""
        cabeceras = {}
        for clave, valor in self.headers.items():
            if clave.lower() not in HOP_BY_HOP:
                cabeceras[clave] = valor
        return cabeceras

    def _cuerpo(self):
        """Lee el cuerpo de la peticion (si lo hay) segun Content-Length."""
        largo = int(self.headers.get("Content-Length", 0) or 0)
        return self.rfile.read(largo) if largo > 0 else None

    def _reenviar(self):
        """Ejecuta la peticion contra el destino y replica la respuesta."""
        cuerpo = self._cuerpo()
        peticion = urllib.request.Request(
            self._url_destino(),
            data=cuerpo,
            headers=self._cabeceras_envio(),
            method=self.command,
        )

        try:
            with urllib.request.urlopen(peticion, timeout=10) as respuesta:
                datos = respuesta.read()
                self.send_response(respuesta.status)
                for clave, valor in respuesta.headers.items():
                    if clave.lower() not in HOP_BY_HOP:
                        self.send_header(clave, valor)
                self.send_header("Content-Length", str(len(datos)))
                self.end_headers()
                if self.command != "HEAD":
                    self.wfile.write(datos)
        except urllib.error.HTTPError as error:
            # El destino respondio con un error (404, 500, ...): se replica tal cual
            datos = error.read()
            self.send_response(error.code)
            for clave, valor in error.headers.items():
                if clave.lower() not in HOP_BY_HOP:
                    self.send_header(clave, valor)
            self.send_header("Content-Length", str(len(datos)))
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(datos)
        except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
            # El destino no responde: 502 Bad Gateway
            mensaje = f"No se pudo contactar {TARGET_HOST}:{TARGET_PORT} - {error}"
            datos = mensaje.encode("utf-8")
            self.send_response(502)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(datos)))
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(datos)

    # ---------------------------------------------------------------- verbos HTTP
    # Todos los metodos se procesan igual: reenviar y replicar.
    do_GET = _reenviar
    do_POST = _reenviar
    do_PUT = _reenviar
    do_DELETE = _reenviar
    do_PATCH = _reenviar
    do_HEAD = _reenviar
    do_OPTIONS = _reenviar

    def log_message(self, formato, *args):
        """Log legible: metodo, ruta y estado."""
        sys.stderr.write(
            "[proxy] %s -> %s %s\n" % (self.command, self.path, formato % args)
        )


def main():
    global TARGET_HOST, TARGET_PORT

    parser = argparse.ArgumentParser(description="Proxy inverso HTTP local")
    parser.add_argument("--listen-port", type=int, default=LISTEN_PORT)
    parser.add_argument("--target", default=TARGET_HOST)
    parser.add_argument("--target-port", type=int, default=TARGET_PORT)
    args = parser.parse_args()

    # Los valores elegidos por CLI actualizan las constantes del handler
    TARGET_HOST = args.target
    TARGET_PORT = args.target_port

    servidor = ThreadingHTTPServer(("0.0.0.0", args.listen_port), ProxyInverso)
    print(
        f"Proxy activo:  http://localhost:{args.listen_port}  ->  http://{TARGET_HOST}:{TARGET_PORT}"
    )
    print("Ctrl+C para detener.")
    try:
        servidor.serve_forever()
    except KeyboardInterrupt:
        print("\nDeteniendo proxy...")
        servidor.server_close()


if __name__ == "__main__":
    main()
