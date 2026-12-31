#***************************************************************************
#               __________                   __    __________
#    Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
#    Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
#    Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
#    Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
#                                                \/        \/               \/
#
# Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
# Not affiliated with or endorsed by Apple Inc.
#
# Copyright (C) 2026 prokopto-dev
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#
#***************************************************************************

import struct,sys
def mhod(ty,s,enc=1):
    b=s.encode("utf-8" if enc==2 else "utf-16le")
    return struct.pack("<4sIIIII",b"mhod",24,40+len(b),ty,0,0)+struct.pack("<IIII",enc,len(b),1,0)+b
def mhit(ods): b=b"".join(ods); return (struct.pack("<4sIII",b"mhit",0x184,0x184+len(b),len(ods))).ljust(0x184,b"\0")+b
def sd(t,b): return struct.pack("<4sIII",b"mhsd",96,96+len(b),t).ljust(96,b"\0")+b
def walk(p):
    b=open(p,"rb").read(); u=lambda o:struct.unpack_from("<I",b,o)[0]; o=u(4)
    while o<len(b):
        if u(o+12)==1:
            l=o+u(o+4); n=u(l+8); q=l+u(l+4)
            for _ in range(n):
                d={}; m=q+u(q+4)
                while m<q+u(q+8):
                    if u(m+12) in(1,2): d[u(m+12)]=b[m+40:m+40+u(m+28)].decode("utf-8" if u(m+24)==2 else "utf-16le")
                    m+=u(m+8)
                yield d.get(2,"").replace(":","/"),d.get(1,""); q+=u(q+8)
        o+=u(o+8)
if sys.argv[1]=="--list":
    for a,t in walk(sys.argv[2]): print(a+"\t"+t)
else:
    T=[("Just Tonight",1),("Кобра",1),("Її ґанок",2),("🎵 Mix",1),("",1),("x"*400,1)]+[(f"Song {i}",1+i%2) for i in range(300)]
    P=[":iPod_Control:Music:F%02d:%s.m4a"%(i%50,"".join(chr(65+i//26**k%26) for k in range(4))) for i in range(len(T))]
    its=[mhit(([mhod(1,t,e)] if t else [])+[mhod(4,"A"*(i%90)),mhod(2,p,e)] if i%3 else [mhod(2,p,e)]+([mhod(1,t,e)] if t else [])) for i,((t,e),p) in enumerate(zip(T,P))]
    body=sd(4,b"\0"*50)+sd(1,struct.pack("<4sII",b"mhlt",92,len(its)).ljust(92,b"\0")+b"".join(its))+sd(2,b"\0"*30)
    open(sys.argv[1]+"/db","wb").write(struct.pack("<4sII",b"mhbd",244,244+len(body)).ljust(244,b"\0")+body)
    open(sys.argv[1]+"/list","w").write("".join(a+"\t"+t+"\n" for a,t in walk(sys.argv[1]+"/db")))
