"""Reads data directives from the original Tempest 2000 assembly source.

This is not an assembler: instructions are skipped, and each label simply marks
a position in one flat list of (size, value) items. That is enough to read
tables by name instead of copying numbers by hand."""

import re
from pathlib import Path

DIRECTIVE = re.compile(r"\.?(dcb|dc)\.([bwl])\s+(.*)$", re.I)
LABEL = re.compile(r"^([A-Za-z_][\w]*):{1,2}")
EQU = re.compile(r"^([A-Za-z_]\w*)\s*:?\s+EQU\s+(.*)$", re.I)
TOKEN = re.compile(r"\"[^\"]*\"|'[^']*'|[^,]+")
SIZES = {"b": 1, "w": 2, "l": 4}


class Break(tuple):
    """Separates data that is not contiguous in the original."""


def strip_comment(line):
    quote = None
    for i, c in enumerate(line):
        if quote:
            quote = None if c == quote else quote
        elif c in "\"'":
            quote = c
        elif c == ";":
            return line[:i]
    return line


class Source:
    def __init__(self, *paths):
        self.items = []  # (size, int or symbol name), or Break
        self.labels = {}
        self.equs = {}
        for path in paths:
            self._read(Path(path))

    def _read(self, path):
        for raw in path.read_text(encoding="latin-1").splitlines():
            line = strip_comment(raw).rstrip()
            if raw.startswith("*") or not line.strip():
                continue
            m = EQU.match(line)
            if m:
                self.equs[m.group(1)] = self.value(m.group(2))
                continue
            m = LABEL.match(line)
            if m:
                # Later definitions (the RAM copies) must not hide the first.
                self.labels.setdefault(m.group(1), len(self.items))
                line = line[m.end():]
            line = line.strip()
            if not line:
                continue
            m = DIRECTIVE.match(line)
            if not m:
                self.items.append(Break())
                continue
            kind, size, args = m.group(1).lower(), SIZES[m.group(2).lower()], m.group(3)
            tokens = [t.strip() for t in TOKEN.findall(args)]
            if kind == "dcb":
                # Only zeroed RAM uses this, sometimes with a computed size.
                self.items.append(Break())
                continue
            for t in tokens:
                if t and t[0] in "\"'":
                    self.items += [(size, ord(c)) for c in t[1:-1]]
                elif t:
                    self.items.append((size, self.value(t)))
        self.items.append(Break())

    def value(self, text):
        """An integer, or the text itself for labels and expressions."""
        text = text.strip()
        m = re.fullmatch(r"(-?)(\$[0-9a-fA-F]+|\d+)", text)
        if not m:
            return self.equs.get(text, text)
        n = int(m.group(2)[1:], 16) if m.group(2)[0] == "$" else int(m.group(2))
        return -n if m.group(1) else n

    def append(self, other):
        for label, position in other.labels.items():
            self.labels.setdefault(label, position + len(self.items))
        self.items += other.items

    def use_released(self, path):
        """Replaces the integers of a purely tabular file with those of its
        unlabelled twin, which holds the bytes of the released cartridge."""
        twin = [i for i in Source(path).items if not isinstance(i, Break)]
        blob = b"".join(assemble([i]) if isinstance(i[1], int) else bytes(i[0]) for i in twin)
        offset = 0
        for n, item in enumerate(self.items):
            if isinstance(item, Break):
                continue
            size, old = item
            if isinstance(old, int):
                self.items[n] = (size, int.from_bytes(blob[offset:offset + size], "big"))
            offset += size
        if offset != len(blob):
            raise ValueError(f"{path} has a different size")

    def reader(self, label):
        return Reader(self, self.labels[label])

    def table(self, label, count):
        return self.reader(label).take(count)

    def until_label(self, label):
        """All contiguous items from a label up to the next label."""
        start = self.labels[label]
        end = min((i for i in self.labels.values() if i > start), default=len(self.items))
        out = []
        for item in self.items[start:end]:
            if isinstance(item, Break):
                break
            out.append(item[1])
        return out


class Reader:
    def __init__(self, source, position):
        self.source, self.position = source, position

    def next(self, signed=False):
        item = self.source.items[self.position]
        if isinstance(item, Break):
            raise ValueError("read past the end of a table")
        self.position += 1
        size, value = item
        if signed and isinstance(value, int) and value >= 1 << (size * 8 - 1):
            value -= 1 << (size * 8)
        return value

    def take(self, count, signed=False):
        return [self.next(signed) for _ in range(count)]


def assemble(items):
    """Big-endian bytes of integer-only (size, value) items."""
    return b"".join((v & ((1 << s * 8) - 1)).to_bytes(s, "big") for s, v in items)
