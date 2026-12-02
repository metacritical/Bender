"""AI-authored, opt-in cache of trusted, same-user desktop JIT dylibs."""

from contextlib import contextmanager
import ctypes as C
import errno
import fcntl
from functools import lru_cache
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import tempfile
import time

import child


SCHEMA = 1
MAX_MANIFEST = 512
MAX_DYLIB = child._MAX_DYLIB
MAX_ENTRIES = 32
MAX_BYTES = 64 * 1024 * 1024
MAX_SCAN = 4 * MAX_ENTRIES + 32
ENTRY = re.compile(r"[0-9a-f]{64}\.cache")
LOCK = ".lock"
PENDING = ".pending"
READ = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
CREATE = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW


class Unusable(OSError):
    """Unsafe storage or a cache entry that cannot be used."""


class _StatFS(C.Structure):
    # Darwin arm64 struct statfs (sys/mount.h).
    _fields_ = [("bsize", C.c_uint32), ("iosize", C.c_int32),
                ("counts", C.c_uint64 * 5), ("fsid", C.c_int32 * 2),
                ("owner", C.c_uint32), ("type", C.c_uint32),
                ("flags", C.c_uint32), ("subtype", C.c_uint32),
                ("names", C.c_char * (16 + 2 * 1024)), ("reserved", C.c_uint32 * 8)]


@lru_cache(maxsize=1)
def _libc():
    lib = C.CDLL(None, use_errno=True)
    lib.fstatfs.argtypes = [C.c_int, C.POINTER(_StatFS)]
    lib.acl_get_fd_np.argtypes = [C.c_int, C.c_int]
    lib.acl_get_fd_np.restype = C.c_void_p
    lib.acl_get_entry.argtypes = [C.c_void_p, C.c_int, C.POINTER(C.c_void_p)]
    lib.acl_get_tag_type.argtypes = [C.c_void_p, C.POINTER(C.c_int)]
    lib.acl_free.argtypes = [C.c_void_p]
    return lib


def _local_mount(fd):
    info = _StatFS()
    local, exported, ignore_ownership = 0x1000, 0x100, 0x200000
    if (_libc().fstatfs(fd, C.byref(info)) or not (info.flags & local)
            or info.flags & (exported | ignore_ownership)):
        raise Unusable("cache requires a local filesystem honoring ownership")


def _check_acl(fd):
    # Darwin ACLs can grant access absent from st_mode. Accept only deny
    # entries, including the standard deny-delete ACL on some home dirs.
    lib = _libc()
    C.set_errno(0)
    acl = lib.acl_get_fd_np(fd, 0x100)  # ACL_TYPE_EXTENDED
    if not acl:
        if C.get_errno() != errno.ENOENT:
            raise Unusable("could not read access ACL")
        return
    try:
        entry = C.c_void_p()
        kind = C.c_int()
        rc = lib.acl_get_entry(acl, 0, C.byref(entry))  # ACL_FIRST_ENTRY
        while rc == 0:
            if lib.acl_get_tag_type(entry, C.byref(kind)) or kind.value != 2:  # ACL_EXTENDED_DENY
                raise Unusable("cache path has an allow ACL")
            rc = lib.acl_get_entry(acl, -1, C.byref(entry))  # ACL_NEXT_ENTRY
        if C.get_errno() != errno.EINVAL:  # Darwin's end-of-list result
            raise Unusable("could not inspect access ACL")
    finally:
        lib.acl_free(acl)


def _open_directory(path, *, create=True):
    path = Path(os.path.abspath(os.path.expanduser(path)))
    parts = path.parts[1:]
    if parts[:1] == ("var",):
        # macOS exposes the standard per-user TMPDIR under this system alias.
        # Recognize only this root-owned alias, not caller-supplied symlinks.
        if os.lstat("/var").st_uid != 0 or os.readlink("/var") != "private/var":
            raise Unusable("unexpected /var alias")
        parts = ("private", *parts)
    if not parts:
        raise Unusable("expected a private cache directory")
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    fd = os.open("/", flags)
    try:
        for i, name in enumerate(parts):
            info = os.fstat(fd)
            if info.st_uid not in (0, os.geteuid()) or info.st_mode & 0o022:
                raise Unusable("untrusted cache ancestor")
            _check_acl(fd)
            try:
                next_fd = os.open(name, flags, dir_fd=fd)
            except FileNotFoundError:
                if not create or i != len(parts) - 1:
                    raise
                try:
                    os.mkdir(name, 0o700, dir_fd=fd)
                except FileExistsError:  # Concurrent creation.
                    pass
                next_fd = os.open(name, flags, dir_fd=fd)
            os.close(fd)
            fd = next_fd
        info = os.fstat(fd)
        if info.st_uid != os.geteuid() or info.st_mode & 0o077:
            raise Unusable("cache directory must be owned by this user and private")
        _check_acl(fd)
        _local_mount(fd)
        return fd
    except BaseException:
        os.close(fd)
        raise


