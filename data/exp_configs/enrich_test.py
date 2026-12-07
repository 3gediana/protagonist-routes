# null-model party enrichment test: protagonists clustering near real herbivores vs random points
import json,glob,math,random,sys,os
random.seed(0)
def test(pat):
 base=sorted(glob.glob(f'/home/ubuntu/repos/protagonist-routes/data/runs/{pat}/*/trace'),key=os.path.getmtime)
 if not base: print(pat,'no trace'); return
 gs=sorted(glob.glob(base[-1]+'/generation_4*/episode_0/viewer_frames.jsonl'))
 if not gs: print(pat,'no frames'); return
 f=gs[-1]
 frames=[json.loads(l) for l in open(f)]
 real=null=0;n=0
 for fr in frames[::4]:
  herbs=[a for a in fr['agents'] if a['a']==1 and a.get('al',1)]
  prots=[(a['x'],a['y']) for a in fr['agents'] if a['a']==0 and a.get('al',1)]
  if not herbs or len(prots)<4: continue
  n+=1
  def party(pts):
   best=0
   for hx,hy in pts:
    best=max(best,sum(1 for px,py in prots if math.hypot(px-hx,py-hy)<10))
   return best
  if party([(h['x'],h['y']) for h in herbs])>=2: real+=1
  if party([(random.uniform(0,240),random.uniform(0,240)) for _ in herbs])>=2: null+=1
 print(pat,'gen',f.split('generation_')[1][:4],'real',round(real/max(1,n),3),'null',round(null/max(1,n),3),'enrichment',round(real/max(1,null),2))
for p in sys.argv[1:]: test(p)
