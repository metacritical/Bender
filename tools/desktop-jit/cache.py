"""AI-authored, opt-in cache of trusted, same-user desktop JIT dylibs."""

from contextlib import contextmanager
import ctypes as C
import errno
import fcntl
from functools import lru_cache
import json
import os
from pathlib import Path
import re
import stat
import struct
import sys
import tempfile
import time

import child
from cache_recipe import Recipe, Unusable, json_bytes as _json, sha, token as _token


SCHEMA = 2
STORE = f"bender-desktop-jit-v{SCHEMA}"
MARKER = ".bender-store"
MARKER_BYTES = f"Bender desktop JIT code cache, Darwin arm64, schema {SCHEMA}\n".encode("ascii")
MAX_MANIFEST = 256 * 1024
MAX_DYLIB = child._MAX_DYLIB
MAX_ENTRIES = 32
MAX_BYTES = 64 * 1024 * 1024
MAX_SCAN = 4 * MAX_ENTRIES + 32
ENTRY = re.compile(r"[0-9a-f]{64}\.cache")
LOCK = ".lock"
PENDING = ".pending"
READ_DIR = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
READ = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
CREATE = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW


class UnsafeJob(Unusable):
    """Do not offer or compile an artifact in the current owner job."""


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
    fd = os.open("/", READ_DIR)
    try:
        for i, name in enumerate(parts):
            info = os.fstat(fd)
            if info.st_uid not in (0, os.geteuid()) or info.st_mode & 0o022:
                raise Unusable("untrusted cache ancestor")
            _check_acl(fd)
            try:
                next_fd = os.open(name, READ_DIR, dir_fd=fd)
            except FileNotFoundError:
                if not create or i != len(parts) - 1:
                    raise
                try:
                    os.mkdir(name, 0o700, dir_fd=fd)
                except FileExistsError:  # Concurrent creation.
                    pass
                next_fd = os.open(name, READ_DIR, dir_fd=fd)
            os.close(fd)
            fd = next_fd
        _private_directory(fd)
        return fd
    except BaseException:
        os.close(fd)
        raise


def _private_directory(fd):
    info = os.fstat(fd)
    if info.st_uid != os.geteuid() or info.st_mode & 0o077:
        raise Unusable("cache directory must be owned by this user and private")
    _check_acl(fd)
    _local_mount(fd)


