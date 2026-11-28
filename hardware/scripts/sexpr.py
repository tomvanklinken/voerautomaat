"""Minimal S-expression reader/writer for KiCad files (no external dependencies)."""

from __future__ import annotations

from typing import Union

Node = Union[str, list["Node"]]


class Sym(str):
    """An unquoted atom (keyword or number) as opposed to a quoted string."""


def parse(text: str) -> Node:
    tokens: list[Node] = []
    stack: list[list[Node]] = [tokens]
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c in " \t\r\n":
            i += 1
        elif c == "(":
            new: list[Node] = []
            stack[-1].append(new)
            stack.append(new)
            i += 1
        elif c == ")":
            stack.pop()
            i += 1
        elif c == '"':
            j = i + 1
            buf = []
            while text[j] != '"':
                if text[j] == "\\":
                    j += 1
                    buf.append({"n": "\n", "t": "\t"}.get(text[j], text[j]))
                else:
                    buf.append(text[j])
                j += 1
            stack[-1].append("".join(buf))
            i = j + 1
        else:
            j = i
            while j < n and text[j] not in ' \t\r\n()"':
                j += 1
            stack[-1].append(Sym(text[i:j]))
            i = j
    return tokens[0]


def dump(node: Node, indent: int = 0) -> str:
    if isinstance(node, Sym):
        return str(node)
    if isinstance(node, str):
        return '"' + node.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'
    pad = "\t" * indent
    if all(not isinstance(x, list) for x in node):
        return "(" + " ".join(dump(x) for x in node) + ")"
    parts = []
    head = []
    for x in node:
        if isinstance(x, list):
            break
        head.append(dump(x))
    rest = node[len(head):]
    out = "(" + " ".join(head)
    for x in rest:
        out += "\n" + pad + "\t" + dump(x, indent + 1)
    out += "\n" + pad + ")"
    return out


def find(node: list, key: str) -> list | None:
    for x in node:
        if isinstance(x, list) and x and x[0] == key:
            return x
    return None


def find_all(node: list, key: str) -> list[list]:
    return [x for x in node if isinstance(x, list) and x and x[0] == key]
