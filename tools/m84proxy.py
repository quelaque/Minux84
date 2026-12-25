#!/usr/bin/env python3
"""m84proxy - the helper that lets Minux84's web app read today's web.

A 1984 Macintosh has no network and cannot do the encryption (TLS) that
web sites need. This program runs on a modern computer joined to the Mac's
modem port by a serial cable. It fetches pages (https too), turns them
into plain text for the Mac's screen and sends them down the cable.

    python3 m84proxy.py --port /dev/ttyUSB0      a real Mac (pip install pyserial)
    python3 m84proxy.py --listen 2323            an emulator whose serial port is a TCP socket
    python3 m84proxy.py --stdio                  tests (tools/emutest.py --modem)
    --home URL_OR_FILE   the first page (default: a page about this helper)
    --baud 19200         must match the Mac (the web app uses 19200)

Protocol (lines end with \\n):
    Mac:    G <address or search words>   go there
            L <n>                         follow the n-th link of the page
            B                             back
            R                             load again
    helper: "." at once and each second while it fetches, then
            M84 <length> <address>        then the page in blocks of 256
                                          bytes; the Mac sends "+" before
                                          each block (flow control, as it
                                          polls the port with interrupts off)
A page is lines of at most 60 characters; a link is \\x01text\\x02, and
the links are numbered in the order they appear."""
import argparse, html, html.parser, re, socket, sys, threading, unicodedata, urllib.parse, urllib.request

WIDTH, MAXPAGE, BLOCK = 60, 8000, 256
LS, LE = "\x01", "\x02"
HOME = """<title>Minux84 Web</title><h1>Minux84 Web</h1>
<p>This page comes from m84proxy, the helper program on the computer at the
other end of the cable. It fetches web pages and sends them to the Mac as text.</p>
<p>Choose Open Location in the File menu and type an address, or a few words to
search for. Click an underlined link to follow it.</p>
<ul><li><a href="https://en.wikipedia.org/wiki/Macintosh_128K">Macintosh 128K on Wikipedia</a></li>
<li><a href="https://lite.duckduckgo.com/lite/?q=vintage+macintosh">Search: vintage macintosh</a></li>
<li><a href="https://text.npr.org/">NPR news, text only</a></li>
<li><a href="https://github.com/quelaque/Minux84">Minux84 on GitHub</a></li></ul>"""

def ascii(s):
    """The Mac's font has ASCII only."""
    s = s.replace("\u2019", "'").replace("\u2018", "'").replace("\u201c", '"').replace("\u201d", '"')
    s = s.replace("\u2013", "-").replace("\u2014", "--").replace("\u2026", "...").replace("\u00a0", " ").replace("\u0131", "i")
    return unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()

class Text(html.parser.HTMLParser):
    """HTML to paragraphs of words; links become \\x01..\\x02 and are kept in order."""
    BLOCK = {"p", "div", "br", "li", "tr", "h1", "h2", "h3", "h4", "h5", "h6", "pre", "blockquote",
             "section", "article", "header", "footer", "nav", "ul", "ol", "table", "hr", "dt", "dd", "form"}
    def __init__(self, base):
        super().__init__(convert_charrefs=True)
        self.base, self.out, self.links, self.title = base, [], [], ""
        self.skip = 0; self.intitle = False; self.inlink = False; self.heading = False; self.pre = 0
    def brk(self, blank=False):
        if self.out and self.out[-1] != "\n": self.out.append("\n")
        if blank and len(self.out) > 1 and self.out[-2] != "\n": self.out.append("\n")
    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag in ("script", "style", "noscript", "svg", "template", "head") and tag != "head": self.skip += 1
        if tag == "title": self.intitle = True
        if tag in self.BLOCK: self.brk(tag in ("p", "h1", "h2", "h3", "ul", "ol", "table", "blockquote", "pre"))
        if tag == "li": self.out.append("* ")
        if tag in ("h1", "h2", "h3"): self.heading = True
        if tag == "pre": self.pre += 1
        if tag == "img" and a.get("alt"): self.out.append("[" + a["alt"] + "] ")
        if tag == "a" and a.get("href") and not a["href"].startswith(("javascript:", "#", "mailto:")) and not self.skip:
            self.links.append(urllib.parse.urljoin(self.base, a["href"])); self.out.append(LS); self.inlink = True
        if tag == "input" and a.get("type", "text") in ("text", "search"): self.out.append("[____] ")
    def handle_endtag(self, tag):
        if tag in ("script", "style", "noscript", "svg", "template") and self.skip: self.skip -= 1
        if tag == "title": self.intitle = False
        if tag == "a" and self.inlink:
            if self.out and self.out[-1] == LS: self.out.append("link")
            self.out.append(LE); self.inlink = False
        if tag in ("h1", "h2", "h3"): self.heading = False
        if tag == "pre" and self.pre: self.pre -= 1
        if tag in self.BLOCK: self.brk(tag in ("p", "h1", "h2", "h3", "ul", "ol", "table", "pre"))
    def handle_data(self, data):
        if self.intitle: self.title += data; return
        if self.skip: return
        if not self.pre: data = re.sub(r"\s+", " ", data)
        if self.heading: data = data.upper()
        self.out.append(data)

