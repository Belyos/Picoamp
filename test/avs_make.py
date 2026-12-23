#!/usr/bin/env python3
"""Writes synthetic .avs presets, byte by byte, that cover every effect of core/avs.c: avs_make.py outdir"""
import os, struct, sys
I = lambda *a: b''.join(struct.pack('<I', x & 0xffffffff) for x in a)
F = lambda x: struct.pack('<f', x)
S = lambda s: I(len(s) + 1) + s.encode() + b'\0'
V = lambda *s: b'\1' + b''.join(S(x) for x in s)
OLD = lambda *s: b''.join(x.encode().ljust(256, b'\0') for x in s)
C = lambda *c: I(len(c), *c)
def fx(i, d=b''): return I(i, len(d)) + d
def ape(n, d=b''): return I(0x4000) + n.encode().ljust(32, b'\0') + I(len(d)) + d
def body(kids, mode, ext):  # ext: None = one mode byte only
    return (bytes([mode & 127]) if ext is None else bytes([mode & 255 | 128]) + I(mode & 0xffffff | 36 << 24) + I(*ext)) + b''.join(kids)
def lst(kids, clear=0, bin=1, bout=1, ain=128, aout=128, bufin=0, bufout=0, iin=0, iout=0, onbeat=0, frames=0, code=None, off=0):
    if code: kids = [ape('AVS 2.8+ Effect List Config', I(1) + S(code[0]) + S(code[1]))] + kids
    return fx(0xfffffffe, body(kids, clear | off << 1 | bin << 8 | (bout ^ 1) << 16, [ain, aout, bufin, bufout, iin, iout, onbeat, frames]))
def preset(kids, clear=1, ver='2'): return b'Nullsoft AVS Preset 0.' + ver.encode() + b'\x1a' + body(kids, clear, None)

W, R_, G, B, Y, CY, M = 0xffffff, 0xff2020, 0x20ff20, 0x3050ff, 0xffd020, 0x20e0ff, 0xff30e0
def ssc(point, frame='', beat='', init='', ch=2, cols=(W,), lines=1): return fx(36, V(point, frame, beat, init) + I(ch) + C(*cols) + I(lines))
def dm(point, frame='', beat='', init='', sub=1, rect=0, x=16, y=16, blend=0, wrap=0, buf=0, nomove=0): return fx(43, V(point, frame, beat, init) + I(sub, rect, x, y, blend, wrap, buf, nomove))
def move(n, code=None, blend=0, smap=0, rect=0, sub=1, wrap=0): return fx(15, (I(32767) + b'\1' + S(code) if code else I(n)) + I(blend, smap, rect, sub, wrap))
mode = lambda b, a=128, w=1: fx(40, I(1 << 31 | w << 16 | a << 8 | b))
fade = lambda n=8, c=0: fx(3, I(n, c))
blur = lambda n=1, r=0: fx(6, I(n, r))
clear = lambda c=0: fx(25, I(1, c, 0, 0, 0))
save = lambda d, n=0, b=0, a=128: fx(18, I(d, n, b, a))
ring = ssc('a=i*$PI*2;d=0.5+v*0.3;x=cos(a)*d;y=sin(a)*d', 'n=300', cols=(CY, M, Y))
scopeline = ssc('x=i*2-1;y=v*0.6', 'n=400', cols=(G, Y))
# still colourful picture for judging filters: hue bars, disc, grid
pic = ssc('x=i*2-1;y=0;red=0.5+0.5*sin(i*6.3);green=0.5+0.5*sin(i*6.3+2);blue=0.5+0.5*sin(i*6.3+4)', 'n=w;linesize=h/2', init='') + \
      ssc('a=i*$PI*2;x=cos(a)*0.8*h/w;y=sin(a)*0.8', 'n=200;linesize=3', cols=(W,)) + ssc('j=floor(i*40);x=(j/2-floor(j/2))*4-1;y=j/20-1;x=if(i*40-j>.5,-.9,.9);', 'n=81', cols=(0x808080,))
flt = lambda *f, **k: preset([pic, *f], **k)

