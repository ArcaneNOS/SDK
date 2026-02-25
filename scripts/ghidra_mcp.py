#!/usr/bin/env python
"""Simple Ghidra MCP client for querying the Ghidra MCP server."""
import json
import http.client
import urllib.request
import sys
import threading
import time

class GhidraMCP:
    def __init__(self, host='localhost', port=8081):
        self.host = host
        self.port = port
        self.endpoint = None
        self.conn = None
        self.resp = None
        self.responses = {}
        self.reader_thread = None
        self._setup()

    def _setup(self):
        self.conn = http.client.HTTPConnection(self.host, self.port)
        self.conn.request('GET', '/sse', headers={'Accept': 'text/event-stream'})
        self.resp = self.conn.getresponse()
        # Read endpoint
        data = b''
        while True:
            chunk = self.resp.read(1)
            if chunk == b'\n':
                line = data.decode('utf-8').strip()
                if line.startswith('data:'):
                    self.endpoint = line[5:].strip()
                    break
                data = b''
            else:
                data += chunk

        # Start background reader
        self.reader_thread = threading.Thread(target=self._read_sse, daemon=True)
        self.reader_thread.start()

    def _read_sse(self):
        data = b''
        while True:
            try:
                chunk = self.resp.read(1)
                if not chunk:
                    break
                if chunk == b'\n':
                    line = data.decode('utf-8').strip()
                    if line.startswith('data:'):
                        payload = line[5:].strip()
                        try:
                            parsed = json.loads(payload)
                            rid = parsed.get('id')
                            if rid is not None:
                                self.responses[rid] = parsed
                        except:
                            pass
                    data = b''
                else:
                    data += chunk
            except:
                break

    def call(self, method, params=None, rid=1, timeout=30):
        if params is None:
            params = {}
        req_data = json.dumps({'jsonrpc': '2.0', 'id': rid, 'method': method, 'params': params}).encode()
        req = urllib.request.Request(
            f'http://{self.host}:{self.port}{self.endpoint}',
            data=req_data,
            headers={'Content-Type': 'application/json'},
            method='POST'
        )
        urllib.request.urlopen(req)
        # Wait for response
        start = time.time()
        while time.time() - start < timeout:
            if rid in self.responses:
                return self.responses.pop(rid)
            time.sleep(0.05)
        return None

    def list_tools(self):
        result = self.call('tools/list', rid=1)
        if result and 'result' in result:
            return result['result'].get('tools', [])
        return []

    def call_tool(self, name, arguments=None, rid=2, timeout=30):
        params = {'name': name}
        if arguments:
            params['arguments'] = arguments
        result = self.call('tools/call', params, rid=rid, timeout=timeout)
        if result and 'result' in result:
            return result['result']
        if result and 'error' in result:
            return result['error']
        return result

    def close(self):
        try:
            self.conn.close()
        except:
            pass


if __name__ == '__main__':
    mcp = GhidraMCP()

    if len(sys.argv) < 2:
        print("Usage: ghidra_mcp.py <command> [args...]")
        print("Commands: list_tools, call_tool <name> <json_args>")
        sys.exit(1)

    cmd = sys.argv[1]
    if cmd == 'list_tools':
        tools = mcp.list_tools()
        for t in tools:
            desc = t.get('description', '')[:120]
            print(f"  {t['name']}: {desc}")

    elif cmd == 'call_tool':
        tool_name = sys.argv[2]
        args = json.loads(sys.argv[3]) if len(sys.argv) > 3 else {}
        rid = int(sys.argv[4]) if len(sys.argv) > 4 else 2
        timeout = int(sys.argv[5]) if len(sys.argv) > 5 else 30
        result = mcp.call_tool(tool_name, args, rid=rid, timeout=timeout)
        print(json.dumps(result, indent=2))

    mcp.close()
