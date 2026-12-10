#!/usr/bin/env python3
"""Serve one test build to a 3DS on the same Wi-Fi, for FBI to install by QR code.

    python3 tools/serve_test.py sonnis.cia

Starts a small HTTP server on this computer, shows a QR code (in the terminal
and as a PNG opened in your image viewer), and waits. On the 3DS open
FBI -> Remote Install -> Scan QR Code and point the camera at the code; FBI
downloads and installs the CIA. The server stops after one complete download,
or after --timeout seconds, whichever comes first.

What it exposes, and to whom: only the one file you name, at a random,
unguessable path, to devices that can reach this computer on your local
network, for as long as it runs. Every other request gets 404. Nothing is
uploaded anywhere. If a firewall prompt appears, allow private networks only.

Needs Python 3.8+ and, for the QR code, the `qrcode` package with Pillow:
pip install "qrcode[pil]". Without it, the link is printed instead (type it in
FBI's Remote Install -> Enter URL).
"""
import argparse
import http.server
import os
import secrets
import socket
import sys
import tempfile
import threading
import time
import webbrowser

MAX_FILE = 64 * 1024 * 1024   # a Sonnis CIA is well under 1 MB; refuse anything absurd
CHUNK = 64 * 1024
CLIENT_TIMEOUT = 20           # seconds without progress before a client is dropped


def lan_address() -> str:
    """The address other devices on the LAN use to reach this computer.

    Connecting a UDP socket sends nothing; it only asks the OS which local
    address it would route from. 192.0.2.1 is a documentation address."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))
        return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"
    finally:
        s.close()


def show_qr(url: str) -> None:
    try:
        import qrcode
    except ImportError:
        print('(install the "qrcode[pil]" package to get a QR code; '
              "until then type the link in FBI -> Remote Install -> Enter URL)")
        return
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, box_size=10, border=4)
    qr.add_data(url)
    qr.make(fit=True)
    qr.print_ascii(invert=True)
    fd, png = tempfile.mkstemp(prefix="sonnis-qr-", suffix=".png")  # created 0600
    os.close(fd)
    qr.make_image(fill_color="black", back_color="white").save(png)
    print(f"QR code image: {png}")
    webbrowser.open("file://" + png)


def main() -> int:
    ap = argparse.ArgumentParser(description="Serve one .cia to FBI on the local network.")
    ap.add_argument("file", help="the .cia to serve (for example sonnis.cia)")
    ap.add_argument("--port", type=int, default=0, help="TCP port (default: any free port)")
    ap.add_argument("--host", help="this computer's LAN address, if the guess is wrong")
    ap.add_argument("--timeout", type=int, default=600, help="seconds to wait (default 600)")
    args = ap.parse_args()

    path = os.path.abspath(args.file)
    if not os.path.isfile(path):
        print(f"not a file: {args.file}", file=sys.stderr)
        return 2
    size = os.path.getsize(path)
    if size == 0 or size > MAX_FILE:
        print(f"refusing to serve {size} bytes (limit {MAX_FILE})", file=sys.stderr)
        return 2
    if not (1 <= args.timeout <= 3600) or not (0 <= args.port <= 65535):
        print("--timeout must be 1..3600 and --port 0..65535", file=sys.stderr)
        return 2

    name = os.path.basename(path)
    token = secrets.token_urlsafe(16)
    served_path = f"/{token}/{name}"
    done = threading.Event()

    class Handler(http.server.BaseHTTPRequestHandler):
        timeout = CLIENT_TIMEOUT
        server_version = "serve_test"
        sys_version = ""

        def log_message(self, fmt, *a):  # one short line per request, to the terminal only
            print(f"{self.client_address[0]}: {fmt % a}")

        def _head(self) -> bool:
            if self.path != served_path:
                self.send_error(404)
                return False
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(size))
            self.end_headers()
            return True

        def do_HEAD(self):
            self._head()

        def do_GET(self):
            if not self._head():
                return
            sent = 0
            with open(path, "rb") as f:
                while sent < size:
                    chunk = f.read(min(CHUNK, size - sent))
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    sent += len(chunk)
            if sent == size:
                print(f"{self.client_address[0]}: sent all {size} bytes")
                done.set()

    host = args.host or lan_address()
    server = http.server.ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    server.daemon_threads = True
    url = f"http://{host}:{server.server_address[1]}{served_path}"
    threading.Thread(target=server.serve_forever, daemon=True).start()

    print(f"Serving {name} ({size} bytes) at {url}")
    print("On the 3DS: FBI -> Remote Install -> Scan QR Code. Ctrl+C stops.")
    show_qr(url)
    try:
        deadline = time.monotonic() + args.timeout
        while not done.wait(0.5):
            if time.monotonic() > deadline:
                print("timed out, stopping")
                break
        else:
            time.sleep(2)  # let FBI finish reading before the socket closes
    except KeyboardInterrupt:
        pass
    server.shutdown()
    server.server_close()
    return 0 if done.is_set() else 1


if __name__ == "__main__":
    sys.exit(main())
