"""Draws the idea-of-the-day figures and the moon into assets/dash/. Run from the project folder.
Each figure is 992x400. The earlier science set is in research/make_figures_science.py."""
import math, os, random
from PIL import Image, ImageDraw, ImageFont, ImageOps
OUT = 'assets/dash/'
class Fig:
    def __init__(s):
        s.k, s.size = 3, (992, 400)
        s.im = Image.new('L', (s.size[0]*3, s.size[1]*3), 255); s.d = ImageDraw.Draw(s.im)
    def w(s, w): return max(1, round(w*s.k))
    def P(s, pts): return [(x*s.k, y*s.k) for x, y in pts]
    def line(s, pts, w=6, c=0):
        p = s.P(pts); s.d.line(p, fill=c, width=s.w(w), joint='curve'); r = s.w(w)/2
        for x, y in (p[0], p[-1]): s.d.ellipse((x-r, y-r, x+r, y+r), fill=c)
    def poly(s, pts, c=0): s.d.polygon(s.P(pts), fill=c)
    def rect(s, x0, y0, x1, y1, c=0): s.d.rectangle([x0*s.k, y0*s.k, x1*s.k, y1*s.k], fill=c)
    def dot(s, x, y, r, c=0): s.d.ellipse([(x-r)*s.k, (y-r)*s.k, (x+r)*s.k, (y+r)*s.k], fill=c)
    def ring(s, x, y, r, w=6, c=0, fill=None):
        s.d.ellipse([(x-r)*s.k, (y-r)*s.k, (x+r)*s.k, (y+r)*s.k], outline=c, width=s.w(w), fill=fill)
    def arc(s, x, y, r, a0, a1, w=6, c=0): s.d.arc([(x-r)*s.k, (y-r)*s.k, (x+r)*s.k, (y+r)*s.k], a0, a1, fill=c, width=s.w(w))
    def arrow(s, x0, y0, x1, y1, w=6, c=0, h=22):
        a = math.atan2(y1-y0, x1-x0); s.line([(x0, y0), (x1-h*.7*math.cos(a), y1-h*.7*math.sin(a))], w, c)
        s.poly([(x1, y1)]+[(x1-h*1.5*math.cos(a+t), y1-h*1.5*math.sin(a+t)) for t in (.42, -.42)], c)
    def dash(s, x0, y, x1, w=3, c=120, n=28):
        for i in range(n):
            a = x0+(x1-x0)*i/n; s.line([(a, y), (a+(x1-x0)/n*.5, y)], w, c)
    def text(s, x, y, t, px=34, a='ls', c=0, f='SemiBold'):
        s.d.text((x*s.k, y*s.k), t, font=ImageFont.truetype(f'{OUT}BarlowCondensed-{f}.ttf', round(px*s.k)), fill=c, anchor=a)
def curve(f, a, b, n=200): return [(a+(b-a)*i/n, f(a+(b-a)*i/n)) for i in range(n+1)]

def password(f):
    for y, n, t in (30, 8, '209 billion combinations'), (225, 12, '95 quadrillion combinations'):
        for i in range(n):
            x = i*83; f.rect(x, y, x+74, y+86); f.dot(x+37, y+43, 11, 255)
        f.text(0, y+134, f'{n} letters', f='Bold'); f.text(150, y+134, t, c=70)
def battery(f):
    g = lambda x: 70 if x < 640 else 70+270*(1-math.exp(-(x-640)/110))
    f.poly([(0, 360)]+curve(g, 0, 992)+[(992, 360)]); f.text(30, 130, 'Fast', 44, c=255, f='Bold'); f.text(850, 250, 'Slow', 44, f='Bold')
    for x, t, a in (0, 'Empty', 'ls'), (640, '80%', 'ms'), (992, 'Full', 'rs'): f.text(x, 392, t, 30, a)
    f.line([(640, 40), (640, 360)], 3, 130); f.text(0, 34, 'Charging speed', 32, c=70)
def phone(f, x, y, h=150):
    w = h*.52; f.d.rounded_rectangle([(x-w/2)*f.k, (y-h/2)*f.k, (x+w/2)*f.k, (y+h/2)*f.k], 14*f.k, fill=0); f.rect(x-w/2+8, y-h/2+18, x+w/2-8, y+h/2-22, 255); f.dot(x, y+h/2-11, 5, 255)
