#!/usr/bin/env python3
"""Write the test vectors test/unit.c checks: hashes from hashlib, signatures from
tools/ed25519.py, gzip files from zlib.

  gen-unit.py OUT.h
"""
import hashlib, os, random, sys, zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import ed25519  # noqa: E402


def carray(name, data):
    lines = ['static const unsigned char %s[%d] = {' % (name, max(len(data), 1))]
    for i in range(0, len(data), 16):
        lines.append('\t' + ', '.join('0x%02x' % b for b in data[i:i + 16]) + ',')
    if not data:
        lines.append('\t0')
    lines.append('};')
    return '\n'.join(lines)


def gzip(data, level, strategy=zlib.Z_DEFAULT_STRATEGY, name=None, body=None):
    if body is None:
        z = zlib.compressobj(level, zlib.DEFLATED, -15, 9, strategy)
        body = z.compress(data) + z.flush()
    flags = 8 if name else 0
    head = bytes([0x1f, 0x8b, 8, flags, 0, 0, 0, 0, 0, 3]) + (name + b'\0' if name else b'')
    tail = zlib.crc32(data).to_bytes(4, 'little') + (len(data) & 0xffffffff).to_bytes(4,
                                                                                      'little')
    return head + body + tail


LBASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99,
         115, 131, 163, 195, 227, 258]
LEXT = [0] * 8 + [1] * 4 + [2] * 4 + [3] * 4 + [4] * 4 + [5] * 4 + [0]
DBASE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
         1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577]
