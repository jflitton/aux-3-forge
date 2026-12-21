#!/usr/bin/env python3
"""Build a port into a pkg package, and optionally test it in A/UX.

  build-port.py [--test | --fetch] [--mirror URL] NAME

Paths are under ports/, except tools/ and pkg/. From NAME/: source (the tarball's URL and
SHA-256 on one line), any *.patch (applied in name order with patch -p1), build.sh and
+PKG. The tarball is downloaded into dist/ once and checked against its SHA-256 every
time. Further lines in source name more files to publish as the package's source (what a
repackaged binary was built from): downloaded and checked the same way, not unpacked.
A file its URL can't give, or gives with another SHA-256, comes from the mirror instead:
the --mirror URL plus the file's name. By default that's distfiles/ on pkg's default server
(pkg/src/defaults.h), where tools/mirror-distfiles.py puts every port's downloads;
--mirror '' fetches from the URLs alone. A program of our own has its source in NAME/src/
instead of a source file. In
build/ports/NAME/ it's unpacked or copied (src/), built (build/, where build.sh runs) and
installed (stage/, laid out from /); build.sh gets SRC, STAGE and TESTDIR, with sdk/bin
first in PATH and CONFIG_SITE set, and puts any files its test needs in TESTDIR. Then
build/packages/ gets NAME-VERSION.pkg, from tools/pkg-build.py, and
build/packages/source/ every file source names and the patches (for a tarball).

--test then boots A/UX in QEMU (tools/aux-run.py) with pkg (pkg/build/aux/pkg, made if
it isn't there), the package, build/test/ptyrun (for typing at interactive programs) and
TESTDIR's files in /usr/local/bin, and runs NAME/aux-test.sh, which installs the package
with pkg. Run `make sdk` in ports/ first; its port and test-port targets do.

--fetch only downloads what NAME/source names into dist/, as above, and stops; NAME needs
no +PKG (test/source names what make test-toolchain builds in A/UX).
"""
import hashlib, http.client, os, re, shutil, subprocess, sys, tarfile, urllib.request

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.join(TOP, 'ports')
TOOLS, PKG = os.path.join(TOP, 'tools'), os.path.join(TOP, 'pkg')


def die(msg):
    sys.exit('build-port: %s' % msg)


def run(cmd, **kw):
    if subprocess.run(cmd, **kw).returncode:
        die('failed: %s' % ' '.join(cmd))


def default_mirror():
    with open(os.path.join(PKG, 'src', 'defaults.h')) as f:
        m = re.search(r'#define\s+DEFAULT_SERVER\s+"([^"]+)"', f.read())
    if not m:
        die('pkg/src/defaults.h has no DEFAULT_SERVER: give --mirror')
    return m.group(1).rstrip('/') + '/distfiles/'


