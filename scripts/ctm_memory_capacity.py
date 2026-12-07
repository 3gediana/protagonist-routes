import torch,json
torch.manual_seed(7)
device='cuda'
B,T,I,A=512,180,128,14
def capacity(H,ticks,trace_len,seq,cue,weight_cache):
    S=H//2
    if H not in weight_cache:
        weight_cache[H]=(
            torch.randn(I,H,device=device)*(1.0/(I**0.5)),
            torch.randn(H,H,device=device)*(0.7/(H**0.5)),
            torch.zeros(H,device=device),
            torch.zeros(H,device=device),
        )
    Win,Wr,bi,br=weight_cache[H]
    h=torch.zeros(B,H,device=device)
    trace=torch.zeros(B,trace_len,H,device=device); pos=0
    feats=[]
    alpha=(0.1/max(ticks,1))/0.08
    alpha=min(max(alpha,0.0),1.0)
    for t in range(T):
        inp=seq[:,t,:]@Win+bi
        if ticks == 0:
            h=torch.tanh(inp)
        for _ in range(ticks):
            target=torch.tanh(inp+h@Wr+br)
            h=h+alpha*(target-h)
            trace[:,pos,:]=h
            pos=(pos+1)%trace_len
        sync=(trace[:,:, :S]*trace[:,:,S:2*S]).mean(1)
        feats.append(torch.cat([h,sync],1))
    X=torch.stack(feats,1) # B,T,F
    # evaluate reconstructing cue at t-k from feature at t, using first half train second half test
    out=[]
    for delay in [0,1,2,4,8,12,16,24,32]:
        if T-delay<40: continue
        x=X[:,delay:,:].reshape(-1,X.shape[-1])
        y=cue[:,:-delay or None,0].reshape(-1) if delay else cue[:,:,0].reshape(-1)
        n=x.shape[0]//2
        xtr,xte=x[:n],x[n:]
        ytr,yte=y[:n],y[n:]
        xtr=torch.cat([xtr,torch.ones(n,1,device=device)],1)
        xte=torch.cat([xte,torch.ones(xte.shape[0],1,device=device)],1)
        lam=1e-3*torch.eye(xtr.shape[1],device=device)
        w=torch.linalg.solve(xtr.T@xtr+lam,xtr.T@ytr)
        pred=xte@w
        ssres=((pred-yte)**2).sum(); sstot=((yte-yte.mean())**2).sum()
        out.append((delay,float(1-ssres/sstot)))
    return out
seq=torch.randn(B,T,I,device=device)*0.15
cue=(torch.rand(B,T,1,device=device)>0.5).float()*2-1
seq[:,:,0]=cue[:,:,0]
weight_cache={}
res={}
for name,H,t,l in [('ctm_h96_t1',96,1,4),('ctm_h96_t3',96,3,4),('ctm_h96_t5',96,5,4),('ctm_h128_t3',128,3,4),('ctm_h96_trace8',96,3,8),('feedforward_h96',96,0,4)]:
    res[name]=capacity(H,t,l,seq,cue,weight_cache)
print(json.dumps(res,indent=2))
