#!/usr/bin/env python3
# ── The orchestrator: other AIs as tools for Claude Code ──
#
# A small MCP server (Model Context Protocol, JSON-RPC over stdin/stdout) that
# Claude Code starts from the repo's .mcp.json. It gives Claude tools to talk to
# other agents and services:
#
#   ask           send a prompt to a named agent (agents.toml): ChatGPT through
#                 the OpenAI API, or a local model through any OpenAI-compatible
#                 server (Ollama, LM Studio, llama.cpp). Threads keep a
#                 conversation going across calls and sessions.
#   list_agents   what agents.toml defines and whether each one is reachable
#   threads       past conversations (out/threads/)
#   meshy_*       Meshy's text/image to 3D: start a job, check it, download it
#
# Why one server and a data file: adding an agent (a second GPT with another
# role, a new local model) is a few lines in agents.toml, no code. Only a new
# *kind* of service (a new API shape) needs a backend function here.
#
# Standard library only, so it runs on a fresh Python with nothing to install.
# Keys come from environment variables or secrets.toml beside this file
# (git-ignored); they are never written anywhere else. Anything made (threads,
# downloaded models) goes in out/ (git-ignored).
#
# stdout is the protocol: anything else printed there breaks it, so logs go to
# stderr. `python server.py --selftest` checks the protocol and the OpenAI-shaped
# backend against a fake server, with no key and no network.

import json
import os
import sys
import time
import tomllib
import urllib.error
import urllib.request
import uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
OUT = HERE / "out"
THREADS = OUT / "threads"
MODELS = OUT / "models"

PROTOCOL = "2025-06-18"
FILE_LIMIT = 200_000          # characters of attached files per call: a guard against sending a whole folder


def log(*a):
    print("[orchestrator]", *a, file=sys.stderr, flush=True)


# ── Config: agents.toml and the keys ──

def load_config():
    with open(HERE / "agents.toml", "rb") as f:
        cfg = tomllib.load(f)
    secrets = {}
    sp = HERE / "secrets.toml"
    if sp.exists():
        with open(sp, "rb") as f:
            secrets = tomllib.load(f)
    return cfg, secrets


def key_for(name, secrets):
    """A key by its env var name: the environment wins over secrets.toml."""
    if not name:
        return ""
    return os.environ.get(name) or str(secrets.get(name, ""))


def agent_settings(cfg, name):
    agents = cfg.get("agent", {})
    if name not in agents:
        raise ToolError(f"No agent '{name}'. Agents: {', '.join(agents) or '(none)'}")
    a = dict(agents[name])
    prov = cfg.get("provider", {}).get(a.get("provider", ""), None)
    if prov is None:
        raise ToolError(f"Agent '{name}' names provider '{a.get('provider')}', which agents.toml doesn't define")
    return a, prov


class ToolError(Exception):
    pass


# ── HTTP ──

def http_json(method, url, body=None, headers=None, timeout=600):
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request(url, data=data, method=method)
    req.add_header("Content-Type", "application/json")
    for k, v in (headers or {}).items():
        req.add_header(k, v)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.loads(r.read().decode() or "{}")
    except urllib.error.HTTPError as e:
        detail = e.read().decode(errors="replace")[:2000]
        raise ToolError(f"{method} {url} → HTTP {e.code}: {detail}")
    except urllib.error.URLError as e:
        raise ToolError(f"{method} {url} → can't connect: {e.reason}")


def download(url, dest, timeout=600):
    dest.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(url, timeout=timeout) as r, open(dest, "wb") as f:
        while chunk := r.read(1 << 16):
            f.write(chunk)


# ── Threads: one conversation per file in out/threads/ ──

def load_thread(tid):
    p = THREADS / f"{tid}.json"
    if not p.exists():
        raise ToolError(f"No thread '{tid}' (see the threads tool)")
    return json.loads(p.read_text(encoding="utf-8"))


def save_thread(t):
    THREADS.mkdir(parents=True, exist_ok=True)
    t["updated"] = time.strftime("%Y-%m-%d %H:%M:%S")
    (THREADS / f"{t['id']}.json").write_text(json.dumps(t, indent=1), encoding="utf-8")


# ── Backends ──
# "openai" is the Chat Completions shape: OpenAI itself, and every local server
# that copies it (Ollama's /v1, LM Studio, llama.cpp's server, vLLM).

