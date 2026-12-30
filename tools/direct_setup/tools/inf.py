"""Windows 95/98 INF files: sections, strings, CopyFiles and DestinationDirs."""
import re
from pathlib import Path

def split(line):
    """The fields of a line, split at commas outside quotes."""
    out, cur, quoted = [], '', False
    for c in line:
        if c == '"': quoted = not quoted; cur += c
        elif c == ',' and not quoted: out.append(cur.strip()); cur = ''
        else: cur += c
    out.append(cur.strip())
    return [f[1:-1].replace('""', '"') if len(f) > 1 and f[0] == f[-1] == '"' else f for f in out]

def uncomment(line):
    quoted = False
    for i, c in enumerate(line):
        if c == '"': quoted = not quoted
        elif c == ';' and not quoted: return line[:i]
    return line

class Inf:
    def __init__(self, path):
        self.path = Path(path); self.name = self.path.name.lower()
        self.sections = {}      # lower name -> list of raw lines
        current = None; pending = ''
        for raw in self.path.read_bytes().decode('latin-1').splitlines():
            line = uncomment(raw).strip()
            if pending: line = pending + line; pending = ''
            if line.endswith('\\') and not line.startswith('['): pending = line[:-1]; continue
            if not line: continue
            if line.startswith('[') and ']' in line:
                current = self.sections.setdefault(line[1:line.index(']')].strip().lower(), []); continue
            if current is not None: current.append(line)
        self.strings = {}
        for line in self.sections.get('strings', []):
            key, eq, value = line.partition('=')
            if eq: self.strings[key.strip().lower()] = split(value)[0] if value.strip() else ''
    def expand(self, text, ldid=None):
        def sub(m):
            key = m.group(1)
            if not key: return '%'
            if key.lower() in self.strings: return self.strings[key.lower()]
            if ldid and key.isdigit(): return ldid(int(key))
            return m.group(0)
        return re.sub(r'%([^%]*)%', sub, text)
    def items(self, section):
        """(key or None, fields) for each line of a section."""
        for line in self.sections.get(section.lower(), []):
            quoted = False; eq = -1
            for i, c in enumerate(line):
                if c == '"': quoted = not quoted
                elif c == '=' and not quoted: eq = i; break
            if eq >= 0: yield line[:eq].strip(), split(line[eq + 1:])
            else: yield None, split(line)
