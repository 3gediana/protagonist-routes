"""Analyze event-level protagonist feed/mark/evict behavior in one trace episode.

Usage: python3 social_action_scan.py EPISODE_DIR [EPISODE_DIR...]
Outputs one JSON line per episode with aggregate adaptivity/selectivity metrics.
"""
import csv,json,sys,os,math,statistics,collections,bisect

def load_trace(path):
    rows=collections.defaultdict(dict)
    times=[]
    for r in csv.DictReader(open(path)):
        a=int(r['agent_id']);t=float(r['time_seconds'])
        rows[a][t]={k:(float(r[k]) if k in ('x','y','energy','fitness','vx','vy','alive') else r[k]) for k in ('x','y','energy','fitness','vx','vy','alive')}
        rows[a][t]['archetype_tag']=int(r.get('archetype_tag') or -1)
        rows[a][t]['in_cave']=float(r['in_cave']) if r.get('in_cave') not in (None,'') else -1.0
        times.append(t)
    return rows,sorted(set(times))

def nearest_time(times,t):
    if not times:return None
    return min(times,key=lambda x:abs(x-t))

def state_at(rows,times,a,t):
    tt=nearest_time(times,t)
    if tt is None or tt not in rows.get(a,{}):return None
    return rows[a][tt]

def state_before(rows,times,a,t):
    i=bisect.bisect_right(times,t)-1
    if i<0:return None
    return rows.get(a,{}).get(times[i])

def state_after(rows,times,a,t,tolerance=2.1):
    # Post-event metrics are only meaningful when the trace actually extends
    # beyond the requested horizon. Reject end-of-episode nearest samples.
    i=bisect.bisect_left(times,t)
    if i>=len(times) or abs(times[i]-t)>tolerance:return None
    return rows.get(a,{}).get(times[i])

def load_fingerprints(ep):
    path=os.path.join(ep,'protagonist_genomes.csv')
    out={}
    if not os.path.exists(path):return out
    for r in csv.DictReader(open(path)):
        out[int(r['agent_id'])]=[float(r[f'fp{i}']) for i in range(24)]
    return out

def cosine(a,b):
    dot=sum(x*y for x,y in zip(a,b));na=math.sqrt(sum(x*x for x in a));nb=math.sqrt(sum(x*x for x in b))
    return max(0.0,dot/max(na*nb,1e-9))

