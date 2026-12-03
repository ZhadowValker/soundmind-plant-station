"""End-to-end test of the plant station's MCP server. Never prints the password.
Usage: python mcp_test.py <base-url> <secrets.ini> [phase]
phase "main" (default) or "persist-check"."""
import base64, configparser, json, sys, time, urllib.request, urllib.error

BASE, SECRETS = sys.argv[1], sys.argv[2]
PHASE = sys.argv[3] if len(sys.argv) > 3 else "main"
cp = configparser.ConfigParser(); cp.read(SECRETS)
PW = cp["secrets"]["ota_pass"].strip()
results = []

def check(name, ok, detail=""):
    results.append(ok)
    print(("PASS " if ok else "FAIL ") + name + (" - " + detail if detail else ""))

def post(body, auth="bearer", raw=None):
    data = raw if raw is not None else json.dumps(body).encode()
    h = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
    if auth == "bearer": h["Authorization"] = "Bearer " + PW
    elif auth == "basic": h["Authorization"] = "Basic " + base64.b64encode(("admin:" + PW).encode()).decode()
    elif auth == "wrong": h["Authorization"] = "Bearer wrong-password"
    req = urllib.request.Request(BASE + "/mcp", data=data, headers=h, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=15) as r:
            txt = r.read().decode()
            return r.status, (json.loads(txt) if txt else None)
    except urllib.error.HTTPError as e:
        txt = e.read().decode()
        try: return e.code, json.loads(txt)
        except Exception: return e.code, txt

nid = [0]
def rpc(method, params=None, auth="bearer"):
    nid[0] += 1
    return post({"jsonrpc": "2.0", "id": nid[0], "method": method, "params": params or {}}, auth)

def tool(name, args=None):
    code, r = rpc("tools/call", {"name": name, "arguments": args or {}})
    res = r["result"]
    return res.get("isError", False), res["content"][0]["text"]

def get(path):
    with urllib.request.urlopen(BASE + path, timeout=15) as r:
        return json.loads(r.read().decode())

if PHASE == "v25":
    import re
    auth = {"Authorization": "Basic " + base64.b64encode(("admin:" + PW).encode()).decode()}
    def post_pw(old, new):
        req = urllib.request.Request(BASE + "/api/password", data=json.dumps({"old": old, "new": new}).encode(),
                                     headers={"Content-Type": "application/json"}, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=15) as r: return r.status
        except urllib.error.HTTPError as e: return e.code
    check("password: wrong current -> 403", post_pw("not-the-password", "whatever-123") == 403)
    check("password: too short -> 400", post_pw(PW, "short") == 400)
    check("password: the default is refused -> 400", post_pw(PW, "soundmind") == 400)
    if 8 <= len(PW) <= 32 and all(32 <= ord(c) <= 126 for c in PW):
        tmp = "Temp-pass-4821"
        check("password: change works", post_pw(PW, tmp) == 200)
        r = urllib.request.Request(BASE + "/mcp-token", headers={"Authorization": "Basic " + base64.b64encode(("admin:" + tmp).encode()).decode()})
        try:
            urllib.request.urlopen(r, timeout=10); check("new password logs in", True)
        except urllib.error.HTTPError as e: check("new password logs in", False, str(e.code))
        check("password: changed back", post_pw(tmp, PW) == 200)
    else:
        print("SKIP password round-trip (current password isn't 8-32 plain characters)")
    def keypage(key=None):
        req = urllib.request.Request(BASE + "/mcp-token", headers=auth, method="POST" if key is not None else "GET",
                                     data=("key=" + key).encode() if key is not None else None)
        if key is not None: req.add_header("Content-Type", "application/x-www-form-urlencoded")
        with urllib.request.urlopen(req, timeout=15) as r: return r.read().decode()
    html = keypage("AB")
    check("own key: too short is refused", "Use 8 to 32" in html)
    keypage("test-leaf-4821")
    def linkping(tok):
        req = urllib.request.Request(BASE + "/mcp/" + tok, data=b'{"jsonrpc":"2.0","id":1,"method":"ping"}',
                                     headers={"Content-Type": "application/json"}, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=10) as r: return r.status
        except urllib.error.HTTPError as e: return e.code
    check("own key: link works", linkping("test-leaf-4821") == 200)
    keypage("")   # back to a new random key
    check("own key: old key stops working", linkping("test-leaf-4821") == 404)
    with urllib.request.urlopen(BASE + "/api/data", timeout=10) as r: d = json.loads(r.read().decode())
    check("data has pass_default and heap", "pass_default" in d and d.get("heap", 0) > 0, f'pass_default={d["pass_default"]} heap={d["heap"]}')
    import time as _t
    with urllib.request.urlopen(BASE + "/api/control?clock=%d,-330" % int(_t.time()), timeout=10) as r: r.read()
    with urllib.request.urlopen(BASE + "/api/data", timeout=10) as r: d = json.loads(r.read().decode())
    check("clock from phone accepted, clock valid", d["clock"] is True)
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if all(results) else 1)

