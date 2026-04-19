from __future__ import annotations

import json
import socket
import threading
import time
from typing import Any


class GhidraMCPClient:
    def __init__(self, host: str = "127.0.0.1", port: int = 8081):
        self.host = host
        self.port = port
        self._raw_buf = bytearray()
        self._responses: dict[int, dict[str, Any]] = {}
        self._lock = threading.Lock()
        self._header_done = threading.Event()
        self._session_path: str | None = None
        self._next_id = 10
        self._thread: threading.Thread | None = None
        self._connected = False
        self._thread_error: str | None = None

    def __enter__(self) -> "GhidraMCPClient":
        self.connect()
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.disconnect()

    def connect(self) -> None:
        if self._connected:
            return

        self._thread = threading.Thread(target=self._sse_thread, daemon=True)
        self._thread.start()
        if not self._header_done.wait(timeout=5):
            message = self._thread_error or f"Timed out connecting to Ghidra MCP at {self.host}:{self.port}"
            raise ConnectionError(message)

        response = self._send_rpc(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "arcane-sdk", "version": "1.0"},
            },
            call_id=1,
            timeout=10,
        )
        if response is None:
            raise ConnectionError("Ghidra MCP did not respond to initialize")

        self._post_notification("notifications/initialized")
        self._connected = True

    def disconnect(self) -> None:
        self._connected = False

    def list_tools(self) -> list[dict[str, Any]] | None:
        response = self._send_rpc("tools/list", timeout=15)
        if response is None:
            return None
        return response.get("result", {}).get("tools")

    def call_tool(self, name: str, arguments: dict[str, Any] | None = None, timeout: float = 30) -> list[dict[str, Any]] | None:
        response = self._send_rpc(
            "tools/call",
            {"name": name, "arguments": arguments or {}},
            timeout=timeout,
        )
        if response is None:
            return None
        return response.get("result", {}).get("content")

    def call_tool_text(self, name: str, arguments: dict[str, Any] | None = None, timeout: float = 30) -> str | None:
        content = self.call_tool(name, arguments=arguments, timeout=timeout)
        if content is None:
            return None

        parts: list[str] = []
        for item in content:
            if item.get("type") == "text":
                parts.append(item.get("text", ""))
            else:
                parts.append(json.dumps(item, indent=2, ensure_ascii=False))
        return "\n".join(parts)

    def _sse_thread(self) -> None:
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(2)
            sock.connect((self.host, self.port))
            sock.sendall(
                f"GET /sse HTTP/1.1\r\nHost: {self.host}:{self.port}\r\nAccept: text/event-stream\r\n\r\n".encode()
            )
        except OSError as exc:
            self._thread_error = f"Unable to connect to Ghidra MCP: {exc}"
            return

        while True:
            try:
                data = sock.recv(16384)
                if not data:
                    break
                with self._lock:
                    self._raw_buf.extend(data)
            except socket.timeout:
                if not self._connected and self._header_done.is_set():
                    continue
                if self._connected:
                    continue
            except OSError:
                break

            with self._lock:
                text = bytes(self._raw_buf).decode(errors="replace")

            for line in text.split("\n"):
                line = line.strip()
                if line.startswith("data: /messages/"):
                    with self._lock:
                        if self._session_path is None:
                            self._session_path = line[6:]
                            self._header_done.set()
                elif line.startswith("data: {"):
                    try:
                        obj = json.loads(line[6:])
                    except json.JSONDecodeError:
                        continue
                    response_id = obj.get("id")
                    if response_id is not None:
                        with self._lock:
                            self._responses[response_id] = obj

    def _send_rpc(
        self,
        method: str,
        params: dict[str, Any] | None = None,
        *,
        call_id: int | None = None,
        timeout: float = 15,
    ) -> dict[str, Any] | None:
        if call_id is None:
            call_id = self._next_id
            self._next_id += 1

        if not self._header_done.is_set() or self._session_path is None:
            raise ConnectionError("Ghidra MCP session is not initialized")

        message: dict[str, Any] = {"jsonrpc": "2.0", "id": call_id, "method": method}
        if params is not None:
            message["params"] = params
        body = json.dumps(message)

        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.settimeout(5)
        sock.connect((self.host, self.port))
        request = (
            f"POST {self._session_path} HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            "Content-Type: application/json\r\n"
            f"Content-Length: {len(body)}\r\n\r\n"
            f"{body}"
        )
        sock.sendall(request.encode())
        try:
            sock.recv(4096)
        except OSError:
            pass
        finally:
            sock.close()

        deadline = time.time() + timeout
        while time.time() < deadline:
            time.sleep(0.15)
            with self._lock:
                if call_id in self._responses:
                    return self._responses.pop(call_id)
        return None

    def _post_notification(self, method: str) -> None:
        if not self._header_done.is_set() or self._session_path is None:
            raise ConnectionError("Ghidra MCP session is not initialized")

        body = json.dumps({"jsonrpc": "2.0", "method": method})
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.settimeout(5)
        sock.connect((self.host, self.port))
        request = (
            f"POST {self._session_path} HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            "Content-Type: application/json\r\n"
            f"Content-Length: {len(body)}\r\n\r\n"
            f"{body}"
        )
        sock.sendall(request.encode())
        try:
            sock.recv(4096)
        except OSError:
            pass
        finally:
            sock.close()
