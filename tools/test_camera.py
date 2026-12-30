"""Cameras at USB. They exist only in camera.py; what the driver does with the controller is also examined by usb_model."""
import io, re, socket, time
import camera, vm
from testkit import *

def fetch(v, path):
    """A file of the machine, through the network."""
    size = int((re.findall(r'\d+', v.sh('wc -c %s' % path)) or [0])[0]); s = socket.create_server(('127.0.0.1', 0)); s.settimeout(10); v.send('nc 10.0.2.2 %d < %s\n' % (s.getsockname()[1], path)); c, _ = s.accept(); c.settimeout(10); d = b''
    while len(d) < size: k = c.recv(65536); d += k; assert k, 'only %d of %d bytes' % (len(d), size)
    c.close(); s.close(); v.expect(r'\$\x1b?\S* ', 10); return d
def look(t, what, data, size, tolerance=40):
    """Is it a picture that the camera has sent, with the right colors?"""
    from PIL import Image
    im = Image.open(io.BytesIO(data)); im.load(); im = im.convert('RGB'); n, off = camera.number_of(im); t.eq(what + ': its size', im.size, size); t.ok(what + ': a picture of the camera, in its colors', n < 24 and off < tolerance, (n, off)); return n
def machine(t, *cams, desktop=False, control='qemu-xhci,id=xhci', more=(), **kw):
    a = ['-device', control, *(x for i, c in enumerate(cams) for x in c.args('cam%d' % i)), *more]; return t.desktop(extra=a, **kw) if desktop else t.vm(cmdline='nogui', extra=a, **kw)
def ends(t, what, *cams): t.eq(what + ': the camera had nothing to complain about', [(c.errors, c.control.wrong) for c in cams], [([], [])] * len(cams)); [c.close() for c in cams]

@group(80)
def camera_photo(t):
    """Photographs in the shell, with cameras of three speeds."""
    def usual():
        c = camera.Camera(); v = machine(t, c); sh = v.sh; t.ok('found', wait(lambda: 'Test Camera HD' in sh('photo -l'), 8), sh('dmesg')[-500:]); out = sh('photo -l')
        t.eq('what it can do', re.findall(r'(\d+)x(\d+) *(\w+), (\d+)', out), [('640', '480', 'JPEG', '30'), ('640', '480', 'JPEG', '15'), ('1280', '720', 'JPEG', '30'), ('320', '240', 'JPEG', '30'), ('640', '480', 'YUY2', '15'), ('320', '240', 'YUY2', '30'), ('320', '240', 'YUY2', '15')]); t.eq('it is off', (c.on, c.began), (False, 0))
        out = sh('photo /home/a.jpg', 20); t.ok('the largest picture, if nothing else is asked for', '1280x720' in out, out); d = fetch(v, '/home/a.jpg'); look(t, 'JPEG', d, (1280, 720)); t.ok('the file has the tables that the camera leaves out', d.count(b'\xff\xc4') == 1 and b'\xff\xc4' not in c.picture(0), len(d)); t.ok('it is off again', wait(lambda: not c.on, 3))
        sh('photo -s 320x240 /home/b.bmp', 20); look(t, 'YUY2', fetch(v, '/home/b.bmp'), (320, 240)); sh('photo -w 0 -s 640x480 /home/c.bmp', 20); look(t, 'YUY2, large', fetch(v, '/home/c.bmp'), (640, 480))
        for cmd, want in (('photo -s 100x100 /home/x.jpg', 'does not make JPEG pictures of this size'), ('photo -c 2 /home/x.jpg', 'there is no camera 2'), ('photo /home/x.png', 'has to end with'), ('photo a b', 'usage'), ('photo -s 5 a.jpg', 'usage')): out = sh(cmd); t.ok(cmd + ': ' + want, want in out, out)
        v.send('photo -w 6 /home/d.jpg\n'); t.ok('pulled out while it looks', wait(lambda: c.on, 5)); time.sleep(.6); c.pull(); v.expect('it has been pulled out', 8); v.expect(r'\$\x1b?\S* ', 5); t.ok('then there is none', 'there is no camera' in sh('photo -l'), sh('photo -l')); c.plug(); t.ok('plugged in again', wait(lambda: 'Test Camera' in sh('photo -l'), 8)); sh('photo -s 640x480 /home/e.jpg', 20); look(t, 'afterwards', fetch(v, '/home/e.jpg'), (640, 480)); v.close(); ends(t, 'usual', c)
    def slow(): c = camera.Camera([('jpeg', [(320, 240, [15])])], camera.FULL, settings=(128, 512, 1023), name='Kleine Kamera', tables=True); v = machine(t, c); t.ok('a slow one', wait(lambda: 'Kleine Kamera' in v.sh('photo -l'), 8), v.sh('dmesg')[-500:]); v.sh('photo /home/a.jpg', 20); d = fetch(v, '/home/a.jpg'); look(t, 'slow', d, (320, 240)); v.close(); ends(t, 'slow', c)
    def bulk(): c = camera.Camera([('jpeg', [(640, 480, [30])]), ('nv12', [(320, 240, [15])])], bulk=True, name='Bulk'); v = machine(t, c, control='nec-usb-xhci,id=xhci'); t.ok('one that sends whenever there is room', wait(lambda: 'Bulk' in v.sh('photo -l'), 8), v.sh('dmesg')[-500:]); v.sh('photo /home/a.jpg', 20); look(t, 'bulk', fetch(v, '/home/a.jpg'), (640, 480)); v.sh('photo /home/a.bmp', 20); look(t, 'bulk, NV12', fetch(v, '/home/a.bmp'), (320, 240)); v.close(); ends(t, 'bulk', c)
    def lossy():
        a, b = camera.Camera(name='Lossy', version=0x150), camera.Camera(name='Second', odd=('no_end',), version=0x110); a.lose = 700; v = machine(t, a, b); t.ok('two of them', wait(lambda: all(n in v.sh('photo -l') for n in ('Lossy', 'Second')), 8), v.sh('photo -l')); l = v.sh('photo -l'); at = {n: re.search(r'(\d): ' + n, l)[1] for n in ('Lossy', 'Second')}
        for i in range(3): v.sh('photo -c %s -w %d -s 640x480 /home/%d.jpg' % (at['Lossy'], i % 2, i), 20); look(t, 'packets are lost: picture %d is whole' % i, fetch(v, '/home/%d.jpg' % i), (640, 480))
        v.sh('photo -c %s -w 4 -s 640x480 /home/a.jpg &' % at['Second']); v.sh('photo -c %s -s 320x240 /home/b.jpg' % at['Lossy'], 20); out = v.sh('photo -c %s -s 1280x720 /home/c.jpg' % at['Second'], 20); t.ok('another size while somebody looks: not now', 'another program uses it' in out, out); out = v.sh('photo -c %s -s 640x480 /home/d.jpg' % at['Second'], 20); t.ok('the same size: at the same time', '640x480' in out, out); look(t, 'the second program', fetch(v, '/home/d.jpg'), (640, 480)); t.eq('it was switched on once', b.began, 1)
        time.sleep(3); look(t, 'the first one', fetch(v, '/home/a.jpg'), (640, 480)); look(t, 'both cameras at once', fetch(v, '/home/b.jpg'), (320, 240)); v.close(); ends(t, 'lossy', a, b)
    def steady():
        c = camera.Camera(name='Steady'); v = machine(t, c); wait(lambda: 'Steady' in v.sh('photo -l'), 8); out = v.sh('photo -w 4 -s 1280x720 /home/a.jpg', 20); m = re.search(r'1280x720, (\d+)\.\d pictures a second', out); t.ok('every picture arrives, thirty in a second', m and 27 <= int(m[1]) <= 32, out); look(t, 'steady', fetch(v, '/home/a.jpg'), (1280, 720)); v.close(); ends(t, 'steady', c)
    all_at_once(usual, slow, bulk, lossy, steady)