if PHASE == "new-token":
    import re
    def page(method):
        req = urllib.request.Request(BASE + "/mcp-token", data=b"" if method == "POST" else None, method=method,
                                     headers={"Authorization": "Basic " + base64.b64encode(("admin:" + PW).encode()).decode()})
        with urllib.request.urlopen(req, timeout=15) as r: return re.search(r'id=tok>([a-z0-9-]+)<', r.read().decode()).group(1)
    old = page("GET"); new = page("POST")
    def ping(tok):
        req = urllib.request.Request(BASE + "/mcp", data=b'{"jsonrpc":"2.0","id":1,"method":"ping"}',
                                     headers={"Content-Type": "application/json", "Authorization": "Bearer " + tok}, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=10) as r: return r.status
        except urllib.error.HTTPError as e: return e.code
    def link(tok):
        req = urllib.request.Request(BASE + "/mcp/" + tok, data=b'{"jsonrpc":"2.0","id":1,"method":"ping"}',
                                     headers={"Content-Type": "application/json"}, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=10) as r: return r.status
        except urllib.error.HTTPError as e: return e.code
    check("New link makes a different token", old != new)
    check("old token rejected", ping(old) == 401)
    check("old link rejected", link(old) == 404)
    check("new token accepted", ping(new) == 200)
    check("new link accepted", link(new) == 200)
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if all(results) else 1)

if PHASE == "persist-check":
    ids = [x["id"] for x in get("/api/recipes")]
    check("recipe survives a restart", "persist-test" in ids)
    err, txt = tool("delete_recipe", {"id": "persist-test"})
    check("delete persist-test", not err, txt)
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if all(results) else 1)

# --- auth ---
def token_page(method="GET"):
    req = urllib.request.Request(BASE + "/mcp-token", data=b"" if method == "POST" else None, method=method,
                                 headers={"Authorization": "Basic " + base64.b64encode(("admin:" + PW).encode()).decode()})
    with urllib.request.urlopen(req, timeout=15) as r:
        html = r.read().decode()
    import re
    m = re.search(r'id=tok>([a-z0-9-]+)<', html)
    return m.group(1) if m else None

try:
    urllib.request.urlopen(BASE + "/mcp-token", timeout=10)
    check("token page needs admin login", False)
except urllib.error.HTTPError as e:
    check("token page needs admin login", e.code == 401, str(e.code))
TOKEN = token_page()
check("token page shows a 24-char token", TOKEN is not None and len(TOKEN) == 24)
def rpc_tok(tok):
    req = urllib.request.Request(BASE + "/mcp", data=json.dumps({"jsonrpc": "2.0", "id": 1, "method": "ping"}).encode(),
                                 headers={"Content-Type": "application/json", "Authorization": "Bearer " + tok}, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=10) as r: return r.status
    except urllib.error.HTTPError as e: return e.code
check("generated token works", rpc_tok(TOKEN) == 200)
def link_call(path, method="POST", body=None):
    req = urllib.request.Request(BASE + path, method=method, headers={"Content-Type": "application/json"},
                                 data=json.dumps(body or {"jsonrpc": "2.0", "id": 5, "method": "tools/list"}).encode() if method == "POST" else None)
    try:
        with urllib.request.urlopen(req, timeout=15) as r: return r.status, json.loads(r.read().decode() or "null")
    except urllib.error.HTTPError as e: return e.code, None
