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


def init_globals(g, names):
    """Initialize undeclared Lua globals to None without overwriting persistent values."""
    for name in names:
        g.setdefault(name, None)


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


def get(obj, key):
    """Lua-safe table/sequence indexing: missing dict keys return None, lists are 1-based."""
    if obj is None:
        return None
    if isinstance(obj, dict):
        return obj.get(key, None)
    if isinstance(obj, (list, tuple)):
        idx = int(num(key)) - 1
        return obj[idx] if 0 <= idx < len(obj) else None
    return obj[key]


def unpack_n(val, n):
    """Unpack a Lua single or multi-return value into exactly `n` targets (padding with None)."""
    if val is None:
        return (None,) * n
    if isinstance(val, tuple):
        if len(val) >= n:
            return val[:n]
        return val + (None,) * (n - len(val))
    return (val,) + (None,) * (n - 1)


def expand_arg(val):
    """Expand a trailing Lua call argument if it returned multiple values (tuple)."""
    return val if isinstance(val, tuple) else (val,)


def as_tuple(val):
    """Expand a trailing Lua call inside a table literal `{ ... }`."""
    if val is None:
        return ()
    return val if isinstance(val, tuple) else (val,)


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


def lua_next(t, k=None):
    if t is None:
        return (None, None)
    items = pairs(t)
    if not items:
        return (None, None)
    if k is None:
        return items[0]
    for i, (key, _val) in enumerate(items):
        if key == k:
            return items[i + 1] if i + 1 < len(items) else (None, None)
    return (None, None)


def tonumber(x, base=None):
    if x is None or isinstance(x, bool):
        return None
    if isinstance(x, (int, float)):
        return x
    s = str(x).strip()
    if not s:
        return None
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


def num(x):
    """Coerce numeric value or numeric string to int/float (Lua arithmetic semantics)."""
    tx = type(x)
    if tx is int or tx is float:
        return x
    r = tonumber(x)
    if r is None:
        raise TypeError(f"attempt to perform arithmetic on {tx.__name__} value ({x!r})")
    return r