def upi(f):
    f.d.rounded_rectangle([386*f.k, 30*f.k, 606*f.k, 170*f.k], 16*f.k, fill=0); f.text(496, 118, 'NPCI', 54, 'ms', 255, 'Bold')
    phone(f, 80, 100); phone(f, 912, 100); f.text(80, 214, 'You', a='ms'); f.text(912, 214, 'Shop', a='ms')
    f.arrow(146, 100, 370, 100); f.arrow(622, 100, 846, 100); f.text(256, 82, 'Pay', a='ms'); f.text(736, 82, 'Paid', a='ms')
    for x, t, l in (290, 'Your bank', 'Takes it out'), (702, "Shop's bank", 'Adds it'):
        f.poly([(x-80, 306), (x, 262), (x+80, 306)]); f.rect(x-80, 362, x+80, 374)
        for i in range(4): f.rect(x-66+i*38, 312, x-48+i*38, 358)
        s = -1 if x < 496 else 1; f.arrow(496+s*50, 176, x-s*40, 256); f.text(x+s*96, 334, t, a='rs' if s < 0 else 'ls', f='Bold'); f.text(x+s*96, 372, l, 30, 'rs' if s < 0 else 'ls', 70)
def noise(f):
    w = lambda x: 62*math.sin(x/19)+26*math.sin(x/8+1)
    for x0, sg, t in (0, 1, 'Noise outside'), (370, -1, 'Its mirror image'), (740, 0, 'What you hear'):
        f.line([(x0, 210), (x0+252, 210)], 2, 170); f.line(curve(lambda x: 210-sg*w(x-x0), x0, x0+252, 260), 8); f.text(x0+126, 384, t, a='ms')
    f.text(311, 232, '+', 80, 'ms', f='Bold'); f.text(681, 232, '=', 80, 'ms', f='Bold')
def eye(f, x, y, shut):
    b = [(x-95+i*4.75, y-62*math.sin(math.pi*i/40)) for i in range(41)]; l = [(p, 2*y-q) for p, q in b]
    if shut:
        f.line(l, 9)
        for i in (6, 13, 20, 27, 34):
            p, q = l[i]; f.line([(p, q), (p+(p-x)*.28, q+34)], 9)
    else: f.line(b, 9); f.line(l, 9); f.dot(x, y, 36); f.dot(x+12, y-12, 10, 255)
def incognito(f):
    for x, shut, a, b in (160, 1, 'Someone who picks', 'up your phone'), (496, 0, 'Websites', 'you visit'), (832, 0, 'Your internet', 'provider'):
        eye(f, x, 130, shut); f.text(x, 270, a, a='ms'); f.text(x, 310, b, a='ms'); f.text(x, 372, "Can't see" if shut else 'Can see', 40, 'ms', f='Bold')
def maps(f):
    f.rect(0, 110, 992, 290, 0)
    for i in range(14): f.rect(12+i*72, 197, 52+i*72, 203, 255)
    def car(x, y): f.d.rounded_rectangle([(x-32)*f.k, (y-22)*f.k, (x+32)*f.k, (y+22)*f.k], 10*f.k, fill=255); f.rect(x-10, y-15, x+12, y+15, 120)
    for i in range(6): car(50+i*76, 153); car(40+i*78, 247)
    for x, y in (640, 153), (900, 153), (760, 247): car(x, y); f.line([(x-52, y-10), (x-92, y-10)], 4, 255); f.line([(x-52, y+10), (x-80, y+10)], 4, 255)
    f.text(0, 84, 'Phones crawling: jam', f='Bold'); f.text(992, 84, 'Phones moving: clear', a='rs', f='Bold'); f.text(0, 340, '6 km/h', c=70); f.text(992, 340, '48 km/h', a='rs', c=70)
def wifi(f):
    for y, h, end, t in (100, 78, 760, '5 GHz: faster, fades sooner'), (290, 40, 992, '2.4 GHz: slower, reaches further'):
        f.poly([(110, y-h/2), (end, y-3), (end, y+3), (110, y+h/2)]); f.text(150, y-h/2-16, t, f='Bold')
    for x in 590, 830: f.rect(x, 0, x+22, 356, 165)
    f.rect(30, 60, 84, 330); [f.dot(57, 300-i*30, 7, 255) for i in range(3)]; f.line([(42, 60), (24, 6)], 7); f.line([(72, 60), (90, 6)], 7)
    for x, t in (57, 'Router'), (601, 'Wall'), (841, 'Wall'): f.text(x, 394, t, 30, 'ms', 70)
