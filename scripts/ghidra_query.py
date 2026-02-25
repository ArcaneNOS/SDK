#!/usr/bin/env python
"""Ghidra MCP query helper - reusable for multiple queries."""
import json
import http.client
import urllib.request
import threading
import time
import sys

class GhidraMCP:
    def __init__(self):
        self.conn = http.client.HTTPConnection('localhost', 8081)
        self.conn.request('GET', '/sse', headers={'Accept': 'text/event-stream'})
        self.resp = self.conn.getresponse()
        self.endpoint = self._read_endpoint()
        self.responses = {}
        self._start_reader()
        self._initialize()

    def _read_endpoint(self):
        data = b''
        while True:
            chunk = self.resp.read(1)
            if chunk == b'\n':
                line = data.decode('utf-8').strip()
                if line.startswith('data:'):
                    return line[5:].strip()
                data = b''
            else:
                data += chunk

    def _start_reader(self):
        def reader():
            data = b''
            while True:
                try:
                    chunk = self.resp.read(1)
                    if not chunk: break
                    if chunk == b'\n':
                        line = data.decode('utf-8').strip()
                        if line.startswith('data:'):
                            try:
                                parsed = json.loads(line[5:].strip())
                                rid = parsed.get('id')
                                if rid is not None:
                                    self.responses[rid] = parsed
                            except: pass
                        data = b''
                    else:
                        data += chunk
                except: break
        t = threading.Thread(target=reader, daemon=True)
        t.start()

    def _initialize(self):
        self._send({'jsonrpc':'2.0','id':0,'method':'initialize','params':{
            'protocolVersion':'2024-11-05','capabilities':{},
            'clientInfo':{'name':'ghidra-query','version':'1.0'}
        }})
        self._wait(0, timeout=10)
        self._send({'jsonrpc':'2.0','method':'notifications/initialized'})
        time.sleep(0.3)

    def _send(self, msg):
        data = json.dumps(msg).encode()
        req = urllib.request.Request(
            f'http://localhost:8081{self.endpoint}',
            data=data, headers={'Content-Type':'application/json'}, method='POST')
        urllib.request.urlopen(req)

    def _wait(self, rid, timeout=30):
        for _ in range(timeout * 20):
            if rid in self.responses:
                return self.responses.pop(rid)
            time.sleep(0.05)
        return None

    def call_tool(self, name, args, rid=None, timeout=60):
        if rid is None:
            rid = int(time.time() * 1000) % 1000000
        self._send({'jsonrpc':'2.0','id':rid,'method':'tools/call',
                     'params':{'name':name,'arguments':args}})
        result = self._wait(rid, timeout)
        if result:
            if 'error' in result:
                return {'error': result['error']}
            content = result.get('result', {}).get('content', [])
            texts = [c.get('text', '') for c in content]
            return {'texts': texts}
        return {'error': 'timeout'}

    def close(self):
        try: self.conn.close()
        except: pass


if __name__ == '__main__':
    mcp = GhidraMCP()

    if len(sys.argv) < 3:
        print("Usage: ghidra_query.py <tool_name> <json_args>")
        sys.exit(1)

    tool_name = sys.argv[1]
    args = json.loads(sys.argv[2])
    result = mcp.call_tool(tool_name, args)

    if 'error' in result:
        print(f"Error: {json.dumps(result['error'])}")
    else:
        for text in result.get('texts', []):
            print(text)

    mcp.close()
