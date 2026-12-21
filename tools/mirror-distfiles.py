#!/usr/bin/env python3
"""Put the files the ports download on a pkg server whose files are in S3, for
tools/build-port.py to fall back to when a file's own site doesn't give it.

  mirror-distfiles.py s3://BUCKET[/DIR] http://SERVER[/DIR]/ [NAME...]

For each port named (by default, every folder in ports/ with a source file, test/ among
them), each file its source names goes to distfiles/ under DIR, from ports/dist/, where
build-port.py downloaded it, once it matches the SHA-256 the port gives. distfiles/ is
flat, as ports/dist/ is: a file two ports name goes up once.

A file never changes once it's up: one already there is left alone if it's the same and
refused if it isn't. New ones go up to be cached for a year, and each is fetched back
through the server's URL and compared.

Needs the AWS CLI, signed in as someone who may read, list and write the bucket (without
listing, S3 answers 403 for a file that isn't there, which this takes as an error, not as
a new file).
"""
import hashlib, os, subprocess, sys, urllib.request

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORTS = os.path.join(TOP, 'ports')
LONG = 'public, max-age=31536000, immutable'


def die(msg):
    sys.exit('mirror-distfiles: %s' % msg)


def aws(*args, **kw):
    return subprocess.run(('aws',) + args, capture_output=True,
                          env=dict(os.environ, AWS_PAGER=''), **kw)


def wanted(names):
    """{file name: (path in ports/dist, SHA-256)} for the ports named."""
    files = {}
    for name in names:
        source = os.path.join(PORTS, name, 'source')
        if not os.path.isfile(source):
            die('no port %s with a source file' % name)
        for line in open(source):
            if not line.strip():
                continue
            url, sha256 = line.split()
            f = os.path.basename(url)
            if files.get(f, (None, sha256))[1] != sha256:
                die('two ports name %s with different SHA-256s' % f)
            path = os.path.join(PORTS, 'dist', f)
            if not os.path.isfile(path):
                die('ports/dist/%s isn\'t there: tools/build-port.py --fetch %s gets it'
                    % (f, name))
            with open(path, 'rb') as fh:
                if hashlib.sha256(fh.read()).hexdigest() != sha256:
                    die('ports/dist/%s isn\'t the file %s/source names' % (f, name))
            files[f] = (path, sha256)
    return files


def main():
    args = sys.argv[1:]
    if len(args) < 2 or not args[0].startswith('s3://') or \
            not args[1].startswith('http://'):
        sys.exit(__doc__.strip().split('\n\n')[1])
    dest, url = args[0][len('s3://'):].rstrip('/'), args[1].rstrip('/') + '/'
    bucket, _, prefix = dest.partition('/')
    if not bucket:
        die('%s: not s3://BUCKET[/DIR]' % args[0])
    prefix = prefix + '/' if prefix else ''
    names = args[2:] or sorted(
        d for d in os.listdir(PORTS) if os.path.isfile(os.path.join(PORTS, d, 'source')))

    files, new = wanted(names), []
    for f, (path, sha256) in sorted(files.items()):
        key = prefix + 'distfiles/' + f
        head = aws('s3api', 'head-object', '--bucket', bucket, '--key', key)
        if head.returncode == 0:
            there = aws('s3', 'cp', 's3://%s/%s' % (bucket, key), '-', '--only-show-errors')
            if there.returncode or hashlib.sha256(there.stdout).hexdigest() != sha256:
                die('%s is in the bucket already, and different' % key)
        elif b'(404)' in head.stderr:
            new.append((f, path, sha256))
        else:
            # an expired sign-in or a failed connection says nothing about what's there
            die('can\'t tell whether %s is in the bucket: %s'
                % (key, head.stderr.decode(errors='replace').strip()))

    for f, path, sha256 in new:
        put = aws('s3', 'cp', path, 's3://%s/%sdistfiles/%s' % (bucket, prefix, f),
                  '--only-show-errors', '--cache-control', LONG,
                  '--content-type', 'application/octet-stream')
        if put.returncode:
            die('uploading %s: %s' % (f, put.stderr.decode(errors='replace').strip()))
    # a new path: no cache has it, so this reads what went up
    for f, path, sha256 in new:
        with urllib.request.urlopen(url + 'distfiles/' + f, timeout=60) as r:
            if hashlib.sha256(r.read()).hexdigest() != sha256:
                die('%sdistfiles/%s doesn\'t come back as sent' % (url, f))
        print('mirror-distfiles: put up distfiles/%s' % f)
    print('mirror-distfiles: %s has %d file(s) for %s, %d new'
          % (url + 'distfiles/', len(files), ', '.join(names), len(new)))


if __name__ == '__main__':
    main()
