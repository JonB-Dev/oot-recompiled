"""Carry a layout 1 save state into layout 2, so a newer build can load it whole.

Layout 1 (before the true save states plan's phase 222) stamped a state with the program file that
wrote it, so every new build refused every older state. Layout 2 carries the patch layout instead
(src/game/patch_layout.h), and the program carries a state of another layout across by it. This
gives a layout 1 state the layout of the build that wrote it: given that build's patches.elf, built
from its commit, the build is the one whose patch code matches the state's own copy byte for byte.

    python tools/savestate_upgrade.py <patches.elf>... -- <state>...            say which build wrote each
    python tools/savestate_upgrade.py --write <patches.elf>... -- <state>...    and rewrite it as layout 2
    python tools/savestate_upgrade.py --selftest

A rewritten state keeps its original beside it as <name>.layout1. A state no build matches, or a file
that is not a layout 1 state, is left alone and said. Build time and maintenance only; never shipped.
"""

import importlib.util
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True   # no __pycache__ left in tools/
HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("patch_layout", os.path.join(HERE, "patch_layout.py"))
patch_layout = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(patch_layout)

MAGIC = b"OoTRSTA1"
V1 = struct.Struct("<8sIIQIIQIIIIIIQIIQQ")      # src/game/savestate_file.cpp, layout 1
V2 = struct.Struct("<8sIIQIIQIIIIIIQIIQQII")    # layout 2: compat where layout 1 kept a reserved word
COMPAT = 1                                      # src/game/savestate_file.h, file::COMPAT
PLACE_SIZE = 16
KINDS = {"Code": 0, "Constant": 1, "Data": 2}
CODE_SECTIONS = patch_layout.CODE_SECTIONS | patch_layout.CONSTANT_SECTIONS
assert V1.size == 0x60 and V2.size == 0x68


def build(elf):
    """A build's layout blob, as patch_layout::serialize writes it, its code room's image, and the
    words of that image a relocation rewrites: the recompiler fixes those up again as it writes the
    image the program embeds, so only the others are the build's own."""
    syms, bounds = patch_layout.layout(elf)
    blob = b"PLAY" + struct.pack("<I", 1) + struct.pack("<4I", *bounds) + struct.pack("<I", len(syms))
    for value, size, kind, name, code in syms:
        blob += struct.pack("<BQIIQ", KINDS[kind], patch_layout.fnv1a(name.encode("utf-8")), value, size, code)
    secs = patch_layout.sections(elf)
    image = bytearray(bounds[1] - bounds[0])
    for name, s in secs:
        if name in CODE_SECTIONS and s[5]:
            at = s[3] - bounds[0]
            image[at:at + s[5]] = elf[s[4]:s[4] + s[5]]
    relocated = {address - bounds[0] for address in patch_layout.relocated_words(elf, secs)}
    return blob, (bytes(image), relocated)


def as_memory(image):
    """An image as the runtime keeps it: every word's bytes reversed."""
    padded = image + b"\0" * (-len(image) % 4)
    return b"".join(padded[i:i + 4][::-1] for i in range(0, len(padded), 4))


def read_v1(data):
    if len(data) < V1.size + 4 or data[:8] != MAGIC:
        return None, "not a state file"
    header = V1.unpack_from(data, 0)
    if header[1] != 1 or header[2] != V1.size:
        return None, "not a layout 1 state"
    if zlib.crc32(data[:-4]) != struct.unpack_from("<I", data, len(data) - 4)[0]:
        return None, "damaged"
    return header, ""


def code_room(data, header):
    """The state's copy of patch memory from its start, as many bytes as `size` asks for."""
    low_size, thread_count, context_size = header[8], header[11], header[12]
    places_end = V1.size + thread_count * PLACE_SIZE
    body = zlib.decompress(data[places_end:len(data) - 4])
    high = thread_count * context_size + low_size
    return body[high:]


def upgrade(data, header, blob):
    thread_count = header[11]
    places_end = V1.size + thread_count * PLACE_SIZE
    fields = list(header)
    fields[1] = 2              # layout version
    fields[2] = V2.size        # header size
    fields[15] = COMPAT        # where layout 1 kept reserved1
    out = V2.pack(*fields, len(blob), 0) + data[V1.size:places_end] + blob + data[places_end:len(data) - 4]
    return out + struct.pack("<I", zlib.crc32(out))