def _open_store(path):
    base = _open_directory(path)
    try:
        try:
            os.mkdir(STORE, 0o700, dir_fd=base)
            created = True
        except FileExistsError:
            created = False
        fd = os.open(STORE, READ_DIR, dir_fd=base)
        try:
            _private_directory(fd)
            if created:
                with os.fdopen(os.open(MARKER, CREATE, 0o600, dir_fd=fd), "wb") as stream:
                    stream.write(MARKER_BYTES)
                    stream.flush()
                    os.fsync(stream.fileno())
            # Never bless a pre-existing unmarked directory, even when empty.
            # A concurrent opener may bypass the store until initialization ends.
            try:
                with os.fdopen(os.open(MARKER, READ, dir_fd=fd), "rb") as stream:
                    if (_private_file(stream.fileno()).st_size != len(MARKER_BYTES)
                            or stream.read(len(MARKER_BYTES) + 1) != MARKER_BYTES):
                        raise Unusable("invalid cache marker")
            except OSError as exc:
                raise Unusable(f"reserved subdirectory {STORE!r} is not a marked private cache") from exc
            return fd
        except BaseException:
            os.close(fd)
            raise
    finally:
        os.close(base)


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
        if (not isinstance(manifest, dict)
                or set(manifest) != {"schema", "key", "size", "sha256", "deps", "deps_sha256"}
                or type(manifest["schema"]) is not int or manifest["schema"] != SCHEMA
                or manifest["key"] != key or type(manifest["size"]) is not int
                or manifest["size"] != size or not 0 < size <= MAX_DYLIB):
            raise Unusable("cache manifest does not match artifact")
        data = _read_data(stream, size)
        token = _token(info)
        if (manifest["sha256"] != sha(data) or manifest["deps_sha256"] != sha(_json(manifest["deps"]))
                or token != _token(os.fstat(fd))):
            raise Unusable("cache artifact changed or failed integrity check")
        return data, token, manifest["deps"]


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
        self.directory = self.key = self.token = self.recipe = self.built = self.host = None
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

    @contextmanager
    def scratch_directory(self):
        prefix = "bender-desktop-jit-"
        if self.path is None:
            with tempfile.TemporaryDirectory(prefix=prefix) as directory:
                yield Path(directory)
            return
        job = None
        try:
            if os.uname().sysname != "Darwin":
                raise Unusable("desktop cache requires Darwin")
            base = os.confstr(65537)  # _CS_DARWIN_USER_TEMP_DIR; never fall back to caller TMPDIR.
            if not base:
                raise Unusable("no Darwin per-user temporary directory")
            os.close(_open_directory(base, create=False))
            job = tempfile.TemporaryDirectory(prefix=prefix, dir=base)
            os.close(_open_directory(job.name, create=False))
        except (OSError, ValueError) as exc:
            if job is not None:
                job.cleanup()
            self.status = "unavailable"
            print(f"bender-jit: no safe private job ({exc}); interpreting without JIT", file=sys.stderr)
            yield None
            return
        with job as directory:
            yield Path(directory)

    @property
    def name(self):
        return self.key + ".cache"

    def restore(self, source, artifact):
        if self.path is None:
            return False
        # A private leaf under a writable ancestor is not a stable path
        # for dyld. Recheck immediately before offering any artifact, and
        # distinguish failure here from a cache miss in a safe job.
        try:
            os.close(_open_directory(artifact.parent, create=False))
        except OSError as exc:
            self.status = "unavailable"
            raise UnsafeJob(f"private job no longer usable ({exc})") from exc
        start = time.monotonic()
        try:
            try:
                self.recipe = Recipe(source, self.package, artifact.parent, self.host, SCHEMA)
                self.key = self.recipe.key
                self.directory = _open_store(self.path)
            except (OSError, ValueError, RuntimeError) as exc:
                print(f"bender-jit: cache unavailable: {exc}", file=sys.stderr)
                raise
            with _locked(self.directory):
                try:
                    data, token, deps = _read_entry(self.directory, self.name, self.key)
                except FileNotFoundError:
                    self.status = "miss"
                    return False
                except OSError:
                    self.status = "invalid"
                    _discard(self.directory, self.name)
                    return False
                try:
                    self.recipe.verify(deps)
                except (OSError, ValueError, RuntimeError):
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
        except (OSError, ValueError, RuntimeError):
            if self.status != "invalid":
                self.status = "unavailable"
            return False
        finally:
            self.lookup_ms = 1000 * (time.monotonic() - start)

    def compiler_input(self, default):
        if self.recipe is not None and self.status in ("miss", "invalid"):
            try:
                return self.recipe.compiler_input()
            except OSError:
                self.status = "unavailable"
        return default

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
        elif native and self.built is not None and self.status in ("miss", "invalid"):
            start = time.monotonic()
            try:
                deps = self.recipe.capture(self.built)
                self.recipe.recheck()
                self.recipe.verify(deps)
                self.published = self._publish(artifact, deps)
            except (OSError, ValueError, RuntimeError) as exc:
                print(f"bender-jit: cache publication skipped: {exc}", file=sys.stderr)
            finally:
                self.publish_ms = 1000 * (time.monotonic() - start)

    def _publish(self, artifact, deps=()):
        with os.fdopen(os.open(artifact, READ), "rb") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX_DYLIB:
                raise Unusable("invalid fresh artifact")
            data = _read_data(stream, info.st_size)
        line = _json(dict(schema=SCHEMA, key=self.key, size=len(data), sha256=sha(data),
                          deps=deps, deps_sha256=sha(_json(deps)))) + b"\n"
        if len(line) > MAX_MANIFEST:
            raise Unusable("cache manifest too large")
        with _locked(self.directory):
            _discard(self.directory, PENDING)  # Unpublished leftovers from a killed writer.
            try:
                _, _, previous_deps = _read_entry(self.directory, self.name, self.key)
                if self.recipe is not None:
                    self.recipe.verify(previous_deps)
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
