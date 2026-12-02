"""CARA Python 3 runtime bootstrap: stdio routing, repository importer, REPL, debugger, and `cara` namespace."""

import code
import importlib.abc
import importlib.machinery
import importlib.util
import sys
import traceback
import types

import _cara_core


class _CaraStream:
    """Redirects sys.stdout / sys.stderr to Py::Engine notifications."""

    def __init__(self, writer, is_error=False):
        self._writer = writer
        self._is_error = is_error
        self.encoding = "utf-8"

    def write(self, data):
        if not data:
            return 0
        if not isinstance(data, str):
            data = str(data)
        self._writer(data)
        return len(data)

    def flush(self):
        pass

    def isatty(self):
        return False


class _CaraRepoLoader(importlib.abc.Loader):
    def __init__(self, source, origin):
        self._source = source
        self._origin = origin

    def create_module(self, spec):
        return None

    def exec_module(self, module):
        code_obj = compile(self._source, self._origin, "exec")
        exec(code_obj, module.__dict__)


class _CaraRepoFinder(importlib.abc.MetaPathFinder):
    """Allows `import MyRepoScript` to load scripts stored in the active .cara repository."""

    def find_spec(self, fullname, path, target=None):
        if "." in fullname:
            return None
        res = _cara_core._internal.find_repo_script(fullname)
        if res is None:
            return None
        source, origin = res
        loader = _CaraRepoLoader(source, origin)
        return importlib.machinery.ModuleSpec(fullname, loader, origin=origin)


class _CaraQrcLoader(importlib.abc.Loader):
    def __init__(self, qrc_path, is_pkg=False):
        self._qrc_path = qrc_path
        self._is_pkg = is_pkg

    def create_module(self, spec):
        return None

    def exec_module(self, module):
        source = _cara_core._internal.read_qrc_file(self._qrc_path)
        if source is None:
            raise ImportError(f"Missing embedded resource: {self._qrc_path}")
        if self._is_pkg:
            module.__path__ = [self._qrc_path.rsplit("/", 1)[0]]
        code_obj = compile(source, f"<cara:{self._qrc_path}>", "exec")
        exec(code_obj, module.__dict__)


class _CaraQrcFinder(importlib.abc.MetaPathFinder):
    """Loads embedded pure-Python modules (cara_lua2py, cara_xml) from Qt resources."""

    _PREFIXES = ("cara_lua2py", "cara_xml")

    def find_spec(self, fullname, path, target=None):
        top = fullname.split(".", 1)[0]
        if top not in self._PREFIXES:
            return None
        rel = fullname.replace(".", "/")
        pkg_path = f":/PyScript/python/{rel}/__init__.py"
        if _cara_core._internal.qrc_exists(pkg_path):
            loader = _CaraQrcLoader(pkg_path, is_pkg=True)
            spec = importlib.machinery.ModuleSpec(fullname, loader, origin=pkg_path, is_package=True)
            spec.submodule_search_locations = [f":/PyScript/python/{rel}"]
            return spec
        mod_path = f":/PyScript/python/{rel}.py"
        if _cara_core._internal.qrc_exists(mod_path):
            loader = _CaraQrcLoader(mod_path, is_pkg=False)
            return importlib.machinery.ModuleSpec(fullname, loader, origin=mod_path, is_package=False)
        return None


class _CaraAbortExecution(BaseException):
    """Internal exception raised when the user aborts a running script."""


def _format_local_val(val):
    try:
        r = repr(val)
    except Exception:
        r = f"<{type(val).__name__}>"
    if len(r) > 200:
        r = r[:197] + "..."
    return r


def _cara_trace_dispatch(frame, event, arg):
    if event != "line":
        return _cara_trace_dispatch
    filename = frame.f_code.co_filename
    # Skip internal bootstrap/stdlib frames unless explicitly debugging them
    if filename.startswith("<cara:") or filename == "<frozen importlib._bootstrap>":
        return _cara_trace_dispatch

    frames_out = []
    cur = frame
    depth = 0
    while cur is not None and depth < 64:
        fn = cur.f_code.co_filename
        if not fn.startswith("<cara:"):
            locs = []
            for k, v in cur.f_locals.items():
                if k.startswith("__") and k.endswith("__"):
                    continue
                locs.append((str(k), _format_local_val(v)))
            frames_out.append((fn, cur.f_code.co_name, int(cur.f_lineno), locs))
            depth += 1
        cur = cur.f_back

    keep_going = _cara_core._internal.on_trace_line(filename, int(frame.f_lineno), frames_out)
    if not keep_going:
        raise _CaraAbortExecution("Script execution aborted")
    return _cara_trace_dispatch