def chatbot(f):
    f.text(0, 150, 'The match was', 62, f='Bold'); f.rect(372, 94, 502, 164, 0); f.text(437, 148, '?', 60, 'ms', 255, 'Bold')
    for i, (t, p) in enumerate((('close', 41), ('cancelled', 27), ('brilliant', 18), ('banana', 0))):
        y = 34+i*96; f.text(560, y+34, t); f.rect(700, y, 700+p*4.8, y+48) if p else f.rect(700, y, 704, y+48); f.text(720+p*4.8, y+37, f'{p}%' if p else 'almost never', 36, c=0 if p else 70, f='Bold')
    f.text(0, 260, 'Example guesses for', c=70); f.text(0, 300, 'the next word', c=70)
def usb(f):
    for i, (t, s, v) in enumerate((('Basic cable', '0.48 Gbps', .48), ('Better cable', '10 Gbps', 10), ('Thunderbolt 4', '40 Gbps', 40))):
        y = 20+i*130; f.d.rounded_rectangle([0, y*f.k, 90*f.k, (y+44)*f.k], 22*f.k, outline=0, width=f.w(7)); f.rect(22, y+18, 68, y+26)
        f.text(116, y+36, t, f='Bold'); w = v/40*520; f.rect(330, y, 330+w, y+48); f.text(348+w, y+37, s, 36)
def cloud(f):
    phone(f, 60, 200, 170); f.text(60, 340, 'You', a='ms')
    f.line([(290, 300), (330, 110)], 6); f.line([(370, 300), (330, 110)], 6); f.line([(304, 236), (356, 236)], 5); f.line([(314, 180), (346, 180)], 5); f.dot(330, 104, 11)
    for r in 34, 58: f.arc(330, 104, r, 215, 325, 5); f.arc(330, 104, r, 145-110+180, 325, 5)
    f.text(330, 340, 'Mast', a='ms'); f.line(curve(lambda x: 300+22*math.sin((x-380)/40), 380, 640), 8); f.text(510, 380, 'Cables', a='ms')
    f.dash(126, 160, 270, 5, 0, 7)
    f.rect(650, 60, 992, 304)
    for i in range(5):
        for j in range(4): f.rect(672+i*62, 82+j*54, 720+i*62, 120+j*54, 255); f.dot(684+i*62, 101+j*54, 5); f.line([(698+i*62, 101+j*54), (712+i*62, 101+j*54)], 3)
    f.text(821, 346, 'Rows of computers', a='ms')
def restart(f):
    random.seed(4)
    for x0, full, t in (0, 1, 'Before: memory full of leftovers'), (592, 0, 'After: a clean start'):
        for i in range(8):
            for j in range(6):
                x, y = x0+i*50, 20+j*50; on = random.random() < .88 if full else (j == 0 and i < 5); f.rect(x, y, x+43, y+43, random.choice([0, 0, 90, 150]) if on and full else 0 if on else 228)
        f.text(x0+196, 372, t, a='ms')
    f.arc(496, 166, 46, 300, 600, 10); f.line([(496, 104), (496, 160)], 10)
def gps(f):
    px, py = 496, 296
    for x, y, t, tx, ty, al in (130, 70, '0.071 s', 250, 210, 'rs'), (496, 40, '0.067 s', 512, 170, 'ls'), (862, 70, '0.069 s', 742, 210, 'ls'):
        d = math.hypot(px-x, py-y); n = 12
        for i in range(1, n): u, v = i/n, (i+.5)/n; f.line([(x+(px-x)*u, y+(py-y)*u), (x+(px-x)*v, y+(py-y)*v)], 4, 110)
        f.rect(x-24, y-20, x+24, y+20); f.rect(x-90, y-15, x-34, y+15); f.rect(x+34, y-15, x+90, y+15); f.line([(x-34, y), (x+34, y)], 5); f.text(tx, ty, t, 38, al, f='Bold')
    phone(f, px, 312, 120); f.line([(0, 376), (992, 376)], 5); f.text(px+50, 356, 'You', f='Bold')
