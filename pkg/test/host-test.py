#!/usr/bin/env python3
"""End-to-end tests of pkg on this machine. Builds packages and a signed server with
tools/, serves it over HTTP, and runs pkg against a scratch root (-r).

  host-test.py PKG

The server answers under a few prefixes, to test the ways a server or network can
behave: /plain/ (as it is), /chunked/ (chunked replies), /redirect/ (a 302 to /plain/),
/https/ (a redirect to HTTPS), /tampered/ (index changed after signing), /unsigned/ (no
index.sig), /damaged/ (packages changed after indexing). /second/ is another server, with
its own key. REQUESTS has the path of every request since it was last emptied.
"""
import gzip, hashlib, http.server, io, os, re, resource, shutil, signal, subprocess, sys
import tarfile, tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, '..', '..', 'tools')
PKG = os.path.abspath(sys.argv[1])
WORK = tempfile.mkdtemp(prefix='pkg-test.')
ROOT = os.path.join(WORK, 'root')
REPO = os.path.join(WORK, 'repo')
REPO2 = os.path.join(WORK, 'repo2')
KEY = os.path.join(WORK, 'key')
KEY2 = os.path.join(WORK, 'key2')
CONF = os.path.join(ROOT, 'etc', 'pkg.conf')
REQUESTS = []
passed = failed = 0

sys.path.insert(0, TOOLS)
import ed25519  # noqa: E402


def check(ok, what, detail=''):
    global passed, failed
    if ok:
        passed += 1
        print('ok   %s' % what)
    else:
        failed += 1
        print('FAIL %s\n%s' % (what, ''.join('     | %s\n' % l for l in str(detail)
                                                  .splitlines())))


def pkg(*args, root=True, cwd=None, split=False, answer=None):
    """pkg's exit status and output; split gives stdout and stderr apart. install,
    upgrade and remove get -y, unless answer is what's typed at their question (None for
    nothing to read) or the test gives -y or -n itself."""
    args = list(args)
    asks = any(a in ('install', 'upgrade', 'remove') for a in args)
    if asks and answer is None and '-n' not in args and '-y' not in args:
        args = ['-y'] + args
    p = subprocess.run([PKG] + (['-r', ROOT] if root else []) + args, cwd=cwd,
                       capture_output=True, text=True, input=answer or '')
    return (p.returncode, p.stdout, p.stderr) if split else (p.returncode,
                                                             p.stdout + p.stderr)


def tool(*args):
    return subprocess.run([sys.executable, '-I'] + list(args), check=True,
                          capture_output=True, text=True).stdout


def make_tree(top, meta, files):
    """files: path -> bytes (a file, mode 644), (bytes, mode), or ('link', target)"""
    os.makedirs(top)
    with open(os.path.join(top, '+PKG'), 'w') as f:
        f.write(''.join('%s %s\n' % kv for kv in meta))
    for path, what in files.items():
        full = os.path.join(top, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        if isinstance(what, tuple) and what[0] == 'link':
            os.symlink(what[1], full)
            continue
        data, mode = what if isinstance(what, tuple) else (what, 0o644)
        with open(full, 'wb') as f:
            f.write(data)
        os.chmod(full, mode)


def build(name, version, files, summary='A test package', extra=(), repo=REPO, format=1):
    top = os.path.join(WORK, 'src', os.path.basename(repo), '%s-%s' % (name, version))
    make_tree(top, [('format', format), ('name', name), ('version', version),
                    ('summary', summary)] + list(extra), files)
    os.makedirs(os.path.join(repo, 'packages'), exist_ok=True)
    return tool(os.path.join(TOOLS, 'pkg-build.py'), top,
                os.path.join(repo, 'packages')).strip()


def raw_package(path, members, notes={}):
    """A package made by hand, for the bad ones: members are (name, bytes, None for a
    directory, or a str for a link to it).
    notes has what goes in a file's header as its link's target, where pkg-build puts its
    SHA-256; the others have none, as in packages from before pkg 0.8."""
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode='w', format=tarfile.USTAR_FORMAT) as tar:
        for name, data in members:
            info = tarfile.TarInfo(name)
            if data is None:
                info.type = tarfile.DIRTYPE
                tar.addfile(info)
            elif isinstance(data, str):
                info.type = tarfile.SYMTYPE
                info.linkname = data
                tar.addfile(info)
            else:
                info.size = len(data)
                info.linkname = notes.get(name, '')
                tar.addfile(info, io.BytesIO(data))
    with open(path, 'wb') as f:
        f.write(gzip.compress(buf.getvalue()))


date = 1764900000       # each list's date: one later than the last, unless told


def index(repo=REPO, key=KEY, when=None):
    global date
    date += 1
    tool(os.path.join(TOOLS, 'pkg-repo.py'), 'index', '-d', str(when or date), repo, key)


def undated(repo=REPO, key=KEY):
    """repo's list as the tools made it before pkg 0.7: without its date, signed again"""
    text = open(os.path.join(repo, 'index'), 'rb').read()
    text = b''.join(l for l in text.splitlines(True) if not l.startswith(b'# date '))
    seed = bytes.fromhex(open(key).read().strip()[len('ed25519-secret '):])
    with open(os.path.join(repo, 'index'), 'wb') as f:
        f.write(text)
    with open(os.path.join(repo, 'index.sig'), 'w') as f:
        f.write('ed25519\t%s\t%s\n' % (ed25519.public_key(seed).hex(),
                                       ed25519.sign(seed, text).hex()))


def conf(*lines):
    with open(CONF, 'w') as f:
        f.write(''.join(l + '\n' for l in lines))


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *args):
        pass

    def send(self, code, body=b'', headers=()):
        self.send_response(code)
        for k, v in headers:
            self.send_header(k, v)
        if ('Transfer-Encoding', 'chunked') not in headers:
            self.send_header('Content-Length', str(len(body)))
        self.send_header('Connection', 'close')
        self.end_headers()
        if ('Transfer-Encoding', 'chunked') in headers:
            for i in range(0, len(body), 1000):
                part = body[i:i + 1000]
                self.wfile.write(b'%x\r\n%s\r\n' % (len(part), part))
            self.wfile.write(b'0\r\nX-Trailer: yes\r\n\r\n')
        else:
            self.wfile.write(body)

    def do_GET(self):
        REQUESTS.append(self.path)
        m = re.match(r'/(\w+)/(.*)$', self.path)
        if not m:
            return self.send(404)
        mode, rel = m.groups()
        if mode == 'redirect':
            return self.send(302, headers=[('Location', '/plain/' + rel)])
        if mode == 'https':
            return self.send(301, headers=[('Location', 'https://example.com/' + rel)])
        full = os.path.join(REPO2 if mode == 'second' else REPO, rel)
        if '..' in rel or not os.path.isfile(full):
            return self.send(404, b'not here')
        if mode == 'unsigned' and rel == 'index.sig':
            return self.send(404)
        body = open(full, 'rb').read()
        if mode == 'tampered' and rel == 'index':
            body = body.replace(b'A test package', b'A test pAckage')
        if mode == 'damaged' and rel.endswith('.pkg'):
            body = body[:-20] + bytes([body[-20] ^ 1]) + body[-19:]
        headers = [('Transfer-Encoding', 'chunked')] if mode == 'chunked' else []
        self.send(200, body, headers)


def files_under(top):
    out = []
    for dirpath, dirs, files in os.walk(top):
        out += [os.path.relpath(os.path.join(dirpath, f), top) for f in files + dirs]
    return sorted(out)


def temporaries():
    return [f for f in files_under(ROOT) if '.pkg-' in f or f.endswith('.part')]