def _install_cara_namespace():
    # Install QRC finder first so `cara_xml` and `cara_lua2py` can be imported immediately
    if not any(isinstance(f, _CaraQrcFinder) for f in sys.meta_path):
        sys.meta_path.append(_CaraQrcFinder())
    if not any(isinstance(f, _CaraRepoFinder) for f in sys.meta_path):
        sys.meta_path.append(_CaraRepoFinder())

    import cara_xml

    cara_mod = types.ModuleType("cara")
    cara_mod.__doc__ = "CARA NMR Python 3 scripting API"
    cara_mod.__package__ = "cara"
    cara_mod.__path__ = []

    cara_mod.spec = _cara_core.spec
    cara_mod.star = _cara_core.star
    cara_mod.dlg = _cara_core.dlg
    cara_mod.gui = _cara_core.gui
    cara_mod.plot = _cara_core.plot
    cara_mod.xml = cara_xml
    cara_mod.explorer = None
    cara_mod.repository = None

    def _cara_getattr(name):
        rep = cara_mod.repository
        if rep is not None and hasattr(rep, name):
            return getattr(rep, name)
        raise AttributeError(f"module 'cara' has no attribute {name!r}")

    cara_mod.__getattr__ = _cara_getattr

    sys.modules["cara"] = cara_mod
    sys.modules["cara.spec"] = _cara_core.spec
    sys.modules["cara.star"] = _cara_core.star
    sys.modules["cara.dlg"] = _cara_core.dlg
    sys.modules["cara.gui"] = _cara_core.gui
    sys.modules["cara.plot"] = _cara_core.plot
    sys.modules["cara.xml"] = cara_xml

    # Convenience top-level aliases matching CARA scripting conventions
    # (Deliberately do NOT shadow Python stdlib `xml` in sys.modules!)
    sys.modules["spec"] = _cara_core.spec
    sys.modules["dlg"] = _cara_core.dlg
    sys.modules["gui"] = _cara_core.gui
    sys.modules["plot"] = _cara_core.plot
    sys.modules["star"] = _cara_core.star

    main_mod = sys.modules["__main__"]
    main_mod.__dict__.setdefault("cara", cara_mod)
    main_mod.__dict__.setdefault("spec", _cara_core.spec)
    main_mod.__dict__.setdefault("dlg", _cara_core.dlg)
    main_mod.__dict__.setdefault("gui", _cara_core.gui)
    main_mod.__dict__.setdefault("plot", _cara_core.plot)
    main_mod.__dict__.setdefault("star", _cara_core.star)


class _CaraConsole(code.InteractiveConsole):
    def write(self, data):
        sys.stderr.write(data)


_console = None


def _get_console():
    global _console
    if _console is None:
        main_mod = sys.modules["__main__"]
        _console = _CaraConsole(locals=main_mod.__dict__, filename="<terminal>")
    return _console


def _reset_console():
    global _console
    main_mod = sys.modules["__main__"]
    _console = _CaraConsole(locals=main_mod.__dict__, filename="<terminal>")


def _push_interactive_line(line):
    con = _get_console()
    return bool(con.push(line))


def _set_tracing(enabled):
    if enabled:
        sys.settrace(_cara_trace_dispatch)
    else:
        sys.settrace(None)


callback_errors = []


def record_callback_error(msg):
    callback_errors.append(str(msg))
    if len(callback_errors) > 200:
        del callback_errors[:-200]


def invoke_callback(cb, args):
    """Invoke a Qt GUI callback, adapting argument count for Lua-style and Pythonic handlers."""
    import inspect
    try:
        sig = inspect.signature(cb)
        params = list(sig.parameters.values())
        has_varargs = any(p.kind == inspect.Parameter.VAR_POSITIONAL for p in params)
        if has_varargs:
            return cb(*args)
        pos_params = [
            p for p in params
            if p.kind in (inspect.Parameter.POSITIONAL_ONLY, inspect.Parameter.POSITIONAL_OR_KEYWORD)
        ]
        max_pos = len(pos_params)
        min_pos = sum(1 for p in pos_params if p.default is inspect.Parameter.empty)
        if len(args) > max_pos:
            args = args[:max_pos]
        elif len(args) < min_pos:
            args = tuple(args) + (None,) * (min_pos - len(args))
    except (ValueError, TypeError):
        pass
    return cb(*args)


def bootstrap():
    sys.stdout = _CaraStream(_cara_core._internal.write_stdout, is_error=False)
    sys.stderr = _CaraStream(_cara_core._internal.write_stderr, is_error=True)
    _install_cara_namespace()


bootstrap()
