"""Ghidra MCP SSE client."""
import socket, json, time, threading, sys

HOST = "127.0.0.1"
PORT = 8081

raw_buf = bytearray()
session_path = None
responses = {}
lock = threading.Lock()
header_done = threading.Event()
_next_id = [10]

def sse_thread():
    global session_path
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(2)
    s.connect((HOST, PORT))
    s.sendall(b"GET /sse HTTP/1.1\r\nHost: localhost:8081\r\nAccept: text/event-stream\r\n\r\n")
    while True:
        try:
            data = s.recv(16384)
            if not data: break
            with lock: raw_buf.extend(data)
        except socket.timeout: pass
        except: break
        with lock:
            text = bytes(raw_buf).decode(errors="replace")
        for line in text.split("\n"):
            line = line.strip()
            if line.startswith("data: /messages/"):
                with lock:
                    if session_path is None:
                        session_path = line[6:]
                        header_done.set()
            elif line.startswith("data: {"):
                try:
                    obj = json.loads(line[6:])
                    rid = obj.get("id")
                    if rid is not None:
                        with lock: responses[rid] = obj
                except: pass

def send_rpc(method, params=None, call_id=None, timeout=15):
    if call_id is None:
        call_id = _next_id[0]; _next_id[0] += 1
    msg = {"jsonrpc": "2.0", "id": call_id, "method": method}
    if params is not None: msg["params"] = params
    body = json.dumps(msg)
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(5)
    s.connect((HOST, PORT))
    req = f"POST {session_path} HTTP/1.1\r\nHost: localhost:8081\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\n\r\n{body}"
    s.sendall(req.encode())
    try: s.recv(4096)
    except: pass
    s.close()
    deadline = time.time() + timeout
    while time.time() < deadline:
        time.sleep(0.15)
        with lock:
            if call_id in responses: return responses.pop(call_id)
    return None

t = threading.Thread(target=sse_thread, daemon=True)
t.start()
if not header_done.wait(timeout=5): sys.exit(1)
send_rpc("initialize", {"protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": {"name": "cli", "version": "1.0"}}, call_id=1)
time.sleep(0.3)
body = json.dumps({"jsonrpc":"2.0","method":"notifications/initialized"})
s2 = socket.socket(socket.AF_INET, socket.SOCK_STREAM); s2.settimeout(5); s2.connect((HOST, PORT))
s2.sendall(f"POST {session_path} HTTP/1.1\r\nHost: localhost:8081\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\n\r\n{body}".encode())
try: s2.recv(4096)
except: pass
s2.close()
time.sleep(0.3)

tool_name = sys.argv[1]
tool_args = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
r = send_rpc("tools/call", {"name": tool_name, "arguments": tool_args}, timeout=30)
if r:
    if "result" in r:
        for c in r["result"].get("content", []):
            if c.get("type") == "text": print(c["text"])
            else: print(json.dumps(c, indent=2))
    elif "error" in r:
        print("ERROR:", json.dumps(r["error"], indent=2))
else:
    print("No response")
