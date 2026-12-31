#!/usr/bin/env python3
"""Listen for incoming video calls on call.peterix.cz and wake tvshell via D-Bus.

Connects to the call signaling server with role "listen" (separate from the browser's
"join"), detects suspend/resume jumps so stale sockets reconnect immediately after a
Wake-on-WLAN resume, and calls local.tvshell.OpenApp("call") when a wake-ring arrives.
"""

import base64
import configparser
import hashlib
import json
import os
import select
import signal
import socket
import ssl
import struct
import subprocess
import sys
import time
import urllib.parse

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
DEFAULT_URL = "wss://call.peterix.cz/ws"
DEFAULT_ID = "sweden"
DEFAULT_APP = "call"

PING_INTERVAL = 15.0
READ_TIMEOUT = 40.0
POLL_STEP = 2.0
RESUME_JUMP_S = 6.0

running = True


def log(msg: str) -> None:
    print(f"call-ring: {msg}", flush=True)


def load_config() -> tuple[str, str, str]:
    url = os.environ.get("CALL_RING_URL", DEFAULT_URL)
    peer_id = os.environ.get("CALL_RING_ID", DEFAULT_ID)
    app_id = os.environ.get("CALL_RING_APP", DEFAULT_APP)

    cfg_path = os.path.expanduser("~/.config/tvshell/call-ring.conf")
    if os.path.exists(cfg_path):
        cp = configparser.ConfigParser()
        try:
            with open(cfg_path, encoding="utf-8") as f:
                raw = f.read()
            if "[" not in raw:
                raw = "[call]\n" + raw
            cp.read_string(raw)
            sec = cp["call"] if "call" in cp else cp[cp.sections()[0]]
            url = sec.get("url", url).strip()
            peer_id = sec.get("id", peer_id).strip()
            app_id = sec.get("app", app_id).strip()
        except Exception as exc:
            log(f"ignoring unreadable {cfg_path}: {exc}")
    return url, peer_id, app_id


class SimpleWS:
    def __init__(self, sock: socket.socket, buf: bytes):
        self.sock = sock
        self.buf = buf

    def close(self) -> None:
        try:
            self.send_frame(0x8, b"")
        except OSError:
            pass
        try:
            self.sock.close()
        except OSError:
            pass

    def send_frame(self, opcode: int, payload: bytes) -> None:
        mask = os.urandom(4)
        header = bytearray([0x80 | (opcode & 0x0F)])
        n = len(payload)
        if n < 126:
            header.append(0x80 | n)
        elif n <= 65535:
            header.append(0x80 | 126)
            header.extend(struct.pack("!H", n))
        else:
            header.append(0x80 | 127)
            header.extend(struct.pack("!Q", n))
        header.extend(mask)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.sock.sendall(bytes(header) + masked)

    def send_json(self, obj: dict) -> None:
        self.send_frame(0x1, json.dumps(obj).encode("utf-8"))

    def _read_exact(self, n: int) -> bytes:
        while len(self.buf) < n:
            chunk = self.sock.recv(max(4096, n - len(self.buf)))
            if not chunk:
                raise EOFError("socket closed")
            self.buf += chunk
        out = self.buf[:n]
        self.buf = self.buf[n:]
        return out

    def has_buffered(self) -> bool:
        return len(self.buf) > 0

    def read_frame(self) -> tuple[int, bytes]:
        h = self._read_exact(2)
        opcode = h[0] & 0x0F
        masked = (h[1] & 0x80) != 0
        length = h[1] & 0x7F
        if length == 126:
            length = struct.unpack("!H", self._read_exact(2))[0]
        elif length == 127:
            length = struct.unpack("!Q", self._read_exact(8))[0]
        mask = self._read_exact(4) if masked else b""
        payload = self._read_exact(length) if length else b""
        if masked:
            payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        return opcode, payload