def sha256_of(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def fetch(url, sha256, mirror):
    dist = os.path.join(ROOT, 'dist')
    name = os.path.basename(url)
    path = os.path.join(dist, name)
    if not os.path.exists(path):
        os.makedirs(dist, exist_ok=True)
        for site in [url] + ([mirror.rstrip('/') + '/' + name] if mirror else []):
            print('fetching %s' % site)
            try:
                with urllib.request.urlopen(site, timeout=60) as r, \
                        open(path + '.part', 'wb') as f:
                    shutil.copyfileobj(r, f)
            except (OSError, ValueError, http.client.HTTPException) as e:
                print('build-port: %s: %s' % (site, e))
                continue
            got = sha256_of(path + '.part')
            if got == sha256:
                os.replace(path + '.part', path)
                break
            print('build-port: %s has SHA-256 %s, not %s' % (site, got, sha256))
        else:
            if os.path.exists(path + '.part'):
                os.remove(path + '.part')
            die('%s: no site gave it' % name)
    got = sha256_of(path)
    if got != sha256:
        die('%s has SHA-256 %s, not %s' % (path, got, sha256))
    return path


def meta(path):
    keys = {}
    for line in open(path, encoding='ascii'):
        key, _, value = line.rstrip('\n').partition(' ')
        if key and not key.startswith('#'):
            keys[key] = value
    return keys


def downloads(name, mirror):
    """Fetch what NAME/source names; its paths in dist/, in order."""
    lines = [line.split() for line in open(os.path.join(ROOT, name, 'source'))
             if line.strip()]
    if not lines or any(len(line) != 2 for line in lines):
        die('%s/source: each line is a URL and a SHA-256' % name)
    return [fetch(url, sha256, mirror) for url, sha256 in lines]


def main():
    args, test, only_fetch, mirror = sys.argv[1:], False, False, None
    while args[:1] in (['--test'], ['--fetch'], ['--mirror']):
        if args[0] == '--test':
            test, args = True, args[1:]
        elif args[0] == '--fetch':
            only_fetch, args = True, args[1:]
        elif len(args) > 1:
            mirror, args = args[1], args[2:]
        else:
            args = []
    if len(args) != 1 or (test and only_fetch):
        sys.exit(__doc__.strip().split('\n\n')[1])
    if mirror is None:
        mirror = default_mirror()
    name = args[0]
    port = os.path.join(ROOT, name)
    if only_fetch:
        if '/' in name or not os.path.isfile(os.path.join(port, 'source')):
            die('no %s/source in ports/' % name)
        downloads(name, mirror)
        return
    if '/' in name or not os.path.isfile(os.path.join(port, '+PKG')):
        die('no port %s (a folder in ports/ with a +PKG)' % name)
    pkg = meta(os.path.join(port, '+PKG'))
    tarball, more = None, []
    if os.path.exists(os.path.join(port, 'source')):
        tarball, *more = downloads(name, mirror)
    elif not os.path.isdir(os.path.join(port, 'src')):
        die('port %s has neither a source file nor a src directory' % name)
    patches = sorted(f for f in os.listdir(port) if f.endswith('.patch'))

    work = os.path.join(ROOT, 'build', 'ports', name)
    shutil.rmtree(work, ignore_errors=True)
    src, build = os.path.join(work, 'src'), os.path.join(work, 'build')
    stage, testdir = os.path.join(work, 'stage'), os.path.join(work, 'test')
    for d in (build, stage, testdir):
        os.makedirs(d)
    if tarball:
        os.makedirs(src)
        with tarfile.open(tarball) as t:
            t.extractall(src, filter='data')
        tops = os.listdir(src)
        if len(tops) == 1 and os.path.isdir(os.path.join(src, tops[0])):
            src = os.path.join(src, tops[0])
    else:
        shutil.copytree(os.path.join(port, 'src'), src)
    for p in patches:
        run(['patch', '-p1', '-s', '-i', os.path.join(port, p)], cwd=src)

    env = dict(os.environ, SRC=src, STAGE=stage, TESTDIR=testdir,
               PATH=os.path.join(ROOT, 'sdk', 'bin') + os.pathsep + os.environ['PATH'],
               CONFIG_SITE=os.path.join(ROOT, 'sdk', 'config.site'))
    run(['/bin/sh', '-e', os.path.join(port, 'build.sh')], cwd=build, env=env)

    shutil.copy(os.path.join(port, '+PKG'), os.path.join(stage, '+PKG'))
    packages = os.path.join(ROOT, 'build', 'packages')
    os.makedirs(os.path.join(packages, 'source'), exist_ok=True)
    out = subprocess.run([sys.executable, '-I', os.path.join(TOOLS, 'pkg-build.py'),
                          stage, packages], capture_output=True, text=True)
    if out.returncode:
        die('pkg-build: %s' % out.stderr.strip())
    package = out.stdout.strip()
    for f in ([tarball] if tarball else []) + more + \
            [os.path.join(port, p) for p in patches]:
        shutil.copy(f, os.path.join(packages, 'source'))
    print(package)

    if test:
        aux_pkg = os.path.join(PKG, 'build', 'aux', 'pkg')
        if not os.path.exists(aux_pkg):
            run(['make', '-C', PKG, 'build/aux/pkg'])
        files = [aux_pkg, package, os.path.join(ROOT, 'build', 'test', 'ptyrun')] + \
            [os.path.join(testdir, f) for f in sorted(os.listdir(testdir))]
        os.chdir(ROOT)
        sys.exit(subprocess.run([sys.executable, '-I', os.path.join(TOOLS, 'aux-run.py'),
                                 os.path.join(port, 'aux-test.sh')] + files).returncode)


if __name__ == '__main__':
    main()
