# python3 firmware/serve-site.py  serves site/ without caching, so a reload always shows the latest code
import functools, http.server, os

class Fresh(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

site = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'site')
handler = functools.partial(Fresh, directory=site)
http.server.ThreadingHTTPServer(('127.0.0.1', int(os.environ.get('PORT', 4751))), handler).serve_forever()
