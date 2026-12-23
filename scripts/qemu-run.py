#!/usr/bin/env python3
"""Boot the Yocto image in QEMU, run commands, save the console log, power off.

Never blocks: every stage has a timeout, and QEMU is always stopped on exit.
Disk writes are discarded by default (QEMU -snapshot); --persist keeps them.

  qemu-run.py --log out.log --cmd 'uname -a' --cmd pmu-hello
  qemu-run.py --log out.log --uboot-cmd version --until uboot

Exit codes: 0 ok, 1 a command failed, 2 timeout, 3 panic, reset or unexpected boot path.
"""
import argparse
import datetime
import os
import re
import signal
import sys
import time

import pexpect

MACHINE = "qemuarm64-secureboot"
UBOOT_PROMPT = r"\n=> "
KERNEL_START = r"Starting kernel \.\.\."
FIRST_STAGE = r"NOTICE: +Booting Trusted Firmware"
# Checked in every stage, so a crash is reported at once instead of as a timeout.
FATAL = [
    r"Kernel panic - not syncing[^\r\n]*",
    r"### ERROR ### Please RESET the board ###",  # U-Boot hang()
    r'"Synchronous Abort" handler[^\r\n]*',       # U-Boot exception
    r"PANIC at PC[^\r\n]*",                       # TF-A
    # A reset falls back to autoboot, so a later login would prove the wrong boot path.
    r"resetting \.\.\.",
    FIRST_STAGE,
]
ANSI = re.compile(r"\x1b(?:\[[0-9;?]*[A-Za-z]|[78])")


class RunError(Exception):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def expect(child, patterns, timeout, stage):
    """Wait for one of patterns and return its index; raise on crash, exit or timeout."""
    try:
        i = child.expect(FATAL + patterns, timeout=timeout)
    except pexpect.TIMEOUT:
        raise RunError(2, f"timeout after {timeout}s: {stage}") from None
    except pexpect.EOF:
        raise RunError(3, f"QEMU exited early: {stage}") from None
    if i < len(FATAL):
        raise RunError(3, f"crash or reset during {stage}: {child.match.group(0)}")
    return i - len(FATAL)


def wait_for_first_stage(child):
    """Consume the first TF-A banner; from here on, seeing it again means a reset."""
    try:
        child.expect(FIRST_STAGE, timeout=60)
    except (pexpect.TIMEOUT, pexpect.EOF):
        raise RunError(3, "QEMU did not start the firmware") from None


def run_uboot(child, args):
    expect(child, [r"Hit any key to stop autoboot"], args.boot_timeout, "waiting for U-Boot")
    child.send(" ")
    expect(child, [UBOOT_PROMPT], 15, "waiting for the U-Boot prompt")
    for n, cmd in enumerate(args.uboot_cmd, 1):
        child.sendline(cmd)
        started = expect(child, [UBOOT_PROMPT, KERNEL_START], args.cmd_timeout, f"U-Boot: {cmd}")
        if started:
            if args.until == "uboot":
                raise RunError(3, f"kernel started, but --until uboot expected a refusal: {cmd}")
            if n < len(args.uboot_cmd):
                raise RunError(3, f"kernel started before all U-Boot commands ran: {cmd}")
            return
    if args.until == "login":
        raise RunError(3, "still at the U-Boot prompt; the last command did not boot a kernel")


def run_linux(child, args):
    """Log in, run the commands and power off. Returns the commands that failed."""
    expect(child, [r"login: "], args.boot_timeout, "waiting for login")
    child.sendline("root")
    expect(child, [r"root@[^\r\n]*# "], 60, "waiting for the shell")
    failed = []
    for cmd in args.cmd:
        # The echoed command line contains a literal "$?", so only real output matches \d+.
        child.sendline(f'{cmd}; echo "@@rc=$?@@"')
        expect(child, [r"@@rc=(\d+)@@"], args.cmd_timeout, f"command: {cmd}")
        rc = int(child.match.group(1))
        if rc:
            failed.append(f"{cmd} (exit {rc})")
    child.sendline("poweroff")
    try:
        child.expect(pexpect.EOF, timeout=60)
    except pexpect.TIMEOUT:
        raise RunError(2, "timeout after 60s: waiting for poweroff") from None
    return failed


