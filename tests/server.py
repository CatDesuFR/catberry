# A server for the download tests: server.py <folder>. Prints its port. cut.bin ends in the
# middle the first time; slow.bin never ends.
import http.server, os, sys, time
os.chdir(sys.argv[1])
cut = [False]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        name = self.path.strip("/")
        file = "big.bin" if name in ("cut.bin", "slow.bin") else name
        if not os.path.isfile(file): return self.send_error(404)
        data, start = open(file, "rb").read(), 0
        want = self.headers.get("Range", "")
        if want.startswith("bytes="): start = int(want[6:].split("-")[0])
        self.send_response(206 if start else 200)
        if start: self.send_header("Content-Range", f"bytes {start}-{len(data)-1}/{len(data)}")
        self.send_header("Content-Length", str(len(data) - start)); self.end_headers()
        part = data[start:]
        try:
            if name == "slow.bin":
                self.wfile.write(part[:1000]); self.wfile.flush(); time.sleep(20); return
            if name == "cut.bin" and not cut[0]:
                cut[0] = True; self.wfile.write(part[:len(part)//2]); self.wfile.flush(); self.connection.close(); return
            self.wfile.write(part)
        except OSError: pass
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
print(s.server_address[1], flush=True)
s.serve_forever()
