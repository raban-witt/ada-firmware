"""Generate the private maintenance AP password once, outside the build tree."""

from pathlib import Path
import os
import secrets

path = Path(__file__).with_name("password.local.hpp")
os.umask(0o077)
try:
    with path.open("x", encoding="ascii") as header:
        header.write(f'inline constexpr char kPassword[]{{"{secrets.token_hex(16)}"}};\n')
except FileExistsError:
    pass
