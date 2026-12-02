"""AST-to-Python 3 code generator for CARA Lua 5.1 scripts."""

import keyword as _py_keyword
from typing import List, Optional, Set, Tuple
from . import parser as ast
from .lexer import Comment

PY_RESERVED = frozenset(_py_keyword.kwlist) | {"None", "True", "False"}
WARN_FUNCS = frozenset({"loadstring", "setmetatable", "getmetatable", "setfenv", "getfenv", "rawget", "rawset", "coroutine"})
KNOWN_BUILTINS = frozenset({
    "cara", "spec", "dlg", "gui", "plot", "star", "xml", "log", "script",
    "print", "pairs", "ipairs", "tonumber", "tostring", "unpack", "pcall",
    "error", "string", "table", "math", "io", "os", "type", "assert",
    "next", "getn", "None", "True", "False", "_lua", "sys",
})

_ARITH_HELPERS = {
    "+": "add",
    "-": "sub",
    "*": "mul",
    "/": "div",
    "%": "mod",
    "^": "pow_",
}


def _safe_ident(name: str) -> str:
    if name in PY_RESERVED:
        return name + "_"
    return name


def _collect_direct_fn_scope(params: List[str], vararg: bool, body: List[ast.Node]) -> Tuple[Set[str], Set[str]]:
    """Collect (fn_locals, non_local_writes) for one function body without entering nested functions."""
    fn_locals: Set[str] = {_safe_ident(p) for p in params}
    if vararg:
        fn_locals.add("_varargs")

    # Pass 1: find all names declared `local` or loop-bound anywhere in this function's direct statements
    def find_locals(stmts: List[ast.Node]):
        for s in stmts:
            if isinstance(s, ast.AssignStmt):
                if s.is_local:
                    for t in s.targets:
                        if isinstance(t, ast.Ident):
                            fn_locals.add(_safe_ident(t.name))
            elif isinstance(s, ast.FuncDefStmt):
                if s.is_local and len(s.name_parts) == 1 and s.method_name is None:
                    fn_locals.add(_safe_ident(s.name_parts[0]))
            elif isinstance(s, ast.ForNumStmt):
                fn_locals.add(_safe_ident(s.var))
                find_locals(s.body)
            elif isinstance(s, ast.ForInStmt):
                for v in s.vars:
                    fn_locals.add(_safe_ident(v))
                find_locals(s.body)
            elif isinstance(s, ast.IfStmt):
                for _cond, br in s.branches:
                    find_locals(br)
                if s.else_body:
                    find_locals(s.else_body)
            elif isinstance(s, (ast.WhileStmt, ast.RepeatStmt, ast.DoBlockStmt)):
                find_locals(s.body)

    find_locals(body)

    # Pass 2: find all bare-identifier writes without `local` that are not in fn_locals
    non_local_writes: Set[str] = set()

    def find_writes(stmts: List[ast.Node]):
        for s in stmts:
            if isinstance(s, ast.AssignStmt):
                if not s.is_local:
                    for t in s.targets:
                        if isinstance(t, ast.Ident):
                            sn = _safe_ident(t.name)
                            if sn not in fn_locals:
                                non_local_writes.add(sn)
            elif isinstance(s, ast.FuncDefStmt):
                if not s.is_local and len(s.name_parts) == 1 and s.method_name is None:
                    sn = _safe_ident(s.name_parts[0])
                    if sn not in fn_locals:
                        non_local_writes.add(sn)
            elif isinstance(s, (ast.ForNumStmt, ast.ForInStmt, ast.WhileStmt, ast.RepeatStmt, ast.DoBlockStmt)):
                find_writes(s.body)
            elif isinstance(s, ast.IfStmt):
                for _cond, br in s.branches:
                    find_writes(br)
                if s.else_body:
                    find_writes(s.else_body)

    find_writes(body)
    return fn_locals, non_local_writes