def chat_openai(prov, agent, messages, secrets):
    base = prov.get("base_url", "https://api.openai.com/v1").rstrip("/")
    headers = {}
    key = key_for(prov.get("key_env", ""), secrets)
    if prov.get("key_env") and not key:
        raise ToolError(f"No key: set {prov['key_env']} in the environment or in tools/orchestrator/secrets.toml")
    if key:
        headers["Authorization"] = f"Bearer {key}"
    body = {"model": agent["model"], "messages": messages}
    for opt in ("temperature", "max_tokens", "reasoning_effort"):
        if opt in agent:
            body[opt] = agent[opt]
    r = http_json("POST", base + "/chat/completions", body, headers, timeout=prov.get("timeout", 600))
    try:
        text = r["choices"][0]["message"]["content"] or ""
    except (KeyError, IndexError):
        raise ToolError(f"Unexpected reply: {json.dumps(r)[:1000]}")
    usage = r.get("usage", {})
    return text, usage


BACKENDS = {"openai": chat_openai}


def read_files(paths):
    parts, total = [], 0
    for p in paths or []:
        fp = (REPO / p) if not os.path.isabs(p) else Path(p)
        try:
            text = fp.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            raise ToolError(f"Can't read {p}: {e}")
        total += len(text)
        if total > FILE_LIMIT:
            raise ToolError(f"Attached files pass {FILE_LIMIT} characters; send fewer or quote the parts that matter")
        parts.append(f"=== {p} ===\n{text}")
    return "\n\n".join(parts)


def tool_ask(args):
    cfg, secrets = load_config()
    name = args.get("agent") or cfg.get("default_agent", "")
    agent, prov = agent_settings(cfg, name)
    prompt = args["prompt"]
    files = read_files(args.get("files"))
    if files:
        prompt = f"{prompt}\n\n{files}"

    if args.get("thread"):
        t = load_thread(args["thread"])
    else:
        t = {"id": uuid.uuid4().hex[:8], "agent": name, "title": args["prompt"][:80], "messages": []}
        system = agent.get("system") or cfg.get("system", "")
        if system:
            t["messages"].append({"role": "system", "content": system})
    t["messages"].append({"role": "user", "content": prompt})

    kind = prov.get("kind", "openai")
    if kind not in BACKENDS:
        raise ToolError(f"Provider kind '{kind}' isn't known (have: {', '.join(BACKENDS)})")
    log(f"ask {name} ({agent['model']}), thread {t['id']}")
    text, usage = BACKENDS[kind](prov, agent, t["messages"], secrets)
    t["messages"].append({"role": "assistant", "content": text})
    save_thread(t)
    used = f", tokens in/out {usage.get('prompt_tokens', '?')}/{usage.get('completion_tokens', '?')}" if usage else ""
    return f"[{name} · {agent['model']} · thread {t['id']}{used}]\n\n{text}"


def tool_list_agents(args):
    cfg, secrets = load_config()
    lines = [f"default: {cfg.get('default_agent', '(none)')}"]
    for name, a in cfg.get("agent", {}).items():
        prov = cfg.get("provider", {}).get(a.get("provider", ""), {})
        state = "ok"
        if prov.get("key_env") and not key_for(prov["key_env"], secrets):
            state = f"no key ({prov['key_env']})"
        elif args.get("probe") and prov.get("base_url"):
            try:
                http_json("GET", prov["base_url"].rstrip("/") + "/models", timeout=5,
                          headers={"Authorization": f"Bearer {key_for(prov.get('key_env', ''), secrets)}"}
                          if prov.get("key_env") else {})
            except ToolError as e:
                state = f"unreachable: {e}"[:200]
        lines.append(f"- {name}: {a.get('provider')} / {a.get('model')} [{state}]  {a.get('about', '')}")
    return "\n".join(lines)


def tool_threads(args):
    if args.get("id"):
        t = load_thread(args["id"])
        out = [f"thread {t['id']} · {t['agent']} · {t.get('updated', '')}"]
        for m in t["messages"]:
            out.append(f"\n--- {m['role']} ---\n{m['content']}")
        return "\n".join(out)
    if not THREADS.exists():
        return "(no threads yet)"
    ts = sorted(THREADS.glob("*.json"), key=lambda p: p.stat().st_mtime, reverse=True)[:30]
    rows = []
    for p in ts:
        t = json.loads(p.read_text(encoding="utf-8"))
        turns = sum(1 for m in t["messages"] if m["role"] == "user")
        rows.append(f"- {t['id']} · {t['agent']} · {turns} turns · {t.get('updated', '')} · {t['title']}")
    return "\n".join(rows)


# ── Meshy: text and image to 3D ──
# A job is started, then polled; when it succeeds its model files are downloaded
# into out/models/<task>/. tools/import_monster.py can take a .glb from there.

