# Finds Russian texts in the sources that have no English translation. Exit code 1 when there are any.
import re
import sys
from pathlib import Path

root = Path(__file__).parent.parent
RU = re.compile('[А-Яа-яЁё]')

def literals(s):
    """String literals; ${...} and printf fields become {}, code inside ${...} is searched too."""
    out, i, n = [], 0, len(s)
    while i < n:
        c = s[i]
        if s.startswith('//', i) and s[i - 1:i] != ':':
            i = s.find('\n', i)
            if i < 0: break
        elif s.startswith('/*', i): i = s.find('*/', i) + 2
        elif c == '/' and re.search(r'[(,=!&|:]\s*$', s[max(0, i - 8):i]):      # regular expression
            i += 1
            depth = False
            while s[i] != '/' or depth:
                if s[i] == '\\': i += 1
                elif s[i] == '[': depth = True
                elif s[i] == ']': depth = False
                i += 1
            i += 1
        elif c == "'" and s[i - 1].isdigit() and s[i + 1].isdigit(): i += 1      # 999'999 in C++
        elif c in '\'"`':
            j, text = i + 1, ''
            while j < n and s[j] != c:
                if s[j] == '\\': text += {'n': '\n', 't': '\t'}.get(s[j + 1], s[j + 1]); j += 2
                elif c == '`' and s.startswith('${', j):
                    k, d = j + 2, 1
                    while d: d += (s[k] == '{') - (s[k] == '}'); k += 1
                    out += literals(s[j + 2:k - 1]); text += '{}'; j = k
                else: text += s[j]; j += 1
            out.append(re.sub(r'%[+.\d]*l*[dfsu]', '{}', text)); i = j + 1
        else: i += 1
    return out

dictionary = (root / 'src/ui/i18n.js').read_text(encoding='utf8')
keys = set(re.findall(r"'((?:[^'\\]|\\.)*)': '", dictionary))
keys = {k.replace('\\\\', '\\') for k in keys}
squeezed = {k.replace('{}', '').strip(' :,.') for k in keys} | {k.strip() for k in keys}
pieces = {p.strip(' :,.«»') for k in keys for r in (r'\{\}|«|»', r'\{\}') for p in re.split(r, k)}
hud = (root / 'src/app/lang.cpp').read_text(encoding='utf8')
bad = 0
for f in sorted([*(root / 'src/ui').glob('*.js'), *(root / 'src/core').glob('*.cpp'), *(root / 'src/app').glob('*.cpp')]):
    if f.name in ('i18n.js', 'cities.js', 'land.js', 'selftest.js', 'lang.cpp', 'panel.js'): continue
    for text in dict.fromkeys(literals(f.read_text(encoding='utf8'))):
        if not RU.search(text) or text in keys or re.sub(r'\d+', '{}', text) in keys or text in ('Блок', 'С'): continue
        t = text.replace('{}', '').strip(' :,.')
        if t in squeezed or t.strip(' «»') in pieces: continue
        if f.name == 'hud.cpp' and re.sub(r'\{\}|[\d.]+', '#', text) in hud: continue
        if f.name == 'link.cpp' and (text.startswith('W') or '"error"' in text): continue       # parts of messages, the texts are in the dictionary
        if f.name == 'main.cpp' and 'WebView2' in text: continue                 # shown before the interface exists
        if all(not RU.search(p) or p.strip(' :,.«»') in pieces | squeezed for p in re.split(r'\{\}|   |, |: ', text)): continue
        print(f'{f.name}: {text}')
        bad += 1
# The same Russian word with two meanings needs two texts: the dictionary would silently keep the last one.
seen = {}
for key, value in re.findall(r"'((?:[^'\\]|\\.)+)': '((?:[^'\\]|\\.)*)'", (root / 'src/ui/i18n.js').read_text(encoding='utf8')):
    if seen.setdefault(key, value) != value: print(f'two translations: {key}: {seen[key]} / {value}'); bad += 1
print('texts without translation:', bad)
sys.exit(bad > 0)