def photo(f):
    def scene(n):
        im = Image.new('L', (n*46, n*30)); d = ImageDraw.Draw(im); W, H = im.size
        for y in range(H): d.line([(0, y), (W, y)], fill=int(150+100*y/H))
        d.ellipse([W*.66, H*.12, W*.82, H*.36], fill=255); d.polygon([(0, H), (0, H*.75), (W*.3, H*.28), (W*.62, H)], fill=70); d.polygon([(W*.3, H), (W*.68, H*.45), (W, H*.85), (W, H)], fill=20)
        d.polygon([(W*.3, H*.28), (W*.235, H*.38), (W*.29, H*.4), (W*.33, H*.44), (W*.365, H*.385)], fill=245); return im
    big = scene(40); w, h = round(460*f.k), round(320*f.k)
    f.im.paste(big.resize((w, h), Image.LANCZOS), (0, 0)); f.im.paste(big.resize((36, 25), Image.BOX).resize((w, h), Image.NEAREST), (round(532*f.k), 0))
    f.text(230, 372, 'Your photo', a='ms'); f.text(762, 372, 'After squeezing', a='ms')
def paper(f):
    random.seed(2)
    for i, up in enumerate((1, 1, 0, 0, 1)):
        cx = 100+i*198; f.ring(cx, 200, 88, 6, 0, 235)
        for _ in range(34):
            for top in (1, 0):
                r = 70*math.sqrt(random.random()); a = random.random()*math.pi; x, y = cx+r*math.cos(a), 200+(-1 if top else 1)*(8+r*.92*math.sin(a)); dark = top != up
                f.dot(x, y, 10, 0) if dark else f.ring(x, y, 10, 3, 0, 255)
        f.rect(cx-92, 60, cx+92, 88, 255 if up else 0); f.line([(cx-92, 60), (cx+92, 60), (cx+92, 88), (cx-92, 88), (cx-92, 60)], 3)
    f.text(0, 40, 'What you see', c=70); f.text(0, 372, 'White specks up: a white dot. Black specks up: a black dot.', f='Bold')
def lighthouse(f):
    X, Y, L = 70, 178, 330
    for k in range(-8, 9):
        y = Y+k*19; f.line([(X, Y), (L, y)], 2, 150); f.line([(L+30, y), (992, y)], 5)
    hs = [38, 66, 92, 116, 138, 158]; f.poly([(L-8, Y-38)]+[(L-8+44*math.cos(a/20*math.pi/2), Y+38*math.sin(a/20*math.pi/2)) for a in range(-20, 21)]+[(L-8, Y+38)])
    for a, b in zip(hs, hs[1:]):
        for g in -1, 1: f.poly([(L-8, Y+g*(a+4)), (L+34, Y+g*(a+4)), (L+22, Y+g*b*.99), (L-8, Y+g*b)])
    f.dot(X, Y, 26); f.dot(X, Y, 17, 255); f.dot(X, Y, 9)
    f.text(X, 380, 'Lamp', a='ms', f='Bold'); f.text(L+10, 380, 'Rings of glass', a='ms', f='Bold'); f.text(992, 380, 'One flat, powerful beam', a='rs', f='Bold')
def flytrap(f):
    for x, a, n, t, u in (150, 52, 1, 'First touch', 'Wait'), (496, 9, 2, 'Again within 20 s', 'Snap shut'), (842, 5, 5, 'Five more touches', 'Start eating'):
        for g in -1, 1:
            r = math.radians(a); q = [(150*t_/20, 30*math.sin(math.pi*t_/20)) for t_ in range(21)]; T = lambda u_, v: (x+g*(u_*math.sin(r)+v*math.cos(r)), 250-u_*math.cos(r)+v*math.sin(r))
            f.poly([T(u_, v+7) for u_, v in q]+[T(u_, v-7) for u_, v in reversed(q)])
            if a > 40: [f.line([T(u_, 26), T(u_+4, 2)], 4) for u_ in (60, 90)]; f.line([T(148, 2), T(176, -26)], 6); f.line([T(120, 16), T(150, -16)], 5)
            else: f.line([T(148, 2), T(172, -30)], 6); f.line([T(126, 14), T(152, -26)], 5)
        f.line([(x, 250), (x, 290)], 14)
        fx, fy = (x-52, 178) if n == 1 else (x, 176); f.dot(fx, fy, 15, 0 if n == 1 else 120); f.line([(fx-10, fy-8), (fx-30, fy-26)], 6, 120); f.line([(fx+10, fy-8), (fx+30, fy-26)], 6, 120) if n == 1 else None
        f.text(x, 340, t, 34, 'ms', 70); f.text(x, 384, u, 42, 'ms', f='Bold')
