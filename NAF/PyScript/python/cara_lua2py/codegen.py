"""AST-to-Python 3 code generator for CARA Lua 5.1 scripts."""

import keyword as _py_keyword
from typing import List, Optional, Tuple
from . import parser as ast

PY_RESERVED = frozenset(_py_keyword.kwlist) | {"None", "True", "False"}
WARN_FUNCS = frozenset({"loadstring", "setmetatable", "getmetatable", "setfenv", "getfenv", "rawget", "rawset", "coroutine"})


def _safe_ident(name: str) -> str:
    if name in PY_RESERVED:
        return name + "_"
    return name


class CodeGen:
    def __init__(self):
        self.lines: List[str] = []
        self.warnings: List[str] = []
        self.indent_level: int = 0
        self.anon_counter: int = 0
        self.uses_lua_compat: bool = False
        self.uses_cara_xml: bool = False
        self.uses_sys: bool = False

    def emit(self, line: str = ""):
        if line:
            self.lines.append(("    " * self.indent_level) + line)
        else:
            self.lines.append("")

    def generate(self, chunk: ast.Chunk) -> Tuple[str, List[str]]:
        self.gen_block_stmts(chunk.body, allow_empty=True)

        header = ["# Auto-converted from Lua 5.1 to Python 3 by CARA (cara_lua2py)"]
        header.append("import cara")
        header.append("from cara import spec, dlg, gui, plot, star")
        if self.uses_sys:
            header.append("import sys")
        if self.uses_lua_compat:
            header.append("from cara_lua2py import compat as _lua")
        header.append("")

        body_text = "\n".join(self.lines).rstrip() + "\n"
        return "\n".join(header) + "\n" + body_text, self.warnings

    def gen_block_stmts(self, stmts: List[ast.Node], allow_empty: bool = False):
        if not stmts:
            if not allow_empty:
                self.emit("pass")
            return
        for s in stmts:
            self.gen_stmt(s)

    def _hoist_stmt_prefix(self, expr_fn):
        """Run expression generation, emitting any hoisted anonymous functions before the statement."""
        hoisted: List[Tuple[str, ast.FuncExpr]] = []
        prev = getattr(self, "_hoist_queue", None)
        self._hoist_queue = hoisted
        try:
            res = expr_fn()
        finally:
            self._hoist_queue = prev
        for fname, fnode in hoisted:
            self._emit_func_def(fname, fnode.params, fnode.vararg, fnode.body)
        return res

    def _emit_func_def(self, name: str, params: List[str], vararg: bool, body: List[ast.Node]):
        p_list = [_safe_ident(p) for p in params]
        if vararg:
            p_list.append("*_varargs")
        self.emit(f"def {name}({', '.join(p_list)}):")
        self.indent_level += 1
        self.gen_block_stmts(body, allow_empty=False)
        self.indent_level -= 1

    def gen_stmt(self, s: ast.Node):
        if isinstance(s, ast.AssignStmt):
            if not s.values:
                # `local a, b` -> `a = b = None`
                lhs = " = ".join(self.gen_expr(t) for t in s.targets)
                self.emit(f"{lhs} = None")
                return
            rhs_strs = self._hoist_stmt_prefix(lambda: [self.gen_expr(v) for v in s.values])
            lhs_strs = self._hoist_stmt_prefix(lambda: [self.gen_expr(t) for t in s.targets])
            # Pad missing RHS values with None (Lua semantics: local a, b = 1 -> b is nil)
            if len(lhs_strs) > len(rhs_strs) and len(rhs_strs) > 1:
                while len(rhs_strs) < len(lhs_strs):
                    rhs_strs.append("None")
            self.emit(f"{', '.join(lhs_strs)} = {', '.join(rhs_strs)}")

        elif isinstance(s, ast.FuncDefStmt):
            params = list(s.params)
            if s.method_name is not None:
                params = ["self"] + params
            if len(s.name_parts) == 1 and s.method_name is None:
                self._emit_func_def(_safe_ident(s.name_parts[0]), params, s.vararg, s.body)
            else:
                self.anon_counter += 1
                tmp_name = f"_fn_{self.anon_counter}"
                self._emit_func_def(tmp_name, params, s.vararg, s.body)
                target = ".".join(_safe_ident(p) for p in s.name_parts)
                if s.method_name is not None:
                    self.uses_lua_compat = True
                    target += "." + _safe_ident(s.method_name)
                    self.emit(f"{target} = _lua.method({tmp_name})")
                else:
                    self.emit(f"{target} = {tmp_name}")

        elif isinstance(s, ast.IfStmt):
            for idx, (cond, body) in enumerate(s.branches):
                cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(cond))
                kw = "if" if idx == 0 else "elif"
                self.emit(f"{kw} {cond_s}:")
                self.indent_level += 1
                self.gen_block_stmts(body, allow_empty=False)
                self.indent_level -= 1
            if s.else_body is not None:
                self.emit("else:")
                self.indent_level += 1
                self.gen_block_stmts(s.else_body, allow_empty=False)
                self.indent_level -= 1

        elif isinstance(s, ast.WhileStmt):
            cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.cond))
            self.emit(f"while {cond_s}:")
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False)
            self.indent_level -= 1

        elif isinstance(s, ast.RepeatStmt):
            self.emit("while True:")
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=True)
            cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.cond))
            self.emit(f"if {cond_s}:")
            self.indent_level += 1
            self.emit("break")
            self.indent_level -= 2

        elif isinstance(s, ast.ForNumStmt):
            self.uses_lua_compat = True
            start_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.start))
            stop_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.stop))
            if s.step is not None:
                step_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.step))
                iter_s = f"_lua.num_range({start_s}, {stop_s}, {step_s})"
            else:
                iter_s = f"_lua.num_range({start_s}, {stop_s})"
            self.emit(f"for {_safe_ident(s.var)} in {iter_s}:")
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False)
            self.indent_level -= 1

        elif isinstance(s, ast.ForInStmt):
            vars_s = ", ".join(_safe_ident(v) for v in s.vars)
            iter_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.iters[0]))
            self.emit(f"for {vars_s} in {iter_s}:")
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False)
            self.indent_level -= 1

        elif isinstance(s, ast.DoBlockStmt):
            self.gen_block_stmts(s.body, allow_empty=True)

        elif isinstance(s, ast.ReturnStmt):
            if not s.values:
                self.emit("return")
            else:
                vals = self._hoist_stmt_prefix(lambda: [self.gen_expr(v) for v in s.values])
                self.emit(f"return {', '.join(vals)}")

        elif isinstance(s, ast.BreakStmt):
            self.emit("break")

        elif isinstance(s, ast.ExprStmt):
            expr_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.expr))
            self.emit(expr_s)

    def gen_expr(self, e: ast.Node) -> str:
        if isinstance(e, ast.NilLit):
            return "None"
        if isinstance(e, ast.BoolLit):
            return "True" if e.value else "False"
        if isinstance(e, ast.NumLit):
            return e.raw
        if isinstance(e, ast.StrLit):
            return repr(e.value)
        if isinstance(e, ast.VarArg):
            return "*_varargs"
        if isinstance(e, ast.Ident):
            name = e.name
            if name in WARN_FUNCS:
                self.warnings.append(f"Line {e.line}: Lua primitive '{name}' may require manual review")
            if name in ("pairs", "ipairs", "tonumber", "tostring", "unpack", "pcall", "error",
                        "string", "table", "math", "io", "os"):
                self.uses_lua_compat = True
                return f"_lua.{name}"
            if name == "type":
                self.uses_lua_compat = True
                return "_lua.lua_type"
            if name == "assert":
                self.uses_lua_compat = True
                return "_lua.lua_assert"
            if name == "xml":
                self.uses_cara_xml = True
                return "cara.xml"
            if name == "log":
                return "dlg"
            if name == "script":
                return "dlg"
            return _safe_ident(name)

        if isinstance(e, ast.UnaryOp):
            operand = self.gen_expr(e.operand)
            if e.op == "-":
                return f"(-{operand})"
            if e.op == "not":
                return f"(not {operand})"
            if e.op == "#":
                self.uses_lua_compat = True
                return f"_lua.length({operand})"

        if isinstance(e, ast.BinOp):
            lhs = self.gen_expr(e.left)
            rhs = self.gen_expr(e.right)
            if e.op == "..":
                self.uses_lua_compat = True
                return f"_lua.concat({lhs}, {rhs})"
            if e.op == "~=":
                return f"({lhs} != {rhs})"
            if e.op == "^":
                return f"({lhs} ** {rhs})"
            return f"({lhs} {e.op} {rhs})"

        if isinstance(e, ast.FieldExpr):
            obj_s = self.gen_expr(e.obj)
            # Map Lua `log.info` -> `dlg.logInfo`, `log.warning` -> `dlg.logWarning`, `log.error` -> `dlg.logError`
            if isinstance(e.obj, ast.Ident) and e.obj.name == "log":
                lmap = {"info": "logInfo", "warning": "logWarning", "error": "logError"}
                if e.name in lmap:
                    return f"dlg.{lmap[e.name]}"
            if isinstance(e.obj, ast.Ident) and e.obj.name == "script" and e.name == "execute":
                return "dlg.doscript"
            return f"{obj_s}.{_safe_ident(e.name)}"

        if isinstance(e, ast.IndexExpr):
            return f"{self.gen_expr(e.obj)}[{self.gen_expr(e.key)}]"

        if isinstance(e, ast.CallExpr):
            fn_s = self.gen_expr(e.func)
            args_s = ", ".join(self.gen_expr(a) for a in e.args)
            return f"{fn_s}({args_s})"

        if isinstance(e, ast.MethodCallExpr):
            obj_s = self.gen_expr(e.obj)
            args_s = ", ".join(self.gen_expr(a) for a in e.args)
            return f"{obj_s}.{_safe_ident(e.method)}({args_s})"

        if isinstance(e, ast.TableLit):
            self.uses_lua_compat = True
            if not e.entries:
                return "_lua.Table()"
            array_items = []
            kv_pairs = []
            for ent in e.entries:
                if ent.key is None:
                    array_items.append(self.gen_expr(ent.value))
                else:
                    kv_pairs.append(f"({self.gen_expr(ent.key)}, {self.gen_expr(ent.value)})")
            parts = []
            if kv_pairs:
                parts.append(f"pairs_list=[{', '.join(kv_pairs)}]")
            if array_items:
                parts.append(f"array_items=[{', '.join(array_items)}]")
            return f"_lua.make_table({', '.join(parts)})"

        if isinstance(e, ast.FuncExpr):
            # Single-return expression -> clean Python lambda
            if (not e.vararg and len(e.body) == 1
                    and isinstance(e.body[0], ast.ReturnStmt)
                    and len(e.body[0].values) == 1):
                p_list = ", ".join(_safe_ident(p) for p in e.params)
                val_s = self.gen_expr(e.body[0].values[0])
                return f"(lambda {p_list}: {val_s})" if p_list else f"(lambda: {val_s})"
            # Multi-statement anonymous function (e.g. GUI callbacks) -> hoist into local def
            self.anon_counter += 1
            fname = f"_callback_{self.anon_counter}"
            if hasattr(self, "_hoist_queue") and self._hoist_queue is not None:
                self._hoist_queue.append((fname, e))
            else:
                self._emit_func_def(fname, e.params, e.vararg, e.body)
            return fname

        return "None"


def transpile(source: str) -> Tuple[str, List[str]]:
    chunk = ast.parse_lua(source)
    return CodeGen().generate(chunk)