def _collect_free_global_reads(chunk: ast.Chunk) -> List[str]:
    """Collect global variable names read anywhere in the chunk that may be undefined on first run."""
    top_defs: Set[str] = set()
    top_uncond_assigned: Set[str] = set()
    free_reads: Set[str] = set()

    # Collect top-level unconditionally defined function names (never need init_globals)
    for s in chunk.body:
        if isinstance(s, ast.FuncDefStmt) and len(s.name_parts) == 1 and s.method_name is None:
            top_defs.add(_safe_ident(s.name_parts[0]))

    def walk_expr(e: ast.Node, locals_set: Set[str]):
        if e is None:
            return
        if isinstance(e, ast.Ident):
            if e.name not in KNOWN_BUILTINS:
                sn = _safe_ident(e.name)
                if sn not in locals_set and sn not in top_defs:
                    free_reads.add(sn)
        elif isinstance(e, ast.UnaryOp):
            walk_expr(e.operand, locals_set)
        elif isinstance(e, ast.BinOp):
            walk_expr(e.left, locals_set)
            walk_expr(e.right, locals_set)
        elif isinstance(e, ast.FieldExpr):
            walk_expr(e.obj, locals_set)
        elif isinstance(e, ast.IndexExpr):
            walk_expr(e.obj, locals_set)
            walk_expr(e.key, locals_set)
        elif isinstance(e, ast.CallExpr):
            walk_expr(e.func, locals_set)
            for a in e.args:
                walk_expr(a, locals_set)
        elif isinstance(e, ast.MethodCallExpr):
            walk_expr(e.obj, locals_set)
            for a in e.args:
                walk_expr(a, locals_set)
        elif isinstance(e, ast.TableLit):
            for ent in e.entries:
                if ent.key is not None:
                    walk_expr(ent.key, locals_set)
                walk_expr(ent.value, locals_set)
        elif isinstance(e, ast.FuncExpr):
            sub_locals, _ = _collect_direct_fn_scope(e.params, e.vararg, e.body)
            walk_stmts(e.body, locals_set | sub_locals, is_top=False)

    def walk_lvalue(t: ast.Node, locals_set: Set[str]):
        # For `a.b = v` or `a[k] = v`, `a` and `k` ARE read!
        if isinstance(t, ast.FieldExpr):
            walk_expr(t.obj, locals_set)
        elif isinstance(t, ast.IndexExpr):
            walk_expr(t.obj, locals_set)
            walk_expr(t.key, locals_set)

    def walk_stmts(stmts: List[ast.Node], locals_set: Set[str], is_top: bool):
        cur_locals = set(locals_set)
        for s in stmts:
            if isinstance(s, ast.AssignStmt):
                for v in s.values:
                    walk_expr(v, cur_locals)
                for t in s.targets:
                    walk_lvalue(t, cur_locals)
                if s.is_local:
                    for t in s.targets:
                        if isinstance(t, ast.Ident):
                            cur_locals.add(_safe_ident(t.name))
                elif is_top:
                    for t in s.targets:
                        if isinstance(t, ast.Ident):
                            sn = _safe_ident(t.name)
                            if sn not in free_reads:
                                top_uncond_assigned.add(sn)
            elif isinstance(s, ast.FuncDefStmt):
                if len(s.name_parts) > 1 or s.method_name is not None:
                    if s.name_parts[0] not in KNOWN_BUILTINS:
                        sn = _safe_ident(s.name_parts[0])
                        if sn not in cur_locals and sn not in top_defs:
                            free_reads.add(sn)
                params = list(s.params) + (["self"] if s.method_name is not None else [])
                sub_locals, _ = _collect_direct_fn_scope(params, s.vararg, s.body)
                walk_stmts(s.body, cur_locals | sub_locals, is_top=False)
            elif isinstance(s, ast.IfStmt):
                for cond, br in s.branches:
                    walk_expr(cond, cur_locals)
                    walk_stmts(br, cur_locals, is_top=False)
                if s.else_body:
                    walk_stmts(s.else_body, cur_locals, is_top=False)
            elif isinstance(s, (ast.WhileStmt, ast.RepeatStmt)):
                walk_expr(s.cond, cur_locals)
                walk_stmts(s.body, cur_locals, is_top=False)
            elif isinstance(s, ast.ForNumStmt):
                walk_expr(s.start, cur_locals)
                walk_expr(s.stop, cur_locals)
                if s.step is not None:
                    walk_expr(s.step, cur_locals)
                walk_stmts(s.body, cur_locals | {_safe_ident(s.var)}, is_top=False)
            elif isinstance(s, ast.ForInStmt):
                for it in s.iters:
                    walk_expr(it, cur_locals)
                walk_stmts(s.body, cur_locals | {_safe_ident(v) for v in s.vars}, is_top=False)
            elif isinstance(s, ast.DoBlockStmt):
                walk_stmts(s.body, cur_locals, is_top=False)
            elif isinstance(s, ast.ReturnStmt):
                for v in s.values:
                    walk_expr(v, cur_locals)
            elif isinstance(s, ast.ExprStmt):
                walk_expr(s.expr, cur_locals)

    walk_stmts(chunk.body, set(), is_top=True)
    needed = sorted(free_reads - top_uncond_assigned - top_defs)
    return needed


