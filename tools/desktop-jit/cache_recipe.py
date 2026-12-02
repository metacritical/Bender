"""AI-authored pinned Darwin compile recipe and bounded dependency validation."""

import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import stat

import child


MAX_DEPS = 768
MAX_DEPFILE = 256 * 1024
MAX_PATH = 4096
MAX_SELECTION = 32 * 1024
MAX_INPUT_BYTES = 64 * 1024 * 1024
MAX_TREE_ENTRIES = 40_000
HEX = re.compile(r"[0-9a-f]{64}")


class Unusable(OSError):
    """A cache input cannot be identified or verified safely."""


def token(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def json_bytes(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":")).encode("ascii")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def _within(path, roots):
    return any(root == path or root in path.parents for root in roots)


def _read(path, limit):
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= limit:
            raise Unusable(f"unexpected build input size: {path}")
        data = stream.read(info.st_size + 1)
        if len(data) != info.st_size or token(info) != token(path.stat()):
            raise Unusable(f"build input changed while reading: {path}")
    return data, info


def _snapshot(path):
    target = path.resolve(strict=True)
    return (str(path), str(target), token(target.stat()))


def _toolchain(package):
    # Only packaging may resolve the active Xcode selection. Runtime cannot
    # guess a replacement if the sidecar or one of its concrete paths is gone.
    names = ("clang", "ld", "sdk", "resource")
    try:
        raw, _ = _read(package / "toolchain.json", MAX_SELECTION)
        selected = json.loads(raw)
    except (OSError, ValueError) as exc:
        raise Unusable("missing or invalid packaged toolchain; run make desktop-jit-refresh-toolchain") from exc
    if (not isinstance(selected, dict) or set(selected) != {"format", *names}
            or type(selected["format"]) is not int or selected["format"] != 1):
        raise Unusable("unrecognized packaged Darwin toolchain selection")
    paths = []
    for name in names:
        value = selected[name]
        if (not isinstance(value, str) or len(value) > MAX_PATH or not value.startswith("/")
                or any(c in value for c in "\n\r\0")):
            raise Unusable(f"invalid packaged {name} path")
        path = Path(value)
        if str(path) != value or path.resolve(strict=True) != path:
            raise Unusable(f"noncanonical packaged {name} path; refresh toolchain")
        paths.append(path)
    clang, ld, sdk, resource = paths
    if not (clang.is_file() and ld.is_file() and sdk.is_dir() and resource.is_dir()
            and os.access(clang, os.X_OK) and os.access(ld, os.X_OK)):
        raise Unusable("unusable packaged Darwin toolchain; refresh toolchain")
    return clang, ld, sdk, resource


def search_signature(roots, baseline=None):
    """Detect added/removed names, without hashing unused SDK file contents."""
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    records = []
    count = 0

    def scan(path, parent_fd, name, depth):
        if depth > 64:
            raise Unusable("compiler search tree exceeds depth bound")
        fd = os.open(name, flags, dir_fd=parent_fd)
        try:
            directory = token(os.fstat(fd))
            enumerate_directory(path, fd, depth, directory)
            if (directory != token(os.fstat(fd))
                    or directory != token(os.stat(name, dir_fd=parent_fd, follow_symlinks=False))):
                raise Unusable("compiler search directory changed during enumeration")
        finally:
            os.close(fd)

    def enumerate_directory(path, fd, depth, directory):
        nonlocal count
        names = []
        children = []
        # Keep every ancestor open while visiting physical directories.
        # Only actual symlinks need resolve(), not every SDK directory.
        with os.scandir(fd) as listing:
            for item in listing:
                count += 1
                if count > MAX_TREE_ENTRIES:
                    raise Unusable("compiler search trees exceed cache bound")
                if item.is_symlink():
                    link = path / item.name
                    target = link.resolve()
                    try:
                        info = target.stat()
                    except (FileNotFoundError, NotADirectoryError):
                        info = None
                    is_dir = info is not None and stat.S_ISDIR(info.st_mode)
                    if is_dir and not _within(target, roots):
                        raise Unusable("compiler search directory symlink escapes the pinned trees")
                    names.append((item.name, "link", str(target), info is not None, is_dir))
                    if baseline is not None and info is not None and stat.S_ISREG(info.st_mode):
                        baseline[target] = token(info)
                elif item.is_dir(follow_symlinks=False):
                    children.append(item.name)
                    names.append((item.name, "dir"))
                else:
                    names.append((item.name, "file"))
                    if baseline is not None and item.is_file(follow_symlinks=False):
                        baseline[path / item.name] = token(item.stat(follow_symlinks=False))
        records.append((str(path), directory, sorted(names)))
        for child_name in children:
            scan(path / child_name, fd, child_name, depth + 1)

    for root in roots:
        if root.resolve(strict=True) != root:
            raise Unusable("compiler search root changed")
        scan(root, None, root, 0)
        if root.resolve(strict=True) != root:
            raise Unusable("compiler search root changed")
    return sha(json_bytes(sorted(records)))


