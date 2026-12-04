"""Deterministic Ollama API stub for integration tests."""
import argparse
import json
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

class Handler(BaseHTTPRequestHandler):
    def send_json(self, payload, status=200):
        body = json.dumps(payload, ensure_ascii=False).encode('utf-8')
        try:
            self.send_response(status)
            self.send_header('Content-Type', 'application/json; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        if self.path == '/api/tags':
            self.send_json({'models': [{'name': 'deepseek-r1:8b'}, {'name': 'qwen3:1.7b'}]})
        elif self.path == '/redirect':
            self.send_response(302)
            self.send_header('Location', 'https://example.com/')
            self.send_header('Content-Length', '0')
            self.end_headers()
        elif self.path == '/slow':
            time.sleep(5)
            self.send_json({'status': 'ok'})
        else:
            self.send_json({'error': 'not found'}, 404)

    def do_POST(self):
        payload = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        if self.path == '/api/pull':
            assert payload['stream'] is False
            name = payload['model']
            if name == 'missing-model':
                self.send_json({'error': 'model not found'}, 404)
            elif name == 'error-model':
                self.send_json({'error': 'model download failed'})
            elif name == 'incomplete-model':
                self.send_json({'status': 'pulling manifest'})
            elif name == 'invalid-model':
                self.send_json([])
            else:
                if name == 'slow-model':
                    time.sleep(5)
                self.send_json({'status': 'success'})
            return
        if self.path != '/api/chat':
            self.send_json({'error': 'not found'}, 404)
            return
        assert payload['stream'] is False
        assert payload['format']['type'] == 'object'
        user = json.loads(payload['messages'][1]['content'])
        assert isinstance(user['text'], str) and user['text']
        result = {'text': 'Привет! Объясни, пожалуйста.', 'style': 'friendly',
                  'reason': 'Подходит для личной просьбы.', 'edits': ['Упрощена пунктуация.']}
        self.send_json({'message': {'role': 'assistant', 'content': json.dumps(result, ensure_ascii=False)}, 'done': True})

    def log_message(self, *_args):
        pass

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', type=int, default=11435)
    args = parser.parse_args()
    print(f'Mock service listening on 127.0.0.1:{args.port}', flush=True)
    try:
        ThreadingHTTPServer(('127.0.0.1', args.port), Handler).serve_forever()
    except KeyboardInterrupt:
        pass
