import json
import socket
import threading
import time
from typing import Any, Optional


class GhidraMCPClient:
    def __init__(self, host: str = "127.0.0.1", port: int = 8081):
        self.host = host
        self.port = port
        self._session_path: Optional[str] = None
        self._raw_buf = bytearray()
        self._responses: dict[int, dict] = {}
        self._lock = threading.Lock()
        self._header_done = threading.Event()
        self._next_id = 10
        self._sse_thread: Optional[threading.Thread] = None
        self._running = False

    def connect(self, timeout: float = 5.0) -> None:
        self._running = True
        self._sse_thread = threading.Thread(target=self._sse_loop, daemon=True)
        self._sse_thread.start()

        if not self._header_done.wait(timeout=timeout):
            raise ConnectionError(
                f"Timed out waiting for SSE session from {self.host}:{self.port}"
            )

        self._send_rpc("initialize", {
            "protocolVersion": "2024-11-05",
            "capabilities": {},
            "clientInfo": {"name": "pattern-updater", "version": "1.0"},
        }, call_id=1)
        time.sleep(0.3)

        self._post_raw(json.dumps({
            "jsonrpc": "2.0",
            "method": "notifications/initialized",
        }))
        time.sleep(0.3)

    def disconnect(self) -> None:
        self._running = False

    def call_tool(self, tool_name: str, arguments: Optional[dict] = None, timeout: float = 30.0) -> Optional[list[dict]]:
        params = {"name": tool_name}
        if arguments is not None:
            params["arguments"] = arguments

        resp = self._send_rpc("tools/call", params, timeout=timeout)
        if resp is None:
            return None

        if "error" in resp:
            raise RuntimeError(f"MCP error: {json.dumps(resp['error'])}")

        return resp.get("result", {}).get("content", [])

    def call_tool_text(self, tool_name: str, arguments: Optional[dict] = None, timeout: float = 30.0) -> Optional[str]:
        content = self.call_tool(tool_name, arguments, timeout)
        if content is None:
            return None

        for block in content:
            if block.get("type") == "text":
                return block["text"]
        return None

    def list_tools(self, timeout: float = 10.0) -> Optional[list[dict]]:
        resp = self._send_rpc("tools/list", timeout=timeout)
        if resp is None:
            return None
        return resp.get("result", {}).get("tools", [])

    def _sse_loop(self) -> None:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(2)
        try:
            s.connect((self.host, self.port))
        except (ConnectionRefusedError, OSError) as e:
            return

        request = (
            f"GET /sse HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            f"Accept: text/event-stream\r\n"
            f"\r\n"
        )
        s.sendall(request.encode())

        while self._running:
            try:
                data = s.recv(16384)
                if not data:
                    break
                with self._lock:
                    self._raw_buf.extend(data)
            except socket.timeout:
                pass
            except Exception:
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
                        rid = obj.get("id")
                        if rid is not None:
                            with self._lock:
                                self._responses[rid] = obj
                    except (json.JSONDecodeError, ValueError):
                        pass

        s.close()

    def _send_rpc(self, method: str, params: Any = None, call_id: Optional[int] = None, timeout: float = 15.0) -> Optional[dict]:
        if call_id is None:
            call_id = self._next_id
            self._next_id += 1

        msg: dict[str, Any] = {
            "jsonrpc": "2.0",
            "id": call_id,
            "method": method,
        }
        if params is not None:
            msg["params"] = params

        self._post_raw(json.dumps(msg))

        deadline = time.time() + timeout
        while time.time() < deadline:
            time.sleep(0.15)
            with self._lock:
                if call_id in self._responses:
                    return self._responses.pop(call_id)

        return None

    def _post_raw(self, body: str) -> None:
        if self._session_path is None:
            raise ConnectionError("No active SSE session")

        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(5)
        s.connect((self.host, self.port))
        request = (
            f"POST {self._session_path} HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            f"Content-Type: application/json\r\n"
            f"Content-Length: {len(body)}\r\n"
            f"\r\n"
            f"{body}"
        )
        s.sendall(request.encode())
        try:
            s.recv(4096)
        except Exception:
            pass
        s.close()

    def __enter__(self):
        self.connect()
        return self

    def __exit__(self, *args):
        self.disconnect()