def _format_single_comment(raw: str) -> str:
    txt = raw.rstrip()
    if not txt:
        return "#"
    if txt.startswith(" "):
        return "#" + txt
    if txt.startswith("-"):
        return "# " + txt
    return "# " + txt


def _format_comment_lines(c: Comment) -> List[str]:
    if not c.is_block:
        return [_format_single_comment(c.text)]
    lines = c.text.split("\n")
    # Trim single leading/trailing empty line from multiline --[[ ... ]] blocks
    if len(lines) > 1 and lines[0].strip() == "":
        lines = lines[1:]
    if len(lines) > 1 and lines[-1].strip() == "":
        lines = lines[:-1]
    out = []
    for ln in lines:
        s = ln.rstrip()
        if not s:
            out.append("#")
        elif s.startswith(" "):
            out.append("#" + s)
        else:
            out.append("# " + s)
    return out


class CodeGen:
    def __init__(self, comments: Optional[List[Comment]] = None, blank_lines: Optional[Set[int]] = None):
        self.lines: List[str] = []
        self.warnings: List[str] = []
        self.indent_level: int = 0
        self.anon_counter: int = 0
        self.uses_lua_compat: bool = False
        self.uses_cara_xml: bool = False
        self.uses_sys: bool = False
        self.scope_stack: List[Set[str]] = []
        self.comments: List[Comment] = comments or []
        self.c_idx: int = 0
        self.blank_lines: Set[int] = blank_lines or set()
        self.last_src_line: int = 0

    def emit(self, line: str = ""):
        if line:
            self.lines.append(("    " * self.indent_level) + line)
        else:
            self.lines.append("")

    def _can_emit_blank(self) -> bool:
        if not self.lines:
            return False
        prev = self.lines[-1]
        if prev == "":
            return False
        # Avoid blank line immediately after opening a Python suite (`def ...:`, `if ...:`, etc.)
        if prev.rstrip().endswith(":"):
            return False
        return True

    def _maybe_emit_blank(self, target_line: int):
        if target_line <= 0 or self.last_src_line <= 0 or target_line <= self.last_src_line + 1:
            return
        if not self._can_emit_blank():
            return
        for ln in range(self.last_src_line + 1, target_line):
            if ln in self.blank_lines:
                self.emit("")
                return

    def _emit_comments_before(self, line_limit: int, inclusive: bool = False):
        while self.c_idx < len(self.comments):
            c = self.comments[self.c_idx]
            if inclusive:
                if c.start_line > line_limit:
                    break
            else:
                if c.start_line >= line_limit:
                    break
            self._maybe_emit_blank(c.start_line)
            for cl in _format_comment_lines(c):
                self.emit(cl)
            self.last_src_line = max(self.last_src_line, c.end_line)
            self.c_idx += 1

    def _pop_inline_comment(self, line: int) -> str:
        if line <= 0 or self.c_idx >= len(self.comments):
            return ""
        c = self.comments[self.c_idx]
        if c.start_line == line and c.inline and not c.is_block:
            self.c_idx += 1
            self.last_src_line = max(self.last_src_line, c.end_line)
            return "  " + _format_single_comment(c.text)
        return ""

    def _emit_stmt_line(self, code: str, line: int, end_line: int = 0):
        suffix = self._pop_inline_comment(end_line if end_line > 0 else line)
        self.emit(code + suffix)
        self.last_src_line = max(self.last_src_line, end_line if end_line > 0 else line)

    def generate(self, chunk: ast.Chunk) -> Tuple[str, List[str]]:
        free_globals = _collect_free_global_reads(chunk)
        self.scope_stack = [set()]
        self.gen_block_stmts(chunk.body, allow_empty=True, end_line=chunk.end_line)
        if chunk.end_line > 0:
            self._emit_comments_before(chunk.end_line + 1, inclusive=True)

        if free_globals:
            self.uses_lua_compat = True

        header = ["# Auto-converted from Lua 5.1 to Python 3 by CARA (cara_lua2py)"]
        header.append("import cara")
        header.append("from cara import spec, dlg, gui, plot, star")
        if self.uses_sys:
            header.append("import sys")
        if self.uses_lua_compat:
            header.append("from cara_lua2py import compat as _lua")
        if free_globals:
            names_lit = ", ".join(repr(n) for n in free_globals)
            if len(free_globals) == 1:
                names_lit += ","
            header.append(f"_lua.init_globals(globals(), ({names_lit}))")
        header.append("")

        body_text = "\n".join(self.lines).rstrip() + "\n"
        return "\n".join(header) + "\n" + body_text, self.warnings

    def gen_block_stmts(self, stmts: List[ast.Node], allow_empty: bool = False, end_line: int = 0):
        if not stmts:
            if end_line > 0:
                self._emit_comments_before(end_line, inclusive=False)
            if not allow_empty:
                self.emit("pass")
            return
        for s in stmts:
            self.gen_stmt(s)
        if end_line > 0:
            self._emit_comments_before(end_line, inclusive=False)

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
            self._emit_func_def(fname, fnode.params, fnode.vararg, fnode.body,
                                start_line=fnode.line, end_line=fnode.end_line)
        return res

    def _emit_func_def(self, name: str, params: List[str], vararg: bool, body: List[ast.Node],
                       start_line: int = 0, end_line: int = 0):
        if start_line > 0:
            self._emit_comments_before(start_line, inclusive=False)
            self._maybe_emit_blank(start_line)
        p_list = [_safe_ident(p) for p in params]
        if vararg:
            p_list.append("*_varargs")
        fn_locals, non_local_writes = _collect_direct_fn_scope(params, vararg, body)

        # Enclosing function locals (excluding scope_stack[0] which is Python module global scope!)
        enclosing_fn_locals: Set[str] = set()
        for sc in self.scope_stack[1:]:
            enclosing_fn_locals |= sc

        nonlocals = sorted(w for w in non_local_writes if w in enclosing_fn_locals)
        globals_ = sorted(w for w in non_local_writes if w not in enclosing_fn_locals)

        suffix = self._pop_inline_comment(start_line)
        self.emit(f"def {name}({', '.join(p_list)}):{suffix}")
        if start_line > 0:
            self.last_src_line = max(self.last_src_line, start_line)
        self.indent_level += 1
        if globals_:
            self.emit(f"global {', '.join(globals_)}")
        if nonlocals:
            self.emit(f"nonlocal {', '.join(nonlocals)}")
        self.scope_stack.append(fn_locals)
        try:
            self.gen_block_stmts(body, allow_empty=False, end_line=end_line)
        finally:
            self.scope_stack.pop()
        self.indent_level -= 1
        if end_line > 0:
            self.last_src_line = max(self.last_src_line, end_line)
            # Consume inline comment attached to Lua's closing `end` (e.g., `end -- function Foo`)
            end_c = self._pop_inline_comment(end_line)
            if end_c:
                self.emit(end_c.strip())

    def gen_lvalue(self, t: ast.Node) -> str:
        """Generate an assignment target (keeps `obj[key]` writable instead of `_lua.get`)."""
        if isinstance(t, ast.IndexExpr):
            return f"{self.gen_expr(t.obj)}[{self.gen_expr(t.key)}]"
        if isinstance(t, ast.FieldExpr):
            return f"{self.gen_expr(t.obj)}.{_safe_ident(t.name)}"
        if isinstance(t, ast.Ident):
            return _safe_ident(t.name)
        return self.gen_expr(t)

    def gen_stmt(self, s: ast.Node):
        if s.line > 0:
            self._emit_comments_before(s.line, inclusive=False)
            self._maybe_emit_blank(s.line)

        if isinstance(s, ast.AssignStmt):
            if not s.values:
                lhs = " = ".join(self.gen_lvalue(t) for t in s.targets)
                self._emit_stmt_line(f"{lhs} = None", s.line, s.end_line)
                return
            rhs_strs = self._hoist_stmt_prefix(lambda: [self.gen_expr(v) for v in s.values])
            lhs_strs = self._hoist_stmt_prefix(lambda: [self.gen_lvalue(t) for t in s.targets])
            n_lhs = len(lhs_strs)
            n_rhs = len(rhs_strs)
            if n_lhs == 1 and n_rhs == 1:
                self._emit_stmt_line(f"{lhs_strs[0]} = {rhs_strs[0]}", s.line, s.end_line)
            elif n_lhs >= 2 and n_rhs == 1:
                self.uses_lua_compat = True
                self._emit_stmt_line(f"{', '.join(lhs_strs)} = _lua.unpack_n({rhs_strs[0]}, {n_lhs})", s.line, s.end_line)
            elif n_lhs > n_rhs and n_rhs >= 2:
                self.uses_lua_compat = True
                rem = n_lhs - (n_rhs - 1)
                head = ", ".join(rhs_strs[:-1])
                self._emit_stmt_line(f"{', '.join(lhs_strs)} = ({head}, *_lua.unpack_n({rhs_strs[-1]}, {rem}))", s.line, s.end_line)
            elif n_lhs < n_rhs:
                self.uses_lua_compat = True
                code = (f"{', '.join(lhs_strs)} = _lua.unpack_n(({', '.join(rhs_strs)}), {n_lhs})" if n_lhs > 1
                        else f"{lhs_strs[0]} = ({', '.join(rhs_strs)})[0]")
                self._emit_stmt_line(code, s.line, s.end_line)
            else:
                self._emit_stmt_line(f"{', '.join(lhs_strs)} = {', '.join(rhs_strs)}", s.line, s.end_line)

        elif isinstance(s, ast.FuncDefStmt):
            params = list(s.params)
            if s.method_name is not None:
                params = ["self"] + params
            if len(s.name_parts) == 1 and s.method_name is None:
                self._emit_func_def(_safe_ident(s.name_parts[0]), params, s.vararg, s.body,
                                    start_line=s.line, end_line=s.end_line)
            else:
                self.anon_counter += 1
                tmp_name = f"_fn_{self.anon_counter}"
                self._emit_func_def(tmp_name, params, s.vararg, s.body,
                                    start_line=s.line, end_line=s.end_line)
                target = ".".join(_safe_ident(p) for p in s.name_parts)
                if s.method_name is not None:
                    self.uses_lua_compat = True
                    target += "." + _safe_ident(s.method_name)
                    self.emit(f"{target} = _lua.method({tmp_name})")
                else:
                    self.emit(f"{target} = {tmp_name}")

        elif isinstance(s, ast.IfStmt):
            n_br = len(s.branches)
            for idx, (cond, body) in enumerate(s.branches):
                br_line = s.branch_lines[idx] if idx < len(s.branch_lines) else s.line
                if idx > 0 and br_line > 0:
                    self._emit_comments_before(br_line, inclusive=False)
                cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(cond))
                kw = "if" if idx == 0 else "elif"
                suffix = self._pop_inline_comment(br_line)
                self.emit(f"{kw} {cond_s}:{suffix}")
                if br_line > 0:
                    self.last_src_line = max(self.last_src_line, br_line)
                if idx + 1 < n_br:
                    next_limit = s.branch_lines[idx + 1] if (idx + 1) < len(s.branch_lines) else 0
                elif s.else_line:
                    next_limit = s.else_line
                else:
                    next_limit = s.end_line
                self.indent_level += 1
                self.gen_block_stmts(body, allow_empty=False, end_line=next_limit)
                self.indent_level -= 1
            if s.else_body is not None:
                el_line = s.else_line or 0
                if el_line > 0:
                    self._emit_comments_before(el_line, inclusive=False)
                suffix = self._pop_inline_comment(el_line)
                self.emit(f"else:{suffix}")
                if el_line > 0:
                    self.last_src_line = max(self.last_src_line, el_line)
                self.indent_level += 1
                self.gen_block_stmts(s.else_body, allow_empty=False, end_line=s.end_line)
                self.indent_level -= 1
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)
                end_c = self._pop_inline_comment(s.end_line)
                if end_c:
                    self.emit(end_c.strip())

        elif isinstance(s, ast.WhileStmt):
            cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.cond))
            suffix = self._pop_inline_comment(s.line)
            self.emit(f"while {cond_s}:{suffix}")
            self.last_src_line = max(self.last_src_line, s.line)
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False, end_line=s.end_line)
            self.indent_level -= 1
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)
                end_c = self._pop_inline_comment(s.end_line)
                if end_c:
                    self.emit(end_c.strip())

        elif isinstance(s, ast.RepeatStmt):
            suffix = self._pop_inline_comment(s.line)
            self.emit(f"while True:{suffix}")
            self.last_src_line = max(self.last_src_line, s.line)
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=True, end_line=s.until_line)
            cond_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.cond))
            until_c = self._pop_inline_comment(s.end_line)
            self.emit(f"if {cond_s}:{until_c}")
            self.indent_level += 1
            self.emit("break")
            self.indent_level -= 2
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)

        elif isinstance(s, ast.ForNumStmt):
            self.uses_lua_compat = True
            start_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.start))
            stop_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.stop))
            if s.step is not None:
                step_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.step))
                iter_s = f"_lua.num_range({start_s}, {stop_s}, {step_s})"
            else:
                iter_s = f"_lua.num_range({start_s}, {stop_s})"
            suffix = self._pop_inline_comment(s.line)
            self.emit(f"for {_safe_ident(s.var)} in {iter_s}:{suffix}")
            self.last_src_line = max(self.last_src_line, s.line)
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False, end_line=s.end_line)
            self.indent_level -= 1
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)
                end_c = self._pop_inline_comment(s.end_line)
                if end_c:
                    self.emit(end_c.strip())

        elif isinstance(s, ast.ForInStmt):
            vars_s = ", ".join(_safe_ident(v) for v in s.vars)
            iter_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.iters[0]))
            suffix = self._pop_inline_comment(s.line)
            self.emit(f"for {vars_s} in {iter_s}:{suffix}")
            self.last_src_line = max(self.last_src_line, s.line)
            self.indent_level += 1
            self.gen_block_stmts(s.body, allow_empty=False, end_line=s.end_line)
            self.indent_level -= 1
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)
                end_c = self._pop_inline_comment(s.end_line)
                if end_c:
                    self.emit(end_c.strip())

        elif isinstance(s, ast.DoBlockStmt):
            self.gen_block_stmts(s.body, allow_empty=True, end_line=s.end_line)
            if s.end_line > 0:
                self.last_src_line = max(self.last_src_line, s.end_line)
                end_c = self._pop_inline_comment(s.end_line)
                if end_c:
                    self.emit(end_c.strip())

        elif isinstance(s, ast.ReturnStmt):
            if not s.values:
                self._emit_stmt_line("return", s.line, s.end_line)
            else:
                vals = self._hoist_stmt_prefix(lambda: [self.gen_expr(v) for v in s.values])
                self._emit_stmt_line(f"return {', '.join(vals)}", s.line, s.end_line)

        elif isinstance(s, ast.BreakStmt):
            self._emit_stmt_line("break", s.line, s.end_line)

        elif isinstance(s, ast.ExprStmt):
            expr_s = self._hoist_stmt_prefix(lambda: self.gen_expr(s.expr))
            self._emit_stmt_line(expr_s, s.line, s.end_line)

    def _gen_call_args(self, args: List[ast.Node]) -> str:
        if not args:
            return ""
        parts = []
        last_idx = len(args) - 1
        for i, a in enumerate(args):
            s = self.gen_expr(a)
            if i == last_idx and isinstance(a, (ast.CallExpr, ast.MethodCallExpr)):
                self.uses_lua_compat = True
                parts.append(f"*_lua.expand_arg({s})")
            else:
                parts.append(s)
        return ", ".join(parts)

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
            if name == "next":
                self.uses_lua_compat = True
                return "_lua.lua_next"
            if name == "getn":
                self.uses_lua_compat = True
                return "_lua.length"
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
                if isinstance(e.operand, ast.NumLit):
                    return f"(-{operand})"
                self.uses_lua_compat = True
                return f"_lua.neg({operand})"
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
            if e.op in _ARITH_HELPERS:
                if isinstance(e.left, ast.NumLit) and isinstance(e.right, ast.NumLit):
                    py_op = "**" if e.op == "^" else e.op
                    return f"({lhs} {py_op} {rhs})"
                self.uses_lua_compat = True
                return f"_lua.{_ARITH_HELPERS[e.op]}({lhs}, {rhs})"
            return f"({lhs} {e.op} {rhs})"

        if isinstance(e, ast.FieldExpr):
            obj_s = self.gen_expr(e.obj)
            if isinstance(e.obj, ast.Ident) and e.obj.name == "log":
                lmap = {"info": "logInfo", "warning": "logWarning", "error": "logError"}
                if e.name in lmap:
                    return f"dlg.{lmap[e.name]}"
            if isinstance(e.obj, ast.Ident) and e.obj.name == "script" and e.name == "execute":
                return "dlg.doscript"
            return f"{obj_s}.{_safe_ident(e.name)}"

        if isinstance(e, ast.IndexExpr):
            self.uses_lua_compat = True
            return f"_lua.get({self.gen_expr(e.obj)}, {self.gen_expr(e.key)})"

        if isinstance(e, ast.CallExpr):
            fn_s = self.gen_expr(e.func)
            args_s = self._gen_call_args(e.args)
            return f"{fn_s}({args_s})"

        if isinstance(e, ast.MethodCallExpr):
            obj_s = self.gen_expr(e.obj)
            args_s = self._gen_call_args(e.args)
            return f"{obj_s}.{_safe_ident(e.method)}({args_s})"

        if isinstance(e, ast.TableLit):
            self.uses_lua_compat = True
            if not e.entries:
                return "_lua.Table()"
            pos_entries = [ent for ent in e.entries if ent.key is None]
            array_items = []
            kv_pairs = []
            pos_idx = 0
            for ent in e.entries:
                if ent.key is None:
                    val_s = self.gen_expr(ent.value)
                    if pos_idx == len(pos_entries) - 1 and isinstance(ent.value, (ast.CallExpr, ast.MethodCallExpr)):
                        array_items.append(f"*_lua.as_tuple({val_s})")
                    else:
                        array_items.append(val_s)
                    pos_idx += 1
                else:
                    kv_pairs.append(f"({self.gen_expr(ent.key)}, {self.gen_expr(ent.value)})")
            parts = []
            if kv_pairs:
                parts.append(f"pairs_list=[{', '.join(kv_pairs)}]")
            if array_items:
                parts.append(f"array_items=[{', '.join(array_items)}]")
            return f"_lua.make_table({', '.join(parts)})"

        if isinstance(e, ast.FuncExpr):
            if (not e.vararg and len(e.body) == 1
                    and isinstance(e.body[0], ast.ReturnStmt)
                    and len(e.body[0].values) == 1):
                p_list = ", ".join(_safe_ident(p) for p in e.params)
                val_s = self.gen_expr(e.body[0].values[0])
                return f"(lambda {p_list}: {val_s})" if p_list else f"(lambda: {val_s})"
            self.anon_counter += 1
            fname = f"_callback_{self.anon_counter}"
            if hasattr(self, "_hoist_queue") and self._hoist_queue is not None:
                self._hoist_queue.append((fname, e))
            else:
                self._emit_func_def(fname, e.params, e.vararg, e.body)
            return fname

        return "None"


def transpile(source: str) -> Tuple[str, List[str]]:
    chunk, comments, blank_lines = ast.parse_lua_with_trivia(source)
    return CodeGen(comments=comments, blank_lines=blank_lines).generate(chunk)
