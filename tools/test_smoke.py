#!/usr/bin/env python3

import os
import selectors
import subprocess
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SERIAL_TIMEOUT = 15
POST_EXIT_WAIT = 1
FAILURE_MARKERS = (
    "CPU EXCEPTION ENCOUNTERED",
    "KERNEL PANIC DETECTED",
    "[EXCEPTION]",
)


def fail(message, output):
    print(f"smoke test failed: {message}", file=sys.stderr)
    print(output, file=sys.stderr)
    return 1


def main():
    command = [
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
        "format=raw,file=output/bytebandit-smoke-data.img",
        "-serial",
        "stdio",
    ]
    process = subprocess.Popen(
        command,
        cwd=ROOT,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        bufsize=0,
    )
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    output = bytearray()
    exec_sent = False
    echo_sent = False
    returned_at = None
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

                if not exec_sent and "bb>" in text:
                    process.stdin.write(b"exec /bin/smoke\n")
                    process.stdin.flush()
                    exec_sent = True

                if "[SYSCALL] exit(0) - Process terminating" in text:
                    returned_at = returned_at or time.monotonic()
                    if not echo_sent:
                        process.stdin.write(b"echo SMOKE_RETURNED\n")
                        process.stdin.flush()
                        echo_sent = True

                failures = [marker for marker in FAILURE_MARKERS if marker in text]
                if failures:
                    return fail(
                        f"kernel reported {', '.join(failures)}",
                        text,
                    )

                if process.poll() is not None:
                    return fail(
                        f"QEMU exited with status {process.returncode}",
                        text,
                    )

            text = output.decode("utf-8", errors="replace")
            if (
                echo_sent
                and "SMOKE_RETURNED" in text.splitlines()
                and returned_at is not None
                and time.monotonic() - returned_at >= POST_EXIT_WAIT
            ):
                required = (
                    "[CONSOLE] queued user task",
                    "[SYSCALL] spawn(",
                    "[SYSCALL] exit(42) - Process terminating",
                    "[SYSCALL] wait(",
                    " -> 42",
                    "[SYSCALL] exit(0) - Process terminating",
                )
                missing = [marker for marker in required if marker not in text]
                for marker, minimum in (
                    ("[SYSCALL] spawn(", 2),
                    ("[SYSCALL] exit(42) - Process terminating", 2),
                    ("[SYSCALL] wait(", 2),
                    (" -> 42", 2),
                ):
                    if text.count(marker) < minimum:
                        missing.append(f"{marker} (expected {minimum} occurrences)")
                if missing:
                    return fail(f"missing expected output: {missing}", text)
                print(text)
                print(
                    "smoke test passed: ring-3 task exited and "
                    "the console resumed"
                )
                return 0

        return fail(
            "timed out waiting for the smoke task and console return",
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