def _token(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def _snapshot(path):
    # Record the resolved selection, and replacement or in-place modification.
    target = path.resolve(strict=True)
    return (str(path), str(target), _token(target.stat()))


def _digest_file(path):
    with path.open("rb") as stream:
        before = _token(os.fstat(stream.fileno()))
        digest = hashlib.sha256()
        for chunk in iter(lambda: stream.read(128 * 1024), b""):
            digest.update(chunk)
        if before != _token(path.stat()):
            raise Unusable("build input changed while hashing")
    return digest.hexdigest()


def _toolchain(job):
    # Mirror child._run's clean environment; do not honor the launcher's
    # DEVELOPER_DIR, TOOLCHAINS, SDKROOT, CPATH or deployment target. Query
    # Apple's selector, never start clang or the linker on a cache hit.
    env = {"PATH": "/usr/bin:/bin", "LANG": "C", "LC_ALL": "C",
           "HOME": str(job), "TMPDIR": str(job)}

    def select(*args):
        result = subprocess.run(
            ["/usr/bin/xcrun", *args], cwd=job, env=env, stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=2, check=True)
        value = os.fsdecode(result.stdout.rstrip(b"\n"))
        if not value.startswith("/") or "\n" in value or len(value) > 4096:
            raise Unusable("unexpected xcrun selection")
        return Path(value)

    if child._CLANG != "/usr/bin/clang":
        raise Unusable("cache requires Apple's default compiler selector")
    clang = select("--find", "clang")
    ld = select("--find", "ld")
    sdk = select("--show-sdk-path")
    # The fixed flags use the clang driver's sibling linker, with no -B
    # or -fuse-ld override. Don't cache a nonstandard split selection.
    if (not clang.is_file() or not ld.is_file() or not sdk.is_dir()
            or clang.with_name("ld").resolve(strict=True) != ld.resolve(strict=True)):
        raise Unusable("no usable Darwin toolchain selection")
    toolchain = clang.parent.parent
    tracked = [Path(child._CLANG), Path("/usr/bin/xcrun"), clang, ld, sdk]
    tracked += [p for p in (toolchain / "lib/libLTO.dylib", sdk / "usr/include",
                            sdk / "usr/lib", sdk / "System/Library/Frameworks") if p.exists()]
    tracked += sorted((toolchain / "lib/clang").glob("*"))
    settings = [p for p in (sdk / "SDKSettings.json", sdk / "SDKSettings.plist") if p.is_file()]
    if not settings:
        raise Unusable("no Darwin SDK settings")
    return ([_snapshot(p) for p in tracked], [(p.name, _digest_file(p)) for p in settings])


def _key(source, package, job, pre_spawn):
    host = package / "host"
    include = package / "include"
    system = os.uname()
    if (system.sysname, system.machine) != ("Darwin", "arm64"):
        raise Unusable("desktop cache requires Darwin arm64")
    if pre_spawn is None or pre_spawn != _token(host.stat()):
        raise Unusable("host changed after launch")
    binaries = {"host": _digest_file(host), "child.py": _digest_file(Path(child.__file__))}
    headers = sorted(include.glob("*.h"))
    if not {"bender.h", "benderconf.h", "desktop-unit.h"} <= {p.name for p in headers}:
        raise Unusable("missing desktop build headers")
    config = {
        "schema": SCHEMA, "unit": hashlib.sha256(source).hexdigest(), "binaries": binaries,
        "headers": [(p.name, _digest_file(p)) for p in headers], "include": str(include.resolve()),
        "flags": child._FLAGS, "toolchain": _toolchain(job),
        "system": (system.sysname, system.machine, system.release, system.version,
                   _digest_file(Path("/System/Library/CoreServices/SystemVersion.plist"))),
    }
    if pre_spawn != _token(host.stat()):
        raise Unusable("host changed while making cache key")
    return hashlib.sha256(_json(config)).hexdigest()


def _json(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":")).encode("ascii")


