"""Check the configured board before flashing with ESP-IDF."""

import re
import subprocess
import sys


def main(port: str, expected: str) -> None:
    pattern = r"(?:[0-9a-f]{2}:){5}[0-9a-f]{2}"
    if not port or not re.fullmatch(pattern, expected, re.IGNORECASE):
        sys.exit("Missing port or invalid MAC. Check Makefile.local.")

    try:
        output = subprocess.check_output(
            ["esptool", "--port", port, "read-mac"],
            text=True,
            stderr=subprocess.STDOUT,
        )
    except FileNotFoundError:
        sys.exit("esptool not found. Use an ESP-IDF terminal.")
    except subprocess.CalledProcessError as error:
        sys.exit(error.output)

    addresses = set(re.findall(
        rf"^\s*(?:base\s+)?mac\s*:\s*({pattern})(?=\s|$)",
        output.lower(),
        re.MULTILINE,
    ))
    if addresses != {expected.lower()}:
        print(output, file=sys.stderr)
        sys.exit(f"Board verification failed. Expected {expected} on {port}.")

    print(f"Verified {expected} on {port}")


if __name__ == "__main__":
    main(*sys.argv[1:])
