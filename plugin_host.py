#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-only
"""Optional compatibility process for user-installed Python search plugins.
No plugins are distributed here. This is not a sandbox: only run trusted code.
Output is newline-delimited JSON; log messages stay on stderr.
"""
import contextlib, importlib.util, json, os, pathlib, re, sys, tempfile, types
import urllib.request, urllib.parse, urllib.error, html, ssl, gzip, io, time, socket

MAX = 8 * 1024 * 1024
OUT = sys.stdout
COUNT = 0
LAST_NETWORK_FAILURE = None

def classify_error(exc):
    if isinstance(exc, urllib.error.HTTPError):
        if exc.code == 403:
            return "forbidden", "HTTP 403 — access denied by provider"
        if exc.code == 429:
            return "rate_limit", "HTTP 429 — provider rate limit"
        if exc.code in (408, 500, 502, 503, 504):
            return "temporary", f"HTTP {exc.code} — temporary provider failure"
        return "http", f"HTTP {exc.code} — provider request failed"
    reason = exc.reason if isinstance(exc, urllib.error.URLError) else exc
    if isinstance(reason, ssl.SSLError):
        return "tls", "TLS verification or handshake failed"
    if isinstance(reason, (TimeoutError, socket.timeout)):
        return "timeout", "Provider response timed out"
    if isinstance(reason, socket.gaierror):
        return "dns", "Provider hostname could not be resolved"
    if isinstance(reason, (ConnectionError, urllib.error.URLError)):
        return "connection", "Provider connection failed"
    if isinstance(exc, ValueError):
        return "invalid", "Invalid provider response or parameters"
    return "plugin", f"Provider raised {type(exc).__name__}"

def read_response(req, context):
    global LAST_NETWORK_FAILURE
    # Only idempotent GETs are retried; do not retry 403, 429, or TLS failures.
    for attempt in range(2):
        try:
            with urllib.request.urlopen(req, timeout=(12 if attempt == 0 else 18), context=context) as response:
                data = response.read(MAX + 1)
                if len(data) > MAX:
                    raise ValueError("Provider response too large")
                return data, response.headers
        except (urllib.error.URLError, TimeoutError, ConnectionError, ValueError, ssl.SSLError) as exc:
            code, message = classify_error(exc)
            if isinstance(exc, urllib.error.HTTPError):
                exc.close()
            if attempt == 0 and req.get_method() == "GET" and code in ("timeout", "temporary", "connection"):
                time.sleep(0.65)
                continue
            LAST_NETWORK_FAILURE = (code, message)
            raise

def report_failure(code, message):
    print("DARKELF_PROVIDER_STATUS " + json.dumps({"code":code,"message":message}), file=sys.stderr)

def emit(row):
    global COUNT
    if COUNT >= 1000 or not isinstance(row, dict):
        return
    result = {k: str(row.get(k, ""))[:8192] for k in
              ("name", "link", "size", "seeds", "leech", "desc_link", "engine_url")}
    if result["name"] and result["link"]:
        OUT.write(json.dumps(result, ensure_ascii=False) + "\n")
        OUT.flush()
        COUNT += 1

def provider_tls_context():
    ctx = ssl.create_default_context()
    if ctx.minimum_version < ssl.TLSVersion.TLSv1_2:
        ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.set_ciphers("ECDHE+AESGCM:ECDHE+CHACHA20")
    return ctx