def _header_tokens(path):
    raw, _ = _read(path, MAX_DEPFILE)
    text = os.fsdecode(raw.replace(b"\\\n", b"").rstrip(b"\n"))
    if not text.startswith("unit: ") or any(c in text for c in "\n\r$#"):
        raise Unusable("unrecognized Clang dependency file")
    words = shlex.split(text[len("unit: "):], posix=True)
    if not words or len(words) > MAX_DEPS or "unit.c" not in words:
        raise Unusable("incomplete Clang dependency file")
    return words


def _link_tokens(path):
    raw, _ = _read(path, MAX_DEPFILE)
    i = 0
    outputs = versions = 0
    discovered = set()
    while i < len(raw):
        kind = raw[i]
        end = raw.find(b"\0", i + 1)
        if end < 0:
            raise Unusable("truncated Darwin linker dependency record")
        value = os.fsdecode(raw[i + 1:end])
        i = end + 1
        if kind == 0 and (value.startswith("@(#)PROGRAM:ld ") or value.startswith("@(#)PROGRAM:ld64 ")):
            versions += 1
        elif kind == 0x40 and value == "unit.dylib":
            outputs += 1
        elif kind in (0x10, 0x11):
            discovered.add((value, kind == 0x10))
        else:
            raise Unusable("unrecognized Darwin linker dependency record")
        if len(discovered) > MAX_DEPS:
            raise Unusable("too many Darwin linker dependencies")
    if versions != 1 or outputs != 1 or not discovered:
        raise Unusable("incomplete Darwin linker dependency file")
    return discovered


