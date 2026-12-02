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


@dataclass(frozen=True)
class Comment:
    text: str
    start_line: int
    end_line: int
    inline: bool = False
    is_block: bool = False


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


def tokenize_with_trivia(src: str):
    """Tokenize Lua 5.1 source string into (tokens, comments, blank_lines)."""
    src = src.replace("\r\n", "\n").replace("\r", "\n")
    tokens = []
    comments = []
    # Pre-compute blank lines (1-based) outside multiline strings/comments
    raw_lines = src.split("\n")
    blank_lines = {idx for idx, ln in enumerate(raw_lines, 1) if ln.strip() == ""}
    multiline_spans = []

    pos = 0
    n = len(src)
    line = 1
    last_code_line = 0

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
            start_line = line
            is_inline = (last_code_line == start_line)
            pos += 2
            lb = _match_long_bracket(src, pos)
            if lb is not None:
                eq_count, cstart = lb
                content, pos, line = _read_long_string(src, eq_count, cstart, line)
                comments.append(Comment(content, start_line, line, inline=is_inline, is_block=True))
                if line > start_line:
                    multiline_spans.append((start_line, line))
            else:
                nl = src.find("\n", pos)
                end_pos = n if nl == -1 else nl
                content = src[pos:end_pos]
                pos = end_pos
                comments.append(Comment(content, start_line, start_line, inline=is_inline, is_block=False))
            continue

        # Long bracket string: [[...]] or [=[...]=]
        if ch == "[":
            lb = _match_long_bracket(src, pos)
            if lb is not None:
                start_line = line
                eq_count, cstart = lb
                content, pos, line = _read_long_string(src, eq_count, cstart, line)
                tokens.append(Token("STR", content, start_line))
                last_code_line = line
                if line > start_line:
                    multiline_spans.append((start_line, line))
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
            last_code_line = line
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
            last_code_line = line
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
            last_code_line = line
            continue

        # Three-char operator ...
        if src[pos:pos + 3] == "...":
            tokens.append(Token("OP", "...", line))
            last_code_line = line
            pos += 3
            continue

        # Two-char operators
        if src[pos:pos + 2] in TWO_CHAR_OPS:
            tokens.append(Token("OP", src[pos:pos + 2], line))
            last_code_line = line
            pos += 2
            continue

        # Single-char punctuation/operators
        if ch in SINGLE_CHAR_TOKENS:
            tokens.append(Token("OP", ch, line))
            last_code_line = line
            pos += 1
            continue

        raise LexError(f"Unexpected character {ch!r} at line {line}")

    for s_ln, e_ln in multiline_spans:
        for ln in range(s_ln, e_ln + 1):
            blank_lines.discard(ln)

    tokens.append(Token("EOF", "", line))
    return tokens, comments, blank_lines


def tokenize(src: str):
    """Tokenize Lua 5.1 source string into a list of Token objects ending with EOF."""
    return tokenize_with_trivia(src)[0]
