"""Local browser smoke test using independent temporary profiles."""
import http.server, json, os, pathlib, re, subprocess, tempfile, threading, base64
base=pathlib.Path(__file__).resolve().parents[1]
public=base/'public'
edge=pathlib.Path(os.environ.get('ProgramFiles(x86)',r'C:\Program Files (x86)'))/'Microsoft/Edge/Application/msedge.exe'
assert edge.is_file(), f'Edge not found: {edge}'
data=json.loads((public/'updates.json').read_bytes())
modified=dict(data)
modified['signature']=('A' if data['signature'][0]!='A' else 'B')+data['signature'][1:]
tampered=json.dumps(modified).encode()
class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self,*args,**kw): super().__init__(*args,directory=str(public),**kw)
    def guess_type(self,path):
        if path.endswith('.mjs'): return 'text/javascript'
        return super().guess_type(path)
    def end_headers(self):
        self.send_header('Cache-Control','no-cache, max-age=0, must-revalidate')
        self.send_header('Content-Security-Policy',"default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'none'; form-action 'none'")
        self.send_header('X-Content-Type-Options','nosniff')
        return super().end_headers()
    def do_GET(self):
        if self.path=='/updates.json' and self.server.invalid:
            self.send_response(200);self.send_header('Content-Type','application/json');self.send_header('Content-Length',str(len(tampered)));self.end_headers();self.wfile.write(tampered)
        else: super().do_GET()
    def log_message(self,*args): pass
def render(url,flags,profile):
    cmd=[str(edge),'--headless','--disable-gpu','--no-first-run','--disable-background-networking','--disable-default-apps','--disable-extensions','--no-proxy-server','--user-data-dir='+str(profile),'--virtual-time-budget=7000']+flags+[url]
    result=subprocess.run(cmd,capture_output=True,timeout=36)
    if result.returncode: raise RuntimeError(f'Edge returned {result.returncode}: '+result.stderr.decode('utf-8','replace')[-1000:])
    return result.stdout.decode('utf-8','replace')
server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler);server.invalid=False
threading.Thread(target=server.serve_forever,daemon=True).start()
url=f'http://127.0.0.1:{server.server_port}'
proof=base/'proof';proof.mkdir(exist_ok=True)
try:
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        d=pathlib.Path(d)
        valid=render(url+'/#descargas',['--window-size=1440,1000','--dump-dom'],d/'valid')
        (proof/'verified-dom.html').write_text(valid,encoding='utf-8')
        assert 'data-state="verified"' in valid and 'data-verified-download' in valid, valid[-7500:]
        assert len(re.findall(r'data-verified-download=',valid))>3
        if json.loads(base64.b64decode(data['payload']))['sequence']==1:
            assert '0.10.0 Fix 4' in valid and '1.0.8' in valid
        render(url+'/#descargas',['--window-size=1440,1000','--screenshot='+str(proof/'descargas-desktop.png')],d/'desktop')
        render(url+'/#descargas',['--window-size=420,1000','--screenshot='+str(proof/'descargas-mobile.png')],d/'mobile')
        server.invalid=True
        invalid=render(url+'/#descargas',['--window-size=1440,1000','--dump-dom'],d/'invalid')
        (proof/'invalid-dom.html').write_text(invalid,encoding='utf-8')
        assert 'data-state="error"' in invalid and 'data-verified-download' not in invalid, invalid[-7500:]
        render(url+'/#descargas',['--window-size=1440,1000','--screenshot='+str(proof/'catalogo-error.png')],d/'error')
finally: server.shutdown();server.server_close()
print('Browser: valid signature enabled links; tampered signature hid all package links; desktop/mobile/error screenshots captured.')
