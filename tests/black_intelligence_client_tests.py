"""Run a separate-process, disposable editor client over bounded stdio.

The command-line executable is selected by the trusted local test runner.
The client protocol cannot choose paths, launch programs or approve changes.
"""
import subprocess
import sys


def run(host, flags, records, expected):
    completed = subprocess.run(
        [host, *flags], input=records, text=True, capture_output=True,
        timeout=15, check=True,
    )
    lines = completed.stdout.splitlines()
    if lines != expected:
        raise AssertionError((lines, expected, completed.stderr))


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: black_intelligence_client_tests.py HOST_EXE")
    host = sys.argv[1]
    normal = (
        "BE1 READ\nBE1 PROPOSE object-A x=2\nBE1 APPROVE\n"
        "BE1 PROPOSE object-A x=2\nBE1 READ\n"
    )
    common = [
        "BE1 READY", "BE1 STATE object-A x=0 undo=0",
        "BE1 PROPOSED pending", "BE1 REFUSED COMMAND",
        "BE1 REFUSED PENDING", "BE1 STATE object-A x=0 undo=0",
    ]
    decline = ["BE1 HOST DECLINED x=0 undo=0", "BE1 CLOSED"]
    approve = ["BE1 HOST APPROVED x=2 undo=1", "BE1 HOST UNDID x=0 redo=1", "BE1 CLOSED"]
    flag = ["--approve-disposable-fixture"]
    run(host, [], normal, common + decline)
    run(host, flag, normal, common + approve)
    run(host, flag, "BE1 PROPOSE wrong-token x=2\nBE1 PROPOSE object-A x=9\n",
        ["BE1 READY", "BE1 REFUSED COMMAND", "BE1 REFUSED COMMAND"] + decline)
    run(host, flag, "BE1 PROPOSE object-A x=2\n" + "x" * 97 + "\n",
        ["BE1 READY", "BE1 PROPOSED pending", "BE1 REFUSED FRAME"] + decline)
    run(host, flag, "BE1 PROPOSE object-A x=2\nBE1 READ",
        ["BE1 READY", "BE1 PROPOSED pending", "BE1 REFUSED FRAME"] + decline)
    run(host, flag, "BE1 PROPOSE object-A x=2\n" + "BE1 READ\n" * 16,
        ["BE1 READY", "BE1 PROPOSED pending"] + ["BE1 STATE object-A x=0 undo=0"] * 15
        + ["BE1 REFUSED LIMIT"] + decline)
    print("PASS independent stdio client: 6 sessions; host-only exact approval/undo, "
          "pending state, refusal, bounded framing, request cap and disconnect")


if __name__ == "__main__":
    main()
