# セルごとの弱り具合を言い当てられるかのシミュレーション（PLAN.md）。要: numpy
import numpy as np
rng=np.random.default_rng(1)
# 走行の電流（A、放電が正）: 加速・巡航・回生。1 セル組の抵抗 1.0 mΩ 前後、1 台だけ弱い
def drive(T):
    t=np.arange(0,T,.05); I=np.zeros(len(t)); k=0; lv=20
    while k<len(t):
        d=int(rng.uniform(3,14)/.05); tgt=rng.choice([rng.uniform(60,220),rng.uniform(5,35),-rng.uniform(20,90)],p=[.3,.45,.25]); r=min(int(rng.uniform(.6,2)/.05),len(t)-k); I[k:k+r]=np.linspace(lv,tgt,r); I[k+r:k+d]=tgt; lv=tgt; k+=d
    return t,I[:len(t)]
def run(minutes,every,weak,skew,delay):
    t,I=drive(minutes*60); R=rng.normal(1.0,.04,96); R[36]=weak; off=rng.normal(0,3,96)   # 残量のばらつき mV
    n=int(minutes*60/every); D=[];C=[]
    for j in range(n):
        t0=j*every+rng.uniform(0,.3); i=lambda x:np.interp(x,t,I)
        ts=t0+delay+np.arange(96)/96*skew+rng.uniform(0,.1)
        V=3700+off-R*i(ts); V=np.round(V+rng.normal(0,.5,96)); C.append(i(t0)); D.append(V)
    D=np.array(D);C=np.array(C);M=np.median(D,axis=1,keepdims=True); X=np.c_[C-C.mean()]; dR=-(X.T@(D-M-(D-M).mean(0)))[0]/(X**2).sum()
    z=(dR[36]-np.median(dR))/(1.4826*np.median(abs(dR-np.median(dR)))+1e-9); return dR[36],z,np.argmax(dR)==36
for name,skew,delay in (("理想: 全セル同時",0,.0),("0.3秒ずれ・セル順に0.1秒",.1,.3),("0.5秒ずれ・セル順に0.5秒",.5,.5)):
    for weak in (1.1,1.2,1.4):
        o=[]
        for m,e in ((10,60),(10,10),(30,10)):
            q=[run(m,e,weak,skew,delay) for _ in range(120)]; o.append(f"{m}分・{e}秒ごと: 1位で当たる {100*np.mean([x[2] for x in q]):.0f}%")
        print(name,f"弱さ {weak:.1f}倍 |"," / ".join(o))