def connect_ws(url: str) -> SimpleWS:
    parsed = urllib.parse.urlparse(url)
    use_tls = parsed.scheme == "wss"
    if parsed.scheme not in ("ws", "wss"):
        raise ValueError(f"unsupported scheme in {url}")
    host = parsed.hostname
    if not host:
        raise ValueError(f"missing host in {url}")
    port = parsed.port or (443 if use_tls else 80)
    path = parsed.path or "/"
    if parsed.query:
        path += "?" + parsed.query

    raw_sock = socket.create_connection((host, port), timeout=10.0)
    if use_tls:
        ctx = ssl.create_default_context()
        sock: socket.socket = ctx.wrap_socket(raw_sock, server_hostname=host)
    else:
        sock = raw_sock
    sock.settimeout(10.0)

    key = base64.b64encode(os.urandom(16)).decode("ascii")
    expected = base64.b64encode(hashlib.sha1((key + WS_GUID).encode("ascii")).digest()).decode("ascii")
    host_hdr = host if (port == (443 if use_tls else 80)) else f"{host}:{port}"
    req = (
        f"GET {path} HTTP/1.1\r\n"
        f"Host: {host_hdr}\r\n"
        f"Upgrade: websocket\r\n"
        f"Connection: Upgrade\r\n"
        f"Sec-WebSocket-Key: {key}\r\n"
        f"Sec-WebSocket-Version: 13\r\n\r\n"
    ).encode("ascii")
    sock.sendall(req)

    buf = b""
    while b"\r\n\r\n" not in buf:
        chunk = sock.recv(4096)
        if not chunk:
            sock.close()
            raise EOFError("closed during handshake")
        buf += chunk
        if len(buf) > 16384:
            sock.close()
            raise ValueError("handshake response too large")

    head, rest = buf.split(b"\r\n\r\n", 1)
    lines = head.decode("iso-8859-1").split("\r\n")
    if not lines or "101" not in lines[0]:
        sock.close()
        raise RuntimeError(f"websocket upgrade rejected: {lines[0] if lines else 'empty'}")

    accept = ""
    for line in lines[1:]:
        if ":" in line:
            k, v = line.split(":", 1)
            if k.strip().lower() == "sec-websocket-accept":
                accept = v.strip()
    if accept != expected:
        sock.close()
        raise RuntimeError("invalid Sec-WebSocket-Accept")

    return SimpleWS(sock, rest)


def open_app(app_id: str) -> None:
    log(f"requesting tvshell OpenApp({app_id!r})")
    try:
        res = subprocess.run(
            ["busctl", "--user", "call", "local.tvshell", "/local/tvshell", "local.tvshell", "OpenApp", "s", app_id],
            capture_output=True,
            text=True,
            timeout=5,
        )
        if res.returncode != 0:
            log(f"OpenApp failed (rc={res.returncode}): {res.stderr.strip()}")
    except Exception as exc:
        log(f"OpenApp error: {exc}")


def run_once(url: str, peer_id: str, app_id: str) -> None:
    ws = connect_ws(url)
    try:
        ws.send_json({"type": "listen", "id": peer_id})
        log(f"listening as {peer_id!r} on {url}")

        last_rx = time.monotonic()
        last_ping = time.monotonic()
        last_wall = time.time()

        while running:
            now_wall = time.time()
            if now_wall - last_wall > RESUME_JUMP_S:
                log(f"wall clock jumped {now_wall - last_wall:.1f}s (resume from sleep); reconnecting")
                return
            last_wall = now_wall

            now_mono = time.monotonic()
            if now_mono - last_rx > READ_TIMEOUT:
                log("connection timed out; reconnecting")
                return
            if now_mono - last_ping >= PING_INTERVAL:
                ws.send_json({"type": "ping"})
                last_ping = now_mono

            has_data = ws.has_buffered()
            if not has_data:
                if isinstance(ws.sock, ssl.SSLSocket) and ws.sock.pending() > 0:
                    has_data = True
                else:
                    r, _, _ = select.select([ws.sock], [], [], POLL_STEP)
                    has_data = bool(r)

            if not has_data:
                continue

            opcode, payload = ws.read_frame()
            last_rx = time.monotonic()
            if opcode == 0x8:  # close
                return
            if opcode == 0x9:  # ping
                ws.send_frame(0xA, payload)
                continue
            if opcode == 0xA:  # pong
                continue
            if opcode != 0x1:
                continue

            try:
                msg = json.loads(payload.decode("utf-8"))
            except Exception:
                continue
            if msg.get("type") == "wake-ring":
                log(f"incoming wake-ring from {msg.get('from')!r} (callId={msg.get('callId')!r})")
                open_app(app_id)
    finally:
        ws.close()


def main() -> int:
    def handle_sig(_signum, _frame):
        global running
        running = False

    signal.signal(signal.SIGTERM, handle_sig)
    signal.signal(signal.SIGINT, handle_sig)

    url, peer_id, app_id = load_config()
    backoff = 1.0
    while running:
        started = time.monotonic()
        try:
            run_once(url, peer_id, app_id)
        except Exception as exc:
            log(f"disconnected: {exc}")
        if not running:
            break
        # Reset backoff after a healthy session or sleep resume so reconnect is immediate.
        if time.monotonic() - started > 10.0:
            backoff = 1.0
        time.sleep(backoff)
        backoff = min(backoff * 1.5, 5.0)
    return 0


if __name__ == "__main__":
    sys.exit(main())