code, r = link_call("/mcp/" + TOKEN)
check("MCP link works with no header", code == 200 and len(r["result"]["tools"]) == 12, str(code))
code, _ = link_call("/mcp/" + TOKEN + "/"); check("MCP link with trailing slash", code == 200, str(code))
code, _ = link_call("/mcp/abcdefghjkmnpqrstuvwxyz2"); check("wrong MCP link -> 404", code == 404, str(code))
code, _ = link_call("/mcp/" + TOKEN, method="GET"); check("GET on MCP link -> 405", code == 405, str(code))
code, _ = rpc("ping", auth=None);     check("no token -> 401", code == 401, str(code))
code, _ = rpc("ping", auth="wrong");  check("wrong token -> 401", code == 401, str(code))
code, r = rpc("ping", auth="basic");  check("basic auth works", code == 200 and r.get("result") == {}, str(code))

# --- handshake ---
code, r = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}})
res = r["result"]
check("initialize", code == 200 and res["protocolVersion"] == "2025-06-18" and "tools" in res["capabilities"],
      f'{res["serverInfo"]["name"]} {res["serverInfo"]["version"]}')
code, r = rpc("initialize", {"protocolVersion": "2025-03-26"})
check("older protocol echoed", r["result"]["protocolVersion"] == "2025-03-26")
code, r = post({"jsonrpc": "2.0", "method": "notifications/initialized"})
check("notification -> 202", code == 202, str(code))
code, r = rpc("tools/list")
tools = r["result"]["tools"]
names = [t["name"] for t in tools]
check("tools/list has 12 tools with schemas", len(tools) == 12 and all("inputSchema" in t for t in tools), ", ".join(names))
code, r = rpc("no/such")
check("unknown method -> -32601", r.get("error", {}).get("code") == -32601)
code, r = post(None, raw=b"{not json")
check("bad JSON -> 400 parse error", code == 400)
code, r = post([{"jsonrpc": "2.0", "id": 91, "method": "ping"}, {"jsonrpc": "2.0", "method": "notifications/initialized"},
                {"jsonrpc": "2.0", "id": 92, "method": "ping"}])
check("batch -> 2 responses", isinstance(r, list) and [x["id"] for x in r] == [91, 92])

# --- read tools ---
err, txt = tool("get_status"); st = json.loads(txt)
check("get_status", not err and "recipe" in st and "t_soil" in st, f'{st["recipe_name"]} / {st["stage"]}, {st["temp_c"]} C, {st["humidity"]} %')
err, txt = tool("get_stats", {"hours": 6}); s = json.loads(txt)
check("get_stats", not err and "in_range_pct" in s and "soil_pct" in s, f'{s["samples"]} samples, in range {s["in_range_pct"]} %')
err, txt = tool("get_history", {"hours": 2, "step_minutes": 30}); h = json.loads(txt)
check("get_history", not err and isinstance(h["rows"], list), f'{len(h["rows"])} rows, first {h["rows"][0] if h["rows"] else None}')
err, txt = tool("list_recipes"); lr = json.loads(txt)
check("list_recipes", not err and len(lr["recipes"]) >= 7, f'active {lr["active"]}, {len(lr["recipes"])} recipes')
err, txt = tool("get_rules"); rules0 = json.loads(txt)["rules"]
check("get_rules", not err and "limits_for_ai_changes" in json.loads(txt), f'mist_on_s={rules0["mist_on_s"]} mist_day_m={rules0["mist_day_m"]}')

# --- recipes ---
bad = {"id": "tomato-test", "name": "Tomato test", "stages": [{"name": "Growing", "days": 0, "soil": [50, 70], "hum": [50, 70], "temp": [20, 60], "light": 14}]}
err, txt = tool("save_recipe", bad);  check("save_recipe rejects temp 60", err and "temp" in txt, txt)
err, txt = tool("save_recipe", dict(bad, id="general")); check("save_recipe rejects built-in id", err, txt)
err, txt = tool("save_recipe", dict(bad, id="Tomato!")); check("save_recipe rejects bad id", err, txt)
good = {"id": "tomato-test", "name": "Tomato (test)", "desc": "Test recipe from the MCP test.", "icon": "sprout", "mist": True,
        "stages": [{"name": "Germination", "days": 7, "soil": [65, 80], "hum": [70, 90], "temp": [22, 28], "light": 0},
                   {"name": "Fruiting", "days": 0, "soil": [55, 70], "hum": [50, 70], "temp": [20, 29], "light": 14}]}