def stop(child):
    """Stop QEMU: monitor quit first, then signals to the whole process group."""
    if child.isalive():
        try:
            child.send("\x01x")  # Ctrl-A x: quit from the monitor on stdio
            child.expect(pexpect.EOF, timeout=5)
        except (pexpect.TIMEOUT, pexpect.EOF, OSError):
            pass
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(child.pid, sig)  # pexpect starts the child in its own session
        except (ProcessLookupError, PermissionError):
            break
        time.sleep(1)
    child.close(force=True)


def parse_args():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--log", required=True, help="where to save the console log")
    p.add_argument("--image", default="core-image-minimal", help="image recipe name")
    p.add_argument("--yocto", default=os.path.expanduser("~/yocto"), help="folder with poky/ and build/")
    p.add_argument("--cmd", action="append", default=[], help="Linux command (repeatable)")
    p.add_argument("--uboot-cmd", action="append", default=[], help="stop autoboot and run this (repeatable)")
    p.add_argument("--until", choices=["login", "uboot"], default="login",
                   help="expected end state; 'uboot' means no kernel may start")
    p.add_argument("--qemu-params", default="", help="extra QEMU arguments")
    p.add_argument("--boot-timeout", type=int, default=180)
    p.add_argument("--cmd-timeout", type=int, default=60)
    p.add_argument("--persist", action="store_true", help="write disk changes to the image")
    args = p.parse_args()
    if args.until == "uboot" and (args.cmd or not args.uboot_cmd):
        p.error("--until uboot needs --uboot-cmd and cannot be used with --cmd")
    return args


def main():
    args = parse_args()
    conf = (f"{args.yocto}/build/tmp/deploy/images/{MACHINE}/"
            f"{args.image}-{MACHINE}.rootfs.qemuboot.conf")
    if not os.path.exists(conf):
        sys.exit(f"no such image: {conf}")

    runqemu = [conf, "nographic", "slirp"]
    if not args.persist:
        runqemu.append("snapshot")
    if args.qemu_params:
        runqemu.append(f"qemuparams={args.qemu_params}")
    shell = f'cd "{args.yocto}" && . poky/oe-init-build-env build >/dev/null && exec runqemu "$@"'

    os.makedirs(os.path.dirname(os.path.abspath(args.log)), exist_ok=True)
    raw_path = args.log + ".tmp"  # gitignored; survives if this script is killed
    start = time.monotonic()
    code, result = 0, "ok"
    # SIGTERM (for example from `timeout`) must also reach the cleanup below.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    with open(raw_path, "w", encoding="utf-8", newline="") as raw:
        child = pexpect.spawn("bash", ["-c", shell, "bash", *runqemu],
                              encoding="utf-8", codec_errors="replace", dimensions=(50, 200))
        child.logfile_read = raw
        try:
            wait_for_first_stage(child)
            if args.uboot_cmd:
                run_uboot(child, args)
            if args.until == "login":
                failed = run_linux(child, args)
                if failed:
                    code, result = 1, "command failed: " + "; ".join(failed)
        except RunError as e:
            code, result = e.code, str(e)
        finally:
            stop(child)

    result = f"RESULT: {result} (exit {code}, {time.monotonic() - start:.0f}s)"
    with open(raw_path, encoding="utf-8", newline="") as raw:
        console = ANSI.sub("", raw.read()).replace("\r", "").replace("\b", "")
    with open(args.log, "w", encoding="utf-8", newline="\n") as log:
        log.write(f"# {datetime.datetime.now():%Y-%m-%d %H:%M:%S} qemu-run.py {' '.join(sys.argv[1:])}\n")
        log.write(f"{console}\n# {result}\n")
    os.remove(raw_path)
    print(f"{result}\nlog: {args.log}")
    return code


if __name__ == "__main__":
    sys.exit(main())
