#!/usr/bin/env python3
"""Make an A/UX 3.0.1 disk image that QEMU's Quadra 800 boots, so that pkg's and the
ports' tests can run in 3.0.1 as well as 3.1: `make test-aux AUX_DISK=OUT` and so on.

  make-301-disk.py CD DISK OUT

CD is an image of the A/UX 3.0.1 install CD, DISK a stock A/UX 3.1 disk image (the one
AUX_DISK names), OUT the disk made. CD and DISK are only read.

The CD's root partition holds a complete 3.0.1 system. OUT is DISK with its root
partition overwritten by the CD's; DISK's Mac OS partition (System 7.1, whose A/UX
Startup boots 3.0.1's kernel), swap and the rest are kept. The first time 3.0.1 starts
on QEMU's Quadra 800, autoconfig rebuilds the kernel for it, remakes device nodes, and
asks for a click to restart. So this boots OUT once with autoconfig told to restart by
itself (-t1 in /etc/sysinitrc). The restart writes everything out, then hangs in QEMU:
once /unix is a whole new kernel and QEMU has stopped writing to OUT, this stops QEMU,
puts /etc/sysinitrc back as it was, and checks that OUT runs a script with
tools/aux-run.py. OUT is then as a real install is after its first restart.

Environment: AUX_ROM, a Quadra 800 ROM, as for aux-run.py. Takes about a minute. Its
scratch files are in a folder beside OUT, removed unless something failed.
"""
import os, shutil, socket, subprocess, sys, tempfile, time

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
from ufs import SECTOR, UFS, apm  # noqa: E402
from coff import Coff  # noqa: E402

ROOT = 'Root&Usr'
AUTOCONFIG = (b'/etc/autoconfig -t0 ', b'/etc/autoconfig -t1 ')
QUIET = 15          # seconds without a write to OUT that mean the restart has hung
CHECK = 'sed -n 2p /etc/RELEASE_ID\nuname -sr\n'


def die(msg):
    sys.exit('make-301-disk: ' + msg)


def root_partition(path):
    hits = [p for p in apm(path) if ROOT in p[1]]
    if len(hits) != 1:
        die('%s: %d partitions named %s, not one' % (path, len(hits), ROOT))
    return hits[0]          # (index, name, type, start, blocks)


def cat(path, part, name):
    fs = UFS(path, part)
    return fs.data(fs.lookup(name))


def release(path, part):
    try:
        return cat(path, part, '/etc/RELEASE_ID').decode('latin-1')
    except Exception:
        return ''


def put(disk, part, tmp, data, path):
    f = os.path.join(tmp, os.path.basename(path))
    with open(f, 'wb') as out:
        out.write(data)
    subprocess.run([sys.executable, '-I', os.path.join(TOOLS, 'ufsput.py'), disk,
                    str(part), 'put', f, path, '--apply'], check=True,
                   stdout=subprocess.DEVNULL)


def whole_kernel(data):
    """Whether data is a whole COFF kernel: its sections and symbols all there, and no
    section still zeros, as MODULES is until autoconfig patches it in."""
    try:
        c = Coff(data)
    except Exception:
        return False
    secs = [s for s in c.sections if s['scnptr']]
    ends = [s['scnptr'] + s['size'] for s in secs]
    return (c.nsyms > 0 and max(ends + [c.symptr + 18 * c.nsyms]) <= len(data) and
            all(data[s['scnptr']:s['scnptr'] + s['size']].strip(b'\0') for s in secs))


