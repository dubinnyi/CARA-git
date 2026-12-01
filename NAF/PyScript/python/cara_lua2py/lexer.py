"""Lua 5.1 tokenizer for CARA's embedded Lua -> Python transpiler."""

from dataclasses import dataclass

KEYWORDS = frozenset({
    "and", "break", "do", "else", "elseif", "end", "false", "for",
    "function", "if", "in", "local", "nil", "not", "or", "repeat",
    "return", "then", "true", "until", "while",
})

TWO_CHAR_OPS = frozenset({"==", "~=", "<=", ">=", ".."})
SINGLE_CHAR_TOKENS = frozenset("+-*/%^#<>=(){}[];:,.")


@dataclass(frozen=True)
class Token:
    kind: str   # 'KW', 'IDENT', 'NUM', 'STR', 'OP', 'EOF'
    value: str
    line: int


class LexError(SyntaxError):
    pass


def _match_long_bracket(src: str, pos: int):
    """If src[pos:] starts with [===[, return (eq_count, content_start), else None."""
    n = len(src)
    if pos >= n or src[pos] != "[":
        return None
    j = pos + 1
    while j < n and src[j] == "=":
        j += 1
    if j < n and src[j] == "[":
        return (j - pos - 1, j + 1)
    return None


def _read_long_string(src: str, eq_count: int, start: int, line: int):
    close = "]" + ("=" * eq_count) + "]"
    pos = start
    if pos < len(src) and src[pos] == "\n":
        pos += 1
        line += 1
    idx = src.find(close, pos)
    if idx == -1:
        raise LexError(f"Unterminated long bracket starting at line {line}")
    content = src[pos:idx]
    line += content.count("\n")
    return content, idx + len(close), line


def tokenize(src: str):
    """Tokenize Lua 5.1 source string into a list of Token objects ending with EOF."""
    src = src.replace("\r\n", "\n").replace("\r", "\n")
    tokens = []
    pos = 0
    n = len(src)
    line = 1

    # Skip optional shebang
    if src.startswith("#!"):
        nl = src.find("\n")
        pos = n if nl == -1 else nl + 1
        line += 1

    while pos < n:
        ch = src[pos]

        # Whitespace
        if ch in " \t\f\v":
            pos += 1
            continue
        if ch == "\n":
            pos += 1
            line += 1
            continue

        # Comments: -- or --[=[ ... ]=]
        if ch == "-" and pos + 1 < n and src[pos + 1] == "-":
            pos += 2
            lb = _match_long_bracket(src, pos)
            if lb is not None:
                eq_count, cstart = lb
                _, pos, line = _read_long_string(src, eq_count, cstart, line)
            else:
                nl = src.find("\n", pos)
                pos = n if nl == -1 else nl
            continue

        # Long bracket string: [[...]] or [=[...]=]
        if ch == "[":
            lb = _match_long_bracket(src, pos)
            if lb is not None:
                eq_count, cstart = lb
                content, pos, line = _read_long_string(src, eq_count, cstart, line)
                tokens.append(Token("STR", content, line))
                continue

        # Quoted strings: "..." or '...'
        if ch in ('"', "'"):
            quote = ch
            start_line = line
            pos += 1
            buf = []
            while pos < n and src[pos] != quote:
                c = src[pos]
                if c == "\n":
                    raise LexError(f"Unfinished string at line {start_line}")
                if c == "\\" and pos + 1 < n:
                    nxt = src[pos + 1]
                    pos += 2
                    esc_map = {
                        "a": "\a", "b": "\b", "f": "\f", "n": "\n",
                        "r": "\r", "t": "\t", "v": "\v", "\\": "\\",
                        '"': '"', "'": "'", "\n": "\n",
                    }
                    if nxt in esc_map:
                        if nxt == "\n":
                            line += 1
                        buf.append(esc_map[nxt])
                    elif nxt.isdigit():
                        digits = nxt
                        for _ in range(2):
                            if pos < n and src[pos].isdigit():
                                digits += src[pos]
                                pos += 1
                            else:
                                break
                        buf.append(chr(int(digits) & 0xFF))
                    else:
                        buf.append(nxt)
                else:
                    buf.append(c)
                    pos += 1
            if pos >= n or src[pos] != quote:
                raise LexError(f"Unfinished string at line {start_line}")
            pos += 1
            tokens.append(Token("STR", "".join(buf), start_line))
            continue

        # Numbers
        if ch.isdigit() or (ch == "." and pos + 1 < n and src[pos + 1].isdigit()):
            start = pos
            if src[pos:pos + 2] in ("0x", "0X"):
                pos += 2
                while pos < n and src[pos] in "0123456789abcdefABCDEF":
                    pos += 1
            else:
                while pos < n and src[pos].isdigit():
                    pos += 1
                if pos < n and src[pos] == "." and (pos + 1 >= n or src[pos + 1] != "."):
                    pos += 1
                    while pos < n and src[pos].isdigit():
                        pos += 1
                if pos < n and src[pos] in "eE":
                    pos += 1
                    if pos < n and src[pos] in "+-":
                        pos += 1
                    while pos < n and src[pos].isdigit():
                        pos += 1
            tokens.append(Token("NUM", src[start:pos], line))
            continue

        # Identifiers / Keywords
        if ch.isalpha() or ch == "_":
            start = pos
            pos += 1
            while pos < n and (src[pos].isalnum() or src[pos] == "_"):
                pos += 1
            word = src[start:pos]
            kind = "KW" if word in KEYWORDS else "IDENT"
            tokens.append(Token(kind, word, line))
            continue

        # Three-char operator ...
        if src[pos:pos + 3] == "...":
            tokens.append(Token("OP", "...", line))
            pos += 3
            continue

        # Two-char operators
        if src[pos:pos + 2] in TWO_CHAR_OPS:
            tokens.append(Token("OP", src[pos:pos + 2], line))
            pos += 2
            continue

        # Single-char punctuation/operators
        if ch in SINGLE_CHAR_TOKENS:
            tokens.append(Token("OP", ch, line))
            pos += 1
            continue

        raise LexError(f"Unexpected character {ch!r} at line {line}")

    tokens.append(Token("EOF", "", line))
    return tokens
