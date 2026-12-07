#!/usr/bin/env python3
"""Print every file path in an Unreal IoStore .utoc directory index (read from stdin).

Usage: sudo cat X.utoc | python3 -I utoc_paths.py [substring ...]
Read-only; layout from UE5 IoStore.h (FIoStoreTocHeader, FIoDirectoryIndexResource).
"""
import struct
import sys

data = sys.stdin.buffer.read()
if data[:16] != b"-==--==--==--==-":
    raise SystemExit("not a utoc")
version = data[16]
(header_size, entry_count, block_count, block_entry_size, method_count, method_len, block_size,
 dir_index_size, partition_count) = struct.unpack_from("<9I", data, 20)
flags = data[80]
seeds_count = struct.unpack_from("<I", data, 84)[0]
no_hash_count = struct.unpack_from("<I", data, 96)[0]
pos = header_size
pos += entry_count * 12          # chunk ids
pos += entry_count * 10          # offset/lengths
if version >= 4:                 # PerfectHash
    pos += seeds_count * 4
if version >= 5:                 # PerfectHashWithOverflow
    pos += no_hash_count * 4
pos += block_count * block_entry_size
pos += method_count * method_len
if flags & 4:                    # Signed
    hash_size = struct.unpack_from("<i", data, pos)[0]
    pos += 4 + 2 * hash_size + block_count * 20
if not flags & 8 or not dir_index_size:
    raise SystemExit("no directory index (flags %d)" % flags)
if flags & 2:
    raise SystemExit("directory index is encrypted")
buf = data[pos:pos + dir_index_size]
p = 0


def i32():
    global p
    v = struct.unpack_from("<i", buf, p)[0]
    p += 4
    return v


def fstring():
    global p
    n = i32()
    if n == 0:
        return ""
    if n > 0:
        s = buf[p:p + n].decode("latin-1").rstrip("\0")
        p += n
    else:
        s = buf[p:p - 2 * n].decode("utf-16-le").rstrip("\0")
        p += -2 * n
    return s


mount = fstring()
dirs = [struct.unpack_from("<4I", buf, p + 16 * k) for k in range(i32())]
p += 16 * len(dirs)
files = [struct.unpack_from("<3I", buf, p + 12 * k) for k in range(i32())]
p += 12 * len(files)
names = [fstring() for _ in range(i32())]
NONE = 0xFFFFFFFF


def walk(d, prefix):
    name, child, _sibling, first_file = dirs[d]
    here = prefix if name == NONE else prefix + names[name] + "/"
    f = first_file
    while f != NONE:
        yield here + names[files[f][0]]
        f = files[f][1]
    c = child
    while c != NONE:
        yield from walk(c, here)
        c = dirs[c][2]


wanted = sys.argv[1:]
total = 0
for path in walk(0, mount):
    total += 1
    if not wanted or any(w in path for w in wanted):
        print(path)
print("# version %d, flags %d, files %d" % (version, flags, total), file=sys.stderr)
