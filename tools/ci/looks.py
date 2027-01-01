"""Colors, boxes behind text and rolling text, judged by the pixels the program composes. Needs no video encoder.

python tools/ci/looks.py PROGRAM [ARGUMENTS BEFORE THE COMMAND]     for example: looks.py wine ./Bloodstream.exe
"""
import json, os, struct, subprocess, sys, tempfile
exe=[os.path.abspath(a) if os.path.exists(a) else a for a in sys.argv[1:]]
def scene(items): return {"schema":1,"name":"t","canvas_w":320,"canvas_h":180,"program":1,"preview":1,"next_id":99,"scenes":[{"id":1,"name":"S","items":items}],"channels":[]}
def col(img,**k): return {"id":2,"name":"I","source":{"type":"image","path":img},"transform":{"cx":160,"cy":90,"w":320,"h":180},**k}
os.chdir(tempfile.mkdtemp())
# A picture of one color as a BMP, which needs no library.
open("flat.bmp", "wb").write(b"BM" + struct.pack("<IIIIiiHHIIiiII", 54 + 64 * 64 * 4, 0, 54, 40, 64, 64, 1, 32, 0, 64 * 64 * 4, 0, 0, 0, 0) + bytes((50, 100, 200, 255)) * 64 * 64)
p=os.path.abspath("flat.bmp"); p='Z:'+p.replace('/','\\') if 'wine' in exe[0] else p
def expect(l,c,s):
    r=[200,100,50]; y=.2126*r[0]+.7152*r[1]+.0722*r[2]
    return [round(max(0,min(255,((y+(v-y)*(1+s))-127.5)*(1+c)+127.5+l*127.5))) for v in r]
cases=[("plain",{},expect(0,0,0)),("light",{"light":.4},expect(.4,0,0)),("contrast",{"contrast":.5},expect(0,.5,0)),("grey",{"saturation":-1},expect(0,0,-1)),("all",{"light":-.2,"contrast":-.3,"saturation":.4},expect(-.2,-.3,.4))]
bad=0
def probe(doc,at,secs=2):
    json.dump(doc,open("case.json","w")); o=subprocess.run(exe+["probe","case.json","--at",at,"--seconds",str(secs)],capture_output=True,text=True).stdout
    return [l.split("\t")[2].strip() for l in o.replace("\r","").splitlines() if "\tcolor\t" in l]
for n,k,w in cases:
    got=probe(scene([col(p,**k)]),"160,90"); g=[int(x) for x in got[-1].split(",")] if got else None
    ok=g and max(abs(a-b) for a,b in zip(g,w))<=3; bad+=not ok; print("ok  " if ok else "FAIL",n,"got",g,"want",w)
# text: background box, then a rolling text whose letters pass one pixel again and again
t={"id":2,"name":"T","source":{"type":"text","text":"HHHH","font":"Arial","size":80,"color":"#FFFFFFFF"},"transform":{"cx":160,"cy":90,"w":300,"h":100}}
got=probe(scene([{**t,"back_color":"#C8102EFF"}]),"13,45"); ok=got and got[-1]=="200,16,46"; bad+=not ok; print("ok  " if ok else "FAIL","background",got)
got=probe(scene([{**t,"roll":200,"back_color":"#C8102EFF"}]),"160,90",3); ok=len(got)>=5; bad+=not ok; print("ok  " if ok else "FAIL","rolling: changes",len(got))
got=probe(scene([t]),"160,90",3); ok=len(got)<=1; bad+=not ok; print("ok  " if ok else "FAIL","still text: changes",len(got))
sys.exit(bad)
