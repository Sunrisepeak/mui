# The rough cut of One Dot: fourteen beats of the story as documents of their own, to judge the camera and the pace.
import json,math,sys
S=19.3; K=S/1000; Z=-30; D=6
adv={"h":635.5,"a":588.5,"n":635.3,"ı":283.2,"m":927.0}
W="hanım"; X={}; x=-sum(adv[c] for c in W)*K/2
for c in W: X[c]=x+adv[c]*K/2; x+=adv[c]*K
IX=X["ı"]; TOP=.546*S; DOT=(IX,.70*S+.4,Z+D/2); DR=.103*S
LOOK={"like":"night","bloom":{"threshold":.7,"radius":20,"strength":.6},"air":{"haze":.035,"fade":60},"vignette":.35,"rate":24,"shutter":{"angle":180,"samples":1}}
MOON={"toward":[.25,-.5,.8],"color":"#8fb0ff","strength":1.7}
SOFT={"toward":[.35,-.8,.5],"color":"#8fb0ff","strength":.8}
GRAD=["#ff5c8a","#d95cff","#8a5cff","#4d7bff","#35d0ff"]
def word(color="#0e1220",glow=0,cols=None):
    out=[]
    for i,c in enumerate(W):
        n={"id":f"w{i}","mesh":{"text":{"text":c,"size":S,"weight":800,"thickness":D}},"color":(cols[i] if cols else color),"roughness":.6,"metallic":0,"at":[round(X[c],3),0,Z]}
        if glow: n["glow"]=glow
        out.append(n)
    return out
def sea(count=160000,light=.2,x=(-45,45),z=(-60,10),size=.028,y="0.05*sin(1.3*x)*cos(1.1*z)",id="sea",color=None,travel=(.4,.2)):
    return {"id":id,"color":"#ffffff","mesh":{"cloud":{"count":count,"size":size,"light":light,"color":color or ["#142060","#2b5cff","#8fb6ff"],"along":[0,0,1],"form":{"surface":{"y":y,"x":list(x),"z":list(z),"travel":list(travel)}}}}}
FLOOR={"id":"floor","mesh":{"box":[240,.1,240]},"color":"#05070f","roughness":.3,"metallic":0,"at":[0,-.1,-40]}
def man(at,turn,plays,hidden=False,**k):
    return {"id":"man","mesh":{"gltf":"figure.glb"},"at":list(at),"rotation":{"axis":[0,1,0],"degrees":turn},"hidden":hidden,"character":{"plays":plays,**k}}
def hand(at,turn,local=(-.28,1.40,.46)):
    a=math.radians(turn); x,y,z=local; return (at[0]+x*math.cos(a)+z*math.sin(a),at[1]+y,at[2]-x*math.sin(a)+z*math.cos(a))
def skin(count=26000,light=.22): return {"id":"skin","color":"#000000","mesh":{"cloud":{"count":count,"size":.009,"light":light,"color":["#7a5cff","#ff5c8a","#ffb27a"],"along":[0,1,0],"form":{"character":"man"}}}}
def dot(at,r=.075,glow=7,reach=16,id="dot"): return {"id":id,"mesh":{"sphere":r},"color":"#ff8a3d","glow":glow,"reach":reach,"at":[round(v,3) for v in at]}
def world(cam,nodes,light=MOON,ambient="#0a1024",shadows=True,focus=None,aperture=None):
    c={"at":cam[0],"look":cam[1],"fov":cam[2]}
    if focus: c["focus"]=focus; c["aperture"]=aperture or .03
    return {"camera":c,"light":light,"ambient":ambient,"shadows":shadows,"nodes":nodes}
def cam(at,look,dur,fov=None,ease="in_out_sine"):
    s={"do":"camera_to","at":at,"look":look,"duration":dur,"ease":ease}
    if fov: s["fov"]=fov
    return s
def seq(*i): return {"do":"sequence","items":list(i)}
def par(*i): return {"do":"parallel","items":list(i)}
def wait(t): return {"do":"wait","duration":t}
def move(node,to,dur,ease="linear"): return {"do":"place_to","node":node,"to":[round(v,3) for v in to],"duration":dur,"ease":ease}
def col(node,to,dur,ease="in_out_quad"): return {"do":"color3_to","node":node,"to":to,"duration":dur,"ease":ease}
def sc(node,to,dur,ease="out_quad"): return {"do":"scale3_to","node":node,"to":to,"duration":dur,"ease":ease}
def flow(node,form,dur,**k): return {"do":"flow_to","node":node,"form":form,"duration":dur,**k}
SHOTS=[]
def shot(name,dur,w,program,look=None,objects=None,**k):
    SHOTS.append((name,dur,{"version":1,"size":[1280,536],"background":["#0b1430","#02040a"],"look":look or LOOK,"objects":objects or [],"world":w,"program":par(wait(dur),*program),**k}))
