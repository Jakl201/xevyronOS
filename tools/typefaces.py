#!/usr/bin/env python3
"""The Noto typefaces for writing systems that Xevyron Sans does not have. They are not in the repository: about 50 MB from GitHub.

  python tools/typefaces.py fetch      download what is missing, from the places and with the checksums in third_party/config/typefaces/files.txt
  python tools/typefaces.py check      compare what is there with these checksums

They lie in the folder `typefaces` beside the output of the build. tools/mozilla_large.py puts them into the package of the browser."""
import concurrent.futures, hashlib, os, re, struct, sys, urllib.request
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.dirname(os.path.dirname(os.path.abspath(__file__)))]
import build
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); LIST = ROOT + '/third_party/config/typefaces/files.txt'
HOME = os.environ.get('XEV_TYPEFACES', os.path.join(os.path.dirname(os.path.abspath(build.OUT)), 'typefaces')).replace('\\', '/')

def listed():
    """-> [(name, size, sha256, where it comes from)]"""
    base, out = '', []
    for l in open(LIST, encoding='utf-8'):
        w = l.split()
        if not w or w[0] == '#': continue
        if w[0] == 'from': base = w[1]
        else: out.append((w[2].rsplit('/', 1)[-1], int(w[0]), w[1], base + w[2]))
    return out
def good(name, size, sha):
    p = HOME + '/' + name; return os.path.exists(p) and os.path.getsize(p) == size and hashlib.sha256(open(p, 'rb').read()).hexdigest() == sha
def missing(): return [x for x in listed() if not good(*x[:3])]
def fetch(x):
    name, size, sha, url = x; data = urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'python'}), timeout=120).read()
    if len(data) != size or hashlib.sha256(data).hexdigest() != sha: return '%s is not the file it should be (%d bytes)' % (url, len(data))
    os.makedirs(HOME, exist_ok=True); open(HOME + '/' + name + '.part', 'wb').write(data); os.replace(HOME + '/' + name + '.part', HOME + '/' + name)
def fonts():
    """-> the paths of the typefaces, or an empty list if they have not been fetched"""
    return [] if missing() else [HOME + '/' + x[0] for x in listed() if x[0].endswith(('.ttf', '.ttc'))]
def names(path):
    """-> {number: text} from the first face of a file: 0 copyright, 1 family, 13 licence"""
    d = open(path, 'rb').read(); u = lambda f, o: struct.unpack_from('>' + f, d, o); at = u('I', 12)[0] if d[:4] == b'ttcf' else 0
    o = next(u('I', at + 20 + i * 16)[0] for i in range(u('H', at + 4)[0]) if d[at + 12 + i * 16:at + 16 + i * 16] == b'name'); n, text = u('2H', o + 2); out = {}
    for i in range(n):
        pf, enc, lang, num, size, off = u('6H', o + 6 + i * 12)
        if pf == 3 and lang == 0x409: out[num] = d[o + text + off:o + text + off + size].decode('utf-16-be')
    return out

if __name__ == '__main__':
    if sys.argv[1:] not in (['fetch'], ['check']): sys.exit(__doc__)
    left = missing()
    if sys.argv[1] == 'fetch' and left:
        print('fetching %d files, %.1f MB, to %s' % (len(left), sum(x[1] for x in left) / 1e6, HOME), flush=True)
        with concurrent.futures.ThreadPoolExecutor(6) as ex: wrong = [r for r in ex.map(fetch, left) if r]
        if wrong: sys.exit('\n'.join(wrong))
        left = missing()
    if left: sys.exit('missing or changed: ' + ' '.join(x[0] for x in left))
    print('%d files, all as they should be' % len(listed()))
