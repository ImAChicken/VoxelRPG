# The character builder's colour presets and defaults, read out of its main.js for export_avatars.py
#   python3 builder_consts.py <builder dir>   → builder_consts.json beside this file
import re, json, os, sys
s = open(os.path.join(sys.argv[1], 'main.js')).read()
i = s.index('const WEARITEMS = {'); block = s[i:s.index('const WEAR = {', i)]
items = {}
for m in re.finditer(r"(\w+): \{ slot: '(\w+)', labels: \[[^\]]*\], col: \{([^}]*)\},\s*presets: \{(.*?)\} \}", block, re.S):
    name, slot, col, pre = m.groups()
    items[name] = dict(slot=slot, H=re.search(r"H: '(#[0-9a-f]+)'", col).group(1),
                       presets=re.findall(r"(\w+): \['(#[0-9a-f]+)', '(#[0-9a-f]+)', '(#[0-9a-f]+)', '(#[0-9a-f]+)'\]", pre))
L = re.search(r"const LAYERS = \{(.*?)\n\};", s, re.S).group(1)
slots = {k: re.findall(r"'(#[0-9a-f]+)'", v) for k, v in re.findall(r"(\w+):\s*\{ name: '[^']*', slots: \[([^\]]*)\]", L)}
fs = re.search(r"const FSLOTS = \{(.*?)\n\};", s, re.S).group(1)
fsl = {k: re.findall(r"\['(\w)', '[^']*', '(#[0-9a-f]+)'\]", v) for k, v in re.findall(r"(\w+):\s*\[(.*?)\],\n", fs + '\n')}
json.dump(dict(wear=items, slots=slots, fslots=fsl), open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'builder_consts.json'), 'w'))
