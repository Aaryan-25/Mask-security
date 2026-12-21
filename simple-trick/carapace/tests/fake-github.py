# fake-github.py: a pretend GitHub for tests. Serves files from a folder like a repo's contents:
#   GET  /repos/OWNER/NAME/contents/PATH   -> the file (needs the token)
#   PUT  /repos/OWNER/NAME/contents/PATH   -> {"content": base64} saved there, answers 201
# Usage: python3 fake-github.py FOLDER PORTFILE TOKEN
# How it fits: tests/test.sh starts this in the background, then points carapace at it (through its own
# carapace.conf), so tasks and reports can be tested without the internet or the real GitHub.
# It only knows the two things Carapace uses: get a file, put a file.
import base64, json, os, sys
from http.server import BaseHTTPRequestHandler, HTTPServer

# The three things test.sh passes in: the folder acting as the repo, a file to write the port number into,
# and the token it accepts.
folder, portfile, token = sys.argv[1], sys.argv[2], sys.argv[3]

# Repo: decides the answer to each web request.
class Repo(BaseHTTPRequestHandler):
    # where: turn the web address into a file path. Everything after "/contents/" is the path inside FOLDER.
    # If there's no "/contents/" in the address, None (= not a file).
    def where(self):
        part = self.path.split("/contents/", 1)
        return os.path.join(folder, part[1]) if len(part) == 2 else None
    # allowed: if the request doesn't carry exactly "Bearer TOKEN", answer 401 (not allowed), like GitHub.
    # This is what lets test.sh check the "wrong token" case.
    def allowed(self):
        if self.headers.get("Authorization") != "Bearer " + token:
            self.send_response(401); self.end_headers(); return False
        return True
    # GET = download. Logic: no token -> 401; no such file -> 404; else 200 and the file's bytes.
    def do_GET(self):
        if not self.allowed(): return
        path = self.where()
        if not path or not os.path.isfile(path):
            self.send_response(404); self.end_headers(); return
        data = open(path, "rb").read()
        self.send_response(200); self.end_headers(); self.wfile.write(data)
    # PUT = upload. Reads the JSON body, decodes the base64 "content", saves it (making folders as needed),
    # and answers 201 (created). Unlike real GitHub, it happily overwrites a file that already exists.
    def do_PUT(self):
        if not self.allowed(): return
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        path = self.where()
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "wb").write(base64.b64decode(body["content"]))
        self.send_response(201); self.end_headers()
    # log_message: silenced, so the test output stays clean.
    def log_message(self, *a): pass

# Port 0 = "any free port". The chosen port is written to PORTFILE so test.sh knows where to connect.
# Then it answers requests forever, until test.sh kills it.
server = HTTPServer(("127.0.0.1", 0), Repo)
open(portfile, "w").write(str(server.server_port))
server.serve_forever()
