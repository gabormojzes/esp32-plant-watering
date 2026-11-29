#!/usr/bin/env python3
"""Writes data/time_zones.txt, the zones config::TIME_ZONE can name, from the tzdata package.

usage: scripts/time_zones.py [--tzdata VERSION]

  --tzdata VERSION   the tzdata release to read (default: the latest one)

Each line pairs an IANA zone name with the POSIX TZ rule its zone file ends with. Only zones
with an area prefix are taken, such as Europe/Berlin or Etc/UTC, which leaves out the legacy
names like EST5EDT and the Factory placeholder. Aliases are left out too, since tzdata lists them
as links, not zones. A zone is also left out when its file lists clock changes past 1 January of
the year after the tzdata release: until its last listed change the rule does not describe it.
The script names each zone it leaves out.

The list is made in a throwaway container that installs tzdata, and only data/time_zones.txt is
written back. The file's header names the release it came from, and --tzdata with that release
writes the same list again. The script needs Docker and network access.

examples:
  scripts/time_zones.py
  scripts/time_zones.py --tzdata 2026.6
"""

import argparse
import importlib.metadata
import importlib.resources
import shlex
import shutil
import struct
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

IMAGE = "python:3.13-slim"

PREAMBLE = """\
# The zones config::TIME_ZONE can name: an IANA name and its POSIX TZ rule on each line, separated
# by one space and sorted by name in byte order.
# Written by scripts/time_zones.py from tzdata {package} (IANA {iana}).
"""


def zone_names(zoneinfo):
    """The zones tzdata.zi defines, links left out."""
    lines = zoneinfo.joinpath("tzdata.zi").read_text(encoding="ascii").splitlines()
    return [line.split()[1] for line in lines if line.startswith("Z ")]


def read_tzif(data):
    """The 64-bit transition times of a TZif file, and the POSIX rule on its last line."""
    header = struct.Struct(">4sc15x6l")
    magic, version, isutcnt, isstdcnt, leapcnt, timecnt, typecnt, charcnt = header.unpack_from(data)
    if magic != b"TZif" or version < b"2":
        raise ValueError("not a TZif file of version 2 or later")
    # The 32-bit data block comes first, and the 64-bit one repeats it at full width.
    skip = header.size + (timecnt * 5) + (typecnt * 6) + charcnt + (leapcnt * 8) + isstdcnt + isutcnt
    _, _, _, _, _, timecnt, _, _ = header.unpack_from(data, skip)
    transitions = struct.unpack_from(f">{timecnt}q", data, skip + header.size)
    rule = data.split(b"\n")[-2].decode("ascii")
    return transitions, rule


def generate():
    """Prints the file to stdout from the installed tzdata, and each zone left out to stderr."""
    import tzdata

    zoneinfo = importlib.resources.files("tzdata").joinpath("zoneinfo")
    release_year = int(tzdata.IANA_VERSION[:4])
    cutoff = datetime(release_year + 1, 1, 1, tzinfo=timezone.utc).timestamp()

    kept = []
    for name in zone_names(zoneinfo):
        if "/" not in name:
            print(f"left out {name}: no area prefix", file=sys.stderr)
            continue
        transitions, rule = read_tzif(zoneinfo.joinpath(*name.split("/")).read_bytes())
        if not rule:
            print(f"left out {name}: no POSIX rule", file=sys.stderr)
            continue
        if transitions and transitions[-1] >= cutoff:
            last = datetime.fromtimestamp(transitions[-1], timezone.utc).date().isoformat()
            print(f"left out {name}: changes listed until {last}", file=sys.stderr)
            continue
        kept.append((name, rule))

    # Byte order, which is the order the firmware compares names in
    kept.sort(key=lambda zone: zone[0].encode("ascii"))
    package = importlib.metadata.version("tzdata")
    sys.stdout.write(
        PREAMBLE.format(package=package, iana=tzdata.IANA_VERSION)
        + "".join(f"{name} {rule}\n" for name, rule in kept)
    )


def check_docker():
    if not shutil.which("docker"):
        sys.exit("Docker is not installed")
    running = subprocess.run(["docker", "info"], capture_output=True).returncode == 0
    if not running:
        sys.exit("Docker is not running; start it first")


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
        usage=argparse.SUPPRESS,
    )
    parser.add_argument("--tzdata", metavar="VERSION", help=argparse.SUPPRESS)
    # Run inside the container, where the script arrives on stdin
    parser.add_argument("--generate", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.generate:
        generate()
        return

    root = Path(__file__).resolve().parent.parent
    output = root / "data" / "time_zones.txt"
    check_docker()
    package = f"tzdata=={args.tzdata}" if args.tzdata else "tzdata"
    inside = (
        "pip install --quiet --disable-pip-version-check --root-user-action=ignore "
        f"{shlex.quote(package)} && python - --generate"
    )
    command = ["docker", "run", "--rm", "-i", IMAGE, "sh", "-c", inside]
    print(f"$ {shlex.join(command)}", flush=True)
    result = subprocess.run(command, input=Path(__file__).read_bytes(), stdout=subprocess.PIPE)
    if result.returncode != 0 or not result.stdout:
        sys.exit("no list written")

    text = result.stdout.decode("ascii")
    output.parent.mkdir(exist_ok=True)
    output.write_text(text, encoding="ascii")
    count = sum(1 for line in text.splitlines() if line and not line.startswith("#"))
    print(f"wrote {count} zones to {output.relative_to(root)}")


if __name__ == "__main__":
    main()
