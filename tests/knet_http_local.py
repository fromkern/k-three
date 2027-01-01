# SPDX-License-Identifier: EUPL-1.2
"""Controlled HTTP origin for the VM regression. Binds to host loopback only."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread

from test_knet_gateway import capture_guest, require

BODY = bytes((65 + i % 26) for i in range(2345)) + b'\n'


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def do_GET(self):
        if self.headers.get('Host') != f'10.0.2.2:{self.server.server_port}':
            self.send_error(400)
            return
        self.close_connection = True
        self.send_response(200)
        self.send_header('Connection', 'close')
        if self.path == '/chunks':
            self.send_header('Transfer-Encoding', 'chunked')
            self.end_headers()
            for part in (BODY[:23], BODY[23:1800], BODY[1800:]):
                self.wfile.write(f'{len(part):x};k=3\r\n'.encode() + part + b'\r\n')
            self.wfile.write(b'0\r\nX-Test: complete\r\n\r\n')
        elif self.path == '/cut':
            self.send_header('Content-Length', '900')
            self.end_headers()
            self.wfile.write(BODY[:71])
        else:
            self.end_headers()
            self.wfile.write(b'close-delimited\n')


def check_local(args, pcs, apps):
    with HTTPServer(('127.0.0.1', 0), Origin) as origin:
        url = f'http://10.0.2.2:{origin.server_port}'.encode()

        def challenge(run):
            def get(path, output, code):
                response = run(b'wget -O ' + output + b' ' + url + path)
                rc = run(b'echo $?')
                require(rc == code, f'{path!r}: {response!r} exit {rc!r}')
                return response
            require(b'Saved body' in get(b'/chunks', b'body', b'0\n'), 'chunked response')
            require(run(b'cat body') == BODY, 'mismatched chunked body')
            require(b'incomplete' in get(b'/cut', b'partial', b'1\n'), 'truncated body')
            run(b'cat partial')
            require(run(b'echo $?') != b'0\n', 'left a partial file')
            require(b'cannot create' in get(b'/existing', b'body', b'1\n'), 'exclusive create')
            require(run(b'cat body') == BODY, 'overwrote prior file')
            require(get(b'/eof', b'-', b'0\n') == b'close-delimited\n', 'close-delimited body')
            return {'chunked_bytes': len(BODY)}

        server = Thread(target=origin.serve_forever, daemon=True)
        server.start()
        try:
            result = capture_guest(args, pcs, challenge, apps)
            require(result['hits']['fn_knet_tcp_connect'] == 4, 'connection reuse or missing TCP')
            return result
        finally:
            origin.shutdown()
            server.join()
