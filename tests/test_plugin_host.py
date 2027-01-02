# SPDX-License-Identifier: LGPL-3.0-only
import pathlib, subprocess, tempfile, json, sys
host = pathlib.Path(__file__).resolve().parents[1]/"plugin_host.py"
with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d)/"sample.py"
    p.write_text("from novaprinter import prettyPrinter, anySizeToBytes\nclass sample:\n def search(self, query, category):\n  assert anySizeToBytes('1 MiB') == 1048576\n  prettyPrinter({'name': 'Sample '+query, 'link':'magnet:?xt=urn:btih:'+'a'*40, 'size':'42'})\n")
    result=subprocess.run([sys.executable,str(host),str(p),"sample file","all"],capture_output=True,text=True,check=True)
    assert json.loads(result.stdout)["name"]=="Sample sample%20file"
    p.rename(pathlib.Path(d)/"jackett.py")
    assert subprocess.run([sys.executable,str(host),str(pathlib.Path(d)/"jackett.py"),"sample","all"],capture_output=True).returncode!=0
print("Plugin bridge fixture passed")

# Retry and failure classification fixtures. No external network calls.
import importlib.util, urllib.error, urllib.request, ssl, socket
from unittest.mock import patch, MagicMock
spec=importlib.util.spec_from_file_location("darkelf_host_test",host)
mod=importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
req=urllib.request.Request("https://example.invalid/fixture")
context=ssl.create_default_context()
response=MagicMock()
response.__enter__.return_value=response
response.read.return_value=b"fixture"
response.headers={}
with patch.object(mod.time,"sleep"), patch.object(mod.urllib.request,"urlopen",side_effect=[TimeoutError(),response]) as perform:
    assert mod.read_response(req,context)[0]==b"fixture"
    assert perform.call_count==2
for code in (403,429):
    error=urllib.error.HTTPError(req.full_url,code,"Denied",{},None)
    with patch.object(mod.urllib.request,"urlopen",side_effect=error) as perform:
        try: mod.read_response(req,context)
        except urllib.error.HTTPError: pass
        else: raise AssertionError("Expected HTTP failure")
        assert perform.call_count==1
        assert mod.classify_error(error)[0]==("forbidden" if code==403 else "rate_limit")
assert mod.classify_error(urllib.error.URLError(socket.gaierror()))[0]=="dns"
assert mod.classify_error(ssl.SSLError("test"))[0]=="tls"
# POST must never be replayed.
post=urllib.request.Request(req.full_url,data=b"x")
with patch.object(mod.urllib.request,"urlopen",side_effect=TimeoutError()) as perform:
    try: mod.read_response(post,context)
    except TimeoutError: pass
    else: raise AssertionError("Expected timeout")
    assert perform.call_count==1
print("Provider retry and cooldown classification fixtures passed")


# Verify default provider HTTPS security configuration.
import ssl

ctx = mod.provider_tls_context()

assert ctx.check_hostname
assert ctx.verify_mode == ssl.CERT_REQUIRED
assert ctx.minimum_version >= ssl.TLSVersion.TLSv1_2

assert all(
    c["protocol"] == "TLSv1.3"
    or c["name"].startswith("ECDHE-")
    for c in ctx.get_ciphers()
)

print("Default provider TLS security tests passed")
