"""CARA embedded Lua 5.1 -> Python 3 AST transpiler."""

from .codegen import transpile


def convert_with_warnings(lua_source: str):
    """Convert Lua 5.1 source code to Python 3, returning (python_code, warnings_list)."""
    return transpile(lua_source)


def convert(lua_source: str) -> str:
    """Convert Lua 5.1 source code to Python 3."""
    py_code, _ = transpile(lua_source)
    return py_code