def meshy(cfg, secrets):
    m = cfg.get("meshy", {})
    key = key_for(m.get("key_env", "MESHY_API_KEY"), secrets)
    if not key:
        raise ToolError(f"No Meshy key: set {m.get('key_env', 'MESHY_API_KEY')} in the environment or secrets.toml")
    return m.get("base_url", "https://api.meshy.ai").rstrip("/"), {"Authorization": f"Bearer {key}"}, m


MESHY_PATHS = {"text": "/openapi/v2/text-to-3d", "image": "/openapi/v1/image-to-3d"}


def tool_meshy_start(args):
    cfg, secrets = load_config()
    base, headers, m = meshy(cfg, secrets)
    kind = args.get("kind", "text")
    if kind == "text":
        body = {"mode": "preview", "prompt": args["prompt"], "art_style": args.get("art_style", m.get("art_style", "realistic"))}
        if args.get("preview_task"):        # refine: textures a finished preview
            body = {"mode": "refine", "preview_task_id": args["preview_task"]}
    elif kind == "image":
        if not args.get("image_url"):
            raise ToolError("kind 'image' needs image_url (a public URL or a data: URI)")
        body = {"image_url": args["image_url"]}
    else:
        raise ToolError("kind is 'text' or 'image'")
    for k, v in (m.get("extra", {}) or {}).items():
        body.setdefault(k, v)
    r = http_json("POST", base + MESHY_PATHS[kind], body, headers)
    return f"Started Meshy {kind} task {r.get('result')}. Check it with meshy_status (kind '{kind}')."


def tool_meshy_status(args):
    cfg, secrets = load_config()
    base, headers, _ = meshy(cfg, secrets)
    kind = args.get("kind", "text")
    r = http_json("GET", f"{base}{MESHY_PATHS[kind]}/{args['task']}", headers=headers)
    status = r.get("status")
    lines = [f"task {args['task']}: {status} {r.get('progress', '')}%"]
    urls = r.get("model_urls") or {}
    if status == "SUCCEEDED" and args.get("download", True):
        dest = MODELS / args["task"]
        for fmt in args.get("formats", ["glb"]):
            if urls.get(fmt):
                download(urls[fmt], dest / f"model.{fmt}")
                lines.append(f"saved {(dest / f'model.{fmt}').relative_to(REPO)}")
        if r.get("thumbnail_url"):
            download(r["thumbnail_url"], dest / "thumbnail.png")
            lines.append(f"saved {(dest / 'thumbnail.png').relative_to(REPO)}")
    elif status == "FAILED":
        lines.append(json.dumps(r.get("task_error", r))[:1000])
    return "\n".join(lines)


# ── The tool list ──

TOOLS = {
    "ask": (tool_ask, "Send a prompt to another AI agent (ChatGPT, a local model…) named in tools/orchestrator/agents.toml and get its answer. Pass thread to continue an earlier conversation; files to attach repo files (paths from the repo root).", {
        "type": "object",
        "properties": {
            "prompt": {"type": "string", "description": "What to ask. The other agent knows nothing of this conversation: give it the context it needs."},
            "agent": {"type": "string", "description": "Agent name from list_agents; omit for the default."},
            "thread": {"type": "string", "description": "Thread id from an earlier answer, to continue that conversation."},
            "files": {"type": "array", "items": {"type": "string"}, "description": "Repo files to include, e.g. src/game/Combat.h"},
        },
        "required": ["prompt"],
    }),
    "list_agents": (tool_list_agents, "List the agents in agents.toml, their models and whether their keys are set. probe=true also checks each server answers.", {
        "type": "object", "properties": {"probe": {"type": "boolean"}},
    }),
    "threads": (tool_threads, "List recent conversations with other agents, or show one in full by id.", {
        "type": "object", "properties": {"id": {"type": "string"}},
    }),
    "meshy_start": (tool_meshy_start, "Start a Meshy 3D generation. kind 'text' (prompt, art_style 'realistic'|'sculpture'; or preview_task to refine/texture a finished preview) or 'image' (image_url). Returns a task id.", {
        "type": "object",
        "properties": {
            "kind": {"type": "string", "enum": ["text", "image"]},
            "prompt": {"type": "string"},
            "art_style": {"type": "string"},
            "preview_task": {"type": "string"},
            "image_url": {"type": "string"},
        },
    }),
    "meshy_status": (tool_meshy_status, "Check a Meshy task; when it has succeeded, download its model (glb by default) into tools/orchestrator/out/models/<task>/.", {
        "type": "object",
        "properties": {
            "task": {"type": "string"},
            "kind": {"type": "string", "enum": ["text", "image"]},
            "download": {"type": "boolean"},
            "formats": {"type": "array", "items": {"type": "string", "enum": ["glb", "fbx", "obj", "usdz"]}},
        },
        "required": ["task"],
    }),
}


