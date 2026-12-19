#!/usr/bin/env python3
"""Make a pkg server's package list, and the key that signs it.

  pkg-repo.py keygen KEYFILE       make a signing key: KEYFILE gets the secret (keep it
                                   safe and private), the public key is printed
  pkg-repo.py pubkey KEYFILE       print KEYFILE's public key
  pkg-repo.py index [-d DATE] DIR [KEYFILE]
                                   write DIR/index, listing the newest version of each
                                   *.pkg under DIR, and DIR/index.sig signing it with
                                   KEYFILE

A list names only the newest version of each package, as pkg uses only that one, so the
list grows with the number of packages and not with every version. Older packages can
stay on the server, unlisted. The list is dated now, or DATE (seconds since 1970): pkg
0.7 and later refuse a list older than the one they have from the same address.

KEYFILE may also be a .env file holding the key's line as PKG_KEY=ed25519-secret ...
(this repository's .env is ignored by git). While keys are being changed, the .env's
PKG_OLD_KEY signs the list too (docs/publishing.md).

Then copy DIR to the server as it is (docs/publishing.md). The public key is what pkg
must trust: built in for the default server (src/defaults.h), or a "key" line in
/etc/pkg.conf.
"""
import gzip, hashlib, os, re, sys, tarfile, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ed25519  # noqa: E402

PREFIX = 'ed25519-secret '


def die(msg):
    sys.exit('pkg-repo: %s' % msg)


def read_keys(path):
    """The keys in a key file, or in a .env: PKG_KEY, then PKG_OLD_KEY if it has one (while
    keys are being changed, lists are signed with both)"""
    try:
        text = open(path).read().strip()
    except OSError as e:
        die('can\'t read %s: %s' % (path, e.strerror))
    env = {}
    for line in text.splitlines():
        name, eq, value = line.partition('=')
        if eq:
            env[name.strip()] = value.strip().strip('"\'')
    texts = [env[n] for n in ('PKG_KEY', 'PKG_OLD_KEY') if n in env] if 'PKG_KEY' in env \
        else [text]
    for t in texts:   # (never say what's in the file: it's a secret)
        if not t.startswith(PREFIX) or len(t) != len(PREFIX) + 64:
            die('%s isn\'t a key made by pkg-repo.py keygen' % path)
    return [bytes.fromhex(t[len(PREFIX):]) for t in texts]


def read_key(path):
    return read_keys(path)[0]


def keygen(path):
    seed = os.urandom(32)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'w') as f:
        f.write(PREFIX + seed.hex() + '\n')
    print(ed25519.public_key(seed).hex())


def package_meta(path):
    with gzip.open(path) as z, tarfile.open(fileobj=z, mode='r|') as tar:
        first = tar.next()
        if first is None or first.name != '+PKG' or not first.isfile():
            die('%s doesn\'t start with +PKG: not a package' % path)
        text = tar.extractfile(first).read().decode('ascii')
    meta = dict(line.partition(' ')[::2] for line in text.splitlines()
                if line and not line.startswith('#'))
    for key in ('name', 'version', 'summary'):
        if key not in meta:
            die('%s: +PKG has no %s' % (path, key))
    return meta


def entry(full, rel):
    """The list's line for the package FULL, which the server has at REL"""
    data = open(full, 'rb').read()
    m = package_meta(full)
    if '\t' in rel or '\t' in m['summary']:
        die('%s: no tabs allowed' % rel)
    return '\t'.join((m['name'], m['version'], str(len(data)),
                      hashlib.sha256(data).hexdigest(), rel, m['summary']))


def vercmp(a, b):
    """Compares versions as pkg does (Debian's order: vercmp in pkg/src/util.c)"""
    def order(c):
        if c == '~':
            return -1
        if c == '' or c.isdigit():
            return 0
        if c.isalpha():
            return ord(c)
        return ord(c) + 256

    while a or b:
        na, nb = re.match(r'\D*', a).group(), re.match(r'\D*', b).group()
        for i in range(max(len(na), len(nb))):
            ca, cb = order(na[i:i + 1]), order(nb[i:i + 1])
            if ca != cb:
                return -1 if ca < cb else 1
        a, b = a[len(na):], b[len(nb):]
        da, db = re.match(r'\d*', a).group(), re.match(r'\d*', b).group()
        if int(da or 0) != int(db or 0):
            return -1 if int(da or 0) < int(db or 0) else 1
        a, b = a[len(da):], b[len(db):]
    return 0


def newest(entries):
    """ENTRIES, a list's lines, less those of a package's older versions"""
    best = {}
    for i, line in enumerate(entries):
        name, version = line.split('\t')[:2]
        if name not in best or vercmp(version, best[name][0]) > 0:
            best[name] = (version, i)
    keep = {i for version, i in best.values()}
    return [line for i, line in enumerate(entries) if i in keep]


def list_date(text):
    """The date of a package list (bytes): 0 if it has none, as lists made for pkg 0.6
    and older don't"""
    for line in text.decode('ascii', 'replace').splitlines():
        m = re.match(r'# date ([0-9]+)$', line)
        if m:
            return int(m.group(1))
    return 0


def index(top, keyfile, date=None, after=0):
    """Write TOP/index, listing the newest version of each *.pkg under TOP, and
    TOP/index.sig, signing it with KEYFILE's keys (or none). The list is dated DATE, or
    now; later than AFTER either way, the date of the list it replaces, so that a clock
    that's behind doesn't make a list pkg would refuse as older."""
    seeds = read_keys(keyfile) if keyfile else []
    entries = []
    for dirpath, dirs, files in os.walk(top):
        dirs.sort()
        for name in sorted(files):
            if name.endswith('.pkg'):
                full = os.path.join(dirpath, name)
                entries.append(entry(full, os.path.relpath(full, top)))
    entries = newest(entries)
    date = max(int(time.time()) if date is None else date, after + 1)
    # The date is a comment line, which pkg 0.6 and older skip: the format is still 1.
    lines = ['aux-pkg-index 1', '# date %d' % date] + entries
    text = ('\n'.join(lines) + '\n').encode('ascii')
    with open(os.path.join(top, 'index'), 'wb') as f:
        f.write(text)
    sig_path = os.path.join(top, 'index.sig')
    if seeds:
        with open(sig_path, 'w') as f:
            for seed in seeds:
                f.write('ed25519\t%s\t%s\n' % (ed25519.public_key(seed).hex(),
                                               ed25519.sign(seed, text).hex()))
    elif os.path.exists(sig_path):
        os.remove(sig_path)
    print('%s: %d packages, %s' % (os.path.join(top, 'index'), len(entries),
                                   'signed by %d keys' % len(seeds) if len(seeds) > 1
                                   else 'signed' if seeds else 'unsigned'))


def main():
    a = sys.argv[1:]
    if a[:1] == ['keygen'] and len(a) == 2:
        keygen(a[1])
    elif a[:1] == ['pubkey'] and len(a) == 2:
        print(ed25519.public_key(read_key(a[1])).hex())
    elif a[:1] == ['index'] and a[1:2] == ['-d'] and len(a) in (4, 5):
        if not a[2].isdigit():
            die('-d takes a date as seconds since 1970')
        index(a[3], a[4] if len(a) == 5 else None, int(a[2]))
    elif a[:1] == ['index'] and len(a) in (2, 3) and a[1] != '-d':
        index(a[1], a[2] if len(a) == 3 else None)
    else:
        sys.exit(__doc__.strip().split('\n\n')[1])


if __name__ == '__main__':
    main()
