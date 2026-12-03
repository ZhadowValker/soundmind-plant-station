"""Connect Claude Desktop (chat) to your plant station on your home Wi-Fi.

Claude Desktop starts local MCP servers as programs that talk over stdin/stdout. This bridge is
that program: it passes each message to the plant station's MCP link and the answer back.
No extra packages; Python 3.8 or newer.

The MCP link comes from the app (Settings, AI assistant (MCP), Get MCP link). Give it either as
the first argument or in the PLANT_MCP_URL environment variable:

    python mcp_bridge.py http://plantstation.local/mcp/<token>
    python mcp_bridge.py https://plantstation.local/mcp/<token> C:\path\to\plantstation-ca.pem

For https:// the station's CA certificate (/ca.pem on the station) is needed, as the second
argument or in the PLANT_MCP_CA environment variable.

Claude Desktop config (Settings > Developer > Edit Config), see README "Claude Desktop (chat)".
"""
import json
import os
import sys
import urllib.error
import urllib.request

URL = (sys.argv[1] if len(sys.argv) > 1 else os.environ.get("PLANT_MCP_URL", "")).strip()
# For an https:// link: the station's CA certificate (download /ca.pem from the station)
CA = (sys.argv[2] if len(sys.argv) > 2 else os.environ.get("PLANT_MCP_CA", "")).strip()
stdin = sys.stdin.buffer
stdout = sys.stdout.buffer
CTX = None
if URL.startswith("https://"):
    import ssl
    CTX = ssl.create_default_context(cafile=CA) if CA else ssl.create_default_context()


def log(msg):
    sys.stderr.write("plantstation bridge: " + msg + "\n")
    sys.stderr.flush()


def write(obj):
    stdout.write(json.dumps(obj, separators=(",", ":"), ensure_ascii=False).encode("utf-8") + b"\n")
    stdout.flush()


def error_for(msg, text):
    if isinstance(msg, dict) and msg.get("id") is not None and "method" in msg:
        write({"jsonrpc": "2.0", "id": msg["id"], "error": {"code": -32000, "message": text}})


def main():
    if not URL.startswith("http"):
        log("no MCP link. Pass it as the first argument or set PLANT_MCP_URL (get it in the plant station app).")
    for raw in stdin:
        line = raw.decode("utf-8", "replace").strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            log("ignored a line that isn't JSON")
            continue
        if not URL.startswith("http"):
            error_for(msg, "The plant station bridge has no MCP link. Set PLANT_MCP_URL to the link from the app.")
            continue
        req = urllib.request.Request(URL, data=line.encode("utf-8"), method="POST", headers={
            "Content-Type": "application/json", "Accept": "application/json, text/event-stream"})
        try:
            with urllib.request.urlopen(req, timeout=40, context=CTX) as r:
                body = r.read().decode("utf-8", "replace").strip()
        except urllib.error.HTTPError as e:
            body = e.read().decode("utf-8", "replace").strip()
            if not body:
                error_for(msg, "The plant station answered HTTP %d." % e.code)
                continue
        except Exception as e:  # not reachable: off, other network, wrong address, or certificate not trusted
            if "CERTIFICATE_VERIFY_FAILED" in str(e):
                error_for(msg, "The plant station's certificate isn't trusted. Download /ca.pem from the station "
                               "and pass it as the second argument or set PLANT_MCP_CA to it.")
            else:
                error_for(msg, "Can't reach the plant station (%s). Is it on and on the same Wi-Fi?" % e)
            continue
        if not body:
            continue  # notification: nothing to send back
        try:
            write(json.loads(body))  # one line per message, as stdio requires
        except ValueError:
            error_for(msg, "The plant station sent an answer that isn't JSON.")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
