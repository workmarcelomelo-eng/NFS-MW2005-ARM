# cmp.py <run>...: bench_scene.txt of each, whole scene and by 5 s stretches of the scene
import sys
R={}
for n in sys.argv[1:]:
    R[n]=[tuple(map(float,l.split())) for l in open(n+'/bench_scene.txt')]
def pc(v,p): v=sorted(v); return v[min(len(v)-1,int(len(v)*p))]
print(f"{'':10}quadros  dur  FPS   p50  p95  p99   max >50ms cpu   draws")
for n,f in R.items():
    f=[x for x in f if x[0]>5000]; ms=[x[1] for x in f]; T=sum(ms)/1000
    print(f"{n:10}{len(f):6} {T:5.1f} {len(f)/T:5.1f} {pc(ms,.5):5.1f} {pc(ms,.95):5.1f} {pc(ms,.99):5.1f} {max(ms):5.0f} {sum(m>50 for m in ms):4} {sum(x[2] for x in f)/len(f):5.2f} {sum(x[3] for x in f)/len(f):6.0f}")
print('FPS (draws) por 5 s de cena')
for n,f in R.items():
    o=[]
    for k in range(1,12):
        g=[x for x in f if k*5000<=x[0]<(k+1)*5000]
        if g: o.append(f"{len(g)*1000/sum(x[1] for x in g):4.0f}({sum(x[3] for x in g)/len(g):4.0f})")
    print(f"{n:10}",' '.join(o))
