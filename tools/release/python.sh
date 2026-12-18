#!/bin/bash
# Called before the build or the creation of a staging directory. A Windows
# app execution alias can exist on PATH despite having no interpreter.
set -eu
managed=${APPDATA:-"$HOME/AppData/Roaming"}/uv/python
managed=${managed//\\//}
for candidate in "${VIBE_RELEASE_PYTHON:-}" python python3 py "$managed"/cpython-3.*-windows-*/python.exe; do
    [[ -n "$candidate" ]] || continue
    if exe=$("$candidate" -c 'import sys
if sys.version_info < (3,9): sys.exit(1)
from pathlib import Path
print(Path(sys.executable).as_posix())' 2>/dev/null); then
        exe=${exe%$'\r'}
        if [[ -n "$exe" && -x "$exe" ]]; then
            printf '%s\n' "$exe"
            exit 0
        fi
    fi
    if [[ -n "${VIBE_RELEASE_PYTHON:-}" ]]; then break; fi
done
echo 'Set VIBE_RELEASE_PYTHON to a working Python 3.9 or newer executable.' >&2
exit 1
