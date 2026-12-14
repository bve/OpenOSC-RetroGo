"""Prepare pinned engine sources and the shareware WAD index."""
import hashlib
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from urllib.request import urlopen

URL = "https://github.com/ArturBieniek4/DMC100-Doom.git"
REV = "0cdc78eb66cdddacc43112d5f79c258c4a5440b7"
SHAREWARE_URL = ("https://raw.githubusercontent.com/slash-proc/gnw-doom/"
                 "7a13e5f8e5ef3d315c89c8cda11a8f43589dd00b/doom1-shareware.wad")
SHAREWARE_SHA256 = "1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771"


def write(path, data):
    if not path.exists() or path.read_bytes() != data:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def shareware(out, iwad):
    target = out.parent / "dist/DOOM1.WAD"
    path = Path(iwad).resolve() if iwad else target
    if path.is_file():
        data = path.read_bytes()
    else:
        print("Downloading Doom 1.9 shareware...", flush=True)
        with urlopen(SHAREWARE_URL, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != SHAREWARE_SHA256:
        raise SystemExit("Doom 1.9 shareware checksum mismatch. Supply IWAD=/path/to/DOOM1.WAD")
    write(target, data)
    return target


def stage(src, out):
    """Apply the port patch to a disposable copy, leaving the checkout alone."""
    patch = Path(__file__).resolve().with_name("engine.patch")
    with TemporaryDirectory() as temp:
        tree = Path(temp)
        for folder in ("engine", "port/game", "port/render", "port/data",
                       "port/math", "port/obj", "port/ovl", "platform"):
            for path in (src / folder).glob("*.[ch]"):
                write(tree / folder / path.name, path.read_bytes())
        subprocess.run(["git", "apply", "--no-index", "--ignore-space-change", patch], cwd=tree, check=True)
        for path in tree.rglob("*.[ch]"):
            write(out / path.relative_to(tree), path.read_bytes())


def engine(out, override):
    src = Path(override).resolve() if override else out / "DMC100-Doom"
    if not override and not src.exists():
        out.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(dir=out) as temp:
            clone = Path(temp) / "engine"
            subprocess.run(["git", "clone", "--quiet", "--no-checkout", URL, clone], check=True)
            subprocess.run(["git", "-C", clone, "checkout", "--quiet", "--detach", REV], check=True)
            clone.rename(src)
    if not (src / "tools/conv").is_dir():
        raise SystemExit(f"Missing DMC100-Doom sources in {src}")
    # The release source archive includes both pinned trees without Git metadata.
    if override and not (src / ".git").exists():
        if (src / "REVISION").read_text().strip() != REV:
            raise SystemExit(f"Expected DMC100-Doom at {REV} in {src}")
    elif subprocess.check_output(["git", "-C", src, "rev-parse", "HEAD"], text=True).strip() != REV:
        raise SystemExit(f"Expected DMC100-Doom at {REV} in {src}")
    return src


def main(build, iwad, override):
    out = Path(build).resolve()
    if iwad and not Path(iwad).is_file():
        raise SystemExit(f"IWAD file not found: {iwad}")
    src = engine(out, override)
    if (src / ".git").exists():
        subprocess.run(["sh", "oracle/fetch.sh"], cwd=src, check=True)
    wad = shareware(out, iwad)
    index = Path(__file__).resolve().with_name("wad_index.py")
    subprocess.run([sys.executable, "-I", index, src, out / "gen", wad], cwd=src, check=True)
    stage(src, out)


if __name__ == "__main__":
    try:
        main(*sys.argv[1:])
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