class Recipe:
    def __init__(self, source, package, job, pre_spawn, schema):
        self.source, self.package, self.job = source, package, job
        self.pre_spawn, self.schema = pre_spawn, schema
        host = package / "host"
        system = os.uname()
        if (system.sysname, system.machine) != ("Darwin", "arm64"):
            raise Unusable("desktop cache requires Darwin arm64")
        host_data, host_info = _read(host, MAX_INPUT_BYTES)
        if pre_spawn != token(host_info):
            raise Unusable("host changed after launch")
        include = package / "include"
        self.headers = {}
        left = MAX_INPUT_BYTES
        for header in sorted(include.glob("*.h")):
            data, _ = _read(header, left)
            self.headers[header.name] = data
            left -= len(data)
        if not {"bender.h", "benderconf.h", "desktop-unit.h"} <= self.headers.keys():
            raise Unusable("missing desktop build headers")
        self.clang, ld, self.sdk, self.resource = _toolchain(package)
        self.roots = tuple(p.resolve(strict=True) for p in (
            self.sdk / "usr/include", self.sdk / "usr/lib", self.resource / "include", self.resource / "lib"))
        self.shape = search_signature(self.roots)
        self.flags = (*child._FLAGS, "--no-default-config", "-arch", "arm64",
                      "--ld-path=" + str(ld), "-isysroot", str(self.sdk), "-resource-dir", str(self.resource),
                      "-nostdinc", "-isystem", str(self.resource / "include"),
                      "-isystem", str(self.sdk / "usr/include"), "-fno-modules",
                      "-Wl,-Z", "-L" + str(self.sdk / "usr/lib"),
                      "-MD", "-MF", "headers.d", "-MT", "unit", "-Wl,-dependency_info,link.dep")
        tools = [self.clang, ld, self.resource, self.sdk]
        lto = self.clang.parent.parent / "lib/libLTO.dylib"
        if lto.exists():
            tools.append(lto)
        self.settings = [p for name in ("SDKSettings.json", "SDKSettings.plist")
                         if (p := self.sdk / name).is_file()]
        if not self.settings:
            raise Unusable("no Darwin SDK settings")
        config = {
            "schema": schema, "unit": sha(source), "host": sha(host_data),
            "recipe": [sha(_read(Path(p).resolve(), MAX_INPUT_BYTES)[0]) for p in (child.__file__, __file__)],
            "headers": [(name, sha(data)) for name, data in self.headers.items()],
            "flags": self.flags, "toolchain": [_snapshot(p) for p in tools],
            "settings": [(p.name, sha(_read(p.resolve(strict=True), MAX_DEPFILE)[0])) for p in self.settings],
            "search_shape": self.shape,
            "system": (system.sysname, system.machine, system.release, system.version,
                       sha(_read(Path("/System/Library/CoreServices/SystemVersion.plist").resolve(strict=True),
                                 MAX_DEPFILE)[0])),
        }
        if pre_spawn != token(host.stat()):
            raise Unusable("host changed while making cache key")
        self.key = sha(json_bytes(config))
        self.include = job / "pinned-include"
        self.baseline = None

    def compiler_input(self):
        self.include.mkdir(mode=0o700)
        for name, data in self.headers.items():
            with (self.include / name).open("xb") as stream:
                stream.write(data)
        # Before Clang starts, record metadata (not file contents) for the
        # search roots. Its depfiles later tell us exactly which of these
        # files must match their precompile identity and be hashed.
        baseline = {}
        if self.shape != search_signature(self.roots, baseline):
            raise Unusable("SDK search path changed before compilation")
        for setting in self.settings:
            target = setting.resolve(strict=True)
            baseline[target] = token(target.stat())
        self.baseline = baseline
        return child.PinnedCompile(self.clang, self.flags, self.include)

    def _identify(self, name, positive, left, baseline):
        if not isinstance(name, str) or not 0 < len(name) <= MAX_PATH or "\0" in name:
            raise Unusable("invalid dependency name")
        path = Path(name)
        roots = (self.sdk, self.resource)
        if not path.is_absolute() or ".." in path.parts or not _within(path, roots):
            raise Unusable("dependency outside pinned SDK/toolchain")
        if not positive:
            if os.path.lexists(path):
                raise Unusable("a missing linker input appeared")
            return None, left
        target = path.resolve(strict=True)
        if not _within(target, roots):
            raise Unusable("dependency resolves outside pinned SDK/toolchain")
        data, info = _read(target, left)
        if baseline is not None and baseline.get(target) != token(info):
            raise Unusable("SDK dependency changed during compilation or wasn't in the pinned search trees")
        if target != path.resolve(strict=True):
            raise Unusable("dependency symlink changed during read")
        return sha(json_bytes((str(target), token(info), sha(data)))), left - len(data)

    def capture(self, artifact):
        """Read closure from this pinned compiler job, not from caller metadata."""
        if self.baseline is None:
            raise Unusable("no pinned compile")
        work = artifact.parent.resolve(strict=True)
        include = self.include.resolve(strict=True)
        headers = set()
        for name in _header_tokens(work / "headers.d"):
            if name == "unit.c":
                continue
            path = Path(name)
            if path.parent.resolve(strict=True) == include and path.name in self.headers:
                if _read(path, MAX_INPUT_BYTES)[0] != self.headers[path.name]:
                    raise Unusable("private header snapshot changed")
                continue
            headers.add((name, True))
        links = set()
        objects = set()
        for name, positive in _link_tokens(work / "link.dep"):
            path = Path(name)
            if positive and re.fullmatch(r"unit-[A-Za-z0-9]+\.o", path.name) and path.parent.resolve() == work:
                objects.add(name)
            else:
                links.add((name, positive))
        if (not headers or len(objects) != 1 or not any(p and n.endswith((".tbd", ".dylib")) for n, p in links)):
            raise Unusable("dependency files did not attest a complete compile/link")
        inputs = sorted(headers | links)
        if len(inputs) > MAX_DEPS or len({name for name, _ in inputs}) != len(inputs):
            raise Unusable("too many or contradictory dependency records")
        left = MAX_INPUT_BYTES
        deps = []
        for name, positive in inputs:
            fingerprint, left = self._identify(name, positive, left, self.baseline)
            deps.append([name, fingerprint])
        return deps

    def verify(self, deps):
        if not isinstance(deps, list) or not 0 < len(deps) <= MAX_DEPS:
            raise Unusable("missing SDK/toolchain dependency closure")
        left = MAX_INPUT_BYTES
        seen = set()
        for pair in deps:
            if not isinstance(pair, list) or len(pair) != 2 or not isinstance(pair[0], str) or pair[0] in seen:
                raise Unusable("invalid dependency manifest")
            name, expected = pair
            if expected is not None and (not isinstance(expected, str) or not HEX.fullmatch(expected)):
                raise Unusable("invalid dependency fingerprint")
            actual, left = self._identify(name, expected is not None, left, None)
            if expected != actual:
                raise Unusable("SDK/toolchain dependency differs")
            seen.add(name)
        if self.shape != search_signature(self.roots):
            raise Unusable("SDK/toolchain search path changed")

    def recheck(self):
        current = Recipe(self.source, self.package, self.job, self.pre_spawn, self.schema)
        if current.key != self.key:
            raise Unusable("compile recipe changed during job")