def drop(f):
    cx, cy, r = 170, 214, 96; mid = lambda x: cy+20*math.sin(max(0, x-cx)/120); hw = lambda x: math.sqrt(max(0, r*r-(x-cx)**2)) if x < cx else max(2.6, r*math.exp(-((x-cx)/150)**1.5))
    for k, c in (1, 0), (.8, 255), (.62, 0), (.44, 255), (.26, 0):
        xs = [cx-r*k+i*3 for i in range(int((640*(1 if k == 1 else k*.6)+r*k)/3))]; g = lambda x: hw(x) if k == 1 else hw(cx+(x-cx)/k)*k
        f.poly([(x, mid(x)-g(x)) for x in xs]+[(x, mid(x)+g(x)) for x in reversed(xs)], c)
    f.d.rounded_rectangle([112*f.k, 28*f.k, 228*f.k, 92*f.k], 10*f.k, fill=0); f.line([(228, 60), (470, 36)], 18, 90); [f.line([(170+g*66, 98), (170+g*92, 84)], 5) for g in (-1, 1)]
    random.seed(5); tx, ty = 830, mid(810)
    for _ in range(46):
        a, d, z = random.uniform(-3.1, 3.1), random.uniform(8, 100), random.uniform(3, 9); x, y = tx+d*math.cos(a), ty+d*math.sin(a)*.8; b = random.uniform(0, 6); f.poly([(x+z*math.cos(b+j*2.1), y+z*math.sin(b+j*2.1)) for j in range(3)], random.choice([0, 0, 110]))
    f.text(0, 384, 'Hit the head: nothing happens', 38, f='Bold'); f.text(992, 384, 'Snip the tail: it all explodes', 38, 'rs', f='Bold')
def qr(f):
    m = 29; z = 10.6
    for x0, hurt in (0, 0), (420, 1):
        for y, row in enumerate(QR):
            for x, v in enumerate(row): f.rect(x0+x*z, y*z, x0+(x+1)*z-.3, (y+1)*z-.3, 0) if v == '1' else None
        if hurt:
            f.poly([(x0+(13+5.2*math.cos(a/12*math.pi)*(1+.16*math.sin(a*2.2)))*z, (17+4.4*math.sin(a/12*math.pi)*(1+.16*math.cos(a*1.7)))*z) for a in range(24)], 130)
    f.text(154, 372, 'As printed', a='ms'); f.text(574, 372, 'Coffee spilled on it', a='ms'); f.arrow(748, 154, 830, 154); f.line([(866, 158), (900, 196), (968, 104)], 20); f.text(916, 256, 'Still works', a='ms', f='Bold')
def touch(f):
    for x0, g in (0, 0), (532, 1):
        f.rect(x0, 268, x0+460, 284); f.rect(x0, 284, x0+460, 318, 215); c = x0+230
        for i in range(12): f.rect(x0+12+i*38, 294, x0+30+i*38, 306)
        for i in range(11):
            a = x0+21+i*38; far = abs(a+19-c)
            if not g and far < 70: continue
            for h in 20, 38: f.line([(a+19-19*math.cos(t/14*math.pi), 268-h*math.sin(t/14*math.pi)) for t in range(15)], 3.5, 110)
        if not g:                                                       # the field is pulled up into the finger
            for i in range(-3, 4):
                f.line([(c+i*30*(1-t/10*.55), 268-38*(t/10)**1.6) for t in range(11)], 4)
        f.d.rounded_rectangle([(c-36)*f.k, -60*f.k, (c+36)*f.k, (232 if not g else 222)*f.k], 36*f.k, fill=0 if not g else 255, outline=0, width=f.w(6))
        if g: f.d.rounded_rectangle([(c-15)*f.k, -60*f.k, (c+15)*f.k, 182*f.k], 15*f.k, fill=0)
        f.text(c, 372, 'Bare finger: the field bends' if not g else 'Thick glove: nothing changes', a='ms', f='Bold')
def microwave(f):
    f.d.rounded_rectangle([0, 0, 640*f.k, 330*f.k], 22*f.k, outline=0, width=f.w(12)); w = lambda x: 88*math.sin((x-40)/560*math.pi*4)
    for g in 1, -1: f.line(curve(lambda x: 120+g*w(x), 40, 600), 5, 0 if g > 0 else 150)
    f.rect(60, 268, 580, 282)
    for i in range(4): f.dot(110+i*140, 244, 24); f.text(110+i*140, 254, 'Hot', 26, 'ms', 255, 'Bold')
    for i in range(3): f.ring(180+i*140, 244, 22, 4, 0, 255)
    f.d.ellipse([700*f.k, 130*f.k, 940*f.k, 230*f.k], outline=0, width=f.w(8), fill=235); f.d.arc([670*f.k, 100*f.k, 970*f.k, 270*f.k], 20, 150, fill=0, width=f.w(7)); f.poly([(968, 214), (976, 178), (942, 196)]); f.dot(770, 176, 15); f.dot(870, 188, 15)
    f.text(320, 382, 'The waves stand still, so some spots stay cold', a='ms', f='Bold'); f.text(830, 382, 'Turning evens it out', a='ms', f='Bold')