def retrieve_url(url, custom_headers=None, request_data=None, ssl_context=None,
                 unescape_html_entities=True):
    if urllib.parse.urlsplit(url).scheme not in ("http", "https"):
        raise ValueError("Unsupported URL scheme")
    headers = {"User-Agent": "DarkelfBitTorrent/0.1", "Accept-Encoding": "identity"}
    headers.update(custom_headers or {})
    if isinstance(request_data, dict):
        request_data = urllib.parse.urlencode(request_data).encode()
    elif isinstance(request_data, str):
        request_data = request_data.encode()
    req = urllib.request.Request(url, data=request_data, headers=headers)
    # Retain verified TLS; never silently downgrade to an unverified context.
    context = ssl_context or provider_tls_context()
    if context.verify_mode != ssl.CERT_REQUIRED or not context.check_hostname:
        raise ValueError("TLS verification must remain enabled")
    data, response_headers = read_response(req, context)
    if response_headers.get("Content-Encoding", "").lower() == "gzip":
        with gzip.GzipFile(fileobj=io.BytesIO(data)) as stream:
            data = stream.read(MAX + 1)
        if len(data) > MAX:
            raise ValueError("Provider response too large")
    result = data.decode(response_headers.get_content_charset() or "utf-8", errors="replace")
    return html.unescape(result) if unescape_html_entities else result

def download_file(url, referer=None, ssl_context=None):
    if urllib.parse.urlsplit(url).scheme not in ("http", "https"):
        raise ValueError("Unsupported URL")
    headers = {"User-Agent": "DarkelfBitTorrent/0.1"}
    if referer:
        headers["Referer"] = referer
    context = ssl_context or provider_tls_context()
    if context.verify_mode != ssl.CERT_REQUIRED or not context.check_hostname:
        raise ValueError("TLS verification must remain enabled")
    data, _ = read_response(urllib.request.Request(url, headers=headers), context)
    with tempfile.NamedTemporaryFile(suffix=".torrent", delete=False) as f:
        f.write(data)
        return f.name + " " + url

def anySizeToBytes(value):
    s = str(value).strip().replace(",", "")
    m = re.fullmatch(r"([0-9.]+)\s*([kmgtpe]?i?b)?", s, re.I)
    if not m:
        return -1
    unit = (m.group(2) or "b").lower()
    powers = {"b":0,"kb":1,"kib":1,"mb":2,"mib":2,"gb":3,"gib":3,"tb":4,"tib":4,"pb":5,"pib":5,"eb":6,"eib":6}
    try: return int(float(m.group(1)) * 1024 ** powers[unit])
    except (KeyError, ValueError, OverflowError): return -1

def main():
    if len(sys.argv) != 4:
        raise ValueError("usage: plugin_host.py PLUGIN QUERY CATEGORY")
    path = pathlib.Path(sys.argv[1]).resolve()
    if path.suffix != ".py" or not path.is_file() or "jackett" in path.stem.lower():
        raise ValueError("Unsupported provider")
    helpers = types.ModuleType("helpers")
    helpers.retrieve_url = retrieve_url
    helpers._getBrowserUserAgent = lambda: "DarkelfBitTorrent/0.1"
    def enable_socks_proxy(enabled):
        if enabled:
            raise ValueError("SOCKS proxy is not implemented by this host")
    helpers.enable_socks_proxy = enable_socks_proxy
    helpers.download_file = download_file
    helpers.anySizeToBytes = anySizeToBytes
    helpers.htmlentitydecode = html.unescape
    helpers.unescape = html.unescape
    printer = types.ModuleType("novaprinter")
    printer.prettyPrinter = emit
    printer.anySizeToBytes = anySizeToBytes
    sys.modules["helpers"] = helpers
    sys.modules["novaprinter"] = printer
    sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location(path.stem, path)
    with contextlib.redirect_stdout(sys.stderr):
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        cls = getattr(module, path.stem, None)
        if not isinstance(cls, type):
            raise ValueError("Provider class not found")
        engine = cls()
        engine.search(urllib.parse.quote(sys.argv[2]), sys.argv[3])
    if not COUNT and LAST_NETWORK_FAILURE:
        report_failure(*LAST_NETWORK_FAILURE)
        return 1
    return 0
if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as e:
        # Structured diagnostics do not disclose request URLs, cookies or credentials.
        report_failure(*classify_error(e))
        sys.exit(1)
