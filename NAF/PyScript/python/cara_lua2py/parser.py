"""Recursive-descent Lua 5.1 parser producing a clean AST."""

from dataclasses import dataclass, field
from typing import List, Optional, Tuple
from .lexer import Comment, Token, tokenize, tokenize_with_trivia


class ParseError(SyntaxError):
    pass


# --- AST Node Definitions ---

@dataclass
class Node:
    line: int = 0
    end_line: int = 0


@dataclass
class Chunk(Node):
    body: List[Node] = field(default_factory=list)


@dataclass
class NilLit(Node):
    pass


@dataclass
class BoolLit(Node):
    value: bool = False


@dataclass
class NumLit(Node):
    raw: str = "0"


@dataclass
class StrLit(Node):
    value: str = ""


@dataclass
class VarArg(Node):
    pass


@dataclass
class Ident(Node):
    name: str = ""


@dataclass
class UnaryOp(Node):
    op: str = ""
    operand: Node = None


@dataclass
class BinOp(Node):
    op: str = ""
    left: Node = None
    right: Node = None


@dataclass
class FieldExpr(Node):
    obj: Node = None
    name: str = ""


@dataclass
class IndexExpr(Node):
    obj: Node = None
    key: Node = None


@dataclass
class CallExpr(Node):
    func: Node = None
    args: List[Node] = field(default_factory=list)


@dataclass
class MethodCallExpr(Node):
    obj: Node = None
    method: str = ""
    args: List[Node] = field(default_factory=list)


@dataclass
class TableEntry(Node):
    key: Optional[Node] = None   # None for positional array entry
    value: Node = None


@dataclass
class TableLit(Node):
    entries: List[TableEntry] = field(default_factory=list)


@dataclass
class FuncExpr(Node):
    params: List[str] = field(default_factory=list)
    vararg: bool = False
    body: List[Node] = field(default_factory=list)


@dataclass
class AssignStmt(Node):
    targets: List[Node] = field(default_factory=list)
    values: List[Node] = field(default_factory=list)
    is_local: bool = False


@dataclass
class FuncDefStmt(Node):
    name_parts: List[str] = field(default_factory=list)
    method_name: Optional[str] = None
    params: List[str] = field(default_factory=list)
    vararg: bool = False
    body: List[Node] = field(default_factory=list)
    is_local: bool = False


@dataclass
class IfStmt(Node):
    branches: List[Tuple[Node, List[Node]]] = field(default_factory=list)
    branch_lines: List[int] = field(default_factory=list)
    else_body: Optional[List[Node]] = None
    else_line: Optional[int] = None


@dataclass
class WhileStmt(Node):
    cond: Node = None
    body: List[Node] = field(default_factory=list)


@dataclass
class RepeatStmt(Node):
    body: List[Node] = field(default_factory=list)
    cond: Node = None
    until_line: int = 0


@dataclass
class ForNumStmt(Node):
    var: str = ""
    start: Node = None
    stop: Node = None
    step: Optional[Node] = None
    body: List[Node] = field(default_factory=list)


@dataclass
class ForInStmt(Node):
    vars: List[str] = field(default_factory=list)
    iters: List[Node] = field(default_factory=list)
    body: List[Node] = field(default_factory=list)


@dataclass
class DoBlockStmt(Node):
    body: List[Node] = field(default_factory=list)


@dataclass
class ReturnStmt(Node):
    values: List[Node] = field(default_factory=list)


@dataclass
class BreakStmt(Node):
    pass


@dataclass
class ExprStmt(Node):
    expr: Node = None


# Operator precedence table (Lua 5.1 Reference Manual)
BINOP_PREC = {
    "or": (1, 1),
    "and": (2, 2),
    "<": (3, 3), ">": (3, 3), "<=": (3, 3), ">=": (3, 3), "~=": (3, 3), "==": (3, 3),
    "..": (5, 4),  # right-associative
    "+": (6, 6), "-": (6, 6),
    "*": (7, 7), "/": (7, 7), "%": (7, 7),
    "^": (10, 9),  # right-associative
}
UNARY_PREC = 8
BLOCK_FOLLOW = frozenset({"else", "elseif", "end", "until"})


