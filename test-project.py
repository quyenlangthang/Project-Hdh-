#!/usr/bin/env python3
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time


def run_qemu_suite(cpus, timeout=60):
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp_fs = os.path.join(tmpdir, "fs.img")
        shutil.copyfile("fs.img", tmp_fs)
        cmd = [
            "qemu-system-riscv64",
            "-machine", "virt",
            "-bios", "none",
            "-kernel", "kernel/kernel",
            "-m", "128M",
            "-smp", str(cpus),
            "-nographic",
            "-global", "virtio-mmio.force-legacy=false",
            "-drive", f"file={tmp_fs},if=none,format=raw,id=x0",
            "-device", "virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0",
        ]
        return _run_qemu(cmd, cpus, timeout)


def _run_qemu(cmd, cpus, timeout):
    proc = subprocess.Popen(
        cmd,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    os.set_blocking(proc.stdout.fileno(), False)
    buf = bytearray()

    def read_until(pattern, deadline, start_offset=0):
        while time.time() < deadline:
            while True:
                try:
                    chunk = os.read(proc.stdout.fileno(), 4096)
                except BlockingIOError:
                    break
                if not chunk:
                    return buf.decode("utf-8", "replace"), False
                buf.extend(chunk)
            text = buf.decode("utf-8", "replace")
            if re.search(pattern, text[start_offset:]):
                return text, True
            time.sleep(0.1)
        return buf.decode("utf-8", "replace"), False

    try:
        out, ok = read_until(r"\$ ", time.time() + 20)
        if not ok:
            print(out)
            print(f"FAIL: boot timeout on CPUS={cpus}")
            return False

        for prog in ("projecttests", "procfs_test"):
            start_len = len(buf.decode("utf-8", "replace"))
            proc.stdin.write(f"{prog}\n".encode("utf-8"))
            proc.stdin.flush()
            text, ok = read_until(
                r"Summary:\s*\d+/\d+\s+PASSED,\s+\d+\s+FAILED[\s\S]*\$ ",
                time.time() + timeout,
                start_offset=start_len,
            )
            seg = text[start_len:]
            print(seg, end="")
            if not ok:
                print(f"\nFAIL: {prog} timed out on CPUS={cpus}")
                return False
            if "[FAIL]" in seg or not re.search(r"Summary:\s*\d+/\d+\s+PASSED,\s+0\s+FAILED", seg):
                print(f"\nFAIL: {prog} failed on CPUS={cpus}")
                return False
            if "panic:" in seg:
                print(f"\nFAIL: kernel panic during {prog} on CPUS={cpus}")
                return False
        return True
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()


def main():
    parser = argparse.ArgumentParser(description="Run xv6 project test suites in QEMU")
    parser.add_argument("--repeat", type=int, default=1, help="Repetitions per CPU count")
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 4], help="CPU counts to test")
    args = parser.parse_args()

    for cpus in args.cpus:
        for r in range(1, args.repeat + 1):
            print(f"=== Running projecttests & procfs_test (CPUS={cpus}, run {r}/{args.repeat}) ===")
            if not run_qemu_suite(cpus):
                sys.exit(1)
    print("ALL PROJECT TESTS PASSED")


if __name__ == "__main__":
    main()