def scan_ep(ep):
    combat=os.path.join(ep,'combat_events.jsonl')
    trace=os.path.join(ep,'agent_trace.csv')
    if not os.path.exists(combat) or not os.path.exists(trace):return None
    events=[]
    for line in open(combat):
        try:e=json.loads(line)
        except Exception:continue
        if e.get('type')=='AgentSocialAction' and float(e.get('time_seconds',0))>=5:
            events.append(e)
    rows,times=load_trace(trace)
    fingerprints=load_fingerprints(ep)
    out={'episode':ep,'feed_events':0,'mark_events':0,'evict_events':0}
    feeds=[e for e in events if e.get('action')==0]
    marks=[e for e in events if e.get('action')==1]
    evicts=[e for e in events if e.get('action')==2]
    out['feed_events']=len(feeds);out['mark_events']=len(marks);out['evict_events']=len(evicts)
    # Feed adaptivity: energy should flow from richer actor to poorer target.
    diffs=[];rels=[];target_energy=[];actor_energy=[];target_energy_pct=[];actor_energy_pct=[];null_excess=[];null_percentile=[];null_median_excess=[];null_candidate_counts=[]
    for e in feeds:
        t=float(e['time_seconds']);a=state_before(rows,times,e['actor'],t);b=state_before(rows,times,e['target'],t)
        if not a or not b:continue
        if 'actor_energy_before' in e and 'target_energy_before' in e:
            exact_actor_energy=float(e['actor_energy_before']);exact_target_energy=float(e['target_energy_before'])
        else:
            exact_actor_energy=a['energy'];exact_target_energy=b['energy']
        chosen=exact_actor_energy-exact_target_energy
        diffs.append(chosen);rels.append(float(e.get('relatedness',0)))
        actor_energy.append(exact_actor_energy);target_energy.append(exact_target_energy)
        # Null over simultaneously eligible kin: same actor, same timestamp, within
        # the same 24m feed radius, fingerprint relatedness >=0.6.
        i=bisect.bisect_right(times,t)-1
        candidates=[]
        if i>=0 and e['actor'] in fingerprints:
            tt=times[i]
            for cid,byt in rows.items():
                if cid in (e['actor'],e['target']) or tt not in byt or cid not in fingerprints:continue
                c=byt[tt]
                if c.get('archetype_tag')!=0 or c.get('alive',0)<=0:continue
                # Outside actors cannot feed companions inside caves. In newer
                # traces in_cave is explicit; legacy traces leave it as -1 and
                # retain the approximate all-position null.
                if a.get('in_cave',-1)==0 and c.get('in_cave',-1)==1:continue
                if math.dist((a['x'],a['y']),(c['x'],c['y']))<=24 and cosine(fingerprints[e['actor']],fingerprints[cid])>=0.6:
                    candidates.append(exact_actor_energy-c['energy'])
        if i>=0:
            tt=times[i]
            population=[]
            for cid,byt in rows.items():
                if tt not in byt:continue
                c=byt[tt]
                if c.get('archetype_tag')==0 and c.get('alive',0)>0:population.append(c['energy'])
            if population:
                target_energy_pct.append(sum(x<=b['energy'] for x in population)/len(population))
                actor_energy_pct.append(sum(x<=a['energy'] for x in population)/len(population))
        if candidates:
            null_candidate_counts.append(len(candidates))
            null_excess.append(chosen-statistics.mean(candidates))
            null_median_excess.append(chosen-statistics.median(candidates))
            null_percentile.append(sum(x<=chosen for x in candidates)/len(candidates))
    if diffs:
        out.update(feed_actor_minus_target_mean=round(statistics.mean(diffs),2),
                   feed_actor_minus_target_median=round(statistics.median(diffs),2),
                   feed_downhill_fraction=round(sum(x>0 for x in diffs)/len(diffs),3),
                   feed_actor_energy_mean=round(statistics.mean(actor_energy),2),
                   feed_target_energy_mean=round(statistics.mean(target_energy),2),
                   feed_actor_energy_percentile_mean=round(statistics.mean(actor_energy_pct),3) if actor_energy_pct else None,
                   feed_target_energy_percentile_mean=round(statistics.mean(target_energy_pct),3) if target_energy_pct else None,
                   feed_relatedness_mean=round(statistics.mean(rels),3),
                   feed_null_excess_mean=round(statistics.mean(null_excess),2) if null_excess else None,
                   feed_null_median_excess_mean=round(statistics.mean(null_median_excess),2) if null_median_excess else None,
                   feed_null_percentile_mean=round(statistics.mean(null_percentile),3) if null_percentile else None,
                   feed_null_candidates_mean=round(statistics.mean(null_candidate_counts),2) if null_candidate_counts else None)
    # Evict adaptivity: separation should persist beyond the immediate 4m push.
    dpre=[];d10=[];d30=[];rels=[];open_frac=[]
    for e in evicts:
        t=float(e['time_seconds']);aid=e['actor'];bid=e['target']
        pre_a=state_at(rows,times,aid,max(0,t-2));pre_b=state_at(rows,times,bid,max(0,t-2))
        p10a=state_after(rows,times,aid,t+10);p10b=state_after(rows,times,bid,t+10)
        p30a=state_after(rows,times,aid,t+30);p30b=state_after(rows,times,bid,t+30)
        if pre_a and pre_b:
            dpre.append(math.dist((pre_a['x'],pre_a['y']),(pre_b['x'],pre_b['y'])))
            edge=min(pre_a['x'],600-pre_a['x'],pre_a['y'],600-pre_a['y']);open_frac.append(edge>=30)
        if p10a and p10b:d10.append(math.dist((p10a['x'],p10a['y']),(p10b['x'],p10b['y'])))
        if p30a and p30b:d30.append(math.dist((p30a['x'],p30a['y']),(p30b['x'],p30b['y'])))
        rels.append(float(e.get('relatedness',0)))
    if dpre:
        out.update(evict_pre_dist_mean=round(statistics.mean(dpre),2),
                   evict_post10_dist_mean=round(statistics.mean(d10),2) if d10 else None,
                   evict_post30_dist_mean=round(statistics.mean(d30),2) if d30 else None,
                   evict_persistent_gain30=round(statistics.mean(d30)-statistics.mean(dpre),2) if d30 else None,
                   evict_relatedness_mean=round(statistics.mean(rels),3),
                   evict_open_fraction=round(sum(open_frac)/len(open_frac),3) if open_frac else None)
    # Mark spatial use: low dispersion per actor relative to how much actor moves means place-specific marking.
    by_actor=collections.defaultdict(list)
    for e in marks:by_actor[e['actor']].append((float(e['actor_x']),float(e['actor_y']),float(e['time_seconds'])))
    ratios=[];spreads=[]
    for a,ms in by_actor.items():
        if len(ms)<3:continue
        xs=[m[0] for m in ms];ys=[m[1] for m in ms]
        spread=(max(xs)-min(xs)+max(ys)-min(ys))/2
        # Use the actor's whole trajectory between first and last mark, not only
        # positions sampled at marking instants; otherwise repeated return-to-
        # site marking is indistinguishable from never leaving the site.
        t0=min(m[2] for m in ms);t1=max(m[2] for m in ms)
        # Exact mark positions are true trajectory samples too. Include them in
        # the movement denominator so sparse trace sampling cannot make the mark
        # spread appear larger than the actor's total movement envelope.
        traj=[{'x':m[0],'y':m[1]} for m in ms]
        for tt,p in sorted(rows.get(a,{}).items()):
            if t0<=tt<=t1:traj.append(p)
        if len(traj)>=3:
            pathspread=(max(p['x'] for p in traj)-min(p['x'] for p in traj)+max(p['y'] for p in traj)-min(p['y'] for p in traj))/2
            if pathspread>1:ratios.append(spread/pathspread)
        spreads.append(spread)
    if spreads:
        out.update(mark_actor_spread_mean=round(statistics.mean(spreads),2),
                   mark_spread_to_movement_median=round(statistics.median(ratios),3) if ratios else None,
                   mark_actors=len(by_actor))
    # Selectivity/noise proxies: repetition per actor-action and inter-event variability.
    per=collections.Counter((e['actor'],e['action']) for e in events)
    counts=list(per.values())
    if counts:
        out.update(action_actor_pairs=len(per),events_per_actor_action_mean=round(statistics.mean(counts),2),events_per_actor_action_median=round(statistics.median(counts),2))
    return out

for ep in sys.argv[1:]:
    r=scan_ep(ep)
    if r:print(json.dumps(r,ensure_ascii=False))