B=60/103.5; BAR=4*B
# 1 a light falls out of the dark; 2 it strikes the water
P=(-6,0,2)
shot("01-fall",2*BAR,world(([-9,1.0,13],[-3,3.2,-20],38),word()+[sea(),FLOOR,dot((14,26,-40),.12,10,26)]),
 [seq(wait(.5),move("dot",(P[0],.08,P[2]),1.8,"in_quad"),par(sc("dot",[1.9,.5,1.9],.06),{"do":"burst","node":"splash","from":[P[0],0,P[2]],"speed":[3.2,2.4],"gravity":3.2,"color":"#ff9a4a","duration":1.6}),),
  seq(wait(2.42),sc("dot",1,.4,"out_back")),
  cam([-7.6,.7,8.2],[-5.2,1.2,-14],2*BAR)])
SHOTS[-1][2]["world"]["nodes"].append({"id":"splash","color":"#000000","at":[P[0],0,P[2]],"mesh":{"cloud":{"count":7000,"size":.02,"light":.5,"color":["#ff9a4a","#ff5c8a","#2b5cff"],"along":[0,1,0],"form":{"sphere":.12}}}})
SHOTS[-1][2]["program"]["items"].append(seq(wait(2.25),col("splash","#ffffff",.05)))
# 3 the grains rise from the water and get up
M=(-6.9,0,1.6)
shot("02-wake",3*BAR,world(([-4.6,.55,4.6],[-6.6,.35,1.6],34),[sea(90000,.2,(-30,20),(-40,8)),FLOOR]+word()+[man(M,60,[{"clip":"LayToIdle","start":2.4,"speed":.42,"loop":False},{"clip":"Idle_Loop","start":5.6,"fade":.6}],True,looks=[{"name":"watch","joint":"Head","joints":3,"at":"dot","start":4.4,"fade":1.0,"mix":.8}]),
  {"id":"body","color":"#000000","mesh":{"cloud":{"count":42000,"size":.011,"light":.34,"color":["#7a5cff","#ff5c8a","#ffb27a"],"along":[0,1,0],"form":{"surface":{"y":"0.01*sin(3*x)-0.02","x":[-11,-3],"z":[-2.5,5.5]}}}}},dot((P[0],.55,P[2]),.075,6,9)]),
 [col("body","#ffffff",.8),seq(wait(.35),flow("body",{"character":"man"},2.3,swirl=1.4,sweep=.3,ease="in_out_cubic")),
  seq(move("dot",(P[0]+.1,1.25,P[2]+.35),4.5,"in_out_sine"),move("dot",(P[0]+.05,1.35,P[2]+.2),2.4,"in_out_sine")),
  cam([-3.9,1.15,3.6],[-6.6,1.0,1.7],3*BAR)])
# 4 a hand reaches; the light draws back, then comes
H=hand(M,60,(-.12,1.30,.62))
shot("03-touch",2*BAR,world(([-5.55,1.42,2.75],[-6.35,1.27,1.85],30),[sea(60000,.14,(-30,20),(-40,8)),FLOOR]+word()+[man(M,60,[{"clip":"Idle_Loop"}],reaches=[{"name":"touch","joint":"hand_r","to":"palm","start":.3,"fade":1.1,"mix":1}],looks=[{"name":"watch","joint":"Head","joints":3,"at":"dot","mix":.9}]),skin(60000,.3),dot(H,.045,3.2,3.2),{"id":"palm","mesh":{"sphere":.001},"color":"#000000","hidden":True,"at":[round(H[0]-.08,3),round(H[1]-.09,3),round(H[2]-.05,3)]}],light=SOFT,focus="dot",aperture=.012),
 [seq(wait(1.35),move("dot",(H[0]+.13,H[1]+.12,H[2]+.02),.26,"out_cubic"),wait(1.0),move("dot",(H[0]-.03,H[1]-.005,H[2]-.01),.9,"in_out_cubic")),
  cam([-5.7,1.38,2.62],[-6.33,1.27,1.9],2*BAR)])