@group(70)
def camera_desktop(t):
    """What the desktop shows while a camera is on, the settings, and the permission."""
    from test_apps import make
    c = camera.Camera(); v = machine(t, c, desktop=True); sh = v.sh; seen = lambda: ':camera' in v.texts(part='bar'); wait(lambda: 'Test Camera' in sh('photo -l'), 8); t.ok('nobody looks at the beginning', not seen(), v.texts(part='bar')); sh('photo -w 9 -s 640x480 /home/a.jpg &'); t.ok('the menu bar shows that somebody looks', wait(seen, 6), v.texts(part='bar')); t.shot(v, 'camera')
    sh('/apps/settings &'); v.window('System Settings'); v.press('Sound', nth=0, where=lambda r: r[0] < 530); t.ok('System Settings too', v.sees('Camera') and v.sees('In use'), v.texts()); t.ok('and it disappears', wait(lambda: not seen(), 14), v.texts(part='bar')); t.ok('then the settings have its name', v.sees('Test Camera HD'), v.texts()); t.shot(v, 'camera-settings'); c.pull(); t.ok('pulled out', v.sees('None was found', timeout=6), v.texts()); c.plug(); wait(lambda: 'Test Camera' in sh('photo -l'), 8)
    for id, conf in (('t.eye', 'permissions=files'), ('t.eye2', 'permissions=files,camera')): make(v, id, '/bin/photo', conf); out = sh('xpkg run /tmp/%s -s 320x240 /home/%s.jpg' % (id, id), 20); t.ok('with the permission it sees' if id == 't.eye2' else 'without the permission it sees nothing', '320x240' in out if id == 't.eye2' else 'may not use the camera' in out, out)
    sh('xpkg build /tmp/t.eye2 /home/eye.xvapp; open /home/eye.xvapp'); v.window('Install an Application'); t.ok('the installer says so', v.sees('See with the camera'), v.texts()); v.close(); ends(t, 'desktop', c)