err, txt = tool("save_recipe", good); check("save_recipe valid", not err, txt)
rest = get("/api/recipes"); tt = [x for x in rest if x["id"] == "tomato-test"]
check("app API shows it as 'user'", len(tt) == 1 and tt[0]["kind"] == "user" and len(tt[0]["stages"]) == 2)
good["stages"][1]["light"] = 15
err, txt = tool("save_recipe", good); check("save_recipe replaces", not err, txt)
check("replaced value stored", [x for x in get("/api/recipes") if x["id"] == "tomato-test"][0]["stages"][1]["light"] == 15)
err, txt = tool("use_recipe", {"id": "nope"}); check("use_recipe unknown id", err and "tomato-test" in txt, txt[:80])
err, txt = tool("delete_recipe", {"id": "general"}); check("delete built-in refused", err, txt)

# --- rules (guardrails) ---
err, txt = tool("set_rules", {"mist_day_m": 0});   check("mist_day_m 0 refused", err, txt)
err, txt = tool("set_rules", {"night": False});    check("night pause off refused", err, txt)
err, txt = tool("set_rules", {"mist_on_s": 120});  check("mist_on_s 120 refused", err, txt)
err, txt = tool("set_rules", {"cool_on_s": 30});   check("cool_on_s 30 refused", err, txt)
err, txt = tool("set_rules", {"bogus": 1});        check("unknown rule refused", err, txt)
err, txt = tool("set_rules", {"mist_on_s": 15, "mist_day_m": 20}); check("set_rules valid", not err, txt[:70])
c = get("/api/control"); check("rules applied", c["mist_on_s"] == 15 and c["mist_day_m"] == 20)
urllib.request.urlopen(BASE + f'/api/control?mist_on_s={rules0["mist_on_s"]}&mist_day_m={rules0["mist_day_m"]}', timeout=10).read()
c = get("/api/control"); check("rules restored", c["mist_on_s"] == rules0["mist_on_s"] and c["mist_day_m"] == rules0["mist_day_m"])

# --- modes and stages, on the no-mist Desert recipe so nothing sprays; then restore ---
before = get("/api/data"); cb = get("/api/control")
err, txt = tool("set_mode", {"output": "mist", "mode": "sideways"}); check("set_mode bad value", err)
err, txt = tool("use_recipe", {"id": "desert"}); d = get("/api/data"); c = get("/api/control")
check("use_recipe desert -> all auto", not err and d["recipe"] == "desert" and c["mist"] == "auto" and c["led"] == "auto" and not d["mist"], txt[:90])
err, txt = tool("set_stage", {"action": "next"});  check("set_stage next at last stage refused", err, txt)
err, txt = tool("set_mode", {"output": "light", "mode": "off"}); d = get("/api/data")
check("set_mode light off -> warning", not err and d["manual"] == "light", txt)
urllib.request.urlopen(BASE + f'/api/control?recipe={before["recipe"]}&mist={cb["mist"]}&led={cb["led"]}', timeout=10).read()
d = get("/api/data"); c = get("/api/control")
check("restored recipe and modes", d["recipe"] == before["recipe"] and c["mist"] == cb["mist"] and c["led"] == cb["led"] and not d["mist"],
      f'{d["recipe"]} mist={c["mist"]} led={c["led"]}')

# --- persistence: leave one recipe for the restart check ---
err, txt = tool("delete_recipe", {"id": "tomato-test"}); check("delete own recipe", not err, txt)
err, txt = tool("save_recipe", dict(good, id="persist-test", name="Persist test")); check("save persist-test", not err)
print(f"\n{sum(results)}/{len(results)} passed")
sys.exit(0 if all(results) else 1)
