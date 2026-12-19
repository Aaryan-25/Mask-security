# fake-github.py: a pretend GitHub for tests. Serves files from a folder like a repo's contents:
#   GET  /repos/OWNER/NAME/contents/PATH   -> the file (needs the token)
#   PUT  /repos/OWNER/NAME/contents/PATH   -> {"content": base64} saved there, answers 201
# Usage: python3 fake-github.py FOLDER PORTFILE TOKEN
import base64, json, os, sys
from http.server import BaseHTTPRequestHandler, HTTPServer

folder, portfile, token = sys.argv[1], sys.argv[2], sys.argv[3]

class Repo(BaseHTTPRequestHandler):
    def where(self):
        part = self.path.split("/contents/", 1)
        return os.path.join(folder, part[1]) if len(part) == 2 else None
    def allowed(self):
        if self.headers.get("Authorization") != "Bearer " + token:
            self.send_response(401); self.end_headers(); return False
        return True
    def do_GET(self):
        if not self.allowed(): return
        path = self.where()
        if not path or not os.path.isfile(path):
            self.send_response(404); self.end_headers(); return
        data = open(path, "rb").read()
        self.send_response(200); self.end_headers(); self.wfile.write(data)
    def do_PUT(self):
        if not self.allowed(): return
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        path = self.where()
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(base64.b64decode(body["content"]))
        self.send_response(201); self.end_headers()
    def log_message(self, *a): pass

server = HTTPServer(("127.0.0.1", 0), Repo)
open(portfile, "w").write(str(server.server_port))
server.serve_forever()
