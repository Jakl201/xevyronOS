# The groups for printing: a program in the shell and printers in a model network. See printer.py
import io, os, re, struct, time
import novafs, printer
from testkit import *

def pdf_ok(d):
    """A PDF as strict readers want it: every place in the table is that of its object"""
    at = int(re.search(rb'startxref\s+(\d+)\s+%%EOF\s*$', d)[1]); x = re.match(rb'xref\n0 (\d+)\n0000000000 65535 f \n((?:\d{10} 00000 n \n)*)trailer<</Size (\d+)/Root 1 0 R>>', d[at:]); places = [int(l[:10]) for l in x[2].splitlines()]
    return int(x[1]) == int(x[3]) == len(places) + 1 and all(d[p:].startswith(b'%d 0 obj' % (i + 1)) for i, p in enumerate(places)) and all(int(n) == len(s) for n, s in re.findall(rb'/Length (\d+)>>stream\n(.*?)\nendstream', d, re.S))
def with_files(name, files):
    img = own_image(name, ({},)); f, off, _ = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off)
    for n, d in files.items(): fs.write('users/user/src/' + n, d)
    fs.close(); f.close(); return img
def online(v): return wait(lambda: '192.168.178.23' in v.sh('ifconfig'), 10)

@group(120)
def printing(t):
    """print: finds printers by itself, tells what they can do, and gives them PDF files, pictures and texts; printers that lie, refuse, sleep or are not there"""
    from PIL import Image
    jpeg = io.BytesIO(); Image.new('RGB', (60, 40), (200, 30, 30)).save(jpeg, 'JPEG'); jpeg = jpeg.getvalue(); pdf = b'%PDF-1.4\n' + os.urandom(3000000) + b'\n%%EOF'; text = 'Grüße (1) \\ „so“ 世\n\ttab\n' + 'x' * 85 + '\n' + ''.join('line %d\n' % i for i in range(100))
    office = printer.Printer('Office Printer'); shy = printer.Printer('Büro. 2. Stock (Farbe)', formats=('application/pdf', 'image/urf'), shy=True, later=True, path='printers/two', duplex=False); old = printer.Printer('Inkjet', formats=('image/urf', 'image/jpeg'), color=True); full = printer.Printer('Full', says=0x506)
    junk = [b'', b'\0' * 11, b'\0\0\x84\0\0\0\xff\xff\0\0\0\0' + b'\xc0\x0c' * 40, b'\0\0\x84\0\0\0\0\1\0\0\0\0' + b'\x3f' * 60, os.urandom(300), b'\0\0\x84\0\0\0\0\1\0\0\0\0\4_ipp\4_tcp\5local\0\0\x0c\0\1\0\0\0\x0a\0\x0a\5Ghost\xc0\x0c']
    net = printer.Office([office, shy, old, full], noise=junk)
    v = t.vm(image=with_files('printing', {'a.pdf': pdf, 'b.jpg': jpeg, 'c.txt': text.encode(), 'bin': b'a\0b', 'empty': b''}), snapshot=False, cmdline='nogui', wire=net.port); t.ok('the network is there', online(v)); sh = lambda c, s=30: v.sh(c, s); sh('cd /home/src')
    out = sh('print'); lines = out.strip().splitlines(); t.ok('the list', len(lines) == 4 and all(all(w in l for w in ws) for l, ws in zip(lines, (('Büro. 2. Stock (Farbe)', '192.168.178.', 'color, PDF'), ('Full', 'both sides, PDF'), ('Inkjet', 'JPEG only'), ('Office Printer', 'color, both sides, PDF')))), out)
    names = [l.strip('\r').split('\t') for l in sh('print -t').strip('\r\n').splitlines()]; t.eq('and for programs', names, [['Büro. 2. Stock (Farbe)', 'ipp://192.168.178.41:631/printers/two', 'pdf color '], ['Full', 'ipp://192.168.178.43:631/ipp/print', 'pdf jpeg color duplex '], ['Inkjet', 'ipp://192.168.178.42:631/ipp/print', 'jpeg color duplex '], ['Office Printer', 'ipp://192.168.178.40:631/ipp/print', 'pdf jpeg color duplex ']])
    t.ok('questions go to the group, from a port of its own', net.questions and all(q[0] == 255 and q[1] != 5353 for q in net.questions), net.questions[:3])
    out = sh('print a.pdf'); t.ok('with several printers it asks which one', 'which one' in out and not office.jobs, out)
    out = sh('print -p office -n 3 -2 -g a.pdf'); j = (office.jobs or [{}])[-1]; t.ok('a PDF of three megabytes arrives as it was', j.get('document') == pdf and 'has accepted the document, number 101' in out, (out, office.faults, len(j.get('document', b''))))
    t.eq('with copies, both sides and without color', [j.get(k) for k in ('copies', 'sides', 'print-color-mode', 'document-format', 'job-name', 'requesting-user-name')], [3, 'two-sided-long-edge', 'monochrome', 'application/pdf', 'a.pdf', 'user'])
    out = sh('print -p "Büro. 2. Stock (Farbe)" -j "Zwei Wörter" a.pdf'); j = (shy.jobs or [{}])[-1]; t.ok('a printer that tells everything one by one and answers in pieces', j.get('document') == pdf and j.get('job-name') == 'Zwei Wörter' and 'copies' not in j and 'sides' not in j and j.get('printer-uri') == 'ipp://printer-1.local:631/printers/two', (out, shy.faults, {k: x for k, x in j.items() if k != 'document'}))
    sh('print -p ink b.jpg'); t.ok('a picture', old.jobs and old.jobs[-1]['document'] == jpeg and old.jobs[-1]['document-format'] == 'image/jpeg', old.faults); out = sh('print -p ink a.pdf'); t.ok('what a printer cannot read is not sent', 'does not take PDF files' in out and len(old.jobs) == 1, out)
    out = sh('print -p office c.txt'); d = office.jobs[-1]['document']; t.ok('a text becomes a PDF', pdf_ok(d) and b'/Count 2' in d and b'(Gr\xfc\xdfe \\(1\\) \\\\ \x84so\x93 ?) Tj' in d and b'(        tab) Tj' in d and b'(' + b'x' * 80 + b') Tj T*\n(xxxxx) Tj' in d and '1 of its letters is not' in out, (out, d[:600]))
    out = sh('echo one line | print -p office -'); t.ok('from another program', b'(one line) Tj' in office.jobs[-1]['document'] and office.jobs[-1]['job-name'] == 'Document', out)
    for what, c, want in (('something else', 'print -p office bin', 'is no PDF, no JPEG and no text'), ('nothing', 'print -p office empty', 'is empty'), ('no such file', 'print -p office none', 'no such file'), ('no such printer', 'print -p Nobody a.pdf', 'no printer is called Nobody'), ('more than one fits', 'print -p f a.pdf', 'more than one'), ('a printer that refuses', 'print -p Full b.jpg', 'accepts no documents'),
                      ('one side only', 'print -2 -p Stock a.pdf', 'on one side only'), ('no printer at the address', 'print -p ipp://192.168.178.41:80/x a.pdf', 'does not answer'), ('a wrong path', 'print -p ipp://192.168.178.40/x a.pdf', 'HTTP 404'), ('too many copies', 'print -n 1000 a.pdf', '1 to 999')): out = sh(c); t.ok(what + ' is said', want in out, out)
    out = sh('print -t -p ipp://192.168.178.40/ipp/print').rstrip('\n').split('\t'); t.eq('its papers, the usual one first', out[2:], ['pdf jpeg color duplex ', 'iso_a4_210x297mm iso_a4_210x297mm na_letter_8.5x11in']); sh('print -p office -m na_letter_8.5x11in a.pdf'); t.eq('a paper', office.jobs[-1].get('media'), 'na_letter_8.5x11in')
    n = len(office.jobs); out = sh('print -p ipp://192.168.178.40 b.jpg'); t.ok('by its address, without looking around', len(office.jobs) == n + 1, out); office.lies = True; out = sh('print -p ipp://192.168.178.40 a.pdf'); t.ok('a damaged answer does no harm', 'segfault' not in v.log.decode(errors='replace') and len(office.jobs) == n + 1, out)
    out = sh('print'); t.ok('nor one to the question who is there', 'Full' in out and 'Office' not in out and 'Ghost' not in out and 'segfault' not in v.log.decode(errors='replace'), out); v.close()
    net = printer.Office([]); v = t.vm(image=with_files('printing0', {}), snapshot=True, cmdline='nogui', wire=net.port); online(v); out = v.sh('print'); t.ok('no printer', 'no printer answers' in out, out)