# full presets in classic styles
P = {}
P['00_rollercoaster'] = preset([
    fade(20), dm('d=d*0.97;r=r+rs', 'rs=0.02*sin(getspec(0.02,0.02,0)*9)', x=8, y=8), blur(2),
    ssc("""p=floor(i*(n-1)+0.5);s=floor(p/6);e=p%6; sd=if(e<2,-0.4,if(e<4,if(e==2,-0.4,0.4),0.4)); z=(sg-s)*0.35-fr+if((e==0)+(e==4),0.35,0)+0.05; k=z+pos;
        xx=sin(k*0.31)*2+sin(k*0.17)*1.5-ox-z*tx; yy=cos(k*0.23)*1.6+sin(k*0.11)*0.8-oy-z*ty; xr=xx+sd*cos(rl); yr=yy+sd*sin(rl)+0.5; q=1/(z+0.12); x=xr*q*h/w; y=yr*q;
        g=1-z/(sg*0.35);g=g*g; red=g*(0.6+0.4*sin(k*0.5)); green=g*(0.5+0.5*sin(k*0.4+2)); blue=g; linesize=min(1+q*0.6,6); skip=(e==0)+(e==2)+(e==4)+below(z,0.02)""",
        "pos=pos+sp;sp=sp*0.95+0.004;fr=pos/0.35-floor(pos/0.35);fr=fr*0.35;ox=sin(pos*0.31)*2+sin(pos*0.17)*1.5;oy=cos(pos*0.23)*1.6+sin(pos*0.11)*0.8;tx=sin((pos+1)*0.31)*2+sin((pos+1)*0.17)*1.5-ox;ty=cos((pos+1)*0.23)*1.6+sin((pos+1)*0.11)*0.8-oy;rl=tx*0.7",
        'sp=sp+0.05', 'sg=50;n=sg*6;sp=0.08')], clear=0)
P['01_tunnel'] = preset([
    dm('d=d*0.92+0.004*sin(r*6+t);r=r+0.04*sin(t*0.3)', 't=t+0.03', x=20, y=20, wrap=0),
    fx(11, I(1, 1, -1, -1, 1, -1, -1)), blur(2),
    ssc('a=i*$PI*2+t;s=sin(a*5)*0.1+0.75+v*0.25;x=cos(a)*s*h/w;y=sin(a)*s;red=0.6+0.4*sin(t);green=0.6+0.4*sin(t*1.3+i*6);blue=0.8', 'n=240;t=t-0.05')], clear=0)
P['02_layers'] = preset([
    lst([dm('x=x+tx;y=y+ty', 'tx=tx+0.004;ty=ty+0.006', rect=1, x=2, y=2, wrap=1, buf=3), ], clear=1, bin=0, bout=4),
    lst([fade(12), move(0, 'd=d*0.95;r=r+0.03'), mode(1, w=2), ssc('x=i*2-1;y=v*0.7', 'n=200', cols=(Y, R_))], bin=0, bout=4),
    lst([ssc('x=rand(100)/50-1;y=rand(100)/50-1', 'n=40;linesize=2', cols=(B, G), lines=0), save(0, 2)], clear=1, bin=0, bout=0),
    fx(26, I(1, 4, 0, 0, 0))])
P['03_list_code'] = preset([pic, lst([clear(), ring], clear=1, bin=0, bout=10, code=('t=0', 't=t+0.02;alphaout=0.5+0.5*sin(t);enabled=1'))])
P['04_old_format'] = b'Nullsoft AVS Preset 0.1\x1a' + body([
    fx(0xfffffffe, b'\1' + ring),
    fx(36, OLD('x=cos(i*6.283)*0.6;y=sin(i*6.283)*0.6+v*0.2', 'n=100', '', 'n=50') + I(2) + C(R_, G) + I(1)),
    fx(43, OLD('d=d*0.95;r=r+.05', '', '', '') + I(1, 0)), fx(15, I(32767) + b'd=d*.98'.ljust(256, b'\0') + I(0, 0, 0))], 0, None)
