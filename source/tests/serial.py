#!/usr/bin/env python3
#
#       The serial port : OS-9 is started, and somebody else logs in at the other end of it. Run it from anywhere, once
#       build/beta is built. It needs OS-9's disk, in disks/os9_system.dmk or named after it.
#
import os, socket, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.normpath(os.path.join(HERE, "../.."))
DISK = sys.argv[1] if len(sys.argv) > 1 else os.path.join(TOP, "disks/os9_system.dmk")
LINE = "a longer line to see that none are lost 0123456789"
STEPS = (("", "User name?: "), ("", "OS9:"), ("echo " + LINE, LINE + "\r\n\r\nOS9:"), ("dir cmds", "tsmon"), ("list startup", "setime </term\r\n\r\nOS9:"))
failed = 0

with tempfile.TemporaryDirectory() as tmp:
    p = subprocess.Popen([os.path.join(TOP, "build/beta"), "-storage", tmp, "-headless", "-speed", "16", "-uart", "-load", DISK, "-type",
                          "86/12/26 12:00:00\\ntsmon /t1&\\n"], env = dict(os.environ, SDL_VIDEODRIVER = "dummy", SDL_AUDIODRIVER = "dummy"),
                         stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL)
    try:
        for _ in range(50):
            try: s = socket.create_connection(("127.0.0.1", 6511), 1);break
            except OSError: time.sleep(0.1)
        s.settimeout(0.2)
        time.sleep(9)                                                           # Until it is started, and waiting
        for send, want in STEPS:
            s.sendall(send.encode() + b"\r")
            got, end = b"", time.time() + 8
            while want.encode() not in got and time.time() < end:
                try: got += s.recv(1000)
                except socket.timeout: pass
            right = want.encode() in got
            print("{0:<60} : {1}".format(send or "RETURN", "right" if right else "WRONG {0}".format(got)))
            failed += not right
            time.sleep(0.5)
    finally: p.terminate();p.wait()
sys.exit(1 if failed else 0)
