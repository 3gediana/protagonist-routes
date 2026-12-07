"""Strict open-field cooperative-hunt scoreboard for protagonist ecology traces.

Usage: python3 hunt_scoreboard.py TRACE_ROOT [TRACE_ROOT...]
A trace root may be either a generation_* directory or the parent trace directory.
"""
import json,glob,sys,collections,os,math,csv,statistics,bisect

def world_size_for(combat_path):
    epd=os.path.dirname(combat_path)
    for name in ('viewer_world.json','replay_manifest.json'):
        path=os.path.join(epd,name)
        try:
            data=json.load(open(path))
            size=data.get('world_size')
            if isinstance(size,list) and len(size)==2:
                return float(size[0]),float(size[1])
        except Exception:
            pass
    return 600.0,600.0

def scan_file(path,damage_threshold=20.0):
    ev=[]
    try:
        for line in open(path):
            try: ev.append(json.loads(line))
            except Exception: pass
    except OSError:
        return []
    # Legacy AttackCapability events carried the right tick but omitted
    # time_seconds. Infer the clock scale from timestamped events and repair
    # those zero times; JSONL order alone is not needed here.
    ratios=[e['time_seconds']/e['tick'] for e in ev
            if isinstance(e.get('tick'),(int,float)) and e.get('tick',0)>0 and e.get('time_seconds',0)>0]
    tick_scale=statistics.median(ratios) if ratios else 0.1
    attacks=collections.defaultdict(list); deaths=[]
    for e in ev:
        if e.get('type')=='AgentAttacked':
            if e.get('time_seconds',0)==0 and e.get('tick',0)>0:
                e['time_seconds']=e['tick']*tick_scale
                e['time_inferred']=1
            attacks[e.get('victim')].append(e)
        elif e.get('type')=='AgentDied' and e.get('agent_archetype')==1:
            deaths.append(e)
    width,height=world_size_for(path)
    out=[]
    for d in deaths:
        if d.get('cause') not in ('predation','combat'):
            continue
        vid=d['agent_id']; t=d['time_seconds']
        ats=[e for e in attacks.get(vid,[]) if t-60<=e['time_seconds']<=t]
        prot=[e for e in ats if e.get('attacker_archetype')==0]
        if not prot: continue
        direct=collections.defaultdict(float)
        threshold_events=[]
        for e in ats:
            source=e.get('attack_source')
            # Legacy logs lack attack_source; the only legacy events with
            # missing time_seconds were generic direct-melee AttackCapability.
            legacy_direct=('attack_source' not in e and e.get('time_inferred'))
            if source in (1,4) or legacy_direct:
                direct[e['attacker']]+=e.get('damage',0)
            else:
                threshold_events.append(e)
        realized=collections.defaultdict(float)
        active=[]
        for e in sorted(threshold_events,key=lambda x:x['time_seconds']):
            active.append(e)
            cutoff=e['time_seconds']-1.0
            active=[x for x in active if x['time_seconds']>cutoff]
            if sum(x.get('damage',0) for x in active)>=damage_threshold:
                for hit in active:
                    realized[hit['attacker']]+=hit.get('damage',0)
                active=[]
        for attacker,value in direct.items():
            realized[attacker]+=value
        total_damage=sum(realized.values())
        prot_damage=sum(value for attacker,value in realized.items()
                        if any(e['attacker']==attacker and e.get('attacker_archetype')==0 for e in ats))
        prot_share=prot_damage/max(total_damage,1e-9)
        lethal_prot=any(t-8<=e['time_seconds']<=t for e in prot)
        if prot_share<0.9 or not lethal_prot or total_damage<=0:
            continue
        by=collections.defaultdict(lambda:[0,0.0])
        for e in prot:
            by[e['attacker']][0]+=1
        for attacker,value in realized.items():
            if attacker in by:by[attacker][1]+=value
        participants={a:v for a,v in by.items() if v[0]>=3 and v[1]/max(prot_damage,1e-9)>=.05}
        bins=collections.defaultdict(set)
        for e in prot:
            if e['attacker'] in participants:bins[int(e['time_seconds']//4)].add(e['attacker'])
        overlap=sum(1 for s in bins.values() if len(s)>=2)
        edge=min(d.get('agent_x',0),width-d.get('agent_x',0),d.get('agent_y',0),height-d.get('agent_y',0))
        coop=len(participants)>=2 and overlap>=2
        participant_times=[e['time_seconds'] for e in prot if e['attacker'] in participants]
        out.append(dict(victim=vid,t=round(t,1),first_attack_t=round(min(participant_times),1) if participant_times else None,
                        cause=d.get('cause'),edge=round(edge,1),open=edge>=30,
                        attackers=dict(sorted((a,[v[0],round(v[1],1)]) for a,v in participants.items())),
                        raw_attackers=len({e['attacker'] for e in ats}),overlap_bins=overlap,coop=coop,
                        protagonist_damage_share=round(prot_share,3)))
    return out

def circmean(ds):
 z=sum(complex(math.cos(math.radians(q)),math.sin(math.radians(q))) for q in ds)/len(ds)
 return math.degrees(math.atan2(z.imag,z.real)),abs(z)

def anglediff(a,b):return abs((a-b+180)%360-180)

def score_ep(epd,damage_threshold=20.0):
 rows=scan_file(epd+'/combat_events.jsonl',damage_threshold)
 if not rows or not os.path.exists(epd+'/agent_trace.csv'):return []
 pos=collections.defaultdict(dict);vel=collections.defaultdict(dict)
 for r in csv.DictReader(open(epd+'/agent_trace.csv')):
  a=int(r['agent_id']);t=float(r['time_seconds'])
  pos[a][t]=(float(r['x']),float(r['y']))
  if r.get('archetype_tag')=='1':vel[a][t]=(float(r['vx']),float(r['vy']))
 ptimes={a:sorted(series) for a,series in pos.items()}
 def nearest_pos(a,t,tol=2.1):
  ts=ptimes.get(a,[])
  if not ts:return None
  i=bisect.bisect_left(ts,t)
  choices=[]
  if i<len(ts):choices.append(ts[i])
  if i>0:choices.append(ts[i-1])
  if not choices:return None
  tt=min(choices,key=lambda x:abs(x-t))
  return pos[a][tt] if abs(tt-t)<=tol else None
 out=[]
 for ev in rows:
  if not ev['coop'] or not ev['open']:continue
  attackers=list(ev['attackers']);death_t=ev['t'];engage_t=ev.get('first_attack_t') or ev['t'];victim=ev['victim']
  # pre-hunt cohesion: synchronous attacker-attacker distance vs 100s shift of second attacker.
  # The window ends before the first recorded attack, not before death, so pursuit contact
  # during a long fight is not mislabeled as pre-hunt cohesion.
  ratios=[];syncmeds=[]
  for i,a in enumerate(attackers):
   for b in attackers[i+1:]:
    if a not in pos or b not in pos:continue
    ts=[t for t in pos[a] if engage_t-60<=t<=engage_t-10 and t in pos[b]]
    if len(ts)<8:continue
    ds=[math.dist(pos[a][t],pos[b][t]) for t in ts]
    sh=[]
    for t in ts:
     shifted=nearest_pos(b,t+100)
     if shifted is not None:sh.append(math.dist(pos[a][t],shifted))
    if len(sh)<8:continue
    sm=statistics.median(ds);hm=statistics.median(sh)
    syncmeds.append(sm);ratios.append(hm/max(sm,.1))
  # heading-relative geometry at attack moments
  vts=sorted(vel.get(victim,{}))
  means={}
  if vts:
   lines=[]
   for line in open(epd+'/combat_events.jsonl'):
    try:x=json.loads(line)
    except:continue
    if x.get('type')=='AgentAttacked' and x.get('victim')==victim and x.get('attacker') in attackers and death_t-60<=x.get('time_seconds',0)<=death_t:
     tt=min(vts,key=lambda z:abs(z-x['time_seconds']));vx,vy=vel[victim][tt]
     if math.hypot(vx,vy)<.2:continue
     bearing=math.atan2(x['attacker_y']-x['victim_y'],x['attacker_x']-x['victim_x']);head=math.atan2(vy,vx)
     lines.append((x['attacker'],math.degrees((bearing-head+math.pi)%(2*math.pi)-math.pi)))
   by=collections.defaultdict(list)
   for a,d in lines:by[a].append(d)
   for a,ds in by.items():
    if len(ds)>=3:
     m,c=circmean(ds)
     if c>=.4:means[a]=m
  seps=[]
  aa=list(means)
  for i in range(len(aa)):
   for j in range(i+1,len(aa)):seps.append(anglediff(means[aa[i]],means[aa[j]]))
  front=sum(1 for x in means.values() if abs(x)<90);back=sum(1 for x in means.values() if abs(x)>120)
  out.append({'where':epd,'victim':victim,'t':death_t,'first_attack_t':engage_t,'natt':len(attackers),'pre_shift_ratio':round(statistics.median(ratios),2) if ratios else None,'pre_median_dist':round(statistics.median(syncmeds),1) if syncmeds else None,'sep90_frac':round(sum(x>90 for x in seps)/len(seps),2) if seps else None,'frontback':front>0 and back>0,'attackers':attackers})
 return out
for root in sys.argv[1:]:
 root=root.rstrip("/")
 damage_threshold=float(os.environ.get("PE_LARGE_PREY_DAMAGE_THRESHOLD","20.0"))
 if '@' in root and not os.path.exists(root):
  prefix,threshold_text=root.rsplit('@',1)
  try:
   parsed_threshold=float(threshold_text)
  except ValueError:
   parsed_threshold=None
  if parsed_threshold is not None and os.path.exists(prefix):
   root=prefix
   damage_threshold=parsed_threshold
 all=[]
 eps=sorted(glob.glob(root+'/episode_*')) if os.path.basename(root).startswith('generation_') else sorted(glob.glob(root+'/generation_*/episode_*'))
 for epd in eps:
  for x in score_ep(epd,damage_threshold):
   x['gen']=int(epd.split('generation_')[-1].split('/')[0]);x['ep']=epd.split('episode_')[-1];all.append(x)
 print(root,'events',len(all))
 for x in all[:30]:print({k:v for k,v in x.items() if k!='where'})
 if all:
  print('summary pre_ratio_med',round(statistics.median(x['pre_shift_ratio'] for x in all if x['pre_shift_ratio'] is not None),2) if any(x['pre_shift_ratio'] is not None for x in all) else None,'sep90_mean',round(statistics.mean(x['sep90_frac'] for x in all if x['sep90_frac'] is not None),2) if any(x['sep90_frac'] is not None for x in all) else None,'frontback',sum(x['frontback'] for x in all),'/',len(all))