def wrap(text, width=WIDTH):
    """Wrap at words; link marks take no room."""
    lines = []
    for para in text.split("\n"):
        para = para.lstrip(" "); line, n = "", 0
        for word in re.split(r"(?<= )", para):
            w = len(word.replace(LS, "").replace(LE, ""))
            if n + w > width and n:
                lines.append(line.rstrip(" ")); line, n = "", 0
                if word.strip(" ") == "": continue
            while w > width:                                 # a word longer than a line
                lines.append(word[:width]); word = word[width:]; w = len(word)
            line += word; n += w
        lines.append(line.rstrip(" "))
    out = []                                                  # no runs of blank lines
    for l in lines:
        if l.strip(" ") == "" and (not out or out[-1] == ""): continue
        out.append(l if l.strip(" ") else "")
    return out

class Browser:
    def __init__(self, home):
        self.home, self.history, self.links = home, [], []
    def fetch(self, url):
        if url == "about:home": return HOME, "text/html"
        if url.startswith("file:") or not re.match(r"^[a-z]+:", url):
            path = urllib.parse.urlparse(url).path if url.startswith("file:") else url
            return open(path, encoding="utf-8", errors="replace").read(), "text/html"
        req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (compatible; m84proxy/0.4; text)"})
        with urllib.request.urlopen(req, timeout=20) as r:
            ctype = r.headers.get("Content-Type", "text/html"); data = r.read(400000)
            cs = r.headers.get_content_charset() or "utf-8"
        return data.decode(cs, errors="replace"), ctype
    def render(self, url):
        try:
            body, ctype = self.fetch(url)
        except Exception as e:
            self.links = []
            return ["COULD NOT LOAD THE PAGE", ""] + wrap(ascii(url)) + [""] + wrap(ascii(str(e))[:240])
        if "html" not in ctype:
            self.links = []
            return [ascii(url), ""] + (wrap(ascii(body)) if ctype.startswith("text") else ["(not a page of text: %s)" % ctype])
        p = Text(url); p.feed(body)
        self.links = p.links
        title = ascii(html.unescape(p.title)).strip() or url
        return [title[:WIDTH], "=" * min(WIDTH, len(title))] + wrap(ascii("".join(p.out)).strip())
    def go(self, url):
        self.history.append(url)
        return url, self.render(url)
    def command(self, line):
        line = line.strip()
        if line.startswith("G "):
            q = line[2:].strip()
            if q and not re.match(r"^[a-z]+:", q) and "." in q and " " not in q and "/" not in q[:1]:
                q = "https://" + q
            elif q and " " in q or (q and "." not in q and not q.startswith("about:")):
                q = "https://lite.duckduckgo.com/lite/?q=" + urllib.parse.quote_plus(q)
            return self.go(q or self.home)
        if line.startswith("L "):
            try: return self.go(self.links[int(line[2:]) - 1])
            except (ValueError, IndexError): pass
        if line == "B" and len(self.history) > 1:
            self.history.pop(); u = self.history[-1]; return u, self.render(u)
        u = self.history[-1] if self.history else self.home
        if not self.history: self.history.append(u)
        return u, self.render(u)

def page_bytes(url, lines):
    body = "\n".join(lines).encode("ascii", "replace")
    if len(body) > MAXPAGE:
        body = body[:MAXPAGE - 40].rsplit(b"\n", 1)[0] + b"\n\n(the rest of the page did not fit)"
    return b"M84 %d %s\n" % (len(body), ascii(url)[:60].encode()), body

def serve(read, write, home, log):
    b = Browser(home); buf = b""
    while True:
        c = read(1)
        if not c: return
        if c in (b"\r", b"\n"):
            line, buf = buf.decode("ascii", "replace"), b""
            if not line.strip() or line.strip() == "+": continue
            write(b".")                                  # "working on it", then once a second
            done, res = threading.Event(), []
            t = threading.Thread(target=lambda: (res.append(b.command(line)), done.set()), daemon=True); t.start()
            while not done.wait(1.0): write(b".")
            url, lines = res[0]
            head, body = page_bytes(url, lines)
            log("%s -> %s (%d bytes)" % (line, url, len(body)))
            write(head)
            for k in range(0, len(body), BLOCK):            # wait for "+" before each block
                while True:
                    c = read(1)
                    if not c: return
                    if c == b"+": break
                write(body[k:k + BLOCK])
        elif c != b"+":
            buf += c

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port"); ap.add_argument("--baud", type=int, default=19200)
    ap.add_argument("--listen", type=int); ap.add_argument("--stdio", action="store_true")
    ap.add_argument("--home", default="about:home")
    a = ap.parse_args()
    log = lambda m: print(m, file=sys.stderr, flush=True)
    if a.stdio:
        i, o = sys.stdin.buffer, sys.stdout.buffer
        serve(lambda n: i.read(n), lambda d: (o.write(d), o.flush()), a.home, log)
    elif a.listen:
        s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("", a.listen)); s.listen(1)
        log("waiting for the emulator on port %d" % a.listen)
        while True:
            c, _ = s.accept(); log("connected")
            serve(lambda n: c.recv(n), c.sendall, a.home, log); c.close()
    elif a.port:
        import serial
        p = serial.Serial(a.port, a.baud, timeout=None)
        log("listening on %s at %d baud" % (a.port, a.baud))
        serve(p.read, p.write, a.home, log)
    else:
        ap.error("give --port, --listen or --stdio")

if __name__ == "__main__":
    main()