def main():
    os.makedirs(os.path.join(ROOT, 'etc'))
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = 'http://localhost:%d' % server.server_address[1]
    url = base + '/plain/'

    pub = tool(os.path.join(TOOLS, 'pkg-repo.py'), 'keygen', KEY).strip()
    conf('# test', 'key %s' % pub)

    hello10 = build('hello', '1.0', {
        'usr/local/bin/hello': (b'#!/bin/sh\necho hello\n', 0o755),
        'usr/local/bin/hi': ('link', 'hello'),
        'usr/local/share/hello/README': b'Says hello.\n',
    }, summary='Prints a greeting', extra=[('url', 'http://example.com/hello')])
    build('macapp', '1.0', {
        'mac/bin/Fancy Term': (b'\0\1COFF', 0o755),
        'mac/bin/%Fancy Term': b'\0\5\26\7 AppleDouble',
    })
    build('clash', '1.0', {'usr/local/bin/hello': b'mine\n'})
    bad = os.path.join(WORK, 'bad')
    os.makedirs(bad)
    meta = b'format 1\nname evil\nversion 1\nsummary x\n'
    raw_package(os.path.join(bad, 'nopkg.pkg'), [('usr/x', b'x')])
    raw_package(os.path.join(bad, 'dotdot.pkg'), [('+PKG', meta), ('../etc/x', b'x')])
    raw_package(os.path.join(bad, 'future.pkg'), [('+PKG', meta.replace(b'format 1',
                                                                            b'format 5'))])
    meta2 = meta.replace(b'format 1', b'format 2')
    raw_package(os.path.join(bad, 'noshell.pkg'), [('+PKG', meta2 + b'shell /usr/x\n'),
                                                   ('usr/y', b'1')])
    raw_package(os.path.join(bad, 'relshell.pkg'), [('+PKG', meta2 + b'shell usr/y\n'),
                                                    ('usr/y', b'1')])
    meta3 = meta.replace(b'format 1', b'format 3')
    raw_package(os.path.join(bad, 'noboot.pkg'), [('+PKG', meta3 + b'boot /usr/x go\n'),
                                                  ('usr/y', b'1')])
    raw_package(os.path.join(bad, 'badboot.pkg'), [('+PKG', meta3 + b'boot /usr/y a:b\n'),
                                                   ('usr/y', b'1')])
    raw_package(os.path.join(bad, 'own.pkg'), [('+PKG', meta),
                                               ('usr/local/lib/pkg/installed/x', b'x')])
    raw_package(os.path.join(bad, 'twice.pkg'), [('+PKG', meta), ('usr/y', b'1'),
                                                 ('usr/y', b'2')])
    raw_package(os.path.join(bad, 'pkgkey.pkg'), [('+PKG', meta + b'server main\n')])
    with open(os.path.join(bad, 'text.pkg'), 'w') as f:
        f.write('not a package\n')

    # the package list
    code, out = pkg('update')
    check(code and 'no server' in out, 'update without a server says so', out)
    index()
    code, out = pkg('-s', url, 'update')
    check(code == 0 and '3 packages' in out, 'update', out)
    code, out = pkg('-s', base + '/tampered/', 'update')
    check(code and "isn't signed by a key pkg trusts" in out, 'tampered list refused', out)
    code, out = pkg('list', '-a')
    check(code == 0 and 'hello' in out and 'unsigned' not in out,
          'refused list leaves the old one', out)
    code, out = pkg('-s', base + '/unsigned/', 'update')
    check(code and "isn't signed" in out, 'unsigned list refused', out)
    code, out = pkg('--unsigned', '-s', base + '/unsigned/', 'update')
    check(code == 0 and 'unsigned' in out, 'unsigned list with --unsigned', out)
    code, out = pkg('list', '-a')
    check("wasn't signed" in out, 'unsigned list marked', out)
    pkg('-s', url, 'update')

    code, out = pkg('list', '-a')
    check(code == 0 and re.search(r'hello\s+1\.0\s+Prints a greeting', out), 'list -a', out)
    code, out = pkg('search', 'GREET')
    check(code == 0 and 'hello' in out and 'macapp' not in out, 'search', out)
    code, out = pkg('search', 'zzz')
    check(code == 1 and 'No package matches' in out, 'search without a match', out)
    code, out = pkg('info', 'hello')
    check(code == 0 and 'Prints a greeting' in out and 'on main: 1.0, ' in out, 'info',
          out)
    code, out = pkg('info', hello10)
    check(code == 0 and 'url http://example.com/hello' in out, 'info of a file', out)
    code, out = pkg('list')
    check('No packages are installed' in out, 'list with nothing installed', out)

    # install, inspect
    code, out = pkg('install', 'hello')
    check(code == 0 and 'Installed hello 1.0' in out, 'install from the server', out)
    hello = os.path.join(ROOT, 'usr/local/bin/hello')
    check(open(hello).read() == '#!/bin/sh\necho hello\n' and
          os.stat(hello).st_mode & 0o777 == 0o755, 'installed file and mode')
    check(os.readlink(os.path.join(ROOT, 'usr/local/bin/hi')) == 'hello', 'installed link')
    code, out = pkg('list')
    check(re.search(r'hello\s+1\.0', out), 'list', out)
    code, out = pkg('files', 'hello')
    check('/usr/local/bin/hi -> hello' in out and '/usr/local/share/hello/README' in out,
          'files', out)
    code, out = pkg('owner', '/usr/local/bin/hello')
    check(code == 0 and out.strip() == 'hello', 'owner', out)
    code, out = pkg('owner', '/etc/pkg.conf')
    check(code == 1 and 'No package' in out, 'owner of an unowned file', out)
    code, out = pkg('verify')
    check(code == 0, 'verify', out)
    readme = os.path.join(ROOT, 'usr/local/share/hello/README')
    with open(readme, 'w') as f:
        f.write('Says hullo.\n')
    code, out = pkg('verify', 'hello')
    check(code == 1 and 'README: changed' in out, 'verify finds a change', out)
    with open(readme, 'w') as f:
        f.write('Says hello.\n')
    code, out = pkg('install', 'hello')
    check(code == 0 and 'already installed' in out, 'install again', out)
    code, out = pkg('info', 'hello')
    check('installed' in out and '(3 files)' in out, 'info of an installed package', out)

    # files in the way
    before = files_under(ROOT)
    code, out = pkg('install', 'clash')
    check(code == 1 and 'already there, from package hello' in out,
          "won't overwrite another package's file", out)
    check(files_under(ROOT) == before and not os.path.exists(os.path.join(
        ROOT, 'usr/local/lib/pkg/installed/clash')), '...and changes nothing',
        set(files_under(ROOT)) ^ set(before))
    os.makedirs(os.path.join(ROOT, 'mac/bin'))
    with open(os.path.join(ROOT, 'mac/bin/Fancy Term'), 'w') as f:
        f.write('mine')
    before = files_under(ROOT)
    code, out = pkg('install', 'macapp')
    check(code == 1 and 'no package installed it' in out,
          "won't overwrite a file no package installed", out)
    check(files_under(ROOT) == before, '...and changes nothing',
          set(files_under(ROOT)) ^ set(before))
    os.remove(os.path.join(ROOT, 'mac/bin/Fancy Term'))
    code, out = pkg('install', 'macapp')
    check(code == 0 and os.path.exists(os.path.join(ROOT, 'mac/bin/%Fancy Term')),
          'names with spaces and %', out)

    # upgrade
    pkg('upgrade')
    build('hello', '1.1', {
        'usr/local/bin/hello': (b'#!/bin/sh\necho hello again\n', 0o755),
        'usr/local/bin/hi': ('link', 'hello'),
        'usr/local/share/hello/NEWS': b'Now says it again.\n',
    }, summary='Prints a greeting')
    index()
    pkg('-s', url, 'update')
    code, out = pkg('list', '-a')
    check(re.search(r'hello\s+1\.1\s+Prints a greeting \(1\.0 installed\)', out),
          'list -a shows upgrades', out)
    code, out = pkg('upgrade')
    check(code == 0 and 'Upgraded hello from 1.0 to 1.1' in out, 'upgrade', out)
    check('again' in open(hello).read() and not os.path.exists(readme) and
          os.path.exists(os.path.join(ROOT, 'usr/local/share/hello/NEWS')),
          'upgrade replaces, removes and adds files')
    code, out = pkg('upgrade')
    check(code == 0 and 'up to date' in out, 'upgrade with nothing to do', out)
    code, out = pkg('verify')
    check(code == 0, 'verify after upgrade', out)

    # remove
    code, out = pkg('remove', 'hello')
    check(code == 0 and 'Removed hello 1.1' in out, 'remove', out)
    check(not os.path.exists(hello) and not os.path.exists(os.path.join(
        ROOT, 'usr/local/share')), 'remove takes files and the directories it made',
        files_under(ROOT))
    code, out = pkg('remove', 'hello')
    check(code == 1 and "isn't installed" in out, 'remove what is not installed', out)

    # from a file, and bad files
    code, out = pkg('install', hello10)
    check(code == 0 and 'Installed hello 1.0' in out, 'install from a file', out)
    code, out = pkg('info', 'hello')
    check(hello10 in out, '...recording where it came from', out)
    check(open(os.path.join(ROOT, 'usr/local/lib/pkg/installed/hello')).read().startswith(
        'format 1\n'), "a record has its package's format, for older pkgs")
    pkg('remove', 'hello')

    # files' SHA-256s in their headers
    sums = lambda name: {f[1]: f[6] for f in (l.split('\t') for l in open(os.path.join(
        ROOT, 'usr/local/lib/pkg/installed', name)).read().split('\n')) if f[0] == 'f'}
    sha = lambda data: hashlib.sha256(data).hexdigest()
    with tarfile.open(hello10) as tar:
        members = tar.getmembers()
        check([m.linkname for m in members if m.isfile()] == [''] + [
              'sha256:' + sha(tar.extractfile(m).read()) for m in members[1:] if m.isfile()],
              "pkg-build puts each file's SHA-256 in its header", members)
    summed = os.path.join(WORK, 'summed.pkg')
    raw_package(summed, [('+PKG', b'format 1\nname summed\nversion 1\nsummary x\n'),
                         ('opt/none', b'none'), ('opt/junk', b'junk'), ('opt/short', b'short'),
                         ('opt/upper', b'upper'), ('opt/given', b'given')],
                {'opt/junk': 'sha256:' + 'z' * 64, 'opt/short': 'sha256:1234',
                 'opt/upper': 'sha256:' + sha(b'upper').upper(),
                 'opt/given': 'sha256:' + sha(b'other')})
    code, out = pkg('install', summed)
    got = sums('summed')
    check(code == 0 and all(got['opt/' + n] == sha(n.encode())
                            for n in ('none', 'junk', 'short', 'upper')),
          "a file's SHA-256 is worked out if its header has none, or not a proper one", got)
    code, out = pkg('verify', 'summed')
    check(got['opt/given'] == sha(b'other') and code == 1 and
          out.strip() == 'summed: /opt/given: changed',
          '...and otherwise is what the header says', out)
    pkg('remove', 'summed')

    # more files than findentry() searches one by one
    many = {'opt/many/%s/file%d' % ('abc'[i % 3], i): b'%d\n' % i for i in range(300)}
    many10 = build('many', '1.0', many)
    many11 = build('many', '1.1', dict(list(many.items())[100:] + [('opt/many/new', b'new\n')]))
    code, out = pkg('install', many10)
    check(code == 0 and sums('many') == {p: sha(d) for p, d in many.items()},
          'a package of 300 files', out)
    code, out = pkg('install', many11)
    check(code == 0 and sorted(sums('many')) == sorted(list(many)[100:] + ['opt/many/new']) and
          not os.path.exists(os.path.join(ROOT, 'opt/many/a/file0')) and
          os.path.exists(os.path.join(ROOT, 'opt/many/b/file100')),
          '...upgraded to one with 100 fewer and 1 more', out)
    code, out = pkg('verify', 'many')
    check(code == 0, '...and verified', out)
    twice = os.path.join(WORK, 'twice-late.pkg')
    raw_package(twice, [('+PKG', b'format 1\nname late\nversion 1\nsummary x\n')] +
                [('opt/late/%d' % i, b'') for i in range(40)] + [('opt/late/5', b'')])
    code, out = pkg('install', twice)
    check(code == 1 and 'opt/late/5 is in it twice' in out, '...and one with a file twice', out)
    pkg('remove', 'many')

    # directories made under a temporary name, and files made with their modes
    share = os.path.join(ROOT, 'usr/share')
    os.makedirs(share)
    modes = {'usr/share/m/a': 0o600, 'usr/share/m/b/c': 0o666, 'usr/share/m/b/d': 0o4755,
             'usr/share/m/e': 0o444, 'usr/share/plain': 0o4711, 'usr/share/open': 0o777}
    tree = build('modes', '1.0', {p: (b'x', m) for p, m in modes.items()})
    for mask in (0o022, 0o077):
        old = os.umask(mask)
        code, out = pkg('install', tree)
        os.umask(old)
        got = {p: os.stat(os.path.join(ROOT, p)).st_mode & 0o7777 for p in modes}
        check(code == 0 and got == modes and
              os.stat(os.path.join(share, 'm/b')).st_mode & 0o777 == 0o755,
              "files get the package's modes, with umask %03o" % mask, (out, got))
        code, out = pkg('verify', 'modes')
        check(code == 0 and not temporaries(), '...and are where they should be',
              (out, temporaries()))
        pkg('remove', 'modes')
    check(files_under(share) == [], '...and go again', files_under(share))
    os.remove(tree)

    head = [('+PKG', b'format 1\nname late\nversion 1\nsummary x\n')]
    outside = os.path.join(WORK, 'outside')
    os.mkdir(outside)
    os.symlink('nowhere', os.path.join(share, 'dangling'))
    for what, members, expect in (
            ("a file in a directory's place", [('usr/share/n/f', b'1'), ('usr/share/n/f/g', b'2')],
             'Not a directory'),
            ("a file through a link, in a new directory",
             [('usr/share/n/l', outside), ('usr/share/n/l/g', b'2')], 'Not a directory'),
            ("a file through a link, in one that's there",
             [('usr/share/l', outside), ('usr/share/l/g', b'2')], 'Not a directory'),
            ("a directory in a file's place", [('usr/share/n/f', b'1'), ('usr/share/n/f', None)],
             'in it twice'),
            ('a directory where a link goes nowhere', [('usr/share/dangling/f', b'1')],
             'File exists')):
        path = os.path.join(WORK, 'late.pkg')
        raw_package(path, head + [('usr/share/first', b'1')] + members)
        before = files_under(ROOT)
        code, out = pkg('install', path)
        check(code == 1 and expect in out and files_under(ROOT) == before and
              os.listdir(outside) == [], 'refused, leaving nothing: ' + what,
              (out, set(files_under(ROOT)) ^ set(before)))
    os.remove(os.path.join(share, 'dangling'))
    raw_package(path, head + [('usr/share/first', b'1'), ('usr/share/n/m/f', b'2')])
    data = bytearray(open(path, 'rb').read())
    data[-6] ^= 1
    with open(path + '.bad.pkg', 'wb') as f:
        f.write(data)
    before = files_under(ROOT)
    code, out = pkg('install', path + '.bad.pkg')
    check(code == 1 and 'damaged' in out and files_under(ROOT) == before,
          'a damaged package leaves nothing', (out, set(files_under(ROOT)) ^ set(before)))

    # killed partway, by the limit on a file's size: its temporaries are left, but nothing
    # that's in the way of installing it again
    raw_package(path, head + [('usr/share/first', b'1'), ('usr/share/n/m/f', b'2'),
                              ('usr/share/n/m/z', os.urandom(300000))])
    p = subprocess.run([PKG, '-r', ROOT, '-y', 'install', path], capture_output=True,
                       preexec_fn=lambda: (signal.signal(signal.SIGXFSZ, signal.SIG_DFL),
                                           resource.setrlimit(resource.RLIMIT_FSIZE,
                                                              (100000, 100000))))
    left = temporaries()
    check(p.returncode == -signal.SIGXFSZ and left and
          not os.path.exists(os.path.join(share, 'n')) and
          not os.path.exists(os.path.join(share, 'first')),
          'killed partway, pkg has put nothing in place', (p, left))
    code, out = pkg('install', path)
    check(code == 0 and os.path.getsize(os.path.join(share, 'n/m/z')) == 300000,
          '...and the package can be installed', out)
    pkg('remove', 'late')
    for f in os.listdir(share):
        if f.startswith('.pkg-'):
            f = os.path.join(share, f)
            shutil.rmtree(f) if os.path.isdir(f) else os.remove(f)
    check(files_under(share) == [], '...and removed', files_under(share))
    shutil.rmtree(os.path.join(ROOT, 'usr/share'))
    os.remove(many10)
    os.remove(many11)

    for name, expect in (('nopkg', "doesn't start with +PKG"),
                         ('dotdot', "isn't allowed"),
                         ('future', 'newer pkg'),
                         ('own', "pkg's own directory"),
                         ('twice', 'in it twice'),
                         ('pkgkey', "pkg's own"),
                         ('noshell', "shell /usr/x isn't a file in it"),
                         ('relshell', "isn't a path from /"),
                         ('noboot', "program /usr/x isn't a file in it"),
                         ('badboot', "isn't a command from /"),
                         ('text', 'not a gzip file')):
        before = files_under(ROOT)
        code, out = pkg('install', os.path.join(bad, name + '.pkg'))
        check(code == 1 and expect in out and files_under(ROOT) == before,
              'bad package refused: %s' % name, out)

    # shells
    local = os.path.join(WORK, 'local')
    for what, fmt, files, expect in (
            ('format 1', 1, {'usr/local/bin/ksh2': b'x'}, 'need format 2'),
            ('not in the package', 2, {'usr/local/bin/other': b'x'}, 'of a file in the package')):
        try:
            build('ksh2', '0', files, repo=local, format=fmt,
                  extra=[('shell', '/usr/local/bin/ksh2')])
            out = 'built'
        except subprocess.CalledProcessError as e:
            out = e.stderr
        check(expect in out, 'pkg-build refuses a shell line: %s' % what, out)
        shutil.rmtree(os.path.join(WORK, 'src', 'local', 'ksh2-0'))
    shells = os.path.join(ROOT, 'etc', 'shells')
    stock = '# List of known shells\n/bin/sh\n/bin/csh\n/bin/ksh'    # no newline at the end
    with open(shells, 'w') as f:
        f.write(stock)
    os.chmod(shells, 0o640)
    passwd = os.path.join(ROOT, 'etc', 'passwd')

    def users(shell):
        with open(passwd, 'w') as f:
            f.write('root::0:0::/:/bin/sh\njeff::100:100:Jeff:/users/jeff:%s\n' % shell)

    users('/bin/sh')
    ksh21 = build('ksh2', '1', {'usr/local/bin/ksh2': (b'x', 0o755)}, repo=local, format=2,
                  extra=[('shell', '/usr/local/bin/ksh2')])
    code, out = pkg('install', ksh21)
    check(code == 0 and 'Added /usr/local/bin/ksh2 to /etc/shells' in out,
          'install adds its shell to /etc/shells', out)
    check(open(shells).read() == stock + '\n/usr/local/bin/ksh2\n' and
          os.stat(shells).st_mode & 0o777 == 0o640, "...keeping the file's lines and mode",
          open(shells).read())
    check(open(os.path.join(ROOT, 'usr/local/lib/pkg/installed/ksh2')).read().startswith(
        'format 2\n'), "...and the record has the package's format")
    code, out = pkg('info', 'ksh2')
    check('shell /usr/local/bin/ksh2' in out, 'info shows the shell', out)
    code, out = pkg('verify', 'ksh2')
    check(code == 0, 'verify', out)
    with open(shells, 'w') as f:
        f.write(stock + '\n')
    code, out = pkg('verify', 'ksh2')
    check(code == 1 and 'ksh2: /usr/local/bin/ksh2: not in /etc/shells' in out,
          'verify finds the shell missing from /etc/shells', out)
    with open(shells, 'a') as f:
        f.write('/usr/local/bin/ksh2\n')
    users('/usr/local/bin/ksh2')
    before = files_under(ROOT)
    code, out = pkg('remove', 'ksh2')
    check(code == 1 and '/usr/local/bin/ksh2 is the login shell of jeff' in out and
          files_under(ROOT) == before, "remove refused while it's someone's login shell", out)
    ksh22 = build('ksh2', '2', {'usr/local/bin/ksh3': (b'x', 0o755)}, repo=local, format=2,
                  extra=[('shell', '/usr/local/bin/ksh3')])
    code, out = pkg('install', ksh22)
    check(code == 1 and 'login shell of jeff' in out and files_under(ROOT) == before,
          '...and so is an upgrade that drops it', out)
    users('/bin/sh')
    code, out = pkg('install', ksh22)
    check(code == 0 and 'Took /usr/local/bin/ksh2 out of /etc/shells' in out and
          'Added /usr/local/bin/ksh3' in out, 'an upgrade changes its shells', out)
    code, out = pkg('remove', 'ksh2')
    check(code == 0 and 'Took /usr/local/bin/ksh3 out of /etc/shells' in out and
          open(shells).read() == stock + '\n', 'remove takes its shell out', out)
    os.remove(shells)
    code, out = pkg('install', ksh21)
    check(code == 0 and "can't add /usr/local/bin/ksh2 to /etc/shells" in out,
          'no /etc/shells: installs, and says so', out)
    pkg('remove', 'ksh2')
    os.remove(passwd)

    # boot commands
    for what, fmt, files, boot, expect in (
            ('format 2', 2, {'usr/local/bin/netd': b'x'}, '/usr/local/bin/netd',
             'need format 3'),
            ('not in the package', 3, {'usr/local/bin/other': b'x'}, '/usr/local/bin/netd',
             'a program in the package'),
            ('a colon', 3, {'usr/local/bin/netd': b'x'}, '/usr/local/bin/netd a:b',
             'a program in the package')):
        try:
            build('netd', '0', files, repo=local, format=fmt, extra=[('boot', boot)])
            out = 'built'
        except subprocess.CalledProcessError as e:
            out = e.stderr
        check(expect in out, 'pkg-build refuses a boot line: %s' % what, out)
        shutil.rmtree(os.path.join(WORK, 'src', 'local', 'netd-0'))
    inittab = os.path.join(ROOT, 'etc', 'inittab')
    rc = 'rc::wait:/etc/rc 1>/dev/syscon 2>&1\t#System initialization - runcom\n'
    head = 'is:2:initdefault:\n' + rc
    tail = 'net9:2:off:/etc/inetd\nco::respawn:/etc/loginrc'    # no newline at the end
    with open(inittab, 'w') as f:
        f.write(head + tail)
    os.chmod(inittab, 0o640)

    def bootline(n, cmd, name, action='wait'):
        return 'pk%02d:2:%s:%s </dev/syscon >/dev/syscon 2>&1\t# pkg %s\n' % (n, action, cmd,
                                                                             name)

    netd1 = build('netd', '1', {'usr/local/bin/netd': (b'x', 0o755)}, repo=local, format=3,
                  extra=[('boot', '/usr/local/bin/netd boot')])
    code, out = pkg('install', netd1)
    check(code == 0 and 'Added /usr/local/bin/netd boot to /etc/inittab' in out,
          'install adds its boot command to /etc/inittab', out)
    netd_line = bootline(0, '/usr/local/bin/netd boot', 'netd')
    check(open(inittab).read() == head + netd_line + tail + '\n' and
          os.stat(inittab).st_mode & 0o777 == 0o640,
          "...after /etc/rc's line, keeping the file's lines and mode", open(inittab).read())
    check(open(os.path.join(ROOT, 'usr/local/lib/pkg/installed/netd')).read().startswith(
        'format 3\n'), "...and the record has the package's format")
    code, out = pkg('verify', 'netd')
    check(code == 0, 'verify', out)
    timed = build('timed', '1', {'usr/local/bin/timed': (b'x', 0o755)}, repo=local, format=3,
                  extra=[('boot', '/usr/local/bin/timed')])
    code, out = pkg('install', timed)
    timed_line = bootline(1, '/usr/local/bin/timed', 'timed')
    check(code == 0 and open(inittab).read() == head + netd_line + timed_line + tail + '\n',
          "a second package's line goes after the first, with the next id",
          open(inittab).read())
    with open(inittab, 'w') as f:
        f.write(head + timed_line + tail + '\n')
    code, out = pkg('verify', 'netd')
    check(code == 1 and 'netd: /usr/local/bin/netd boot: not in /etc/inittab' in out,
          'verify finds the boot command missing from /etc/inittab', out)
    with open(inittab, 'w') as f:
        f.write(head + bootline(0, '/usr/local/bin/netd boot', 'netd', 'off') + timed_line +
                tail + '\n')
    code, out = pkg('verify', 'netd')
    check(code == 0, "a line turned off is still the package's", out)
    netd2 = build('netd', '2', {'usr/local/bin/netd': (b'y', 0o755)}, repo=local, format=3,
                  extra=[('boot', '/usr/local/bin/netd start')])
    code, out = pkg('install', netd2)
    check(code == 0 and 'Took /usr/local/bin/netd boot out of /etc/inittab' in out and
          'Added /usr/local/bin/netd start' in out and open(inittab).read() == head +
          timed_line + bootline(0, '/usr/local/bin/netd start', 'netd') + tail + '\n',
          'an upgrade changes its boot commands, reusing the free id', out + open(inittab).read())
    code, out = pkg('remove', 'netd')
    check(code == 0 and 'Took /usr/local/bin/netd start out of /etc/inittab' in out,
          'remove takes its boot command out', out)
    pkg('remove', 'timed')
    check(open(inittab).read() == head + tail + '\n', '...leaving the rest as it was',
          open(inittab).read())
    os.remove(inittab)
    code, out = pkg('install', netd1)
    check(code == 0 and "can't add /usr/local/bin/netd boot to /etc/inittab" in out,
          'no /etc/inittab: installs, and says so', out)
    pkg('remove', 'netd')

    # the network misbehaving
    pkg('-s', base + '/damaged/', 'update')
    code, out = pkg('install', 'hello')
    check(code == 1 and "doesn't match the package list" in out and not temporaries(),
          'damaged download refused', out)
    code, out = pkg('-s', base + '/redirect/', 'update')
    check(code == 0, 'update through a redirect', out)
    code, out = pkg('install', 'hello')
    check(code == 0, 'install through a redirect', out)
    pkg('remove', 'hello')
    code, out = pkg('-s', base + '/https/', 'update')
    check(code == 1 and "HTTPS, which pkg can't use" in out, 'redirect to HTTPS refused', out)
    code, out = pkg('-s', base + '/chunked/', 'update')
    check(code == 0, 'update with chunked replies', out)
    code, out = pkg('install', 'hello')
    check(code == 0, 'install with chunked replies', out)
    code, out = pkg('-s', 'http://0x7F.0x00.0x00.0x01:%d/plain/' % server.server_address[1],
                    'update')
    check(code == 0, 'address in hex, as A/UX\'s /etc/hosts writes them', out)
    code, out = pkg('-s', 'http://localhost:1/', 'update')
    check(code == 1 and "can't connect" in out, 'server not there', out)
    code, out = pkg('-s', 'http://no-such-host.invalid/', 'update')
    check(code == 1 and ('no host' in out or "can't look up" in out), 'no such host', out)
    code, out = pkg('-s', 'https://example.com/', 'update')
    check(code == 2 and "can't use HTTPS" in out, 'https:// refused', out)

    # the lock
    lock = os.path.join(ROOT, 'usr/local/lib/pkg/lock')
    with open(lock, 'w') as f:
        f.write('%d\n' % os.getpid())
    code, out = pkg('remove', 'hello')
    check(code == 1 and 'another pkg is running' in out, 'lock held', out)
    with open(lock, 'w') as f:
        f.write('999999\n')
    code, out = pkg('remove', 'hello')
    check(code == 0 and not os.path.exists(lock), 'stale lock', out)

    # several servers
    pub2 = tool(os.path.join(TOOLS, 'pkg-repo.py'), 'keygen', KEY2).strip()
    build('hello', '2.0', {'usr/local/bin/hello': (b'#!/bin/sh\necho hello from extra\n',
                                                   0o755)}, repo=REPO2)
    build('only', '1.0', {'usr/local/bin/only': b'only\n'}, repo=REPO2)
    index(REPO2, KEY2)
    second = base + '/second/'
    conf('key %s' % pub, 'repo extra %s %s' % (second, pub2))
    code, out = pkg('-s', url, 'update')
    check(code == 0 and re.search(r'^main: \d+ packages at %s$' % url, out, re.M) and
          'extra: 2 packages at %s\n' % second in out, 'update gets every server', out)
    code, out = pkg('list', '-a')
    check(re.search(r'^hello\s+1\.1\s', out, re.M) and
          re.search(r'^extra/hello\s+2\.0\s', out, re.M) and
          re.search(r'^extra/only\s+1\.0\s', out, re.M), "list -a shows each server's",
          out)
    code, out = pkg('install', 'hello')
    check(code == 0 and 'Installed hello 1.1' in out,
          'the first server with a package has it, not the highest version', out)
    code, out = pkg('list', '-a')
    check(re.search(r'^hello\s+1\.1\s.*\(installed\)$', out, re.M) and
          re.search(r'^extra/hello\s+2\.0\s+A test package$', out, re.M),
          'list -a marks the one installed', out)
    code, out = pkg('upgrade')
    check(code == 0 and 'up to date' in out, "upgrade doesn't take another server's", out)
    code, out = pkg('install', 'only')
    check(code == 0 and 'Installed only 1.0' in out, 'install from the server with it', out)
    code, out = pkg('install', 'extra/hello')
    check(code == 0 and 'Upgraded hello from 1.1 to 2.0' in out and
          'from extra' in open(hello).read(), 'install server/package', out)
    code, out = pkg('info', 'hello')
    check('from extra, ' + second in out and 'on main: 1.1, ' in out and
          'on extra: 2.0, ' in out, 'info names the servers', out)
    code, out = pkg('info', 'extra/only')
    check(code == 0 and 'on extra: 1.0' in out, 'info server/package', out)
    build('hello', '3.0', {'usr/local/bin/hello': (b'#!/bin/sh\necho hello 3\n', 0o755)})
    index()
    pkg('-s', url, 'update')
    code, out = pkg('upgrade')
    check(code == 0 and 'up to date' in out,
          'upgrade stays with the server a package came from', out)
    code, out = pkg('install', 'main/hello')
    check(code == 0 and 'Upgraded hello from 2.0 to 3.0' in out, '...until told', out)
    code, out = pkg('install', 'extra/hello')
    check(code == 0 and 'Downgraded hello from 3.0 to 2.0' in out, 'downgrade', out)
    pkg('remove', 'hello')
    pkg('install', hello10)
    code, out = pkg('upgrade')
    check(code == 0 and 'Upgraded hello from 1.0 to 3.0' in out,
          'one installed from a file follows the first server that has it', out)
    pkg('remove', 'hello')
    code, out = pkg('install', 'nowhere/hello')
    check(code == 1 and 'no server called nowhere' in out, 'server/package, no server',
          out)
    code, out = pkg('install', 'extra/macapp')
    check(code == 1 and 'no package called macapp at extra' in out,
          "server/package that isn't there", out)

    # whose keys sign what
    code, out = pkg('-s', second, 'update')
    check(code == 1 and "isn't signed by a key pkg trusts" in out and
          'kept the package list pkg had from main' in out and 'extra: 2 packages' in out,
          "main doesn't trust another server's key", out)
    code, out = pkg('list', '-a')
    check(re.search(r'^hello\s+3\.0\s', out, re.M), '...and keeps its old list', out)
    conf('key %s' % pub, 'repo extra %s %s' % (url, pub2))
    code, out = pkg('-s', url, 'update')
    check(code == 1 and "isn't signed by a key pkg trusts for extra" in out,
          "a repo doesn't trust main's key", out)
    conf('repo extra %s %s' % (second, pub2))
    code, out = pkg('-s', url, 'update')
    check(code == 1 and "isn't signed by a key pkg trusts.\n" in out,
          "a repo's key doesn't sign main's list", out)
    conf('key %s' % pub, 'repo loose %s' % (base + '/unsigned/'))
    code, out = pkg('--unsigned', '-s', url, 'update')
    check(code == 1 and "trusts for loose" in out, "--unsigned is for main's list only",
          out)
    conf('key %s' % pub, 'repo loose %s unsigned' % (base + '/unsigned/'))
    code, out = pkg('-s', url, 'update')
    check(code == 0 and re.search(r'^loose: .*\(unsigned: not checked\)$', out, re.M),
          'a repo accepted unsigned', out)
    code, out = pkg('list', '-a')
    check('list from loose wasn\'t signed' in out and 'main wasn\'t' not in out,
          '...is marked', out)

    # servers coming and going
    conf('key %s' % pub, 'repo extra %s %s' % (second, pub2))
    pkg('-s', url, 'update')
    pkg('install', 'extra/hello')
    lists = os.path.join(ROOT, 'usr/local/lib/pkg/lists')
    check(sorted(os.listdir(lists)) == ['extra', 'main'], 'a list per server',
          os.listdir(lists))
    conf('key %s' % pub, 'repo extra http://localhost:1/ %s' % pub2)
    code, out = pkg('-s', url, 'update')
    check(code == 1 and "can't connect" in out and
          'kept the package list pkg had from extra' in out, 'a server down', out)
    code, out = pkg('info', 'extra/hello')
    check(code == 0 and 'on extra: 2.0, ' + second in out, '...keeps its list and address',
          out)
    conf('key %s' % pub)
    code, out = pkg('-s', url, 'update')
    check(code == 0 and 'extra' not in out and os.listdir(lists) == ['main'],
          'a server taken out of pkg.conf is dropped', out)
    code, out = pkg('upgrade')
    check('hello came from extra, which pkg has no package list from' in out and
          'up to date' not in out, "...and what came from it isn't upgraded from elsewhere",
          out)
    code, out = pkg('upgrade', 'hello')
    check(code == 1 and 'came from extra' in out, '...even when named', out)
    pkg('remove', 'hello', 'only')

    # pkg.conf mistakes
    conf('key %s' % pub, 'repo main %s %s' % (second, pub2),
         'repo extra %s %s' % (second, pub2), 'repo extra %s %s' % (url, pub),
         'repo bad %s 1234' % second)
    code, out = pkg('-s', url, 'update')
    check('"repo main": that name isn\'t allowed' in out and
          'two repo lines for extra' in out and '"1234" on the repo line for bad' in out
          and 'extra: 2 packages' in out, 'repo lines that are no good', out)
    conf('key %s' % pub)
    pkg('-s', url, 'update')

    # the command line
    conf('key %s' % pub, 'repo extra %s %s' % (second, pub2))
    pkg('update', '-s', url)
    code, out = pkg('install', 'extra/hello')
    check(code == 0 and 'Installed hello 2.0' in out, 'options after the command', out)
    code, out = pkg('list', '-r', ROOT, root=False)
    check(code == 0 and re.search(r'^extra/hello\s+2\.0\s', out, re.M),
          "-r after the command, and list shows a package's server", out)
    code, out = pkg('remove', 'hello', '-r', '/no/such/dir')
    check(code == 2 and "isn't a directory" in out and os.path.exists(hello),
          'a mistake anywhere does nothing', out)
    code, out = pkg('-s', 'extra', 'update')
    check(code == 2 and "http:// address, not extra" in out and 'main:' not in out,
          '-s takes an address, checked first', out)
    for args, expect in ((['instal', 'hello'], "instal isn't a command"),
                         (['-x', 'list'], "-x isn't an option"),
                         (['search'], 'usage: pkg search word\n'),
                         (['owner', 'a', 'b'], 'usage: pkg owner /path\n'),
                         (['-s', url, 'list'], '-s goes with update'),
                         (['--unsigned', 'install', 'hello'], '--unsigned goes with update'),
                         (['search', '-a', 'x'], '-a goes with list'),
                         (['update', '-s'], '-s needs a URL'),
                         (['owner', 'usr/local/bin/hello'], 'starting with /'),
                         (['owner', '/usr/local/bin/../bin/hello'], 'without . or ..')):
        code, out = pkg(*args)
        check(code == 2 and expect in out and len(out.splitlines()) == 1,
              'mistake: pkg %s' % ' '.join(args), out)
    code, out, err = pkg(split=True)
    check(code == 2 and out == '' and err.startswith('usage: pkg'), 'pkg alone', err)
    for args in (['help'], ['-h'], ['--help'], ['install', '--help']):
        code, out, err = pkg(*args, split=True)
        check(code == 0 and out.startswith('usage: pkg') and 'owner /path' in out and
              err == '', 'pkg %s' % ' '.join(args), out + err)
    code, out = pkg('remove', '--', '-x')
    check(code == 1 and "-x isn't installed" in out, '-- ends the options', out)

    # files and packages, by how they're written
    os.makedirs(os.path.join(WORK, 'extra'))
    shutil.copy(hello10, os.path.join(WORK, 'extra', 'hello'))
    code, out = pkg('info', 'extra/hello', cwd=WORK)
    check(code == 0 and 'on extra: 2.0' in out, 'SERVER/NAME is a package, even when a '
          'file has that name', out)
    code, out = pkg('info', './extra/hello', cwd=WORK)
    check(code == 0 and 'url http://example.com/hello' in out, '...and ./ makes it a file',
          out)
    code, out = pkg('install', 'nothere.pkg', cwd=WORK)
    check(code == 1 and "can't open nothere.pkg" in out, 'NAME.pkg is a file', out)

    # SERVER/NAME for what's installed
    for cmd in ('files', 'verify', 'upgrade', 'info'):
        code, out = pkg(cmd, 'extra/hello')
        check(code == 0, '%s SERVER/NAME' % cmd, out)
    code, out = pkg('remove', 'main/hello')
    check(code == 1 and 'hello came from extra, not main' in out and os.path.exists(hello),
          "SERVER/NAME has to be where it came from", out)
    code, out = pkg('remove', 'extra/hello')
    check(code == 0 and 'Removed hello 2.0' in out, 'remove SERVER/NAME', out)
    pkg('install', hello10)
    code, out = pkg('files', 'main/hello')
    check(code == 1 and "isn't recorded as coming from main" in out,
          '...and one from a file has none', out)

    # owner
    code, out = pkg('owner', '/usr//local/bin/hello/')
    check(code == 0 and out == 'hello\n', 'owner, // and a trailing /', out)
    code, out = pkg('owner', '/usr/local/share/hello')
    check(code == 0 and out == 'hello\n', 'owner of a directory a package made', out)
    code, out = pkg('owner', '/usr/local/bin')
    check(code == 1 and 'No package installed /usr/local/bin.' in out,
          "owner of one it didn't", out)
    pkg('remove', 'hello')
    conf('key %s' % pub)
    pkg('update', '-s', url)

    # pkg upgrades itself first. With -r it carries on itself, as the pkg running isn't
    # the one it upgraded, which here would say if it ran.
    new_pkg = {'usr/local/bin/pkg': (b'#!/bin/sh\necho the new pkg ran\n', 0o755)}
    build('pkg', '1.0', new_pkg)
    index()
    pkg('-s', url, 'update')
    pkg('install', 'pkg')
    pkg('install', hello10)
    build('pkg', '1.1', new_pkg)
    index()
    pkg('-s', url, 'update')
    code, out = pkg('upgrade')
    check(code == 0 and out == 'Upgraded pkg from 1.0 to 1.1\n'
          'Upgraded hello from 1.0 to 3.0\n', 'upgrade does pkg first', out)
    build('pkg', '1.2', new_pkg)
    build('hello', '3.1', {'usr/local/bin/hello': (b'#!/bin/sh\necho hello 3\n', 0o755)})
    index()
    pkg('-s', url, 'update')
    code, out = pkg('upgrade', 'hello', 'main/pkg')
    check(code == 0 and out == 'Upgraded pkg from 1.1 to 1.2\n'
          'Upgraded hello from 3.0 to 3.1\n', '...even when it is named last', out)
    pkg('remove', 'pkg', 'hello')


    # the question before install, upgrade and remove
    lock = os.path.join(ROOT, 'usr/local/lib/pkg/lock')
    code, out = pkg('install', 'hello', answer='n\n')
    check(code == 1 and out == 'install   hello 3.1\nGo ahead? [y/N] Nothing done.\n' and
          not os.path.exists(hello), 'install shows what it will do and asks; n does nothing',
          out)
    code, out = pkg('install', 'hello', answer='')
    check(code == 1 and 'no answer, so nothing was done: -y goes ahead' in out and
          not os.path.exists(hello), 'no answer does nothing, and says about -y', out)
    os.chmod(os.path.join(ROOT, 'usr/local/lib/pkg'), 0o555)
    code, out = pkg('install', '-n', 'hello')
    os.chmod(os.path.join(ROOT, 'usr/local/lib/pkg'), 0o755)
    check(code == 0 and out == 'install   hello 3.1\n' and not os.path.exists(hello),
          "-n only shows, and doesn't need to write anything", out)
    code, out = pkg('install', 'hello', answer='y\n')
    check(code == 0 and out == 'install   hello 3.1\nGo ahead? [y/N] Installed hello 3.1\n',
          'y goes ahead', out)
    code, out = pkg('install', 'hello', answer='')
    check(code == 0 and out == 'hello 3.1 is already installed\n',
          'nothing to do, so nothing to ask', out)
    code, out = pkg('install', '-n', hello10)
    check(code == 0 and out == 'downgrade hello 3.1 to 1.0 from %s\n' % hello10,
          'a package file is shown by its name and version', out)
    pkg('install', hello10)
    code, out = pkg('upgrade', '-n')
    check(code == 0 and out == 'upgrade   hello 1.0 to 3.1\n', 'upgrade -n', out)
    code, out = pkg('upgrade', answer='maybe\n')
    check(code == 1 and 'Nothing done.' in out and 'hello' in open(hello).read() and
          '3' not in open(hello).read(), 'only y is yes', out)
    code, out = pkg('upgrade', answer=' Yes\n')
    check(code == 0 and 'Upgraded hello from 1.0 to 3.1' in out, 'upgrade asks', out)
    code, out = pkg('remove', 'hello', 'hello', answer='n\n')
    check(code == 1 and out == 'remove    hello 3.1\nGo ahead? [y/N] Nothing done.\n' and
          os.path.exists(hello), 'remove asks, once for a package named twice', out)
    conf('key %s' % pub, 'repo extra %s %s' % (second, pub2))
    pkg('-s', url, 'update')
    code, out = pkg('install', '-n', 'extra/hello', 'nosuch', 'extra/only')
    check(code == 1 and out == 'downgrade hello 3.1 to 2.0 from extra\n'
          'install   only 1.0 from extra\n'
          "pkg: there's no package called nosuch (try pkg search)\n",
          "another server's packages say so, and one that isn't there is still a failure",
          out)
    for args, expect in ((['-y', 'list'], '-y goes with install, upgrade and remove'),
                         (['-n', 'update'], '-n goes with install, upgrade and remove'),
                         (['-y', '-n', 'remove', 'hello'], 'give one of them'),
                         (['--older', 'install', 'hello'], '--older goes with update')):
        code, out = pkg(*args)
        check(code == 2 and expect in out and len(out.splitlines()) == 1 and
              os.path.exists(hello), 'mistake: pkg %s' % ' '.join(args), out)
    pkg('remove', 'hello')
    conf('key %s' % pub)
    pkg('-s', url, 'update')

    # package lists: the newest versions only, dated, and checked once
    servers = os.path.join(ROOT, 'usr/local/lib/pkg/servers')

    def kept(when, key=pub):
        """main's line in servers, for the list REPO has now"""
        return 'main\t%s\tsigned\t%d\t%s\t%s\n' % (url, when, key, hashlib.sha256(
            open(os.path.join(REPO, 'index'), 'rb').read()).hexdigest())

    for v in ('1.9', '1.10~rc1', '1.10', '1.10~rc2'):
        build('order', v, {'usr/local/bin/order': b'x'})
    index()
    text = open(os.path.join(REPO, 'index')).read()
    listed = [l.split('\t')[:2] for l in text.splitlines()[2:]]
    check(text.startswith('aux-pkg-index 1\n# date %d\n' % date) and
          ['hello', '3.1'] in listed and ['order', '1.10'] in listed and
          ['pkg', '1.2'] in listed and len(listed) == len({n for n, v in listed}) and
          os.path.exists(hello10), "a list names each package's newest version, and is dated",
          text)
    code, out = pkg('-s', url, 'update')
    check(code == 0 and '(no change)' not in out and open(servers).read() == kept(date),
          "update records the list's date, the key that signed it and its checksum",
          out + open(servers).read())
    del REQUESTS[:]
    code, out = pkg('-s', url, 'update')
    check(code == 0 and re.search(r'^main: \d+ packages at \S+ \(no change\)$', out, re.M) and
          REQUESTS == ['/plain/index'] and open(servers).read() == kept(date),
          "a list that hasn't changed isn't checked again: its signature isn't fetched",
          out + str(REQUESTS))
    conf('# no key for main now')
    del REQUESTS[:]
    code, out = pkg('-s', url, 'update')
    check(code == 1 and "isn't signed by a key pkg trusts" in out and
          '/plain/index.sig' in REQUESTS, '...unless its key is no longer trusted', out)
    conf('key %s' % pub)
    del REQUESTS[:]
    code, out = pkg('-s', base + '/chunked/', 'update')
    check(code == 0 and '(no change)' not in out and '/chunked/index.sig' in REQUESTS,
          '...or it comes from another address', out)
    pkg('-s', url, 'update')
    # A pkg that stopped after saving a list and before saving servers leaves a list
    # that servers doesn't describe: here one nobody signed, which servers calls signed.
    good_list = open(os.path.join(REPO, 'index'), 'rb').read()
    forged = good_list.replace(b'A test package', b'A forged package')
    assert forged != good_list
    for path in (os.path.join(REPO, 'index'), os.path.join(ROOT, 'usr/local/lib/pkg/lists/main')):
        with open(path, 'wb') as f:
            f.write(forged)
    code, out = pkg('-s', url, 'update')
    check(code == 1 and "isn't signed by a key pkg trusts" in out,
          "...and it's the list that was checked, not just the one in lists/", out)
    with open(os.path.join(REPO, 'index'), 'wb') as f:
        f.write(good_list)
    code, out = pkg('-s', url, 'update')
    check(code == 0 and open(os.path.join(ROOT, 'usr/local/lib/pkg/lists/main'), 'rb').read()
          == good_list, '...which the next update puts right', out)
    newest = date
    build('late', '1.0', {'usr/local/bin/late': b'x'})
    index(when=newest - 5)
    code, out = pkg('-s', url, 'update')
    check(code == 1 and 'is older than the one pkg has from there: refused' in out and
          'kept the package list pkg had from main' in out, 'an older list is refused', out)
    code, out = pkg('list', '-a')
    check('late' not in out and ('\t%d\t' % newest) in open(servers).read(),
          '...leaving the list pkg had', out + open(servers).read())
    code, out = pkg('-s', base + '/chunked/', 'update')
    check(code == 0, "...but only from the same address: another server's list is its own",
          out)
    pkg('-s', url, 'update', '--older')
    index(when=newest)
    pkg('-s', url, 'update')
    undated()
    code, out = pkg('-s', url, 'update')
    check(code == 1 and 'is older than the one pkg has' in out,
          'a list without a date is older than any with one', out)
    code, out = pkg('-s', url, 'update', '--older')
    check(code == 0 and open(servers).read() == kept(0),
          'update --older takes an older list', out + open(servers).read())
    with open(servers, 'w') as f:       # as pkg 0.6 wrote it
        f.write('main\t%s\tsigned\n' % url)
    code, out = pkg('list', '-a')
    check(code == 0 and re.search(r'^late\s+1\.0\s', out, re.M) and 'signed' not in out,
          "pkg reads what pkg 0.6 kept of its servers", out)
    del REQUESTS[:]
    code, out = pkg('-s', url, 'update')
    check(code == 0 and '/plain/index.sig' in REQUESTS and open(servers).read() == kept(0),
          "...and checks that list itself once, as it has no key for it", out)
    index()
    code, out = pkg('-s', url, 'update')
    check(code == 0 and ('\t%d\t' % date) in open(servers).read(),
          'a dated list follows one without a date', out)

    # config files: the ones that are the Mac's owner's to change
    for what, fmt, files, cfg, expect in (
            ('format 3', 3, {'usr/local/etc/cfg.conf': b'x'}, '/usr/local/etc/cfg.conf',
             'need format 4'),
            ('not in the package', 4, {'usr/local/bin/cfg': b'x'}, '/usr/local/etc/cfg.conf',
             'of a file in the package'),
            ('a link', 4, {'usr/local/bin/cfg': b'x', 'usr/local/etc/cfg.conf':
                           ('link', '../bin/cfg')}, '/usr/local/etc/cfg.conf',
             'of a file in the package')):
        try:
            build('cfg', '0', files, repo=local, format=fmt, extra=[('config', cfg)])
            out = 'built'
        except subprocess.CalledProcessError as e:
            out = e.stderr
        check(expect in out, 'pkg-build refuses a config line: %s' % what, out)
        shutil.rmtree(os.path.join(WORK, 'src', 'local', 'cfg-0'))
    meta4 = meta.replace(b'format 1', b'format 4')
    raw_package(os.path.join(bad, 'noconfig.pkg'), [('+PKG', meta4 + b'config /usr/x\n'),
                                                    ('usr/y', b'1')])
    raw_package(os.path.join(bad, 'relconfig.pkg'), [('+PKG', meta4 + b'config usr/y\n'),
                                                     ('usr/y', b'1')])
    for name, expect in (('noconfig', "config file /usr/x isn't a file in it"),
                         ('relconfig', "a config line isn't a path from /")):
        before = files_under(ROOT)
        code, out = pkg('install', os.path.join(bad, name + '.pkg'))
        check(code == 1 and expect in out and files_under(ROOT) == before,
              'bad package refused: %s' % name, out)

    cfgpath = os.path.join(ROOT, 'usr/local/etc/cfg.conf')
    other = os.path.join(ROOT, 'usr/local/etc/cfg.other')

    def cfg(version, conf_text, other_text=b'other 1\n'):
        return build('cfg', version, {'usr/local/bin/cfg': (b'#!/bin/sh\n', 0o755),
                                      'usr/local/etc/cfg.conf': conf_text,
                                      'usr/local/etc/cfg.other': other_text},
                     repo=local, format=4, extra=[('config', '/usr/local/etc/cfg.conf')])

    def put(path, text):
        with open(path, 'w') as f:
            f.write(text)

    code, out = pkg('install', cfg('1', b'color blue\n'))
    check(code == 0 and open(cfgpath).read() == 'color blue\n' and
          open(os.path.join(ROOT, 'usr/local/lib/pkg/installed/cfg')).read().startswith(
              'format 4\n'), 'a package with a config file', out)
    put(cfgpath, 'color red\n')
    put(other, 'mine\n')
    code, out = pkg('verify', 'cfg')
    check(code == 1 and out == 'cfg: /usr/local/etc/cfg.other: changed\n',
          "verify passes over a config file that was changed, but not another file", out)
    code, out = pkg('install', cfg('2', b'color blue\n', b'other 2\n'))
    check(code == 0 and out == 'Upgraded cfg from 1 to 2\n' and
          open(cfgpath).read() == 'color red\n' and open(other).read() == 'other 2\n' and
          not os.path.exists(cfgpath + '.pkgnew'),
          "an upgrade keeps a changed config file, and says nothing if the package's "
          "hasn't changed", out)
    code, out = pkg('install', cfg('3', b'color green\n'))
    check(code == 0 and out == 'Upgraded cfg from 2 to 3\n/usr/local/etc/cfg.conf was changed '
          "here, so it's kept: the package's is /usr/local/etc/cfg.conf.pkgnew\n" and
          open(cfgpath).read() == 'color red\n' and
          open(cfgpath + '.pkgnew').read() == 'color green\n',
          "...and puts the package's beside it as FILE.pkgnew if that has changed too", out)
    code, out = pkg('verify', 'cfg')
    check(code == 0, '...which verify passes', out)
    code, out = pkg('owner', '/usr/local/etc/cfg.conf')
    check(code == 0 and out == 'cfg\n', "...and the kept file is still the package's", out)
    code, out = pkg('install', cfg('4', b'color green\n'))
    check(code == 0 and open(cfgpath).read() == 'color red\n' and
          open(cfgpath + '.pkgnew').read() == 'color green\n' and 'kept' not in out,
          'FILE.pkgnew stays while the file is still not the package\'s', out)
    put(cfgpath, 'color green\n')
    code, out = pkg('install', cfg('5', b'color green\n'))
    check(code == 0 and open(cfgpath).read() == 'color green\n' and
          not os.path.exists(cfgpath + '.pkgnew'),
          "...and goes once the file is the package's", out)
    code, out = pkg('install', cfg('6', b'color teal\n'))
    check(code == 0 and out == 'Upgraded cfg from 5 to 6\n' and
          open(cfgpath).read() == 'color teal\n' and not os.path.exists(cfgpath + '.pkgnew'),
          'a config file as the package installed it is replaced', out)
    put(cfgpath, 'color pink\n')
    code, out = pkg('install', cfg('7', b'color pink\n'))
    check(code == 0 and out == 'Upgraded cfg from 6 to 7\n' and
          open(cfgpath).read() == 'color pink\n' and not os.path.exists(cfgpath + '.pkgnew'),
          "one changed to what the package's now is needs nothing", out)
    os.remove(cfgpath)
    code, out = pkg('verify', 'cfg')
    check(code == 1 and 'cfg.conf: missing' in out, 'verify finds a config file missing', out)
    code, out = pkg('install', cfg('8', b'color gold\n'))
    check(code == 0 and open(cfgpath).read() == 'color gold\n', '...and an upgrade puts it back',
          out)
    put(cfgpath, 'color red\n')
    cfg9 = cfg('9', b'color grey\n')
    pkg('install', cfg9)
    code, out = pkg('remove', 'cfg')
    check(code == 0 and out == "/usr/local/etc/cfg.conf was changed here, so it's kept\n"
          'Removed cfg 9\n' and open(cfgpath).read() == 'color red\n' and
          not os.path.exists(cfgpath + '.pkgnew') and not os.path.exists(other),
          'remove keeps a changed config file, and takes its FILE.pkgnew', out)
    code, out = pkg('install', cfg9)
    check(code == 0 and out == 'Installed cfg 9\n/usr/local/etc/cfg.conf was here already, so '
          "it's kept: the package's is /usr/local/etc/cfg.conf.pkgnew\n" and
          open(cfgpath).read() == 'color red\n',
          "installing again finds it, and keeps it: it isn't in the way", out)
    put(cfgpath, 'color grey\n')
    code, out = pkg('remove', 'cfg')
    check(code == 0 and out == 'Removed cfg 9\n' and not os.path.exists(cfgpath) and
          not os.path.exists(cfgpath + '.pkgnew') and
          os.listdir(os.path.join(ROOT, 'usr/local/etc')) == [],
          "remove takes a config file that's as the package installed it, and leaves the "
          "directory, which was there before it", out)
    os.rmdir(os.path.join(ROOT, 'usr/local/etc'))
    pkg('install', cfg9)
    grab = build('grab', '1', {'usr/local/etc/cfg.conf': b'grab\n'}, repo=local, format=4,
                 extra=[('config', '/usr/local/etc/cfg.conf')])
    before = files_under(ROOT)
    code, out = pkg('install', grab)
    check(code == 1 and 'already there, from package cfg' in out and
          files_under(ROOT) == before, "another package's config file is in the way", out)
    pkg('remove', 'cfg')
    conf('key %s' % pub)
    pkg('-s', url, 'update')

    check(not temporaries(), 'no temporaries left', temporaries())
    code, out = pkg('version')
    check(code == 0 and out.startswith('pkg '), 'version', out)
    server.shutdown()
    print('host-test: %d passed, %d failed' % (passed, failed))
    if not failed:
        shutil.rmtree(WORK)
    else:
        print('host-test: left %s' % WORK)
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
