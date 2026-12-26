"""Draw the ringer on the DOS 128-row sprite grid. No raster inputs.
Run from the work area with an optional 1024-byte BGRA map palette for PNGs."""
from pathlib import Path
import math, struct, sys, zlib
W,H=64,128
# iron, brown, dead skin, shadows in the sockets. '.' means air.
inks=dict(zip('0123456789ABCDE',range(5,20)))
inks.update(zip('abcdefghijklm',range(200,213)))
inks.update(zip('pqrstuvw',[9,11,13,15,17,19,21,222]))
inks.update(zip('XYZ',[31,35,38]))
def dot(x,y,c):
    assert 0<=x<W and 0<=y<H
    grid[y][x]=inks[c]
def stamp(x,y,rows):
    for j,row in enumerate(rows.strip().split()):
        for i,k in enumerate(row):
            if k!='.':dot(x+i,y+j,k)
def rod(x,y,u,v,ramp):
    n=max(abs(u-x),abs(v-y))
    for j in range(n+1):
        a,b=round(x+j*(u-x)/n),round(y+j*(v-y)/n)
        for k,r in enumerate(ramp):
            s=k-len(ramp)//2
            dot(a+(s if abs(v-y)>abs(u-x) else 0), b+(0 if abs(v-y)>abs(u-x) else s),r[(j*5+j//3)%len(r)])
def wheel(x,y,w,h,near):
    # Narrow rims, cast in different moulds. Spokes converge on the stub axle.
    ax,ay=x+(2 if near else 0),y-1
    for i in range(8):
        a=i*math.pi/4+(.13 if near else -.09)
        rod(ax,ay,round(x+w*math.cos(a)),round(y+h*math.sin(a)),['365434' if i%2 else '24231'])
    for j in range(-h,h+1):
        d=w*math.sqrt(1-(j/h)**2)
        for side in (-1,1):
            u=x+round(side*d)
            k=(j*7+j*j+x)%5
            edge=7 if side<0 and j<4 else 4 if j<17 else 3
            if not near:edge-=1
            if j< -h+8:edge+=2
            for i,b in enumerate((-2,0,-2,-4) if near else (-2,0,-3)):
                tone=max(0,min(10,edge+b+(k==0)-(k==3)))
                dot(u+i-1,y+j,'0123456789A'[tone])
    for s in (-1,1):
        for j in range(2):
            rod(x-int(w*.37)+j,y+s*(h-j),x+int(w*.37)-j,y+s*(h-j),['432323' if s>0 else '87A65'])
    stamp(ax-3,ay-4,"""
      ..4432.
      .792431
      572hi32
      364kf41
      485gb31
      362c211
      .34110.
      ..11...
    """)
def chassis():
    wheel(13,91,9,28,False)
    rod(14,90,39,92,['678757','322232','101'])
    rod(19,58,14,90,['135','6867','32','1'])
    rod(30,58,39,91,['346','876','32','1'])
    stamp(14,47,"""
    ...11a12121212311211...
    ...44c10101gf13412042..
    ...36f1012hjkf3521152..
    ...48221eeecd13710142..
    ...5521231ba213510242..
    ...3620ceda1013710242..
    ...3711agdfee13711252..
    ...38210aibaa12621241..
    ...575444586675643553..
    ...26897889A877868742..
    ..451233433332444331...
    .685210021a01231012....
    473d43112cfed6210132...
    594f42104ehhj9210264...
    475c210123fba4210122...
    .24210111bjda2100121...
    ...31...148541....2....
    """)
    rod(17,63,14,81,['225','66897','344','112'])
    rod(32,64,37,82,['23','79A78','465','12'])
    for j in range(6):
        stamp(12,75+2*j,'.7884 3321')
        stamp(34+j//3,76+2*j,'6A973 .3321')
    wheel(38,92,11,28,True)
    stamp(30,58,"""
       ..6743.
       .896442
       474ff41
       383jc32
       462d321
       .33211.
    """)
def shell():
    stamp(10,25,"""
    ........2242345432321..........
    .....3237877666432454331.......
    ...35476232444222211357541.....
    ..376444fghhhgjhggeeebc6752....
    .4732fghilkjijhgghgfeecb372....
    27441fhklklljikijhfhgfeab673...
    69522hjkkmlklkjijjhgfedf11752..
    46312ijklmllkjhjjighfeedb3751..
    24113hijmlkkjihijhfgfggedc431..
    .212eijlkjkjhgfdcdefffeedd21...
    ...2ghhkjhjghd367653dhegee11...
    ...2ghijjigfe3A876553egfdd1....
    ...1gihkijhgd671121471fgde1....
    ...1egjhhiggc630011342egfc1....
    ...1egihggfed430112342fgec1....
    ...2fghgefedc37221475dgeed1....
    ...2gggfeffdb18777662dfgdc1....
    ..25ihehggfedd123332bdefee2....
    ..4jgehkiggggcdeeefgddcgfc3....
    .36hgddfigf86cfgghgffe3eged2...
    .5gfejijgfe21aefgggfga2cfhf3...
    36ehihghggggfeffhggffddefehe1..
    7lkkjjijjkikkjjhjjihhiihggfg4..
    4223eefggfghijfghijhgfffgd332..
    ....122223234343232322111......
    """)
    # Ash among the copper where the casting has worn through.
    for y in range(29,48):
        for x in range(14,36):
            v=grid[y][x]
            if 202<=v<=212 and (x*7+y*y+3*x*y)%11<4:
                grid[y][x]=v-196
    stamp(12,24,"""
    ...153......132.....143221
    ..3652.....36532.......462
    .3651.....273.53......373.
    .561......36..662....364..
    .672......562..67554674...
    .483.....475...2335652....
    ..674...575...............
    ...4788763................
    .....242..................
    """)
    stamp(9,31,'2653 49331 47e41 36231 .321')
    rod(10,35,6,46,['342','98768','34','11'])
    rod(6,46,5,51,['32','775','32'])
    stamp(3,43,'.5753 47321 26g31 .342')
    # Spear and side hook, with a cracked socket.
    rod(5,16,6,58,['32','78655','21'])
    stamp(1,6,"""
    ....6....
    ....7....
    ...472...
    ...493...
    ...5A3...
    ..15932..
    ..36532..
    ..47531..
    .157631.2
    .376642.4
    .46357333
    265.26453
    34..34232
    2...464.2
    ....342..
    ...3fe3..
    ...2542..
    """)
    stamp(2,47,'..431. .65742 752112 376542 463321 276441 .1221.')
    stamp(4,57,'3563 2431 .21')
    # Crooked stack and crooked winding key.
    stamp(30,5,'..47653 ..67532 ...342. ...473. ...463. ...473. ...353. ...453. ...473. ...562. ..4751. 35863.. 2542...')
    stamp(13,11,'...34442 ..36..41 ..35..32 .474..24 66h42..3 34c42... .232....')
# Separate carved masks. Tilt the grin up at the far cheek.
heads=[
"""
.....3425443...
....578455674..
...36663865452.
..456742673473.
..3476536744641
..2433324332223
..2222321223422
..3511211211q13
..36423442p1212
..472576431q4rs
..36345542q44rt
..28236432rsptt
...4423432pr110
....3224311rtus
.....23213prsq2
......11224332.
""",
"""
.....3455443...
....577455674..
...36863865452.
..456742673473.
..3476536744641
..2433324332223
..2222321223422
..3521211111211
..36324421p1q11
..4725743q31r3s
..3634532sr4pst
..2823424r34tvs
...44232p310202
....32241qsutts
.....23213prsq2
......11224332.
""",
"""
.....3455543...
....577555674..
...36873865452.
..456742673473.
..3476536744641
..2433324332223
..2222321223422
..3521111111211
..3632321pq1q11
..472441s21r21p
..363452rtq4srq
..28234qt3russt
...4422prp0021p
....3224ruttusq
.....2323prsrq2
......11224332.
""",
"""
.....3465543...
....576555674..
...36873865452.
..456742673473.
..3476536744641
..2433324332223
..2222321223422
..3521111111111
..36323pq21q311
..47242r11qs11p
..3634qtsrptpsr
..2824ps4puvs3q
...4423r10100rp
....322qstusutp
.....232prrsqp2
......11224332.
""",
"""
.....3465543...
....576555674..
...36873865452.
..456742673473.
..3476536744641
..2433324332223
..2222321223422
..3521111111111
..3632pq21qp321
..472pr11qs11r2
..363qtsrptpss2
..282ps4puvs4p2
...443r10001qp2
....32qstutsrp2
.....23qrrsqp2.
......1123432..
"""]
# Each elbow, wrist, striking head is placed on its own hold.
poses=[(43,38,47,37,51,24),(42,36,46,32,48,19),(42,33,45,28,44,15),
       (41,31,43,26,40,13),(43,32,49,29,53,16),(44,35,51,33,60,24),
       (44,37,50,37,61,30),(44,36,49,35,58,26)]
def arm(p):
    x,y,u,v,h,k=poses[p]
    rod(37,32,x,y,['354','867','31'])
    rod(x,y,u,v,['343','798','21'])
    stamp(x-2,y-2,'.34.. 57431 35g31 2432. .12..')
    rod(u-(h-u)//4,v-(k-v)//4,h,k,['31','76567','22'])
    stamp(u-2,v-2,'.342. 57232 47f41 35421 .242.')
    if p<5:
        stamp(h-5,k-4,'2......3. 43....34. 654..574. 577657762 486476632 47322643. 35...253. 2.....24.')
    else:
        stamp(h-4,k-5,'.22343. .476553 .368752 ..37632 ..26321 .43853. 487752. 58763.. 4623... 31.....')
    stamp(34,28,'..3321.. .487643. 37545631 57324321 483ef542 375cf431 .362432. ..2532..')
def frame(p,h):
    global grid
    grid=[[0]*W for _ in range(H)]
    chassis();shell();arm(p);stamp(17,11,heads[h])
    return bytes(sum(grid,[]))
def indexed(dst,pix,pal):
    def part(tag,b):
        return struct.pack('>I',len(b))+tag+b+struct.pack('>I',zlib.crc32(tag+b))
    data=b''.join(b'\0'+pix[i:i+W] for i in range(0,len(pix),W))
    dst.write_bytes(b'\x89PNG\r\n\x1a\n'+part(b'IHDR',struct.pack('>IIBBBBB',W,H,8,3,0,0,0))+part(b'PLTE',pal)+part(b'tRNS',b'\0')+part(b'IDAT',zlib.compress(data))+part(b'IEND',b''))
if __name__=='__main__':
    frames=[frame(i,0) for i in range(8)]+[frame(0,i) for i in range(1,5)]
    out=Path(__file__).resolve().parents[2]/'src/ringer_pixels.h'
    with out.open('w') as f:
        print('/* Generated by art/gfx04/engrave.py. Zero leaves world depth intact. */',file=f)
        print('static const unsigned char ringer_pixels[12][128][64]={',file=f)
        for pix in frames:
            print('{',file=f)
            for i in range(0,len(pix),64):print('{'+','.join(map(str,pix[i:i+64]))+'},',file=f)
            print('},',file=f)
        print('};',file=f)
    if len(sys.argv)>1:
        raw=Path(sys.argv[1]).read_bytes()
        assert len(raw)==1024
        pal=b''.join(raw[i:i+3][::-1] for i in range(0,1024,4))
        for j,pix in enumerate(frames):indexed(Path(sys.argv[2])/f'{j:02}.png',pix,pal)
