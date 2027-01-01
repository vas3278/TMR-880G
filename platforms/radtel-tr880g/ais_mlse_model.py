import numpy as np
from pathlib import Path
import argparse,zipfile,io
from ais_pluto import packet
parser=argparse.ArgumentParser(description='Regenerate fixed-point model from the frozen NPZ or corpus ZIP')
parser.add_argument('model',type=Path);parser.add_argument('--out',type=Path,default=Path(__file__).with_name('ais_mlse_model.h'))
args=parser.parse_args()
p=np.load(io.BytesIO(zipfile.ZipFile(args.model).read('analysis/ais_viterbi_frozen_v1.npz')) if args.model.suffix=='.zip' else args.model)
pat=((np.arange(128)[:,None]>>np.arange(6,-1,-1))&1)*2-1
T,Q,W,V,A=(p[k] for k in ('T','Q','W','V','A'))
H=pat.T@T/128;J=pat.T@Q/128
# Q12 for lookup coefficients and energies.
print('linear err',np.max(abs(T-pat@H)),np.max(abs(Q-pat@J)))
def run(s):
 k=0
 while k<5 and ((s>>k)&1)==((s>>(k+1))&1):k+=1
 return k
# Reachable payload groups given last six NRZI levels; 0 also preamble.
states=[(0,s) for s in range(64)]
states += sorted((run(s),s) for s in range(64) if run(s))
cur=set(((s<<1)|((s&1)^1))&63 for s in range(64))
for g in range(7,14):
 states+= [(g,s) for s in sorted(cur)]
 cur={((s<<1)|(s&1))&63 for s in cur}
states += [(14,s) for s in range(64)]
print('HD states',len(states))
assert len(states)==226
mp=np.full((15,64),255,int)
for i,(g,s) in enumerate(states):mp[g,s]=i
def arr(name,a,typ='int16_t'):
 a=np.asarray(a);shape=''.join('[%d]'%s for s in a.shape)
 def render(a):
  if a.ndim==1:return '{'+','.join(str(int(v)) for v in a)+'}'
  return '{\n'+',\n'.join(render(v) for v in a)+'\n}'
 definition=f'static const {typ} {name}{shape}={render(a)};\n'
 if name in ('ml_e','ml_f','ml_t','ml_t2'):
  return (f'#if defined(RT_ML_SHARED_TABLES) && !defined(RT_ML_EXP_DEFINE)\nextern const {typ} {name}{shape};\n#else\n'
          '#ifdef RT_ML_SHARED_TABLES\n#define RT_ML_MODEL_STORAGE const\n#else\n#define RT_ML_MODEL_STORAGE static const\n#endif\n'
          +definition.replace('static const','RT_ML_MODEL_STORAGE',1)+'#undef RT_ML_MODEL_STORAGE\n#endif\n')
 return definition
def q(a,k):return np.rint(a*k).astype(int)
out='/* Generated from frozen v1 channel model; see ais_mlse_model.py. */\n'
out+=arr('ml_h',q(H@W,4096))+arr('ml_j',q(J@V,4096))
out+=arr('ml_a',q(A,4096))+arr('ml_e',q((T@W*T).sum(1),4096),'uint32_t')+arr('ml_f',q((Q@V*Q).sum(1),4096),'uint32_t')
out+=arr('ml_t',q(T,256))+arr('ml_t2',q(T*T,16),'uint16_t')
out+='#ifdef RT_ML_EXP_DEFINE\n'+arr('ml_exp',q(np.exp(-np.arange(1537)/192),4096),'uint16_t').removeprefix('static ')+'#else\nextern const uint16_t ml_exp[1537];\n#endif\n' # delta index = Q7 /2, exp(-delta/3)
out+=arr('ml_slot',mp,'uint8_t')+arr('ml_state',np.asarray(states)[:,1],'uint8_t')+arr('ml_group',np.asarray(states)[:,0],'uint8_t')+arr('ml_run',np.array([run(s) for s in range(64)]),'uint8_t')
# At payload positions before the earliest possible end flag, remaining
# unstuffed bits are positive regardless of the survivor's stuffing count.
payload=np.full((96,2),255,int)
for j,(g,s) in enumerate(states[:96]):
 for bit in (0,1):
  hd=bit==(s&1)
  if g==5 and hd:continue
  payload[j,bit]=mp[g+1 if hd else 0,((s<<1)|bit)&63]
out+=arr('ml_hd_payload',payload,'uint8_t')

pt=p['pt'];t=np.interp(np.arange(round(32*float(p['P'])))/float(p['P'])*5,np.arange(len(pt)),pt);t-=t.mean();t=np.round(t*16).astype(int);t[-1]-=t.sum()
out+=arr('ml_preamble',t)+arr('ml_known',np.array(packet(1)[:43]),'int8_t')+arr('ml_pt',q(pt,256))
args.out.write_text(out)