P['05_unsupported'] = preset([fx(28, b'x' * 40), fx(34, I(1)), ape('Holden04: Video Delay', I(1, 2, 3)), ssc('x=i*2-1;y=(((', cols=(R_,)), ring, fx(77, b'abc')])
# render effects
P['10_scope_lines'] = preset([mode(1, w=1), ring, scopeline]); P['11_scope_spec'] = preset([ssc('x=i*2-1;y=-v*.9', 'n=300;linesize=3', ch=6, cols=(R_, Y)), ssc('x=i*2-1;y=.5-v*.3', 'n=60;linesize=5', ch=2, cols=(B,), lines=0)])
for m in range(4): P['12_simple_%d' % m] = preset([fx(0, I(m | 2 << 2 | m << 4 if m < 3 else m | 8 | 32) + C(G, CY))])
P['13_simple_dots'] = preset([fx(0, I(64 | 2 | 8 | 32) + C(Y)), fx(0, I(64 | 8 | 16) + C(M))])
P['14_osc_star'] = preset([fx(2, I(2 << 2 | 2 << 4) + C(Y, R_) + I(24, 3))]); P['15_ring'] = preset([fx(14, I(2 << 2 | 0 << 4) + C(CY) + I(16, 0)), fx(14, I(2 << 2 | 1 << 4) + C(M) + I(16, 1))])
P['16_rot_stars'] = preset([fade(6), fx(13, C(Y, G))], clear=0); P['17_bass_spin'] = preset([fade(4), fx(7, I(3, R_, B, 1))], clear=0); P['18_bass_spin_l'] = preset([fade(4), fx(7, I(3, G, Y, 0))], clear=0)
P['19_particle'] = preset([fade(4), fx(8, I(3, CY, 16, 24, 60, 1))], clear=0); P['20_starfield'] = preset([fx(27, I(1, W, 0, 0) + F(6) + I(700, 1) + F(20) + I(15))])
P['21_dot_grid'] = preset([fx(17, C(G, R_) + I(16, 128, 64, 0))]); P['22_dot_plane'] = preset([fx(1, I(4, 0x186B1C, 0x230A2A, 0x2A1D74, 0x9036D9, 0xFF886B, 25, 0))]); P['23_dot_fountain'] = preset([fx(19, I(8, 0x186B1C, 0x230A2A, 0x2A1D74, 0x9036D9, 0xFF886B, 25, 0))])
P['24_timescope'] = preset([fx(39, I(1, G, 0, 0, 2, 576))], clear=0); P['25_texer2'] = preset([mode(1), ape('Acko.net: Texer II', I(1) + b'x.bmp'.ljust(260, b'\0') + I(1, 0, 1, 0) + S('n=24') + S('t=t+0.02') + S('') + S('a=i*$PI*2+t;x=cos(a)*.6;y=sin(a)*.6;sizex=1+i*2;sizey=sizex;red=i;green=.3;blue=1-i'))])
# movement
for m in range(1, 24): P['3m_%02d' % m] = preset([move(m), ring], clear=0)
P['3n_custom_wrap'] = preset([pic, move(0, 'x=x*3+.2;y=y*2', rect=1, wrap=1)]); P['3o_custom_blend'] = preset([pic, move(0, 'r=r+.4', blend=1)]); P['3p_srcmap'] = preset([pic, move(0, 'd=d*.7', smap=1)]); P['3q_nosub'] = preset([pic, move(0, 'd=d*.9', sub=0)])
# trans on the still picture
T = {
    '40_none': [], '41_blur1': [blur(1)] * 4, '42_blur2': [blur(2)] * 4, '43_blur3': [blur(3, 1)] * 4, '44_bright': [fx(22, I(1, 0, 0, 1000, -2000, 0, 0, 0, 0, 16))], '45_bright_excl': [fx(22, I(1, 0, 0, -3500, -3500, -3500, 0, 0x808080, 1, 60))],
    '46_fbright': [fx(44, I(0))], '47_fdark': [fx(44, I(1))], '48_invert': [fx(37, I(1))], '49_mirror_t': [ring, fx(26, I(1, 1, 0, 0, 0))], '50_mirror_l': [fx(26, I(1, 4, 0, 0, 0))], '51_mirror_r': [fx(26, I(1, 8, 0, 0, 0))],
    '52_mosaic': [fx(30, I(1, 24, 8, 0, 0, 1, 15))], '53_grain': [fx(24, I(1, 0, 0, 40, 0))], '54_scatter': [fx(16, I(1))], '55_interleave': [fx(23, I(1, 3, 3, 0, 0, 0, 0, 1, 1, 4))], '56_colorclip': [fx(12, I(1, 0x808080, 0x202040, 10))],
    '57_tone': [fx(38, I(1, 0x40ff80, 0, 0, 0))], '58_tone_inv': [fx(38, I(1, 0xff8040, 0, 0, 1))], '59_colormod': [fx(45, V('red=1-red;green=green*green;blue=blue+.3', '', '', '') + I(1))], '60_blitter_in': [fx(4, I(10, 10, 0, 0, 1))], '61_blitter_out': [fx(4, I(100, 100, 0, 0, 1))],
    '62_roto': [fx(9, I(40, 40, 0, 0, 0, 31, 0, 1))], '63_dshift': [fx(42, V('', 'x=40;y=20', '') + I(0, 1))], '64_ddm': [fx(35, V('d=d*(1+.3*sin(d*20))', '', '', '') + I(0, 1))], '65_dm_blend': [dm('d=d*.6;alpha=x*.5+.5', blend=1)], '66_dm_wrap': [dm('x=x*2;y=y*2+3', rect=1, wrap=1)],
    '67_dm_nomove': [save(0, 0), fx(37, I(1)), dm('alpha=above(x,0)', blend=1, buf=1, nomove=1, x=40)], '68_bump': [fx(29, I(1, 0, 15, 60, 100, 0, 0) + S('x=.5;y=.5') + S('') + S('') + I(1, 0, 0, 0))], '69_interf': [fx(41, I(1, 3, 10, 30, 128, 0, 0, 0, 30, 128, 0, 1, 0) + F(.2))],
    '70_clear_avg': [fx(25, I(1, 0xff, 0, 1, 0))], '71_chshift': [ape('Channel Shift', I(1020, 0))], '72_colreduce': [ape('Color Reduction', b'\0' * 260 + I(2))], '73_mult': [ape('Multiplier', I(4))], '74_normalise': [fx(44, I(1)), fx(44, I(1)), ape('Trans: Normalise', I(1))],
    '75_colormap': [ape('Color Map', I(5, 0, 0, 0) + b''.join((I(1, 3, 1) if k == 0 else I(0, 2, 2)) + b'm'.ljust(48, b'\0') for k in range(8)) + I(0, 0x000040, 1, 128, 0xff4000, 2, 255, 0xffff80, 3) + I(0, 0, 0, 255, W, 0) * 7)],
    '76_conv_edge': [ape('Holden03: Convolution Filter', I(1, 0, 1, 0, *[8 if k == 24 else -1 if k in (16, 17, 18, 23, 25, 30, 31, 32) else 0 for k in range(49)], 0, 1))], '77_bufblend': [save(0, 0), clear(0x400040), ape('Misc: Buffer blend', I(1, 0, 1, 1))],
    '78_onbeat_clear': [fx(5, I(R_, 1, 1))], '79_comment': [fx(21, S('hello'))], '80_global': [ape('Jheriko : Global', I(0) + b'\0' * 24 + b'reg10=1;\0t=t+.05;reg11=sin(t)\0\0'), dm('d=d*(1+reg11*.4*reg10)')], '81_oldape': [ape('Winamp Brightness APE v1', I(1, 0, 0, -2000, 1000, 0, 0, 0, 0, 16))] }