DEXT = [0, 0] + [i // 2 for i in range(28)]


def deflate(items):
    """A deflate stream of one block, with the fixed codes, of literals (numbers) and
    matches (length, distance), and what it expands to. Literal 286 is a code that means
    nothing. zlib never makes a match from more
    than 32506 back, and picks its own; this takes any."""
    bits, data = [1, 1, 0], bytearray()

    def put(value, n):              # numbers go from the bottom bit
        bits.extend(value >> i & 1 for i in range(n))

    def code(value, n):             # Huffman codes from the top
        bits.extend(value >> i & 1 for i in reversed(range(n)))

    def symbol(s):
        if s < 144:
            code(0x30 + s, 8)
        elif s < 256:
            code(0x190 + s - 144, 9)
        elif s < 280:
            code(s - 256, 7)
        else:
            code(0xc0 + s - 280, 8)
    for item in items:
        if isinstance(item, int):
            symbol(item)
            data.append(item & 255)
            continue
        length, dist = item
        s = max(i for i in range(29) if LBASE[i] <= length)
        symbol(257 + s)
        put(length - LBASE[s], LEXT[s])
        s = max(i for i in range(30) if DBASE[i] <= dist)
        code(s, 5)
        put(dist - DBASE[s], DEXT[s])
        for _ in range(length):
            data.append(data[-dist] if dist <= len(data) else 0)
    symbol(256)
    bits += [0] * (-len(bits) % 8)
    return (bytes(sum(b << i for i, b in enumerate(bits[n:n + 8]))
                  for n in range(0, len(bits), 8)), bytes(data))


def main():
    rng = random.Random(1)
    out = ['/* written by test/gen-unit.py */']

    msgs = [bytes(rng.randrange(256) for _ in range(n))
            for n in (0, 3, 55, 56, 63, 64, 65, 111, 112, 127, 128, 129, 1000)]
    for i, m in enumerate(msgs):
        out.append(carray('shamsg%d' % i, m))
    out.append('static const unsigned char *const shamsg[] = { %s };' % ', '.join(
        'shamsg%d' % i for i in range(len(msgs))))
    out.append('static const struct { int len; const char *sha256, *sha512; } shas[] = {')
    for m in msgs:
        out.append('\t{ %d, "%s", "%s" },' % (len(m), hashlib.sha256(m).hexdigest(),
                                                hashlib.sha512(m).hexdigest()))
    out.append('};')

    # signatures: good ones, then each spoiled one way
    sigs = []
    for i, n in enumerate((0, 1, 77, 300)):
        seed = bytes(rng.randrange(256) for _ in range(32))
        msg = bytes(rng.randrange(256) for _ in range(n))
        pub = ed25519.public_key(seed)
        sig = ed25519.sign(seed, msg)
        sigs.append((pub, msg, sig, 1))
    pub, msg, sig, _ = sigs[2]
    bad_r = bytes([sig[0] ^ 1]) + sig[1:]
    bad_s = sig[:32] + bytes([sig[32] ^ 1]) + sig[33:]
    big_s = sig[:32] + (int.from_bytes(sig[32:], 'little') + ed25519.L).to_bytes(32, 'little')
    bad_msg = bytes([msg[0] ^ 0x80]) + msg[1:]
    other_pub = sigs[1][0]
    sigs += [(pub, msg, bad_r, 0), (pub, msg, bad_s, 0), (pub, msg, big_s, 0),
             (pub, bad_msg, sig, 0), (other_pub, msg, sig, 0)]
    assert [ed25519.verify(p, m, s) for p, m, s, _ in sigs] == [bool(g) for *_, g in sigs]
    for i, (p, m, s, good) in enumerate(sigs):
        out.append(carray('sig%d_pk' % i, p))
        out.append(carray('sig%d_msg' % i, m))
        out.append(carray('sig%d_sig' % i, s))
    out.append('static const struct { const unsigned char *pk, *msg, *sig; int n, good; } '
               'sigs[] = {')
    for i, (p, m, s, good) in enumerate(sigs):
        out.append('\t{ sig%d_pk, sig%d_msg, sig%d_sig, %d, %d },' % (i, i, i, len(m), good))
    out.append('};')

    # gzip files: text-like data, incompressible data, long runs, and more than one
    # window (32KB) so back references cross the ring's wrap
    words = [bytes(rng.choice(b'abcdefghijklmnopqrstuvwxyz') for _ in range(rng.randrange(
        2, 10))) for _ in range(300)]
    text = b' '.join(rng.choice(words) for _ in range(40000))[:200000]
    noise = bytes(rng.randrange(256) for _ in range(40000))
    runs = b''.join(bytes([rng.randrange(4)]) * rng.randrange(1, 600) for _ in range(500))
    cases = [(b'', 6, zlib.Z_DEFAULT_STRATEGY, None), (b'hello, world\n', 9,
             zlib.Z_DEFAULT_STRATEGY, b'hello.txt'), (text, 9, zlib.Z_DEFAULT_STRATEGY, None),
             (text, 1, zlib.Z_DEFAULT_STRATEGY, None), (text, 6, zlib.Z_FIXED, None),
             (text[:70000], 0, zlib.Z_DEFAULT_STRATEGY, None),
             (noise, 9, zlib.Z_DEFAULT_STRATEGY, None), (runs, 9, zlib.Z_RLE, None),
             (runs, 9, zlib.Z_HUFFMAN_ONLY, None)]
    damaged = bytearray(gzip(text[:5000], 9))
    damaged[-6] ^= 1
    truncated = gzip(text[:5000], 9)[:-100]
    # bytes from very common to very rare, for codes longer than the first tables' 9 bits
    rare = bytes(min(int(rng.expovariate(0.08)), 255) for _ in range(60000))
    # the same with a few matches, whose lengths' codes are then the longest there are
    repeats = b''.join(rare[i:i + 3000] + rare[i:i + rng.randrange(20, 250)]
                       for i in range(0, 60000, 3000))
    # matches from every distance that's a special case, at places all round the window
    items = [rng.randrange(256) for _ in range(600)]
    while len(items) < 6000:
        items.append((rng.choice((3, 4, 15, 16, 17, 18, 31, 32, 33, 257, 258,
                                  rng.randrange(3, 259))),
                      rng.choice((1, 2, 3, 4, 5, 500))))
        items += [rng.randrange(256) for _ in range(rng.randrange(3))]
        if len(items) > 1500:       # more than a window so far
            items.append((rng.randrange(3, 259), rng.choice((
                32768, 32767, 32766, 32765, 32760, 32500, rng.randrange(1, 32769)))))
    body, data = deflate(items)
    assert zlib.decompress(body, -15) == data
    cases += [(rare, 9, zlib.Z_HUFFMAN_ONLY, None), (rare, 9, zlib.Z_DEFAULT_STRATEGY, None),
              (repeats, 9, zlib.Z_FILTERED, None)]
    entries = []
    gzs = [gzip(*case) for case in cases] + [gzip(data, 0, body=body)]
    for i, (data, gz) in enumerate(zip([case[0] for case in cases] + [data], gzs)):
        out.append(carray('gz%d' % i, gz))
        entries.append('\t{ gz%d, %d, "%s", 1 },' % (i, len(gz),
                                                     hashlib.sha256(data).hexdigest()))
    # further back than there's anything, early on and just short of a window's worth
    short, data = deflate([65] * 100 + [(3, 101)] + [66] * 100)
    long, data2 = deflate([65] * 32000 + [(3, 32001)] + [66] * 100)
    bad, data3 = deflate([65] * 100 + [286] + [66] * 100)
    for i, gz in enumerate((bytes(damaged), truncated, gzip(data, 0, body=short),
                            gzip(data2, 0, body=long), gzip(data3, 0, body=bad)), len(gzs)):
        out.append(carray('gz%d' % i, gz))
        entries.append('\t{ gz%d, %d, "", 0 },' % (i, len(gz)))
    out.append('static const struct { const unsigned char *gz; int len; const char *sha256; '
               'int good; } gzs[] = {')
    out += entries
    out.append('};')

    with open(sys.argv[1], 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
