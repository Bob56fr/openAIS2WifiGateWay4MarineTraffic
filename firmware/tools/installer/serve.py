# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
"""Sert la page d'installation sur http://localhost:8000, depuis n'importe quel dossier.

Usage : python firmware/tools/installer/serve.py [port]

Seulement sur cette machine (127.0.0.1). Type MIME des .js forcé : sous Windows, le module http.server
le lit dans la base de registre, parfois en text/plain, et Chrome refuse alors de charger esptool-js.
"""
import functools
import http.server
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".js": "text/javascript",
        ".mjs": "text/javascript",
        ".html": "text/html; charset=utf-8",
        ".bin": "application/octet-stream",
    }


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8000
    handler = functools.partial(Handler, directory=str(HERE))
    with http.server.ThreadingHTTPServer(("127.0.0.1", port), handler) as srv:
        print(f"Page d'installation : http://localhost:{port}/  (Ctrl+C pour arrêter)")
        srv.serve_forever()


if __name__ == "__main__":
    main()
