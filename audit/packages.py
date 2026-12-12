"""Compare shipped files and local Markdown links. Run from repository root."""
from pathlib import Path
import posixpath
import re
from subprocess import check_output
from zipfile import ZipFile
from urllib.parse import unquote, urlparse


def links(names, read):
    checked = set()
    missing = []
    for name in names:
        if not name.endswith(".md"):
            continue
        for link in re.findall(r'\]\(([^)\s]+)\)', read(name).decode()):
            url = urlparse(link)
            if url.netloc or url.scheme or not url.path:
                continue
            target = posixpath.normpath(posixpath.join(posixpath.dirname(name), unquote(url.path)))
            checked.add((name, target))
            if target not in names and not any(p.startswith(target + "/") for p in names):
                missing.append((name, target))
    assert not missing, missing
    print("  distinct local link pairs:", len(checked))


files = set(check_output(["git", "ls-files"]).decode().splitlines())
print("Git")
links(files, lambda file: Path(file).read_bytes())
for path in sorted(Path(".").glob("*.zip")):
    with ZipFile(path) as archive:
        names = archive.namelist()
        assert len(names) == len(set(names)) and archive.testzip() is None
        assert all(not p.startswith("/") and ".." not in p.split("/") for p in names)
        changes = [p for p in names if p not in files or archive.read(p) != Path(p).read_bytes()]
        print(path, len(names), "different files:", changes)
        links(names, archive.read)
