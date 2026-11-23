"""Compile extracted Markdown helpers with editor stubs; no Windows SDK needed.

Run: python3 test/TestMarkdownLifelog.py
Optionally pass a Markdown file to check its header and timestamp candidates.
This checks parsing and indicator ranges, not real lexing or the Windows UI.
"""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def main():
    root = Path(__file__).resolve().parent.parent
    source = (root / "src/Edit.c").read_text(encoding="utf-8")
    lexer_include = re.search(r'^#include ["<](?:lexers_x/)?SciX?Lexer\.h[">]', source, re.M)
    if not lexer_include:
        raise RuntimeError("Edit.c is missing its lexer definitions include")
    names = (
        "_IsLifelogTypeLine", "_IsMarkdownFrontMatterFence", "EditIsLifelog",
        "_MarkdownTimeOffset", "_ClearIndicatorInRange", "_UpdateMarkdownTimes",
    )
    functions = []
    for name in names:
        match = re.search(r"^(?:static )?\w+ " + name + r"\([^;]*?\)\n\{.*?^\}", source, re.M | re.S)
        if not match:
            raise RuntimeError(f"Missing production function: {name}")
        functions.append(match.group())
    compiler = os.environ.get("CXX") or next(
        (tool for tool in ("clang++", "g++", "cl") if shutil.which(tool)), None
    )
    if not compiler:
        raise RuntimeError("C++ compiler not found; set CXX or use a Visual Studio developer shell")
    with tempfile.TemporaryDirectory(prefix="np3-markdown-") as temporary:
        temp = Path(temporary)
        (temp / "MarkdownLexerIncludes.inc").write_text(lexer_include.group(), encoding="utf-8")
        (temp / "MarkdownLifelog.inc").write_text("\n\n".join(functions), encoding="utf-8")
        executable = temp / ("TestMarkdownLifelog.exe" if os.name == "nt" else "TestMarkdownLifelog")
        test = root / "test/TestMarkdownLifelog.cpp"
        if Path(compiler).stem.lower() == "cl":
            command = [compiler, "/nologo", "/EHsc", "/std:c++17", "/utf-8", "/W4", "/WX",
                       f"/I{temp}", f"/I{root / 'lexilla'}", f"/I{root / 'lexilla/include'}",
                       str(test), f"/Fe:{executable}"]
        else:
            command = [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                       f"-I{temp}", f"-I{root / 'lexilla'}", f"-I{root / 'lexilla/include'}",
                       str(test), "-o", str(executable)]
        subprocess.run(command, cwd=temp, check=True)
        arguments = [str(executable)]
        if len(sys.argv) > 1:
            sample = Path(sys.argv[1]).resolve()
            text = sample.read_text(encoding="utf-8")
            candidates = re.findall(
                r"^[ \t]*[-+*][ \t]+(?:[01][0-9]|2[0-3]):[0-5][0-9](?=[ \t]|$)", text, re.M
            )
            arguments.extend([str(sample), str(len(candidates))])
        subprocess.run(arguments, cwd=temp, check=True)


if __name__ == "__main__":
    main()