def _private_file(fd):
    info = os.fstat(fd)
    if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.geteuid()
            or info.st_mode & 0o077 or info.st_nlink != 1):
        raise Unusable("unsafe cache file")
    _check_acl(fd)
    return info


@contextmanager
def _locked(directory):
    fd = os.open(LOCK, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | os.O_NONBLOCK,
                 0o600, dir_fd=directory)
    try:
        if _private_file(fd).st_size:
            raise Unusable("unexpected lock contents")
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def _discard(directory, name):
    try:
        os.unlink(name, dir_fd=directory)  # Never follow a link or remove a directory.
    except FileNotFoundError:
        pass


def _dylib(data):
    # Thin little-endian Mach-O, CPU_TYPE_ARM64, MH_DYLIB. The native handle
    # still goes through normal dyld and the unchanged host verifier.
    if len(data) < 32:
        raise Unusable("truncated Darwin dylib")
    magic, cpu, _, kind = struct.unpack_from("<4I", data)
    if magic != 0xfeedfacf or cpu != 0x0100000c or kind != 6:
        raise Unusable("not an arm64 Darwin dylib")
    return data


def _read_data(stream, size):
    data = stream.read(size + 1)
    if not 0 < size <= MAX_DYLIB or len(data) != size:
        raise Unusable("unexpected dylib size")
    return _dylib(data)


def _read_entry(directory, name, key):
    fd = os.open(name, READ, dir_fd=directory)
    with os.fdopen(fd, "rb") as stream:
        info = _private_file(fd)
        if not 0 < info.st_size <= MAX_DYLIB + MAX_MANIFEST:
            raise Unusable("invalid cache entry size")
        line = stream.readline(MAX_MANIFEST + 1)
        if len(line) > MAX_MANIFEST or not line.endswith(b"\n"):
            raise Unusable("invalid cache manifest length")
        try:
            manifest = json.loads(line)
        except (ValueError, RecursionError) as exc:
            raise Unusable("invalid cache manifest") from exc
        size = info.st_size - len(line)
        if (not isinstance(manifest, dict) or set(manifest) != {"schema", "key", "size", "sha256"}
                or type(manifest["schema"]) is not int or manifest["schema"] != SCHEMA
                or manifest["key"] != key or type(manifest["size"]) is not int
                or manifest["size"] != size or not 0 < size <= MAX_DYLIB):
            raise Unusable("cache manifest does not match artifact")
        data = _read_data(stream, size)
        token = _token(info)
        if manifest["sha256"] != hashlib.sha256(data).hexdigest() or token != _token(os.fstat(fd)):
            raise Unusable("cache artifact changed or failed integrity check")
        return data, token


def _make_room(directory, amount):
    # Count only this cache's names; never delete unrelated directory contents.
    # Scan and lock work are bounded even if the user picked the wrong directory.
    if MAX_ENTRIES < 1 or amount > MAX_BYTES:
        raise Unusable("entry exceeds cache budget")
    entries = []
    with os.scandir(directory) as listing:
        for i, item in enumerate(listing):
            if i >= MAX_SCAN:
                raise Unusable("too many files in cache directory")
            if ENTRY.fullmatch(item.name):
                info = item.stat(follow_symlinks=False)
                entries.append((info.st_mtime_ns, item.name, info.st_size))
    total = sum(size for _, _, size in entries)
    count = len(entries)
    for _, name, size in sorted(entries):  # Oldest publications first; reads do not touch files.
        if count < MAX_ENTRIES and total + amount <= MAX_BYTES:
            break
        _discard(directory, name)
        count -= 1
        total -= size


def _output(path, data):
    with os.fdopen(os.open(path, CREATE, 0o600), "wb") as stream:
        stream.write(data)