# 5 they walk; the lantern's rise and fall is a curve behind them
V=.975*1.15; T5=3*BAR; A=(-13,0,-3)
def at5(t):
    h=hand((A[0]+V*t,0,A[2]),90,(-.30,1.22,.52)); return (h[0],h[1]+.17*math.sin(2*math.pi*t/1.45),h[2])
steps=[]; n=int(T5*24)
for i in range(n):
    a,b=i/24,(i+1)/24; steps.append(move("dot",at5(b),b-a))
trail=[{"id":f"t{i}","mesh":{"sphere":.012},"color":"#ff8a3d","glow":2.2,"at":[round(v,3) for v in at5(i/16)],"scale":.001} for i in range(int(T5*16))]
shot("04-walk",T5,world(([-12.4,1.05,3.4],[-11.4,1.15,-6],36),[sea(160000,.2,(-40,30),(-50,6)),FLOOR]+word()+[man(A,90,[{"clip":"Walk_Loop","speed":1.15}],reaches=[{"name":"carry","joint":"hand_r","to":"dot","mix":.9}]),skin(),dot(at5(0),.07,7,9)]+trail[:110]),
 [seq(*steps),move("man",(A[0]+V*T5,0,A[2]),T5),cam([-12.4+V*T5,1.05,3.4],[-11.4+V*T5,1.15,-6],T5,ease="linear")]+[seq(wait(round(i/16+.02,3)),sc(f"t{i}",1,.05)) for i in range(min(110,len(trail)))])
# 6 a wall; the camera rises: it is a word
A6=(-2.6,0,-23); T6=3*BAR
shot("05-reveal",T6,world(([-5.0,1.5,-19.8],[-1.5,1.9,-27],40),[sea(170000,.2,(-45,45),(-60,14)),FLOOR]+word()+[man(A6,140,[{"clip":"Idle_Lantern_Loop"}]),skin(),dot(hand(A6,140),.08,7,17)]),
 [seq(cam([-4.6,1.6,-18.6],[-1.2,2.4,-27],1.4,ease="in_out_sine"),cam([-3.4,7.5,8],[0,6.6,-30],T6-1.4,46,"in_out_cubic"))])
# 7 what is missing
A7=(IX-.9,0,-20.2)
shot("06-missing",1.2*BAR,world(([IX-2.2,1.15,-16.6],[IX-.2,5.2,-27],50),[sea(120000,.2,(-30,30),(-50,0)),FLOOR]+word()+[man(A7,172,[{"clip":"Idle_Lantern_Loop"}],looks=[{"name":"up","joint":"Head","joints":4,"at":[IX,13.5,-27],"start":.2,"fade":.8,"mix":.9}]),skin(),dot(hand(A7,172),.075,6.5,15)],light=SOFT),
 [cam([IX-2.0,.85,-17.0],[IX-.1,8.2,-27.5],1.2*BAR)])
# 8 the light fails; it runs
T8=2.4*BAR; A8=(-26,0,-14)
def go8(t):  # walks, jogs, sprints: as fast as its feet
    def v(s): return .975 if s<.7 else .975+(4.6-.975)*min(1,(s-.7)/.5) if s<2.2 else 4.6+(7.4-4.6)*min(1,(s-2.2)/.6)
    n=max(1,int(t*96)); return sum(v((i+.5)*t/n) for i in range(n))*t/n
steps8m=[];steps8d=[];steps8c=[];n8=int(T8*24)
def d8(t): h=hand((A8[0]+go8(t),0,A8[2]),90,(-.26,1.28,.42)); return (h[0],h[1]+.05*math.sin(t*17),h[2])
def c8(t): lag=.35*math.sin(t*2.1); jit=lambda f,p: .035*math.sin(f*t+p)+.02*math.sin(f*2.7*t+2*p); x=A8[0]+go8(t); return [round(x+1.7-1.5*t/T8+lag+jit(9,1),3),round(.72+jit(11,2),3),round(-9.2-.5*t/T8+jit(7,3),3)],[round(x+.5,3),round(1.15+jit(8,5)*1.4,3),-14]
for i in range(n8):
    a,b=i/24,(i+1)/24
    steps8m.append(move("man",(A8[0]+go8(b),0,A8[2]),b-a)); steps8d.append(move("dot",d8(b),b-a)); e,l=c8(b); steps8c.append(cam(e,l,b-a,ease="linear"))
flick=[]
for t_,c in ((.0,"#ff8a3d"),(.4,"#7a3a18"),(.55,"#ff8a3d"),(1.3,"#5a2a12"),(1.45,"#d9702f"),(2.4,"#401d0c"),(2.6,"#a8541f"),(3.6,"#33170a"),(4.6,"#5a2a12")):
    flick.append(seq(wait(t_+.01),col("dot",c,.12)))