for k, f in T.items(): P[k] = flt(*f)
# feedback (no clear)
P['90_water'] = preset([fx(20, I(1)), lst([ring], onbeat=1, frames=2)], clear=0); P['91_waterbump'] = flt(fx(31, I(1, 6, 600, 1, 1, 1, 60, 0))); P['92_colorfade'] = preset([fx(11, I(1, 8, -8, -8, 0, 0, 0)), move(12), ring], clear=0)
P['93_bpm'] = preset([fade(4), fx(33, I(1, 1, 0, 0, 500, 0, 0)), fx(8, I(3, CY, 16, 8, 90, 0))], clear=0); P['94_dshift_fb'] = preset([fx(42, V('', 'x=3*sin(t);y=2;t=t+.05', '') + I(0, 1)), fade(3), scopeline], clear=0); P['95_roto_fb'] = preset([fx(9, I(28, 36, 0, 1, 2, 20, 1, 1)), fade(3), ring], clear=0); P['96_blitter_fb'] = preset([fx(4, I(28, 20, 0, 1, 1)), fade(4), ring], clear=0)
# blend modes: picture list over a second picture
for m in range(14): P['a_blend_%02d' % m] = preset([ssc('x=0;y=i*2-1;red=i;green=.3;blue=1-i', 'n=h;linesize=w'), save(0, 0), lst([pic], clear=1, bin=0, bout=m, bufout=0, aout=80)])
for m in range(12): P['b_save_%02d' % m] = preset([ssc('x=0;y=i*2-1;red=i;green=.3;blue=1-i', 'n=h;linesize=w'), save(0, 1), pic, save(1, 1, m, 80)])
for m in range(10): P['c_mode_%d' % m] = preset([pic, mode(m, 100, 25), ssc('x=i*1.6-.8;y=x', 'n=2', cols=(0xc08040,)), ssc('x=i*1.6-.8;y=-x', 'n=2', cols=(0x4080c0,))])

out = sys.argv[1]; os.makedirs(out, exist_ok=True)
for k, d in P.items(): open(os.path.join(out, k + '.avs'), 'wb').write(d)
print(len(P), 'presets')
