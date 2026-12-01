"""Runtime compatibility shim for auto-converted CARA Lua 5.1 scripts."""

import math as _py_math
import os as _py_os
import re as _py_re
import sys as _py_sys


class _BoundMethodMarker:
    def __init__(self, fn):
        self._fn = fn

    def __call__(self, *args, **kwargs):
        return self._fn(*args, **kwargs)


def method(fn):
    return _BoundMethodMarker(fn)


class Table(dict):
    """Lua-compatible table supporting both dict/1-based array indexing and attribute access.

    - Missing keys return None (matching Lua `nil`) instead of raising KeyError.
    - Attribute access `t.foo` reads/writes `t['foo']` (matching Lua record tables).
    - `len(t)` returns the count of elements.
    """

    def __init__(self, items=None, **kwargs):
        super().__init__()
        if items is not None:
            if isinstance(items, dict):
                self.update(items)
            else:
                for i, v in enumerate(items, 1):
                    self[i] = v
        if kwargs:
            self.update(kwargs)

    def __getitem__(self, key):
        return super().get(key, None)

    def __setitem__(self, key, value):
        if value is None:
            self.pop(key, None)
        else:
            super().__setitem__(key, value)

    def __getattr__(self, name):
        if name.startswith("__") and name.endswith("__"):
            raise AttributeError(name)
        val = super().get(name, None)
        if isinstance(val, _BoundMethodMarker):
            fn = val._fn
            return lambda *args, **kwargs: fn(self, *args, **kwargs)
        return val

    def __setattr__(self, name, value):
        if name.startswith("__") and name.endswith("__"):
            super().__setattr__(name, value)
        elif value is None:
            self.pop(name, None)
        else:
            super().__setitem__(name, value)

    def __delattr__(self, name):
        self.pop(name, None)


def make_table(pairs_list=None, array_items=None):
    t = Table()
    idx = 1
    if array_items:
        for v in array_items:
            if v is not None:
                t[idx] = v
            idx += 1
    if pairs_list:
        for k, v in pairs_list:
            t[k] = v
    return t


def pairs(obj):
    if obj is None:
        return []
    if isinstance(obj, dict):
        return list(obj.items())
    if isinstance(obj, (list, tuple)):
        return [(i + 1, v) for i, v in enumerate(obj)]
    return list(enumerate(obj, 1))


def ipairs(obj):
    if obj is None:
        return []
    if isinstance(obj, dict):
        out = []
        i = 1
        while i in obj and obj[i] is not None:
            out.append((i, obj[i]))
            i += 1
        return out
    if isinstance(obj, (list, tuple)):
        out = []
        for i, v in enumerate(obj, 1):
            if v is None:
                break
            out.append((i, v))
        return out
    return list(enumerate(obj, 1))


def num_range(start, stop, step=1):
    """Lua numeric `for i = start, stop, step` (inclusive upper/lower bound, supports floats)."""
    if step == 0:
        raise ValueError("for loop step cannot be zero")
    if isinstance(start, int) and isinstance(stop, int) and isinstance(step, int):
        if step > 0:
            return range(start, stop + 1, step)
        return range(start, stop - 1, step)

    def _gen():
        cur = start
        if step > 0:
            while cur <= stop + 1e-12:
                yield cur
                cur += step
        else:
            while cur >= stop - 1e-12:
                yield cur
                cur += step

    return _gen()


def concat(a, b):
    sa = "" if a is None else (f"{a:g}" if isinstance(a, float) and a.is_integer() else str(a))
    sb = "" if b is None else (f"{b:g}" if isinstance(b, float) and b.is_integer() else str(b))
    return sa + sb


def length(x):
    if x is None:
        return 0
    if isinstance(x, Table):
        i = 1
        while i in x and x[i] is not None:
            i += 1
        return i - 1
    return len(x)


def tonumber(x, base=None):
    if x is None:
        return None
    if isinstance(x, (int, float)):
        return x
    s = str(x).strip()
    try:
        if base is not None:
            return int(s, int(base))
        if "." in s or "e" in s or "E" in s:
            return float(s)
        return int(s, 0)
    except ValueError:
        try:
            return float(s)
        except ValueError:
            return None


def tostring(x):
    if x is None:
        return "nil"
    if isinstance(x, bool):
        return "true" if x else "false"
    return str(x)


def lua_type(x):
    if x is None:
        return "nil"
    if isinstance(x, bool):
        return "boolean"
    if isinstance(x, (int, float)):
        return "number"
    if isinstance(x, str):
        return "string"
    if isinstance(x, (dict, list)):
        return "table"
    if callable(x):
        return "function"
    return type(x).__name__


