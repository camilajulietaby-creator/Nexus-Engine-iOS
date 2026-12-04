import numpy as np
from PIL import Image
N=2048
OUT='/home/claude/nexus-engine-ios/assets/textures/terrain/'
def field(beta,seed,n=N):
    r=np.random.default_rng(seed); F=np.fft.fft2(r.standard_normal((n,n)))
    fx=np.fft.fftfreq(n)[:,None]; fy=np.fft.fftfreq(n)[None,:]; f=np.sqrt(fx*fx+fy*fy); f[0,0]=1
    a=np.real(np.fft.ifft2(F/(f**(beta/2))*(f>0))); return (a-a.min())/(a.max()-a.min())
def st(a,lo,hi): return np.clip((a-lo)/(hi-lo),0,1)
def col(h): return np.array([int(h[i:i+2],16) for i in (1,3,5)],dtype=np.float32)/255
def mix(c0,c1,t): return c0*(1-t[...,None])+c1*t[...,None]
def blurx(a,k,ax): return sum(np.roll(a,i,axis=ax) for i in range(-k,k+1))/(2*k+1)
def ridge(a): return 1-np.abs(2*a-1)
def relief(img,h,k=1.0,ao=0.0):
    # baked micro-relief (the terrain shader has no per-layer normal map): soft top-left light from the height field + cavity darkening; wraps, so it still tiles
    gx=(np.roll(h,-1,1)-np.roll(h,1,1))*.5; gy=(np.roll(h,-1,0)-np.roll(h,1,0))*.5
    lit=-(gx+gy)*N*.012*k; lit=np.clip(lit,-.35,.35)
    blur=sum(np.roll(np.roll(h,i,0),j,1) for i in (-6,0,6) for j in (-6,0,6))/9; cav=np.clip((h-blur)*N*.02,-.3,.3)*ao
    return img*(1+lit[...,None]+cav[...,None])
def save(img,name):
    Image.fromarray((np.clip(img,0,1)*255+.5).astype(np.uint8)).save(OUT+name,quality=92)
    Image.fromarray((np.clip(img,0,1)*255+.5).astype(np.uint8)).resize((1024,1024),Image.LANCZOS).save(OUT+name.replace('_2k','_1k'),quality=90)
# GRASS: patches in 3 scales, blades from tiny-axis blurred noise at two orientations, dark soil gaps, dry tufts
big=field(2.8,1); mid=field(1.8,2); f1=field(.3,3); f2=field(.3,4)
bl=(st(blurx(f1,7,0),.35,.65)*.6+st(blurx(f2,7,1),.35,.65)*.4)
tone=st(.5*big+.5*mid,.25,.8)
g=mix(col('#27401a'),col('#6f9437'),tone); g=mix(g,col('#9bb350'),st(bl*.7+mid*.3,.55,.9)*.55)
dry=st(field(2.2,5),.62,.9); g=mix(g,col('#a59a52'),dry*.35)
gap=st(field(1.0,6)*(1-bl),.7,.95); g=g*(1-.45*gap[...,None])
g=g*(.78+.44*bl[...,None]); g=relief(g,bl*.7+f1*.3,1.0,.8); save(g,'proc_grass_2k.jpg')
# DIRT: soil colour, pebbles (thresholded fine noise with soft light/dark edge), cracks, roots-like dark streaks
b=field(2.4,11); p=field(.5,12); c=ridge(field(2.0,13)); fine=field(.2,14)
d=mix(col('#3e2c1d'),col('#86643f'),st(b,.2,.85)); peb=st(p,.8,.9); d=mix(d,col('#a3927a'),peb*.5)
d=d*(1-.35*st(p,.7,.8)[...,None]*(1-peb[...,None])); crack=st(c,.93,.99); d=d*(1-.5*crack[...,None]); d=d*(.82+.36*fine[...,None]); d=relief(d,peb*.8+fine*.2-crack*.6+b*.1,1.4,1.0); save(d,'proc_dirt_2k.jpg')
# SAND: wind ripples with warped phase, fine grain, subtle darker damp patches and shell-like specks
r=field(2.8,21); x=np.linspace(0,1,N)[None,:]; y=np.linspace(0,1,N)[:,None]
rip=.5+.5*np.sin(2*np.pi*(40*x+8*y)+(r-.5)*14); grain=field(.2,22); damp=st(field(2.4,23),.55,.9)
s=mix(col('#b39662'),col('#e3cf9f'),st(.55*r+.45*rip,.25,.85)); s=mix(s,col('#8f7648'),damp*.25); s=s*(.86+.28*grain[...,None]); s=relief(s,.7*rip+.3*grain,1.6,.5); save(s,'proc_sand_2k.jpg')
# SNOW: wind-packed drifts, blue shadows, sparkle
b=field(2.6,31); dr=ridge(field(2.2,33)); fine=field(.2,32); sp=st(field(0.0,34),.985,1)
n=mix(col('#a6b8d4'),col('#f7faff'),st(.6*b+.4*dr,.25,.85)); n=n*(.94+.1*fine[...,None])+sp[...,None]*.12; n=relief(n,.6*dr+.4*b,.7,.4); save(n,'proc_snow_2k.jpg')
# ROCK: stratified layers with warped bedding, ridged cracks, lichen-like patches, grit
w=field(2.6,41); x=np.linspace(0,1,N)[None,:]; y=np.linspace(0,1,N)[:,None]
strata=.5+.5*np.sin(2*np.pi*(9*y+3*(w-.5)*3))+0*x; big=field(2.2,42); cr=ridge(field(1.9,43)); grit=field(.25,44); mid=field(1.4,45)
r_=mix(col('#4a4640'),col('#9a9285'),st(.45*big+.3*strata+.25*mid,.2,.85))
r_=r_*(1-.6*st(cr,.9,.985)[...,None]); lich=st(field(2.0,46),.72,.92); r_=mix(r_,col('#7c8456'),lich*.25)
r_=r_*(.8+.4*grit[...,None]); r_=relief(r_,.5*big+.3*strata+.4*mid+.3*grit-.8*st(cr,.9,.985),1.8,1.0); save(r_,'proc_rock_2k.jpg')
print('ok')
