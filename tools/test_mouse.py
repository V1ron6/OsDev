#!/usr/bin/env python3

import os
import selectors
import subprocess
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SERIAL_TIMEOUT = 15


def fail(message, output):
    print(f"mouse test failed: {message}", file=sys.stderr)
    print(output, file=sys.stderr)
    return 1


def main():
    process = subprocess.Popen(
        [
            "qemu-system-i386",
            "-boot",
            "order=d",
            "-display",
            "none",
            "-monitor",
            "none",
            "-no-reboot",
            "-m",
            "64",
            "-cdrom",
            "output/bytebandit.iso",
            "-drive",
            "format=raw,file=output/bytebandit-data.img",
            "-serial",
            "stdio",
        ],
        cwd=ROOT,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        bufsize=0,
    )
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    output = bytearray()
    deadline = time.monotonic() + SERIAL_TIMEOUT

    try:
        while time.monotonic() < deadline:
            for key, _ in selector.select(timeout=0.1):
                chunk = os.read(key.fileobj.fileno(), 4096)
                if not chunk:
                    return fail(
                        "QEMU closed the serial stream",
                        output.decode(errors="replace"),
                    )
                output.extend(chunk)
                text = output.decode("utf-8", errors="replace")

                if "[MOUSE] PS/2 pointing device IRQ12 enabled" in text:
                    print(text)
                    print("mouse test passed: PS/2 IRQ12 initialized")
                    return 0

            if process.poll() is not None:
                return fail(
                    f"QEMU exited with status {process.returncode}",
                    output.decode(errors="replace"),
                )

        return fail(
            "timed out waiting for PS/2 mouse initialization",
            output.decode(errors="replace"),
        )
    finally:
        selector.close()
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


if __name__ == "__main__":
    sys.exit(main())