# ── MCP over stdio: one JSON-RPC message per line ──

def handle(msg):
    method, mid = msg.get("method"), msg.get("id")
    if mid is None:                 # a notification: nothing to answer
        return None
    if method == "initialize":
        return {"jsonrpc": "2.0", "id": mid, "result": {
            "protocolVersion": msg.get("params", {}).get("protocolVersion", PROTOCOL),
            "capabilities": {"tools": {}},
            "serverInfo": {"name": "voxelrpg-orchestrator", "version": "1.0"},
        }}
    if method == "ping":
        return {"jsonrpc": "2.0", "id": mid, "result": {}}
    if method == "tools/list":
        return {"jsonrpc": "2.0", "id": mid, "result": {"tools": [
            {"name": n, "description": d, "inputSchema": s} for n, (_, d, s) in TOOLS.items()]}}
    if method == "tools/call":
        p = msg.get("params", {})
        name, args = p.get("name"), p.get("arguments") or {}
        if name not in TOOLS:
            return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32602, "message": f"Unknown tool {name}"}}
        try:
            text, err = TOOLS[name][0](args), False
        except ToolError as e:
            text, err = str(e), True
        except Exception as e:                      # keep the server alive; say what broke
            text, err = f"{type(e).__name__}: {e}", True
            log("tool", name, "failed:", text)
        return {"jsonrpc": "2.0", "id": mid, "result": {"content": [{"type": "text", "text": text}], "isError": err}}
    return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"Unknown method {method}"}}


def serve():
    # Windows consoles default to a code page; the protocol is UTF-8.
    sys.stdin.reconfigure(encoding="utf-8")
    sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    log("ready, repo", REPO)
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            reply = handle(json.loads(line))
        except json.JSONDecodeError:
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "Parse error"}}
        if reply is not None:
            sys.stdout.write(json.dumps(reply) + "\n")
            sys.stdout.flush()


# ── Self-test: a fake OpenAI-shaped server, the protocol, a two-turn thread ──

def selftest():
    import http.server
    import threading

    seen = []

    class Fake(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            self._send({"data": [{"id": "fake-model"}]})

        def do_POST(self):
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            seen.append(body)
            n = sum(1 for m in body["messages"] if m["role"] == "user")
            self._send({"choices": [{"message": {"content": f"reply {n}"}}],
                        "usage": {"prompt_tokens": 5, "completion_tokens": 2}})

        def _send(self, obj):
            data = json.dumps(obj).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

    srv = http.server.HTTPServer(("127.0.0.1", 0), Fake)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    port = srv.server_address[1]

    global load_config
    real = load_config
    load_config = lambda: ({
        "default_agent": "fake",
        "provider": {"fake": {"kind": "openai", "base_url": f"http://127.0.0.1:{port}/v1"}},
        "agent": {"fake": {"provider": "fake", "model": "fake-model", "system": "be brief"}},
    }, {})
    global THREADS
    THREADS = OUT / "selftest-threads"
    try:
        r = handle({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}})
        assert r["result"]["serverInfo"]["name"] == "voxelrpg-orchestrator"
        assert handle({"jsonrpc": "2.0", "method": "notifications/initialized"}) is None
        names = [t["name"] for t in handle({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})["result"]["tools"]]
        assert "ask" in names and "meshy_start" in names, names

        def call(name, args):
            res = handle({"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": name, "arguments": args}})["result"]
            return res["content"][0]["text"], res["isError"]

        text, err = call("ask", {"prompt": "hello", "files": ["tools/orchestrator/agents.toml"]})
        assert not err and "reply 1" in text, text
        tid = text.split("thread ")[1].split(",")[0].split("]")[0]
        assert seen[0]["messages"][0] == {"role": "system", "content": "be brief"}
        assert "=== tools/orchestrator/agents.toml ===" in seen[0]["messages"][1]["content"]
        text, err = call("ask", {"prompt": "again", "thread": tid})
        assert not err and "reply 2" in text, text
        assert len(seen[1]["messages"]) == 4          # system, user, assistant, user
        text, err = call("ask", {"prompt": "x", "agent": "nobody"})
        assert err and "No agent" in text
        text, err = call("list_agents", {"probe": True})
        assert "fake" in text and "[ok]" in text, text
        text, err = call("meshy_start", {"prompt": "a barrel"})
        assert err and ("Meshy" in text or "agents.toml" in text), text
        print("all passed")
    finally:
        load_config = real
        srv.shutdown()
        import shutil
        shutil.rmtree(THREADS, ignore_errors=True)


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        selftest()
    else:
        serve()