shot("07-run",T8,world((*c8(0),44),[sea(180000,.2,(-50,30),(-60,2)),FLOOR]+word()+[man(A8,90,[{"clip":"Walk_Loop"},{"clip":"Jog_Fwd_Loop","start":.7,"fade":.5,"speed":.86},{"clip":"Sprint_Loop","start":2.2,"fade":.6,"speed":.9}],reaches=[{"name":"carry","joint":"hand_r","to":"dot","mix":.85}]),skin(30000,.24),dot(d8(0),.06,6,8)]),
 [seq(*steps8m),seq(*steps8d),seq(*steps8c)]+flick)
# 9 it throws
T9=1.6*BAR; A9=(IX-.3,0,-22.4)
def p9(l): return hand(A9,176,l)
keys9=[(0,(-.1,1.25,.42)),(.55,(-.12,1.28,.42)),(1.15,(-.18,.72,.48)),(1.45,(-.18,.70,.46)),(1.72,(-.05,2.0,.42))]
rel=p9((-.02,2.12,.44))
shot("08-throw",T9,world(([IX+3.4,.5,-20.6],[IX-.1,1.45,-22.6],46),[sea(120000,.16,(-30,30),(-50,0)),FLOOR]+word()+[man(A9,176,[{"clip":"Idle_Loop"},{"clip":"Crouch_Idle_Loop","start":.55,"fade":.55},{"clip":"Idle_Loop","start":1.45,"fade":.24}],
   reaches=[{"name":"hold","joint":"hand_r","to":"palm","mix":1},{"name":"both","joint":"hand_l","to":"palm","mix":.9,"until":1.8,"fade":.3}],looks=[{"name":"up","joint":"Head","joints":3,"at":[IX,13,-27],"mix":.8}]),skin(40000,.24),
   {"id":"palm","mesh":{"sphere":.001},"color":"#000000","hidden":True,"at":[round(v,3) for v in p9((-.1,1.17,.40))]},dot(p9(keys9[0][1]),.07,7,12)],light=dict(SOFT,strength=1.4)),
 [seq(*[move("dot",p9(k[1]),k[0]-keys9[i][0],e) for i,(k,e) in enumerate(zip(keys9[1:],("in_out_sine","in_out_cubic","linear","in_quad")))],move("dot",rel,.03),move("dot",(IX,16,-26.4),1.9,"out_cubic")),
  seq(*[move("palm",p9((k[1][0],k[1][1]-.09,k[1][2]-.03)),k[0]-keys9[i][0],e) for i,(k,e) in enumerate(zip(keys9[1:],("in_out_sine","in_out_cubic","linear","in_quad")))],move("palm",p9((-.1,2.0,.4)),.4,"out_quad"),move("palm",p9((-.24,1.5,.4)),1.2,"in_out_sine")),
  seq(cam([IX+3.0,.42,-20.4],[IX-.1,1.5,-22.6],1.62),cam([IX+2.7,.36,-20.1],[IX-.1,9.5,-25.8],T9-1.62,ease="out_cubic"))])
# 10 up with it, to where it hangs
T10=1.6*BAR
shot("09-flight",T10,world(([IX+.5,3.0,-19.5],[IX,6,-27],52),[sea(120000,.1,(-45,45),(-60,14)),FLOOR]+word()+[dot((IX,2.6,-24),.1,3,8)]),
 [seq(move("dot",(IX,15.4,-26.6),2.3,"out_quart"),wait(.45),move("dot",(DOT[0],DOT[1],DOT[2]),T10-2.75,"in_quad")),col("dot","#4a2210",2.6),
  seq(cam([IX+1.1,14.4,-19.2],[IX,14.6,-27],2.3,ease="out_quart"),cam([IX+1.5,14.2,-18.6],[IX,13.9,-27],T10-2.3))])
# 11 it lights
T11=2.6*BAR
lit=[]
for i,c in enumerate(W):
    dt=.10+.17*abs(i-3); lit+= [seq(wait(dt),col(f"w{i}","#ffffff",.07,"out_quad"),col(f"w{i}",GRAD[i],.55,"out_quad")),seq(wait(dt+.03),{"do":"place_to","node":f"w{i}","to":[round(X[c],3),1.1,Z],"duration":.2,"ease":"out_quad"},{"do":"place_to","node":f"w{i}","to":[round(X[c],3),0,Z],"duration":.55,"ease":"out_bounce"})]
