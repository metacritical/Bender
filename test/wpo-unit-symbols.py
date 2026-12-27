"""AI-authored visibility checks on relocatable archive members."""
from pathlib import Path
import subprocess
import sys


def public_symbols(path):
    if sys.platform == "darwin":
        lines = subprocess.check_output(["nm", "-m", path], text=True).splitlines()
        return [line.split()[-1].removeprefix("_") for line in lines
                if " external " in line and "private external" not in line
                and "(undefined)" not in line]
    lines = subprocess.check_output(["readelf", "-Ws", path], text=True).splitlines()
    fields = [line.split() for line in lines]
    return [f[7] for f in fields if len(f) >= 8 and f[4] in ("GLOBAL", "WEAK")
            and f[5] == "DEFAULT" and f[6] != "UND"]


for prefix, count in (("first", 2), ("second", 5)):
    archive = Path(sys.argv[1]) / f"{prefix}.a"
    members = subprocess.check_output(["ar", "t", archive], text=True).splitlines()
    if sys.platform == "darwin" and members and members[0] in ("__.SYMDEF", "__.SYMDEF SORTED"):
        members.pop(0)  # Darwin ar lists its symbol index alongside object files.
    if len(members) != count or len(set(members)) != count:
        raise SystemExit(f"{archive}: unexpected object list {members}")
    public = public_symbols(archive)
    if public != [f"bender_{prefix}_new"]:
        raise SystemExit(f"{archive}: unexpected public definitions {public}")
    print(f"{archive}: {count} objects, public factory {public[0]}")