def unpack(t, i=1, j=None):
    if isinstance(t, dict):
        end = j if j is not None else length(t)
        return tuple(t.get(k) for k in range(int(i), int(end) + 1))
    end = j if j is not None else len(t)
    return tuple(t[int(i) - 1:int(end)])


def pcall(fn, *args):
    try:
        res = fn(*args)
        return (True, res)
    except Exception as exc:
        return (False, str(exc))


def error(msg, level=1):
    raise RuntimeError(str(msg))


def lua_assert(cond, msg="assertion failed!"):
    if not cond:
        raise AssertionError(str(msg))
    return cond


def _lua_pattern_to_regex(pat: str) -> str:
    """Convert common Lua pattern classes (%d, %a, %s, %w, %l, %u, %p, %.) to Python regex."""
    cls_map = {
        "a": r"[A-Za-z]", "A": r"[^A-Za-z]",
        "d": r"\d", "D": r"\D",
        "l": r"[a-z]", "L": r"[^a-z]",
        "u": r"[A-Z]", "U": r"[^A-Z]",
        "s": r"\s", "S": r"\S",
        "w": r"[A-Za-z0-9]", "W": r"[^A-Za-z0-9]",
        "x": r"[0-9A-Fa-f]", "X": r"[^0-9A-Fa-f]",
        "p": r"[^\w\s]",
    }
    out = []
    i = 0
    n = len(pat)
    while i < n:
        c = pat[i]
        if c == "%" and i + 1 < n:
            nxt = pat[i + 1]
            out.append(cls_map.get(nxt, _py_re.escape(nxt)))
            i += 2
        elif c == "-":
            # Non-greedy quantifier in Lua patterns when following a class/atom
            out.append("*?" if out and out[-1] not in ("(", "[", "^", "") else "-")
            i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


class _LuaStringLib:
    @staticmethod
    def format(fmt, *args):
        if len(args) == 1:
            return fmt % args[0]
        return fmt % args

    @staticmethod
    def len(s):
        return len(s)

    @staticmethod
    def lower(s):
        return str(s).lower()

    @staticmethod
    def upper(s):
        return str(s).upper()

    @staticmethod
    def rep(s, n):
        return str(s) * int(n)

    @staticmethod
    def reverse(s):
        return str(s)[::-1]

    @staticmethod
    def sub(s, i, j=None):
        s = str(s)
        n = len(s)
        i = int(i)
        j = n if j is None else int(j)
        if i < 0:
            i = n + i + 1
        if j < 0:
            j = n + j + 1
        i = max(1, i)
        j = min(n, j)
        if i > j:
            return ""
        return s[i - 1:j]

    @staticmethod
    def find(s, pat, init=1, plain=False):
        s = str(s)
        start = int(init)
        if start < 0:
            start = max(1, len(s) + start + 1)
        idx0 = start - 1
        if plain:
            pos = s.find(pat, idx0)
            if pos == -1:
                return None
            return (pos + 1, pos + len(pat))
        m = _py_re.search(_lua_pattern_to_regex(pat), s[idx0:])
        if not m:
            return None
        res = [idx0 + m.start() + 1, idx0 + m.end()]
        if m.groups():
            res.extend(m.groups())
        return tuple(res)

    @staticmethod
    def match(s, pat, init=1):
        s = str(s)
        idx0 = max(0, int(init) - 1)
        m = _py_re.search(_lua_pattern_to_regex(pat), s[idx0:])
        if not m:
            return None
        return m.groups() if len(m.groups()) > 1 else (m.group(1) if m.groups() else m.group(0))

    @staticmethod
    def gmatch(s, pat):
        rx = _py_re.compile(_lua_pattern_to_regex(pat))
        for m in rx.finditer(str(s)):
            if not m.groups():
                yield m.group(0)
            elif len(m.groups()) == 1:
                yield m.group(1)
            else:
                yield m.groups()

    @staticmethod
    def gsub(s, pat, repl, count=0):
        rx = _py_re.compile(_lua_pattern_to_regex(pat))
        if callable(repl):
            res, n = rx.subn(lambda m: str(repl(*(m.groups() or (m.group(0),))) or ""), str(s), count=int(count))
        else:
            py_repl = _py_re.sub(r"%(\d)", r"\\\1", str(repl))
            res, n = rx.subn(py_repl, str(s), count=int(count))
        return res

    @staticmethod
    def byte(s, i=1):
        return ord(str(s)[int(i) - 1])

    @staticmethod
    def char(*args):
        return "".join(chr(int(a)) for a in args)