class ArtifactCache:
    """One launcher/job. A restored image is only a candidate until native success."""

    def __init__(self, path, package):
        self.path = path
        self.package = package
        self.directory = self.key = self.token = self.source = self.host = None
        self.lookup_ms = self.publish_ms = None
        self.status = "not-requested" if path is not None else "disabled"
        self.published = False

    def __enter__(self):
        if self.path is not None:
            try:
                self.host = _token((self.package / "host").stat())
            except OSError:
                pass
        return self

    def __exit__(self, *_):
        if self.directory is not None:
            os.close(self.directory)

    def scratch_directory(self):
        prefix = "bender-desktop-jit-"
        if self.path is not None and os.uname().sysname == "Darwin":
            try:
                # _CS_DARWIN_USER_TEMP_DIR, independent of caller TMPDIR.
                base = os.confstr(65537)
                if base:
                    return tempfile.TemporaryDirectory(prefix=prefix, dir=base)
            except (OSError, ValueError):
                pass
        return tempfile.TemporaryDirectory(prefix=prefix)

    @property
    def name(self):
        return self.key + ".cache"

    def restore(self, source, artifact):
        if self.path is None:
            return False
        start = time.monotonic()
        try:
            self.source = source
            # A private leaf under a writable ancestor is not a stable path
            # for dyld. Verify the job chain just like the cache chain.
            os.close(_open_directory(artifact.parent, create=False))
            self.key = _key(source, self.package, artifact.parent, self.host)
            self.directory = _open_directory(self.path)
            with _locked(self.directory):
                try:
                    data, token = _read_entry(self.directory, self.name, self.key)
                except FileNotFoundError:
                    self.status = "miss"
                    return False
                except OSError:
                    self.status = "invalid"
                    _discard(self.directory, self.name)
                    return False
            # dyld only sees the private job copy, never the cache path or inode.
            try:
                _output(artifact, data)
            except OSError:
                artifact.unlink(missing_ok=True)
                raise
            self.token = token
            self.status = "candidate"
            return True
        except (OSError, ValueError, RuntimeError, subprocess.SubprocessError):
            if self.status != "invalid":
                self.status = "unavailable"
            return False
        finally:
            self.lookup_ms = 1000 * (time.monotonic() - start)

    def reject(self):
        """Evict only the rejected image, not a concurrent replacement."""
        if self.token is None:
            return
        self.status = "rejected"
        try:
            with _locked(self.directory):
                info = os.stat(self.name, dir_fd=self.directory, follow_symlinks=False)
                if _token(info) == self.token:
                    _discard(self.directory, self.name)
        except OSError:
            pass

    def finish(self, result, artifact):
        native = (result["status"] == "installed" and result["first_native_call"] > 0
                  and result["entries"] > 0 and result["native_return_exits"] > 0)
        if self.token is not None:
            if native:
                self.status = "hit"
            else:
                self.reject()
        elif native and self.status in ("miss", "invalid"):
            start = time.monotonic()
            try:
                # A concurrent rebuild or toolchain change must not populate
                # the old key with bytes linked against the new inputs.
                if self.key == _key(self.source, self.package, artifact.parent, self.host):
                    self.published = self._publish(artifact)
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError):
                pass
            finally:
                self.publish_ms = 1000 * (time.monotonic() - start)

    def _publish(self, artifact):
        with os.fdopen(os.open(artifact, READ), "rb") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX_DYLIB:
                raise Unusable("invalid fresh artifact")
            data = _read_data(stream, info.st_size)
        line = _json(dict(schema=SCHEMA, key=self.key, size=len(data),
                          sha256=hashlib.sha256(data).hexdigest())) + b"\n"
        if len(line) > MAX_MANIFEST:
            raise Unusable("cache manifest too large")
        with _locked(self.directory):
            _discard(self.directory, PENDING)  # Unpublished leftovers from a killed writer.
            try:
                _read_entry(self.directory, self.name, self.key)
            except OSError:
                _discard(self.directory, self.name)
            else:
                return False  # A cooperating writer already published a complete image.
            _make_room(self.directory, len(line) + len(data))
            try:
                fd = os.open(PENDING, CREATE, 0o600, dir_fd=self.directory)
                with os.fdopen(fd, "wb") as stream:
                    stream.write(line)
                    stream.write(data)
                    stream.flush()
                    os.fsync(stream.fileno())
                os.replace(PENDING, self.name, src_dir_fd=self.directory, dst_dir_fd=self.directory)
            finally:
                _discard(self.directory, PENDING)
        return True

    def fields(self):
        return dict(cache_status=self.status, cache_key=self.key, cache_lookup_ms=self.lookup_ms,
                    cache_publish_ms=self.publish_ms, cache_published=self.published)
