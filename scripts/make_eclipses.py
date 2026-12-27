"""Writes assets/dash/eclipses.txt: every eclipse visible from Pune to 2036. Needs the ephem package.
Line: kind time x y r : at that time a dark disc of radius r is x,y from the middle of the sun (s) or moon (m). One line every 10 minutes.
Lengths are in radii of the sun or moon, x right and y up as seen from the ground."""
import ephem, math, calendar
from datetime import datetime, timezone
o = ephem.Observer(); o.lat, o.lon, o.elevation = '18.52', '73.86', 560; o.pressure = 0
S, M = ephem.Sun(), ephem.Moon()
def at(t):
    o.date = ephem.Date(datetime.fromtimestamp(t, timezone.utc).replace(tzinfo=None)); S.compute(o); M.compute(o)
def rel(a_az, a_alt, b): return (math.remainder(a_az-b.az, 2*math.pi)*math.cos(b.alt), a_alt-b.alt)
def solar(t):       # moon relative to the sun
    at(t); x, y = rel(M.az, M.alt, S); return x/S.radius, y/S.radius, M.radius/S.radius, S.alt
def lunar(t):       # the earth's shadow relative to the moon, both as seen from the earth's centre
    at(t); g, h = ephem.Sun(), ephem.Moon(); g.compute(o.date); h.compute(o.date)
    d = h.earth_distance*149597870.7; pm = 6378.14/d; ps = 6378.14/(g.earth_distance*149597870.7); r = 1.0128*pm+ps-g.radius    # umbra, enlarged a little by the air
    a, b = (g.g_ra+math.pi, -g.g_dec); dx = math.remainder(a-h.g_ra, 2*math.pi)*math.cos(h.g_dec); dy = b-h.g_dec
    H = o.sidereal_time()-h.g_ra; q = math.atan2(math.sin(H), math.tan(o.lat)*math.cos(h.g_dec)-math.sin(h.g_dec)*math.cos(H)); e, n = dx, dy     # east is left when facing the moon
    X, Y = -(e*math.cos(q)-n*math.sin(q)), e*math.sin(q)+n*math.cos(q); return X/h.radius, Y/h.radius, r/h.radius, M.alt
out = []; t0 = calendar.timegm((2026, 12, 25, 0, 0, 0)); t1 = calendar.timegm((2036, 12, 31, 0, 0, 0))
for kind, f in ('sun', solar), ('moon', lunar):
    t = t0
    while t < t1:
        x, y, r, alt = f(t); gap = math.hypot(x, y)-r-1
        if gap > 0: t += max(60, int(gap*450)); continue
        a = t; best = (9, 0, 0)
        while True:
            x, y, r, alt = f(t); g = math.hypot(x, y)-r-1
            if g > 0: break
            if alt > 0: best = min(best, (g, t, alt))
            t += 60
        while math.hypot(*f(a)[:2])-f(a)[2]-1 < 0: a -= 60
        if best[1]:
            size = min(1, -best[0]/2)
            if size < .1: t += 86400; continue
            for u in range(a, t+600, 600): x, y, r, _ = f(u); out.append((u, f'{kind[0]} {u} {x:.2f} {y:.2f} {r:.2f}'))
            z = lambda s: datetime.fromtimestamp(s+19800, timezone.utc).strftime('%d %b %Y %H:%M'); print(kind, z(a), 'to', z(t)[-5:], 'IST, best seen', z(best[1])[-5:], f'covered {size:.0%} height {math.degrees(best[2]):.0f}')
        t += 86400
open('assets/dash/eclipses.txt', 'w').write('\n'.join(l for _, l in sorted(out))+'\n')
