"""A small HTTPS GET for the countdown's fetchers (parks/waits.py, weather/fetch.py, ships/fetch.py), in
place of urllib.request: on the board, importing urllib.request takes about 5 s of a 600 MHz CPU and
several MB more than ssl and socket alone (it pulls in email, http.client, tempfile...), and each fetch
runs while the countdown is drawing in a board with 25 MB of RAM. ssl and socket are imported only when
something is fetched, so a fetcher with nothing due costs just Python's start.

The fetchers are run by the runtime's screens.sh. It can also be told how soon to run one again: a
fetcher calls next_run(seconds), which writes it to the file in FETCH_NEXT (screens.sh sets that);
without it, the type's "every" (screens.py) applies.
"""
import os

CA_FILE = "/etc/ssl/certs/ca-certificates.crt"           # Buildroot's ca-certificates
_context = None
UNRESERVED = frozenset(b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~")


def quote(text):
    return "".join(chr(b) if b in UNRESERVED else "%%%02X" % b for b in str(text).encode())


def query(params):
    """A dict as a URL query string (what urllib.parse.urlencode makes, for plain values)."""
    return "&".join("%s=%s" % (quote(k), quote(v)) for k, v in params.items())


def get(url, headers=None, timeout=30, redirects=3):
    """GET url (https:// or http://) and return the body, as bytes. Raises OSError when it can't (no
    network, a TLS problem, a timeout, an HTTP status of 400 or more), as urllib's errors are."""
    import socket, ssl, zlib
    global _context
    scheme, _, rest = url.partition("://")
    host, slash, path = rest.partition("/")
    path = slash + path or "/"
    secure = scheme == "https"
    port = 443 if secure else 80
    if ":" in host: host, port = host.rsplit(":", 1); port = int(port)
    sock = socket.create_connection((host, port), timeout)
    try:
        if secure:
            if _context is None:
                _context = ssl.create_default_context(cafile=CA_FILE if os.path.exists(CA_FILE) else None)
            sock = _context.wrap_socket(sock, server_hostname=host)
        lines = ["GET %s HTTP/1.1" % path, "Host: %s" % host, "Connection: close", "Accept-Encoding: gzip"]
        lines += ["%s: %s" % kv for kv in (headers or {}).items()]
        sock.sendall(("\r\n".join(lines) + "\r\n\r\n").encode())
        f = sock.makefile("rb")
        status_line = f.readline().decode("latin-1").split(None, 2)
        if len(status_line) < 2 or not status_line[1].isdigit(): raise OSError("%s: not an HTTP reply" % host)
        status = int(status_line[1])
        head = {}
        while True:
            line = f.readline()
            if line in (b"\r\n", b"\n", b""): break
            k, _, v = line.decode("latin-1").partition(":")
            head[k.strip().lower()] = v.strip()
        if head.get("transfer-encoding", "").lower() == "chunked":
            parts = []
            while True:
                size = int(f.readline().split(b";")[0].strip() or b"0", 16)
                if not size: break
                parts.append(f.read(size)); f.readline()
            body = b"".join(parts)
        elif "content-length" in head:
            body = f.read(int(head["content-length"]))
        else:
            body = f.read()
    finally:
        sock.close()
    if status in (301, 302, 303, 307, 308) and head.get("location") and redirects:
        loc = head["location"]
        if loc.startswith("/"): loc = "%s://%s%s" % (scheme, rest.partition("/")[0], loc)
        return get(loc, headers, timeout, redirects - 1)
    if status >= 400: raise OSError("HTTP %d from %s" % (status, host))
    if head.get("content-encoding", "").lower() == "gzip":
        try: body = zlib.decompress(body, 47)
        except zlib.error as e: raise OSError("%s: bad gzip: %s" % (host, e))
    return body


def next_run(seconds):
    """Tell screens.sh to run this fetcher again in this many seconds (instead of its type's "every")."""
    path = os.environ.get("FETCH_NEXT")
    if not path: return
    try:
        with open(path, "w") as f: f.write("%d\n" % max(60, int(seconds)))
    except OSError: pass