class Parser:
    def __init__(self, tokens: List[Token]):
        self.tokens = tokens
        self.pos = 0

    def cur(self) -> Token:
        return self.tokens[self.pos]

    def peek(self, offset: int = 1) -> Token:
        idx = self.pos + offset
        return self.tokens[idx] if idx < len(self.tokens) else self.tokens[-1]

    def advance(self) -> Token:
        tok = self.tokens[self.pos]
        if tok.kind != "EOF":
            self.pos += 1
        return tok

    def match(self, kind: str, value: Optional[str] = None) -> bool:
        t = self.cur()
        if t.kind == kind and (value is None or t.value == value):
            self.advance()
            return True
        return False

    def expect(self, kind: str, value: Optional[str] = None) -> Token:
        t = self.cur()
        if t.kind == kind and (value is None or t.value == value):
            return self.advance()
        exp = f"{kind} {value!r}" if value else kind
        raise ParseError(f"Line {t.line}: expected {exp}, got {t.kind} {t.value!r}")

    def prev_line(self) -> int:
        return self.tokens[self.pos - 1].line if self.pos > 0 else 1

    def parse(self) -> Chunk:
        stmts = self.parse_block()
        eof_tok = self.expect("EOF")
        return Chunk(line=1, end_line=eof_tok.line, body=stmts)

    def parse_block(self) -> List[Node]:
        stmts = []
        while self.cur().kind != "EOF":
            t = self.cur()
            if t.kind == "KW" and t.value in BLOCK_FOLLOW:
                break
            if t.kind == "OP" and t.value == ";":
                self.advance()
                continue
            stmts.append(self.parse_stmt())
            self.match("OP", ";")
        return stmts

    def parse_stmt(self) -> Node:
        t = self.cur()
        if t.kind == "KW":
            if t.value == "if":
                return self.parse_if()
            if t.value == "while":
                return self.parse_while()
            if t.value == "repeat":
                return self.parse_repeat()
            if t.value == "for":
                return self.parse_for()
            if t.value == "do":
                self.advance()
                body = self.parse_block()
                end_tok = self.expect("KW", "end")
                return DoBlockStmt(line=t.line, end_line=end_tok.line, body=body)
            if t.value == "function":
                return self.parse_funcdef(is_local=False)
            if t.value == "local":
                return self.parse_local()
            if t.value == "return":
                return self.parse_return()
            if t.value == "break":
                self.advance()
                return BreakStmt(line=t.line, end_line=t.line)

        # Assignment or function call expression statement
        expr = self.parse_suffixed_expr()
        if self.cur().kind == "OP" and self.cur().value in ("=", ","):
            targets = [expr]
            while self.match("OP", ","):
                targets.append(self.parse_suffixed_expr())
            self.expect("OP", "=")
            values = self.parse_expr_list()
            return AssignStmt(line=t.line, end_line=self.prev_line(), targets=targets, values=values, is_local=False)
        return ExprStmt(line=t.line, end_line=self.prev_line(), expr=expr)

    def parse_if(self) -> IfStmt:
        line = self.expect("KW", "if").line
        cond = self.parse_expr()
        self.expect("KW", "then")
        body = self.parse_block()
        branches = [(cond, body)]
        branch_lines = [line]
        while self.cur().kind == "KW" and self.cur().value == "elseif":
            el_line = self.advance().line
            econd = self.parse_expr()
            self.expect("KW", "then")
            ebody = self.parse_block()
            branches.append((econd, ebody))
            branch_lines.append(el_line)
        else_body = None
        else_line = None
        if self.cur().kind == "KW" and self.cur().value == "else":
            else_line = self.advance().line
            else_body = self.parse_block()
        end_line = self.expect("KW", "end").line
        return IfStmt(line=line, end_line=end_line, branches=branches, branch_lines=branch_lines,
                      else_body=else_body, else_line=else_line)

    def parse_while(self) -> WhileStmt:
        line = self.expect("KW", "while").line
        cond = self.parse_expr()
        self.expect("KW", "do")
        body = self.parse_block()
        end_line = self.expect("KW", "end").line
        return WhileStmt(line=line, end_line=end_line, cond=cond, body=body)

    def parse_repeat(self) -> RepeatStmt:
        line = self.expect("KW", "repeat").line
        body = self.parse_block()
        until_line = self.expect("KW", "until").line
        cond = self.parse_expr()
        return RepeatStmt(line=line, end_line=self.prev_line(), body=body, cond=cond, until_line=until_line)

    def parse_for(self) -> Node:
        line = self.expect("KW", "for").line
        first_var = self.expect("IDENT").value
        if self.match("OP", "="):
            start = self.parse_expr()
            self.expect("OP", ",")
            stop = self.parse_expr()
            step = self.parse_expr() if self.match("OP", ",") else None
            self.expect("KW", "do")
            body = self.parse_block()
            end_line = self.expect("KW", "end").line
            return ForNumStmt(line=line, end_line=end_line, var=first_var, start=start, stop=stop, step=step, body=body)
        vars_list = [first_var]
        while self.match("OP", ","):
            vars_list.append(self.expect("IDENT").value)
        self.expect("KW", "in")
        iters = self.parse_expr_list()
        self.expect("KW", "do")
        body = self.parse_block()
        end_line = self.expect("KW", "end").line
        return ForInStmt(line=line, end_line=end_line, vars=vars_list, iters=iters, body=body)

    def parse_local(self) -> Node:
        line = self.expect("KW", "local").line
        if self.cur().kind == "KW" and self.cur().value == "function":
            return self.parse_funcdef(is_local=True)
        names = [Ident(line=self.cur().line, name=self.expect("IDENT").value)]
        while self.match("OP", ","):
            names.append(Ident(line=self.cur().line, name=self.expect("IDENT").value))
        values = self.parse_expr_list() if self.match("OP", "=") else []
        return AssignStmt(line=line, end_line=self.prev_line(), targets=names, values=values, is_local=True)

    def parse_funcdef(self, is_local: bool) -> FuncDefStmt:
        line = self.expect("KW", "function").line
        parts = [self.expect("IDENT").value]
        method_name = None
        if not is_local:
            while self.match("OP", "."):
                parts.append(self.expect("IDENT").value)
            if self.match("OP", ":"):
                method_name = self.expect("IDENT").value
        params, vararg, body, end_line = self.parse_func_body()
        return FuncDefStmt(line=line, end_line=end_line, name_parts=parts, method_name=method_name,
                           params=params, vararg=vararg, body=body, is_local=is_local)

    def parse_func_body(self):
        self.expect("OP", "(")
        params = []
        vararg = False
        if not (self.cur().kind == "OP" and self.cur().value == ")"):
            while True:
                if self.match("OP", "..."):
                    vararg = True
                    break
                params.append(self.expect("IDENT").value)
                if not self.match("OP", ","):
                    break
        self.expect("OP", ")")
        body = self.parse_block()
        end_line = self.expect("KW", "end").line
        return params, vararg, body, end_line

    def parse_return(self) -> ReturnStmt:
        line = self.expect("KW", "return").line
        t = self.cur()
        if t.kind == "EOF" or (t.kind == "OP" and t.value == ";") or (t.kind == "KW" and t.value in BLOCK_FOLLOW):
            return ReturnStmt(line=line, end_line=line, values=[])
        vals = self.parse_expr_list()
        return ReturnStmt(line=line, end_line=self.prev_line(), values=vals)

    def parse_expr_list(self) -> List[Node]:
        exprs = [self.parse_expr()]
        while self.match("OP", ","):
            exprs.append(self.parse_expr())
        return exprs

    def parse_expr(self, min_prec: int = 1) -> Node:
        t = self.cur()
        if (t.kind == "OP" and t.value in ("-", "#")) or (t.kind == "KW" and t.value == "not"):
            op = self.advance().value
            operand = self.parse_expr(UNARY_PREC)
            lhs = UnaryOp(line=t.line, op=op, operand=operand)
        else:
            lhs = self.parse_simple_expr()

        while True:
            t = self.cur()
            op = t.value if t.kind in ("OP", "KW") else None
            if op not in BINOP_PREC:
                break
            lprec, rprec = BINOP_PREC[op]
            if lprec < min_prec:
                break
            self.advance()
            rhs = self.parse_expr(rprec)
            lhs = BinOp(line=t.line, op=op, left=lhs, right=rhs)
        return lhs

    def parse_simple_expr(self) -> Node:
        t = self.cur()
        if t.kind == "NUM":
            self.advance()
            return NumLit(line=t.line, raw=t.value)
        if t.kind == "STR":
            self.advance()
            return StrLit(line=t.line, value=t.value)
        if t.kind == "KW":
            if t.value == "nil":
                self.advance()
                return NilLit(line=t.line)
            if t.value == "true":
                self.advance()
                return BoolLit(line=t.line, value=True)
            if t.value == "false":
                self.advance()
                return BoolLit(line=t.line, value=False)
            if t.value == "function":
                self.advance()
                params, vararg, body, end_line = self.parse_func_body()
                return FuncExpr(line=t.line, end_line=end_line, params=params, vararg=vararg, body=body)
        if t.kind == "OP":
            if t.value == "...":
                self.advance()
                return VarArg(line=t.line)
            if t.value == "{":
                return self.parse_table_lit()
        return self.parse_suffixed_expr()

    def parse_primary_expr(self) -> Node:
        t = self.cur()
        if t.kind == "IDENT":
            self.advance()
            return Ident(line=t.line, name=t.value)
        if t.kind == "OP" and t.value == "(":
            self.advance()
            e = self.parse_expr()
            self.expect("OP", ")")
            return e
        raise ParseError(f"Line {t.line}: unexpected token {t.kind} {t.value!r} in expression")

    def parse_suffixed_expr(self) -> Node:
        expr = self.parse_primary_expr()
        while True:
            t = self.cur()
            if t.kind == "OP" and t.value == ".":
                self.advance()
                name = self.expect("IDENT").value
                expr = FieldExpr(line=t.line, obj=expr, name=name)
            elif t.kind == "OP" and t.value == "[":
                self.advance()
                key = self.parse_expr()
                self.expect("OP", "]")
                expr = IndexExpr(line=t.line, obj=expr, key=key)
            elif t.kind == "OP" and t.value == ":":
                self.advance()
                method = self.expect("IDENT").value
                args = self.parse_call_args()
                expr = MethodCallExpr(line=t.line, obj=expr, method=method, args=args)
            elif (t.kind == "OP" and t.value in ("(", "{")) or t.kind == "STR":
                args = self.parse_call_args()
                expr = CallExpr(line=t.line, func=expr, args=args)
            else:
                break
        return expr

    def parse_call_args(self) -> List[Node]:
        t = self.cur()
        if t.kind == "OP" and t.value == "(":
            self.advance()
            if self.match("OP", ")"):
                return []
            args = self.parse_expr_list()
            self.expect("OP", ")")
            return args
        if t.kind == "OP" and t.value == "{":
            return [self.parse_table_lit()]
        if t.kind == "STR":
            self.advance()
            return [StrLit(line=t.line, value=t.value)]
        raise ParseError(f"Line {t.line}: expected function call arguments, got {t.kind} {t.value!r}")

    def parse_table_lit(self) -> TableLit:
        line = self.expect("OP", "{").line
        entries = []
        while not (self.cur().kind == "OP" and self.cur().value == "}"):
            t = self.cur()
            if t.kind == "OP" and t.value == "[":
                self.advance()
                k = self.parse_expr()
                self.expect("OP", "]")
                self.expect("OP", "=")
                v = self.parse_expr()
                entries.append(TableEntry(line=t.line, key=k, value=v))
            elif t.kind == "IDENT" and self.peek().kind == "OP" and self.peek().value == "=":
                k = StrLit(line=t.line, value=self.advance().value)
                self.advance()  # '='
                v = self.parse_expr()
                entries.append(TableEntry(line=t.line, key=k, value=v))
            else:
                v = self.parse_expr()
                entries.append(TableEntry(line=t.line, key=None, value=v))
            if not (self.match("OP", ",") or self.match("OP", ";")):
                break
        self.expect("OP", "}")
        return TableLit(line=line, entries=entries)


def parse_lua_with_trivia(source: str):
    tokens, comments, blank_lines = tokenize_with_trivia(source)
    return Parser(tokens).parse(), comments, blank_lines


def parse_lua(source: str) -> Chunk:
    return Parser(tokenize(source)).parse()