ring={"id":"ring","color":"#000000","mesh":{"cloud":{"count":60000,"size":.10,"light":.9,"color":["#ffd9a0","#ff5c8a","#4d7bff"],"along":[0,1,0],"form":{"sphere":.4}}},"at":[round(DOT[0],3),DOT[1],DOT[2]]}
shot("10-light",T11,world(([IX-1.5,7.5,-6],[IX,11.5,-28],50),[sea(230000,.12,(-70,70),(-90,24)),sea(200000,.75,(-80,80),(-95,26),.045,"0.05*sin(1.3*x)*cos(1.1*z)","sea2",GRAD),FLOOR]+word("#05060c",.95)+[dot(DOT,.12,9,46),ring]),
 [seq(sc("dot",[24,9,24],.07),sc("dot",DR/.12,.5,"out_back")),*lit,seq(wait(.02),col("ring","#ffffff",.05),{"do":"burst","node":"ring","from":[round(DOT[0],3),DOT[1],DOT[2]],"speed":[26,20],"gravity":6,"color":"#ff8a5a","duration":2.6}),
  seq(wait(.25),col("sea2","#ffffff",1.3,"out_quad")),
  seq(cam([IX-1.7,7.2,-3],[IX-.2,10.6,-28],.9,ease="out_quad"),cam([0,3.2,17],[0,7.4,-30],T11-.9,56,"in_out_cubic"))])
for n in SHOTS[-1][2]["world"]["nodes"]:
    if n["id"]=="sea2": n["color"]="#000000"
# 12 it goes out
T12=1.7*BAR; LW=dict(cols=GRAD,glow=.8)
A12=(-1.2,0,-9)
shot("11-gone",T12,world(([-1.9,1.35,-3.6],[-.2,4.4,-30],44),[sea(200000,.28,(-60,60),(-80,6),.03,"0.05*sin(1.3*x)*cos(1.1*z)","sea",GRAD),FLOOR]+word(**LW)+[man(A12,180,[{"clip":"Idle_Loop"}],True),
  {"id":"skin","color":"#ffffff","mesh":{"cloud":{"count":42000,"size":.011,"light":.34,"color":["#ffb27a","#ff5c8a","#8a5cff"],"along":[0,1,0],"form":{"character":"man"}}}},dot(DOT,DR,3,34)]),
 [seq(wait(1.0),{"do":"burst","node":"skin","from":[A12[0]+1.2,-.4,A12[2]+1.2],"speed":[.8,.7],"gravity":-.35,"color":"#ff8a5a","duration":T12-1.0}),cam([-2.4,1.55,-4.9],[-.4,4.8,-30],T12)])
# 13 time turns; it sits by the light
T13=3.2*BAR; A13=(IX+.1,TOP-.40,Z+D+.12)
shot("12-return",T13,world(([IX+1.5,TOP+1.0,Z+D+5.0],[IX+.35,TOP+.98,Z+D-.6],25),[sea(230000,.28,(-70,70),(-90,24),.03,"0.05*sin(1.3*x)*cos(1.1*z)","sea",GRAD),FLOOR]+word(**LW)+[man(A13,10,[{"clip":"Sitting_Idle_Loop"}],looks=[{"name":"side","joint":"Head","joints":3,"at":"dot","start":2.4,"fade":1.2,"mix":.6}]),
  {"id":"body","color":"#ffffff","mesh":{"cloud":{"count":52000,"size":.010,"light":.34,"color":["#8a5cff","#ff5c8a","#ffd0a0"],"along":[0,1,0],"form":{"surface":{"y":f"{TOP}+0.4*sin(2*x)","x":[-4,14],"z":[-34,-20]}}}}},dot((DOT[0]+.9,DOT[1]-.55,DOT[2]-2.4),DR,1.7,34)]),
 [seq(wait(.3),flow("body",{"character":"man"},1.8,swirl=.9,sweep=.35,ease="in_out_cubic")),seq(cam([IX+1.3,TOP+.98,Z+D+4.6],[IX+.3,TOP+.98,Z+D-.6],3.0),cam([3,6.2,17],[0,7.6,-30],T13-3.0,52,"in_out_cubic"))])
if __name__=="__main__":
    t=0; edl=[]
    for name,dur,doc in SHOTS:
        json.dump(doc,open(name+".animation.xdef.json","w"),ensure_ascii=False); edl.append((name,round(t,3),round(dur,3))); t+=dur
    json.dump(edl,open("edl.json","w")); print(len(SHOTS),round(t,2)); [print(*e) for e in edl]
