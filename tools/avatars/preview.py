"""Print a VOXELRPG_SCRIPT to photograph the avatar presets. Run from the repo root."""
from pathlib import Path

def preview():
    path = Path("data/avatars/looks.txt")
    for i, block in enumerate(path.read_text(encoding="utf-8").split("[")[1:]):
        for line in block.splitlines()[1:]:
            if line.startswith("look_"):
                yield "appearance " + line
        for page, label, turn in [(0, "face", 0), (2, "outfit", -15), (4, "back", 158)]:
            yield f"charscreen 7 {page}"
            yield "wait 24"
            yield f"charturn {turn}"
            yield f"shot avatar_{i}_{label}.png"
    yield "quit"

if __name__ == "__main__":
    print("\n".join(preview()))