def window(f):
    for x, w, c, t in (330, 34, 0, 'Outer'), (496, 26, 70, 'Middle'), (640, 12, 150, 'Inner'):
        f.rect(x-w/2, 20, x+w/2, 300, c); f.text(x, 344, t, a='ms', f='Bold')
    f.rect(480, 252, 512, 264, 255); f.arrow(690, 258, 526, 258, 5, 0, 16); f.text(704, 270, 'Tiny hole', 38, f='Bold'); f.line([(474, 258), (420, 258), (400, 230)], 5)
    f.text(0, 130, 'Thin, icy air', 44, f='Bold'); f.text(0, 172, 'about 11 km up', c=70); f.text(992, 130, 'You', 44, 'rs', f='Bold'); f.text(992, 172, 'comfortable air', a='rs', c=70)
    for y in 70, 130, 190: f.arrow(440, y, 356, y, 5, 130, 14)
def manhole(f):
    f.dot(190, 150, 146, 60); f.ring(190, 150, 146, 8); f.d.ellipse([52*f.k, 112*f.k, 328*f.k, 188*f.k], fill=215, outline=0, width=f.w(6))
    f.text(190, 352, 'Same width every way:', a='ms', f='Bold'); f.text(190, 392, "it can't fall in", a='ms', c=70)
    x = 700; f.rect(x-130, 20, x+130, 280, 60); f.line([(x-130, 20), (x+130, 20), (x+130, 280), (x-130, 280), (x-130, 20)], 8)
    f.poly([(x-98, 236), (x+86, 52), (x+98, 64), (x-86, 248)], 235); f.line([(x-98, 236), (x+86, 52), (x+98, 64), (x-86, 248), (x-98, 236)], 5); f.text(x, 352, 'Longer corner to corner:', a='ms', f='Bold'); f.text(x, 392, 'turned, a square slips through', a='ms', c=70)
def card(f):
    f.d.rounded_rectangle([0, 40*f.k, 380*f.k, 290*f.k], 22*f.k, fill=0)
    for i in range(3): f.d.rounded_rectangle([(20+i*13)*f.k, (60+i*13)*f.k, (360-i*13)*f.k, (270-i*13)*f.k], 14*f.k, outline=255, width=f.w(4))
    f.d.rounded_rectangle([84*f.k, 132*f.k, 150*f.k, 190*f.k], 8*f.k, fill=230); f.line([(84, 161), (150, 161)], 3); f.line([(117, 132), (117, 190)], 3); f.line([(84, 176), (48, 176)], 4, 255)
    for i in range(4): f.arc(660, 165, 90+i*44, 155, 205, 8)
    f.d.rounded_rectangle([690*f.k, 0, 930*f.k, 320*f.k], 24*f.k, outline=0, width=f.w(10)); f.rect(718, 30, 902, 128, 0); f.text(810, 94, 'Tap here', 44, 'ms', 255, 'Bold')
    for i in range(12): f.d.rounded_rectangle([(724+i%3*62)*f.k, (150+i//3*38)*f.k, (772+i%3*62)*f.k, (176+i//3*38)*f.k], 6*f.k, fill=120)
    f.text(190, 372, 'A coil of wire and a chip', a='ms', f='Bold'); f.text(810, 372, 'Sends out the power', a='ms', f='Bold')
QR = [r.strip() for r in open('research/tech/qr.txt')]
for fn in (password, battery, upi, noise, incognito, maps, wifi, chatbot, usb, cloud, restart, gps, photo, paper, lighthouse, flytrap, drop, qr, touch, microwave, window, manhole, card):
    f = Fig(); fn(f)
    open(f'{OUT}fig_{fn.__name__}.raw', 'wb').write(f.im.resize(f.size, Image.LANCZOS).tobytes())
m = Image.open('research/tech/moon_nasa_full_frame8580.jpg').convert('L'); b = m.point(lambda v: 255 if v > 40 else 0).getbbox()
open(OUT+'moon.raw', 'wb').write(ImageOps.autocontrast(m.crop(b).resize((124, 124), Image.LANCZOS), cutoff=1).tobytes())
