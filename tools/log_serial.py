#!/usr/bin/env python3
"""Write the lines of the ManySensors sketch to a CSV file, each with the time of the PC.

    python3 tools/log_serial.py /dev/cu.usbmodem1101 messung.csv

Needs nothing but Python (uses termios, so macOS and Linux). Stop with Ctrl-C; the file is complete at any time.
Every line of the sketch is kept as it is, with an ISO time stamp put in front.
"""
import datetime
import os
import sys
import termios


def open_port(path, baud=115200):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    a = termios.tcgetattr(fd)
    a[0] = 0                                    # no input processing
    a[1] = 0                                    # no output processing
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    a[3] = 0                                    # raw
    speed = getattr(termios, "B%d" % baud)
    a[4] = a[5] = speed
    a[6][termios.VMIN], a[6][termios.VTIME] = 1, 0
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    fd, rest, count = open_port(argv[0]), b"", 0
    with open(argv[1], "a", encoding="utf-8") as out:
        try:
            while True:
                rest += os.read(fd, 4096)
                while b"\n" in rest:
                    line, rest = rest.split(b"\n", 1)
                    text = line.decode("utf-8", "replace").strip()
                    if not text:
                        continue
                    out.write(datetime.datetime.now().isoformat(timespec="seconds") + ";" + text + "\n")
                    out.flush()
                    count += 1
                    if count % 50 == 0:
                        print(count, "lines,", text[:60])
        except KeyboardInterrupt:
            print("\n%d lines written to %s" % (count, argv[1]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