def first_boot(disk, part, rom, tmp, limit=300):
    """Boot disk with autoconfig restarting by itself, until the restart hangs."""
    old = cat(disk, part, '/unix')
    rc = cat(disk, part, '/etc/sysinitrc')
    if rc.count(AUTOCONFIG[0]) != 1:
        die('no one "%s" line in /etc/sysinitrc' % AUTOCONFIG[0].decode().strip())
    put(disk, part, tmp, rc.replace(*AUTOCONFIG), '/etc/sysinitrc')
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
    s.close()
    # No sound: with macOS's display asleep, A/UX stops at a white screen as it starts.
    qemu = subprocess.Popen([
        'qemu-system-m68k', '-M', 'q800', '-m', '64', '-bios', rom, '-display', 'none',
        '-audio', 'none',
        '-serial', 'file:%s' % os.path.join(tmp, 'serial.log'),
        '-device', 'scsi-hd,scsi-id=0,drive=hd0',
        '-drive', 'file=%s,format=raw,if=none,id=hd0' % disk,
        '-monitor', 'tcp:127.0.0.1:%d,server,nowait' % port])
    start, kernel, ok = time.time(), None, False
    try:
        while time.time() - start < limit and not ok:
            time.sleep(3)
            if qemu.poll() is not None:
                die('QEMU exited (%d)' % qemu.returncode)
            if kernel is None:
                try:
                    new = cat(disk, part, '/unix')
                except Exception:
                    continue
                if new != old and whole_kernel(new):
                    kernel = new
                continue
            ok = time.time() - os.stat(disk).st_mtime >= QUIET
        mon = socket.create_connection(('127.0.0.1', port))
        if not ok:
            mon.sendall(b'screendump %s\n' % os.path.join(tmp, 'screen.ppm').encode())
            time.sleep(2)
        mon.sendall(b'quit\n')
        qemu.wait(15)
    finally:
        if qemu.poll() is None:
            qemu.kill()
    if not ok:
        die('autoconfig made no new kernel in %d s; screenshot in %s' % (limit, tmp))
    put(disk, part, tmp, rc, '/etc/sysinitrc')
    kernel = cat(disk, part, '/unix')
    if not whole_kernel(kernel):
        die('the first boot left a /unix that isn\'t a whole kernel')
    return kernel


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.strip().split('\n\n')[1])
    cd, disk, out = sys.argv[1:]
    rom = os.environ.get('AUX_ROM')
    if not rom:
        die('set AUX_ROM to a Quadra 800 ROM')
    rom = os.path.abspath(rom)
    for f in (cd, disk):
        if os.path.exists(out) and os.path.samefile(f, out):
            die('OUT must be a new file, not %s' % f)
    cd_root, disk_root = root_partition(cd), root_partition(disk)
    if 'A/UX 3.0.1' not in release(cd, cd_root[0]):
        die('%s: no A/UX 3.0.1 in partition %d' % (cd, cd_root[0]))
    if 'A/UX 3.1' not in release(disk, disk_root[0]):
        die('%s: no A/UX 3.1 in partition %d' % (disk, disk_root[0]))
    if cd_root[4] > disk_root[4]:
        die('the CD\'s root partition (%d blocks) is bigger than the disk\'s (%d)' %
            (cd_root[4], disk_root[4]))
    part = disk_root[0]

    if os.path.exists(out):
        os.remove(out)
    if subprocess.run(['cp', '-c', disk, out], capture_output=True).returncode:
        shutil.copyfile(disk, out)
    os.chmod(out, 0o644)
    with open(cd, 'rb') as src, open(out, 'r+b') as dst:
        src.seek(cd_root[3] * SECTOR)
        dst.seek(disk_root[3] * SECTOR)
        left = cd_root[4] * SECTOR
        while left:
            chunk = src.read(min(left, 1 << 20))
            if not chunk:
                die('%s ends inside its root partition' % cd)
            dst.write(chunk)
            left -= len(chunk)
    print('%s: the CD\'s root partition on a copy of %s' % (out, disk))

    tmp = tempfile.mkdtemp(prefix='make-301-disk.',
                           dir=os.path.dirname(os.path.abspath(out)))
    kernel = first_boot(out, part, rom, tmp)
    print('first boot: autoconfig\'s kernel for the Quadra 800 (%d bytes) is /unix'
          % len(kernel))

    script = os.path.join(tmp, 'check.sh')
    with open(script, 'w') as f:
        f.write(CHECK)
    env = dict(os.environ, AUX_DISK=os.path.abspath(out), AUX_ROM=rom)
    run = subprocess.run([sys.executable, '-I', os.path.join(TOOLS, 'aux-run.py'),
                          '-t', '240', script], cwd=tmp, env=env, capture_output=True,
                         text=True)
    if run.returncode or 'A/UX 3.0.1' not in run.stdout:
        sys.stdout.write(run.stdout + run.stderr)
        die('%s doesn\'t run a script; aux-run.py\'s files are in %s/build/run' %
            (out, tmp))
    shutil.rmtree(tmp)
    print('%s: runs a script in A/UX 3.0.1; give it to the tests as AUX_DISK' % out)


if __name__ == '__main__':
    main()
