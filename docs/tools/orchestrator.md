# The orchestrator: other AIs as tools for Claude

Claude Code can hand questions to other AI agents and services while it works:
ChatGPT for a second opinion or a review, a local model running on the PC's GPU,
and Meshy for turning a description or a picture into a 3D model. It does this
through one small program, `tools/orchestrator/server.py`, which Claude Code
starts by itself when it opens the repo.

```mermaid
flowchart LR
    C[Claude Code] -- MCP over stdin/stdout --> O[orchestrator<br/>server.py]
    O -- agents.toml --> G[ChatGPT<br/>OpenAI API]
    O --> L[Local model<br/>Ollama / LM Studio]
    O --> M[Meshy<br/>text / image to 3D]
    O --> T[(out/threads<br/>out/models)]
```

## How it fits together

- **`.mcp.json`** at the repo root tells Claude Code to start the server. The
  first time a session opens with it, Claude Code asks whether to allow it.
- **`server.py`** speaks MCP (the Model Context Protocol: JSON messages, one a
  line, over stdin and stdout). It uses only Python's standard library, so
  nothing needs installing beyond Python itself.
- **`agents.toml`** is the list of agents (data over code). A *provider* is a
  server and how to reach it; an *agent* is a model on a provider with a role
  (its system prompt). It is read on every call, so edits work at once.
- **Keys** are named by environment variable (`OPENAI_API_KEY`,
  `MESHY_API_KEY`). The server looks in the environment first, then in
  `tools/orchestrator/secrets.toml` (git-ignored; copy `secrets.example.toml`).
- **`out/`** (git-ignored) keeps what it makes: every conversation as
  `out/threads/<id>.json`, Meshy's models in `out/models/<task>/`.

## The tools Claude gets

| Tool | What it does |
|---|---|
| `ask` | Sends a prompt to an agent and returns its answer. `thread` continues an earlier conversation; `files` attaches repo files (up to 200,000 characters a call). |
| `list_agents` | The agents, their models, and whether each one's key is set. `probe` also checks each server answers. |
| `threads` | Recent conversations, or one in full. |
| `meshy_start` | Starts a Meshy job: `text` (a prompt; or `preview_task` to texture a finished preview) or `image` (a URL). |
| `meshy_status` | Checks a job; once it has succeeded, downloads its `.glb` (or `fbx`, `obj`, `usdz`) and thumbnail. |

The other agent knows nothing of Claude's conversation, so a good `ask` carries
its own context. A model from Meshy can go on into the game with
`tools/import_monster.py` (see [monsters](../engine/combat.md)).

## Setting up

**ChatGPT.** The ChatGPT subscription does not include API access: make an API
key at platform.openai.com (it bills per token, separately) and put it in
`secrets.toml` or the environment. The model is `model` in `agents.toml`.

**A local model.** Install [Ollama](https://ollama.com), then
`ollama pull qwen2.5-coder:7b` (fits in the RTX 5060's 8 GB). Ollama listens on
`localhost:11434` by itself. LM Studio or llama.cpp's server work too: change
the provider's `base_url`.

**Meshy.** An API key from meshy.ai, as `MESHY_API_KEY`. The Meshy tools follow
Meshy's published API but haven't been tried against it yet.

## Adding an agent or a service

- **Another agent on an existing provider** (a GPT with a different role, a
  second local model): a new `[agent.<name>]` block in `agents.toml`.
- **Another OpenAI-shaped server** (vLLM, a cloud host that copies the API): a
  new `[provider.<name>]` with `kind = "openai"`.
- **A different kind of API**: a backend function in `server.py` added to
  `BACKENDS`, or new tools in `TOOLS` (as Meshy's are).

## Testing

`python tools/orchestrator/server.py --selftest` runs the protocol and a
two-turn conversation against a fake OpenAI-shaped server, with no key and no
network. It ends with "all passed".