class _LuaTableLib:
    @staticmethod
    def insert(t, *args):
        if isinstance(t, list):
            if len(args) == 1:
                t.append(args[0])
            else:
                t.insert(int(args[0]) - 1, args[1])
            return
        n = length(t)
        if len(args) == 1:
            t[n + 1] = args[0]
        else:
            pos = int(args[0])
            val = args[1]
            for k in range(n, pos - 1, -1):
                t[k + 1] = t[k]
            t[pos] = val

    @staticmethod
    def remove(t, pos=None):
        if isinstance(t, list):
            return t.pop() if pos is None else t.pop(int(pos) - 1)
        n = length(t)
        if n == 0:
            return None
        p = n if pos is None else int(pos)
        val = t.get(p)
        for k in range(p, n):
            t[k] = t.get(k + 1)
        t.pop(n, None)
        return val

    @staticmethod
    def concat(t, sep="", i=1, j=None):
        vals = unpack(t, i, j)
        return str(sep).join(str(v) for v in vals)

    @staticmethod
    def sort(t, comp=None):
        from functools import cmp_to_key
        if isinstance(t, list):
            if comp is None:
                t.sort()
            else:
                t.sort(key=cmp_to_key(lambda a, b: -1 if comp(a, b) else (1 if comp(b, a) else 0)))
            return
        n = length(t)
        arr = [t[k] for k in range(1, n + 1)]
        if comp is None:
            arr.sort()
        else:
            arr.sort(key=cmp_to_key(lambda a, b: -1 if comp(a, b) else (1 if comp(b, a) else 0)))
        for idx, v in enumerate(arr, 1):
            t[idx] = v

    @staticmethod
    def getn(t):
        return length(t)


class _LuaMathLib:
    pi = _py_math.pi
    huge = float("inf")
    abs = staticmethod(abs)
    acos = staticmethod(_py_math.acos)
    asin = staticmethod(_py_math.asin)
    atan = staticmethod(_py_math.atan)
    atan2 = staticmethod(_py_math.atan2)
    ceil = staticmethod(_py_math.ceil)
    cos = staticmethod(_py_math.cos)
    deg = staticmethod(_py_math.degrees)
    exp = staticmethod(_py_math.exp)
    floor = staticmethod(_py_math.floor)
    fmod = staticmethod(_py_math.fmod)
    log = staticmethod(_py_math.log)
    log10 = staticmethod(_py_math.log10)
    max = staticmethod(max)
    min = staticmethod(min)
    pow = staticmethod(pow)
    rad = staticmethod(_py_math.radians)
    sin = staticmethod(_py_math.sin)
    sqrt = staticmethod(_py_math.sqrt)
    tan = staticmethod(_py_math.tan)

    @staticmethod
    def mod(a, b):
        return a % b

    @staticmethod
    def modf(x):
        f, i = _py_math.modf(x)
        return (i, f)


class _LuaFileWrapper:
    def __init__(self, f):
        self._f = f

    def write(self, *args):
        for a in args:
            self._f.write(str(a))
        return self

    def read(self, fmt="*l"):
        if fmt in ("*a", "*all"):
            return self._f.read()
        if fmt in ("*l", "*line"):
            line = self._f.readline()
            if not line:
                return None
            return line.rstrip("\r\n")
        if isinstance(fmt, int):
            data = self._f.read(fmt)
            return data if data else None
        return self._f.readline()

    def lines(self):
        for line in self._f:
            yield line.rstrip("\r\n")

    def close(self):
        self._f.close()

    def flush(self):
        self._f.flush()


class _LuaIoLib:
    @staticmethod
    def open(path, mode="r"):
        try:
            return _LuaFileWrapper(open(path, mode, encoding="utf-8", errors="replace"))
        except OSError as exc:
            return None

    @staticmethod
    def lines(path):
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                yield line.rstrip("\r\n")

    @staticmethod
    def write(*args):
        for a in args:
            _py_sys.stdout.write(str(a))


class _LuaOsLib:
    @staticmethod
    def exit(code=0):
        _py_sys.exit(code)

    @staticmethod
    def getenv(name):
        return _py_os.environ.get(name)

    @staticmethod
    def remove(path):
        _py_os.remove(path)
        return True

    @staticmethod
    def rename(old, new):
        _py_os.rename(old, new)
        return True

    @staticmethod
    def time():
        import time
        return int(time.time())

    @staticmethod
    def clock():
        import time
        return time.perf_counter()

    @staticmethod
    def date(fmt="%c"):
        import time
        return time.strftime(fmt)


string = _LuaStringLib()
table = _LuaTableLib()
math = _LuaMathLib()
io = _LuaIoLib()
os = _LuaOsLib()