def add(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a + b
    return num(a) + num(b)


def sub(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a - b
    return num(a) - num(b)


def mul(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a * b
    return num(a) * num(b)


def div(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a / b
    return num(a) / num(b)


def mod(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a % b
    return num(a) % num(b)


def pow_(a, b):
    ta, tb = type(a), type(b)
    if (ta is int or ta is float) and (tb is int or tb is float):
        return a ** b
    return num(a) ** num(b)


def neg(a):
    ta = type(a)
    if ta is int or ta is float:
        return -a
    return -num(a)


def num_range(start, stop, step=1):
    """Lua numeric `for i = start, stop, step` (inclusive bound, coerces strings & integer floats)."""
    start = num(start)
    stop = num(stop)
    step = num(step)
    if step == 0:
        raise ValueError("for loop step cannot be zero")
    if isinstance(start, float) and start.is_integer():
        start = int(start)
    if isinstance(stop, float) and stop.is_integer():
        stop = int(stop)
    if isinstance(step, float) and step.is_integer():
        step = int(step)
    if isinstance(start, int) and isinstance(stop, int) and isinstance(step, int):
        if step > 0:
            return range(start, stop + 1, step)
        return range(start, stop - 1, step)

    def _gen():
        cur = start
        if step > 0:
            while cur <= stop + 1e-12:
                yield int(cur) if isinstance(cur, float) and cur.is_integer() else cur
                cur += step
        else:
            while cur >= stop - 1e-12:
                yield int(cur) if isinstance(cur, float) and cur.is_integer() else cur
                cur += step

    return _gen()


def concat(a, b):
    sa = "" if a is None else (f"{a:g}" if isinstance(a, float) and a.is_integer() else str(a))
    sb = "" if b is None else (f"{b:g}" if isinstance(b, float) and b.is_integer() else str(b))
    return sa + sb


def length(x):
    if x is None:
        return 0
    if isinstance(x, dict):
        i = 1
        while i in x and x[i] is not None:
            i += 1
        return i - 1
    return len(x)


def tostring(x):
    if x is None:
        return "nil"
    if isinstance(x, bool):
        return "true" if x else "false"
    if isinstance(x, float) and x.is_integer():
        return f"{x:g}"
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
    if t is None:
        return ()
    if isinstance(t, dict):
        end = j if j is not None else length(t)
        return tuple(t.get(k) for k in range(int(num(i)), int(num(end)) + 1))
    end = j if j is not None else len(t)
    return tuple(t[int(num(i)) - 1:int(num(end))])


def pcall(fn, *args):
    try:
        res = fn(*args)
        if isinstance(res, tuple):
            return (True,) + res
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
    """Convert Lua 5.1 patterns (%d, %a, %s, %w, %l, %u, %p, %., [...], -) to Python regex."""
    cls_map = {
        "a": r"[A-Za-z]", "A": r"[^A-Za-z]",
        "c": r"[\x00-\x1f\x7f]", "C": r"[^\x00-\x1f\x7f]",
        "d": r"\d", "D": r"\D",
        "l": r"[a-z]", "L": r"[^a-z]",
        "u": r"[A-Z]", "U": r"[^A-Z]",
        "s": r"\s", "S": r"\S",
        "w": r"[A-Za-z0-9]", "W": r"[^A-Za-z0-9]",
        "x": r"[0-9A-Fa-f]", "X": r"[^0-9A-Fa-f]",
        "p": r"[^\w\s]", "P": r"[\w\s]",
    }
    in_cls_map = {
        "a": r"A-Za-z",
        "d": r"\d", "D": r"\D",
        "l": r"a-z",
        "u": r"A-Z",
        "s": r"\s", "S": r"\S",
        "w": r"A-Za-z0-9",
        "x": r"0-9A-Fa-f",
    }
    out = []
    i = 0
    n = len(pat)
    in_bracket = False
    while i < n:
        c = pat[i]
        if in_bracket:
            if c == "%" and i + 1 < n:
                nxt = pat[i + 1]
                out.append(in_cls_map.get(nxt, _py_re.escape(nxt)))
                i += 2
            elif c == "]":
                in_bracket = False
                out.append("]")
                i += 1
            elif c == "\\":
                out.append(r"\\")
                i += 1
            else:
                out.append(c)
                i += 1
            continue

        if c == "[":
            in_bracket = True
            out.append("[")
            i += 1
            if i < n and pat[i] == "^":
                out.append("^")
                i += 1
            if i < n and pat[i] == "]":
                out.append(r"\]")
                i += 1
        elif c == "%" and i + 1 < n:
            nxt = pat[i + 1]
            out.append(cls_map.get(nxt, _py_re.escape(nxt)))
            i += 2
        elif c == "-":
            # Non-greedy quantifier in Lua patterns when following a matchable atom
            out.append("*?" if out and out[-1] not in ("(", "^", "") else "-")
            i += 1
        elif c in ("{", "}", "\\", "|"):
            out.append("\\" + c)
            i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


_FMT_SPEC_RE = _py_re.compile(r"%([-#+0 ]*(?:\d+)?(?:\.\d+)?)([diuoxXeEfFgGcspq%])")


class _LuaStringLib:
    @staticmethod
    def format(fmt, *args):
        fmt = str(fmt)
        out = []
        arg_idx = 0
        pos = 0
        for m in _FMT_SPEC_RE.finditer(fmt):
            out.append(fmt[pos:m.start()])
            flags, conv = m.group(1), m.group(2)
            if conv == "%":
                out.append("%")
            else:
                val = args[arg_idx] if arg_idx < len(args) else None
                arg_idx += 1
                if conv in ("d", "i", "u", "o", "x", "X"):
                    py_conv = "d" if conv == "u" else conv
                    out.append(f"%{flags}{py_conv}" % int(num(val)))
                elif conv in ("e", "E", "f", "F", "g", "G"):
                    out.append(f"%{flags}{conv}" % float(num(val)))
                elif conv == "c":
                    out.append(chr(int(num(val))))
                elif conv == "q":
                    s = tostring(val).replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\\n")
                    out.append(f'"{s}"')
                else:
                    out.append(f"%{flags}s" % tostring(val))
            pos = m.end()
        out.append(fmt[pos:])
        return "".join(out)

    @staticmethod
    def len(s):
        return len(str(s)) if s is not None else 0

    @staticmethod
    def lower(s):
        return str(s).lower()

    @staticmethod
    def upper(s):
        return str(s).upper()

    @staticmethod
    def rep(s, n):
        return str(s) * int(num(n))

    @staticmethod
    def reverse(s):
        return str(s)[::-1]

    @staticmethod
    def sub(s, i, j=None):
        s = str(s)
        n = len(s)
        i = int(num(i))
        j = n if j is None else int(num(j))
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
        if s is None:
            return None
        s = str(s)
        pat = str(pat)
        start = int(num(init))
        if start < 0:
            start = max(1, len(s) + start + 1)
        idx0 = max(0, start - 1)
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
        if s is None:
            return None
        s = str(s)
        idx0 = max(0, int(num(init)) - 1)
        m = _py_re.search(_lua_pattern_to_regex(str(pat)), s[idx0:])
        if not m:
            return None
        return m.groups() if len(m.groups()) > 1 else (m.group(1) if m.groups() else m.group(0))

    @staticmethod
    def gmatch(s, pat):
        rx = _py_re.compile(_lua_pattern_to_regex(str(pat)))
        for m in rx.finditer(str(s)):
            if not m.groups():
                yield m.group(0)
            elif len(m.groups()) == 1:
                yield m.group(1)
            else:
                yield m.groups()

    gfind = gmatch

    @staticmethod
    def gsub(s, pat, repl, count=0):
        rx = _py_re.compile(_lua_pattern_to_regex(str(pat)))
        if callable(repl):
            res, _n = rx.subn(lambda m: tostring(repl(*(m.groups() or (m.group(0),))) or ""), str(s), count=int(num(count)))
        else:
            py_repl = _py_re.sub(r"%(\d)", r"\\\1", str(repl))
            res, _n = rx.subn(py_repl, str(s), count=int(num(count)))
        return res

    @staticmethod
    def byte(s, i=1):
        return ord(str(s)[int(num(i)) - 1])

    @staticmethod
    def char(*args):
        return "".join(chr(int(num(a))) for a in args)


class _LuaTableLib:
    @staticmethod
    def insert(t, *args):
        if isinstance(t, list):
            if len(args) == 1:
                t.append(args[0])
            else:
                t.insert(int(num(args[0])) - 1, args[1])
            return
        n = length(t)
        if len(args) == 1:
            t[n + 1] = args[0]
        else:
            pos = int(num(args[0]))
            val = args[1]
            for k in range(n, pos - 1, -1):
                t[k + 1] = t[k]
            t[pos] = val

    @staticmethod
    def remove(t, pos=None):
        if isinstance(t, list):
            return t.pop() if pos is None else t.pop(int(num(pos)) - 1)
        n = length(t)
        if n == 0:
            return None
        p = n if pos is None else int(num(pos))
        val = t.get(p)
        for k in range(p, n):
            t[k] = t.get(k + 1)
        t.pop(n, None)
        return val

    @staticmethod
    def concat(t, sep="", i=1, j=None):
        vals = unpack(t, i, j)
        return str(sep).join(tostring(v) for v in vals)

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

    @staticmethod
    def abs(x): return abs(num(x))
    @staticmethod
    def acos(x): return _py_math.acos(num(x))
    @staticmethod
    def asin(x): return _py_math.asin(num(x))
    @staticmethod
    def atan(x): return _py_math.atan(num(x))
    @staticmethod
    def atan2(y, x): return _py_math.atan2(num(y), num(x))
    @staticmethod
    def ceil(x): return _py_math.ceil(num(x))
    @staticmethod
    def cos(x): return _py_math.cos(num(x))
    @staticmethod
    def deg(x): return _py_math.degrees(num(x))
    @staticmethod
    def exp(x): return _py_math.exp(num(x))
    @staticmethod
    def floor(x): return _py_math.floor(num(x))
    @staticmethod
    def fmod(a, b): return _py_math.fmod(num(a), num(b))
    @staticmethod
    def log(x): return _py_math.log(num(x))
    @staticmethod
    def log10(x): return _py_math.log10(num(x))
    @staticmethod
    def max(*args): return max(num(a) for a in args)
    @staticmethod
    def min(*args): return min(num(a) for a in args)
    @staticmethod
    def pow(a, b): return num(a) ** num(b)
    @staticmethod
    def rad(x): return _py_math.radians(num(x))
    @staticmethod
    def sin(x): return _py_math.sin(num(x))
    @staticmethod
    def sqrt(x): return _py_math.sqrt(num(x))
    @staticmethod
    def tan(x): return _py_math.tan(num(x))
    @staticmethod
    def mod(a, b): return num(a) % num(b)

    @staticmethod
    def modf(x):
        f, i = _py_math.modf(num(x))
        return (i, f)


def _check_write_arg(idx, a):
    """Lua file:write / io.write accepts only strings and numbers (not tables/nil/bool)."""
    if isinstance(a, str):
        return a
    if isinstance(a, (int, float)) and not isinstance(a, bool):
        return tostring(a)
    raise TypeError(f"bad argument #{idx} to 'write' (string expected, got {lua_type(a)})")


class _LuaFileWrapper:
    def __init__(self, f):
        self._f = f

    def write(self, *args):
        for idx, a in enumerate(args, 1):
            self._f.write(_check_write_arg(idx, a))
        return self

    def read(self, fmt="*l"):
        if fmt in ("*a", "*all"):
            return self._f.read()
        if fmt in ("*l", "*line"):
            line = self._f.readline()
            if not line:
                return None
            return line.rstrip("\r\n")
        if fmt in ("*n", "*number"):
            buf = []
            while True:
                ch = self._f.read(1)
                if not ch:
                    break
                if ch.isspace():
                    if buf:
                        break
                    continue
                buf.append(ch)
            return tonumber("".join(buf)) if buf else None
        if isinstance(fmt, (int, float)):
            data = self._f.read(int(fmt))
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
    def __init__(self):
        self._default_out = None
        self._default_in = None

    def open(self, path, mode="r"):
        try:
            return _LuaFileWrapper(open(str(path), str(mode), encoding="utf-8", errors="replace"))
        except OSError:
            return None

    def output(self, file=None):
        if file is None:
            return self._default_out if self._default_out is not None else _LuaFileWrapper(_py_sys.stdout)
        if isinstance(file, _LuaFileWrapper):
            self._default_out = file
            return file
        if self._default_out is not None:
            try:
                self._default_out.close()
            except Exception:
                pass
        fh = _LuaFileWrapper(open(str(file), "w", encoding="utf-8", errors="replace"))
        self._default_out = fh
        return fh

    def input(self, file=None):
        if file is None:
            return self._default_in if self._default_in is not None else _LuaFileWrapper(_py_sys.stdin)
        if isinstance(file, _LuaFileWrapper):
            self._default_in = file
            return file
        if self._default_in is not None:
            try:
                self._default_in.close()
            except Exception:
                pass
        fh = _LuaFileWrapper(open(str(file), "r", encoding="utf-8", errors="replace"))
        self._default_in = fh
        return fh

    def write(self, *args):
        target = self._default_out
        if target is not None:
            return target.write(*args)
        for idx, a in enumerate(args, 1):
            _py_sys.stdout.write(_check_write_arg(idx, a))
        return None

    def read(self, fmt="*l"):
        if self._default_in is not None:
            return self._default_in.read(fmt)
        return _LuaFileWrapper(_py_sys.stdin).read(fmt)

    def flush(self):
        if self._default_out is not None:
            self._default_out.flush()
        else:
            _py_sys.stdout.flush()

    def close(self, f=None):
        if f is not None:
            f.close()
            if f is self._default_out:
                self._default_out = None
            if f is self._default_in:
                self._default_in = None
        elif self._default_out is not None:
            self._default_out.close()
            self._default_out = None

    def lines(self, path=None):
        if path is None:
            if self._default_in is not None:
                yield from self._default_in.lines()
            return
        with open(str(path), "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                yield line.rstrip("\r\n")


class _LuaOsLib:
    @staticmethod
    def exit(code=0):
        _py_sys.exit(code)

    @staticmethod
    def getenv(name):
        return _py_os.environ.get(str(name))

    @staticmethod
    def remove(path):
        _py_os.remove(str(path))
        return True

    @staticmethod
    def rename(old, new):
        _py_os.rename(str(old), str(new))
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
        return time.strftime(str(fmt))


string = _LuaStringLib()
table = _LuaTableLib()
math = _LuaMathLib()
io = _LuaIoLib()
os = _LuaOsLib()
