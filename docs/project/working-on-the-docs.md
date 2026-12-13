# Working on these docs

The docs are plain Markdown files in `docs/`, in the repo with the code, so a
change to how something works and the change to its page go in together.

## Reading them

- **Obsidian** (free, [obsidian.md](https://obsidian.md)): "Open folder as
  vault" and pick `docs/`. Best for reading and writing: a file tree, search
  across every page, links you can click, and the pages that link to this one.
- **VS Code**: `Ctrl+Shift+V` previews a page; handy when you're in the code.
- **GitHub**: renders every page in the repo browser.
- **As a website**: `pip install zensical`, then at the repo root
  `zensical serve` and open <http://localhost:8000>. It refreshes as you edit.
  `zensical build` writes the whole site to `site/` (not committed): plain
  HTML you can open from disk or hand to someone. It can be published later
  (Cloudflare Pages, GitHub Pages) without changing a page.
  - [Zensical](https://zensical.org) is the successor to Material for MkDocs,
    from the same team, and reads `mkdocs.yml` as it is. Material for MkDocs
    (`pip install mkdocs-material`, `mkdocs serve`) still works with the same
    file, but its maintenance ended in November 2026.
  - The diagrams are drawn by a script the site loads from the internet; offline,
    they show as their text.

### Obsidian settings (once)

Settings > Files & Links:

- **Use [[Wikilinks]]: off.** Obsidian then writes normal Markdown links,
  which work on GitHub and in MkDocs too.
- **Default location for new attachments: "In subfolder under current
  folder"**, subfolder name `images`. Pasting a screenshot then saves it next
  to the page that uses it.

Obsidian keeps its own settings in `docs/.obsidian/`, which git ignores.

## Writing them

- **Write for a reader who hasn't seen the code.** Say what a system does and
  why it's built that way first; then where the code and the data are.
  `AGENTS.md` is the terse map for agents; these pages explain.
- **Standard Markdown links only**: `[Trees](../rendering/trees.md)`, relative
  to the page. No `[[wikilinks]]`, no Obsidian-only embeds or callouts.
- **Name files and code as code**: `render/FarTerrain.h`, `blocks.toml`,
  `Settings > Far forest`.
- **Pictures** go in an `images/` folder beside the page:
  `![Far trees](images/far-trees.png)`. PNG for menus and anything with text;
  JPEG or WebP for scenes. About 1280-1600 px wide is plenty. The game's test
  scripts take screenshots (`shot`), so the shot that checked a feature can
  go straight onto its page.
- **Diagrams in Mermaid**, written in the page: GitHub, Obsidian and MkDocs all
  draw them, and they don't go stale like a picture of a diagram.
  ````
  ```mermaid
  flowchart LR
      recipe --> shape --> mesh
  ```
  ````
- **A new page goes in `mkdocs.yml`'s `nav`**, or it won't show in the site's
  sidebar.
- **Keep pages current.** A change that alters how a system works updates its
  page in the same change (`AGENTS.md` says so).

## Layout

| Folder | For |
|---|---|
| `getting-started/` | building, running, testing |
| `engine/` | the architecture and the rules |
| `world/` | world generation, dimensions and dungeons |
| `rendering/` | how everything is drawn; the LOD table |
| `data/` | the registries |
| `tools/` | the tools and the tests |
| `project/` | these notes, the handoff history |