def same_code(high, image, relocated):
    memory = as_memory(image)
    if len(high) < len(memory):
        return False
    return all(at in relocated or high[at:at + 4] == memory[at:at + 4] for at in range(0, len(memory), 4))


def which_build(data, header, builds):
    high = code_room(data, header)
    for label, (blob, (image, relocated)) in builds.items():
        if same_code(high, image, relocated):
            return label, blob
    return None, None


def main(argv):
    if argv[1:] == ["--selftest"]:
        return selftest()
    write = "--write" in argv
    args = [a for a in argv[1:] if a != "--write"]
    if "--" not in args:
        print(__doc__)
        return 2
    split = args.index("--")
    elves, states = args[:split], args[split + 1:]
    builds = {elf: build(open(elf, "rb").read()) for elf in elves}
    status = 0
    for path in states:
        data = open(path, "rb").read()
        header, why = read_v1(data)
        if header is None:
            print("SKIPPED %s: %s" % (path, why))
            continue
        label, blob = which_build(data, header, builds)
        if label is None:
            print("NO BUILD %s: none of the given builds wrote it" % path)
            status = 1
            continue
        if write:
            os.replace(path, path + ".layout1")
            open(path, "wb").write(upgrade(data, header, blob))
            print("UPGRADED %s (written by %s)" % (path, label))
        else:
            print("MATCHED %s (written by %s)" % (path, label))
    return status


def selftest():
    failures = []

    def expect(ok, what):
        if not ok:
            failures.append(what)

    # A synthetic layout 1 state: two threads, small memory, a code room the build's image matches.
    image = bytes(range(64))
    blob = b"PLAY-synthetic"
    threads, context_size, low_size = 2, 8, 16
    body = b"\x11" * (threads * context_size) + b"\x22" * low_size + as_memory(image) + b"\x33" * 32
    deflated = zlib.compress(body)
    header = V1.pack(MAGIC, 1, V1.size, 1234, 0xABCDEF01, 0x13572468, 0x9C427099CC30D135, 0x80000000, low_size,
                     0x80801000, len(body) - threads * context_size - low_size, threads, context_size, 99,
                     0x80400000, 0, len(deflated), len(body))
    places = b"\x44" * (threads * PLACE_SIZE)
    data = header + places + deflated
    data += struct.pack("<I", zlib.crc32(data))

    parsed, why = read_v1(data)
    expect(parsed is not None, "a layout 1 state was not read: " + why)
    expect(which_build(data, parsed, {"build": (blob, (image, set()))})[0] == "build", "the build that wrote it was not found")
    other = bytes([image[0] ^ 1]) + image[1:]
    expect(which_build(data, parsed, {"other": (blob, (other, set()))})[0] is None, "another build was taken for it")

    out = upgrade(data, parsed, blob)
    v2 = V2.unpack_from(out, 0)
    expect(v2[0] == MAGIC and v2[1] == 2 and v2[2] == V2.size and v2[15] == COMPAT, "the header is not layout 2")
    expect(v2[3:15] == parsed[3:15] and v2[16:18] == parsed[16:18], "the header's other fields changed")
    expect(v2[18] == len(blob), "the layout's size is wrong")
    places_end = V2.size + threads * PLACE_SIZE
    expect(out[V2.size:places_end] == places, "the thread table changed")
    expect(out[places_end:places_end + len(blob)] == blob, "the layout is not after the thread table")
    expect(out[places_end + len(blob):-4] == deflated, "the body changed")
    expect(zlib.crc32(out[:-4]) == struct.unpack_from("<I", out, len(out) - 4)[0], "the CRC is wrong")
    expect(read_v1(out)[0] is None, "a layout 2 state was read as layout 1")

    damaged = bytearray(data)
    damaged[len(damaged) // 2] ^= 0x55
    expect(read_v1(bytes(damaged))[0] is None, "a damaged state was read")

    for what in failures:
        print("SAVESTATE_UPGRADE_SELFTEST_FAILED: " + what)
    if not failures:
        print("SAVESTATE_UPGRADE_SELFTEST_OK")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
