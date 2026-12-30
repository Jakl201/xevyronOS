"""What happens to the driver for sound in the model: python tools/hwmodel/hda_scenes.py NAME prints one line of JSON for each check."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hda_model import *

INTERNAL, JACK_MIC, LINE = 1000, 5000, 9000
def pattern(d, base): return isinstance(d, list) and all(base <= v < base + 1000 for v in d) and all((b - a) % 1000 == 1 for a, b in zip(d, d[1:]))
def heard(what, d, base): ok(what, pattern(d, base), d if isinstance(d, int) else [(i, d[i - 2:i + 3]) for i in range(len(d)) if not base <= d[i] < base + 1000 or i and (d[i] - d[i - 1]) % 1000 != 1][:4])
def off(m, what='nobody listens any more'): eq(what, ([x.run for x in m.streams[:m.inputs]], [hex(i) for i, n in m.nodes.items() if n.pin & IN and n.control]), ([False] * m.inputs, []))
def play(f):
    """A scene that is a program"""
    def g(m): m.program = lambda: f(m)
    g.__name__ = f.__name__; return g
def listens(base, name):
    def f(m):
        off(m, 'nobody listens at the beginning'); eq('its name', (m.info()['present'], m.info()['device']), (1, name)); h = m.open('microphone'); off(m, 'opening it alone switches nothing on'); t = m.now; d = m.much(h, 48000)
        heard('one second without a gap', d, base); ok('it takes one second', .97 < (m.now - t) / S < 1.06, (m.now - t) / S); eq('it says that somebody listens', m.info()['recording'], 1); m.lib.shim_close(h); off(m); eq('and that nobody does', m.info()['recording'], 0)
        h = m.open('microphone'); heard('a second time', m.much(h, 9000), base); m.lib.shim_close(h); off(m)
    return play(f)
scene('laptop')(listens(INTERNAL, 'Internal Microphone'))
scene('laptop_with_headset', plugged=True)(listens(JACK_MIC, 'Microphone'))
scene('desktop', codec=desktop, plugged=True)(listens(JACK_MIC, 'Microphone'))
scene('desktop_that_cannot_tell', codec=desktop, plugged=True, sense=False)(listens(JACK_MIC, 'Microphone'))
scene('second_converter', codec=direct)(listens(INTERNAL, 'Internal Microphone'))
@scene(codec=laptop)
@play
def plugged_in_later(m):
    h = m.open('microphone'); heard('the one that is built in', m.much(h, 5000), INTERNAL); m.nodes[0x18].plugged = True; heard('stays the one until the end', m.much(h, 5000), INTERNAL); m.lib.shim_close(h)
    h = m.open('microphone'); heard('then the headset', m.much(h, 5000), JACK_MIC); m.lib.shim_close(h); m.nodes[0x18].plugged = False; h = m.open('microphone'); heard('and without it again the one that is built in', m.much(h, 5000), INTERNAL); m.lib.shim_close(h); off(m)
@scene(codec=laptop, internal=False)
@play
def nothing_plugged_in(m): h = m.open('microphone'); d = m.much(h, 5000); eq('silence, no error', set(d), {0}); eq('it waits for a microphone', m.info()['device'], 'Microphone'); m.lib.shim_close(h); off(m)
@scene(codec=deaf)
@play
def no_microphone(m): eq('there is none', m.info()['present'], 0); h = m.open('microphone'); eq('reading says so', m.get(h, 100), -19); m.lib.shim_close(h); sounds(m)
@scene(inputs=0)
@play
def only_plays(m): eq('a controller without streams for recording', m.info()['present'], 0); sounds(m)
@scene()
@play
def two_programs(m):
    a = m.open('microphone'); one = m.much(a, 10000); b = m.open('microphone'); both = []
    for _ in range(20): x, y = m.much(a, 1000), m.much(b, 1000); one += x; both += y
    heard('the first', one, INTERNAL); heard('the second', both, INTERNAL); m.lib.shim_close(a); heard('the second goes on', both + m.much(b, 20000), INTERNAL); eq('and is still listening', m.info()['recording'], 1); m.lib.shim_close(b); off(m)
@scene()
@play
def slow_program(m):
    a, b = m.open('microphone'), m.open('microphone'); m.much(a, 500); m.much(b, 500); fast = []
    for _ in range(60): fast += m.much(a, 1600)
    heard('a slow one does not disturb the others', fast, INTERNAL); eq('what is kept for it has a limit', m.lib.shim_ready(b), 16384 * 4); heard('and has no gap', m.much(b, 16384), INTERNAL); heard('then it goes on with what is said now', m.much(b, 5000), INTERNAL); m.lib.shim_close(a); m.lib.shim_close(b); off(m)
@scene()
@play
def without_waiting(m):
    h = m.open('microphone', wait=False); eq('one can read, or it would never begin', m.lib.shim_poll(h), 1); eq('nothing yet', m.get(h, 100), -11); eq('and one is told to wait', m.lib.shim_poll(h), 0); m.sleep(50 * MS); eq('then there is something', m.lib.shim_poll(h), 1)
    n = m.lib.shim_ready(h); d = m.get(h, 100000); eq('all of it at once', len(d) * 4, n); heard('in order', d, INTERNAL); eq('nothing is left', (m.lib.shim_ready(h), m.lib.shim_poll(h)), (0, 0)); m.lib.shim_close(h); off(m)
def sounds(m):
    f = m.open('audio'); want = [1 + i % 20000 for i in range(30000)]; m.put(f, want); m.lib.shim_close(f); m.sleep(1500 * MS); d = [v[0] for p in m.played for v in struct.iter_unpack('<hh', p)]; first = next((i for i, v in enumerate(d) if v), 0)
    ok('what is played comes out without a gap', first and len([v for v in d if v]) > 25000 and all(b >= a or b < 300 for a, b in zip(d[first + 1500:first + 18000], d[first + 1501:first + 18001])), (first, len(d)))
@scene()
@play
def both_directions(m):
    f, h = m.open('audio'), m.open('microphone'); got = m.much(h, 3000); m.put(f, [9000] * 6000)
    for _ in range(40): m.put(f, [9000] * 1200); got += m.much(h, 1200)
    heard('it hears while it plays', got, INTERNAL); loud = [v[0] for p in m.played for v in struct.iter_unpack('<hh', p)]; ok('and plays while it hears', len(loud) > 40000 and loud[20000:40000].count(0) == 0, (len(loud), loud[20000:40000].count(0)))
    m.lib.shim_close(h); off(m); m.put(f, [9000] * 5000); m.sleep(100 * MS); eq('playing goes on afterwards', m.info()['playing'], 1); m.lib.shim_close(f); m.sleep(1200 * MS); eq('and comes to its end', m.info()['playing'], 0)
@scene()
@play
def listening_begins_while_it_plays(m):
    f = m.open('audio'); m.put(f, [9000] * 16000)
    for i in range(30):
        h = m.open('microphone'); got = m.much(h, 600); m.put(f, [9000] * 1800); got += m.much(h, 1500); m.lib.shim_close(h); before = len(m.played); m.put(f, [9000] * 1200)
        pattern(got, INTERNAL) or heard('time %d' % i, got, INTERNAL)
        if len(m.played) == before and i > 3: m.sleep(60 * MS); len(m.played) > before or ok('it still plays at time %d' % i, False)
    off(m); loud = [v[0] for p in m.played for v in struct.iter_unpack('<hh', p)]; ok('neither beginning nor end of listening disturbs what plays', len(loud) > 40000 and loud[20000:40000].count(0) == 0, (len(loud), loud[20000:40000].count(0))); m.lib.shim_close(f); m.sleep(1200 * MS); eq('and it comes to its end', m.info()['playing'], 0)
@scene(crowded=True)
@play
def both_at_once(m):
    """The periods of both streams end together, one of them while the driver looks after the other: it is not told again"""
    f = m.open('audio'); m.put(f, [9000] * 16000); m.sleep(50 * MS); h = m.open('microphone'); got = m.much(h, 1000)
    for i in range(60): m.put(f, [9000] * 1000); got += m.much(h, 1000)
    heard('it hears', got, INTERNAL); loud = [v[0] for p in m.played for v in struct.iter_unpack('<hh', p)]; ok('and plays', len(loud) > 40000 and loud[20000:40000].count(0) == 0, (len(loud), loud[20000:40000].count(0))); ok('it did happen', m.crowds > 20, m.crowds); m.lib.shim_close(h); m.lib.shim_close(f); m.sleep(1200 * MS); off(m)
@scene()
@play
def no_memory(m):
    h = m.open('microphone'); m.number('shim_fail', 1); eq('no room for the program', m.get(h, 100), -12); m.number('shim_fail', 2); eq('no room for what it hears', m.get(h, 100), -12); off(m); heard('the next try works', m.much(h, 3000), INTERNAL); m.lib.shim_close(h); off(m)
@scene()
@play
def often(m):
    held = m.number('shim_heap')
    for i in range(60): h = m.open('microphone'); d = m.much(h, 700); pattern(d, INTERNAL) or heard('time %d' % i, d, INTERNAL); m.lib.shim_close(h)
    ok('sixty times', True); eq('no memory is lost', m.number('shim_heap'), held); off(m)
if __name__ == '__main__': main(Card)
