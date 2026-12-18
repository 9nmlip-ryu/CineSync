"""Render comparable offline clips from a 48 kHz mono 16 bit PCM WAV.
python tools/spatial-audition.py path/to/CineSyncSpatialTests.exe speech.wav output
The old path reproduces v1.2.5's literal 44.1 kHz taps at 48 kHz, not a resample.
"""
from pathlib import Path
import sys, wave, math, subprocess, tempfile
import numpy as np

exe,source,out=map(Path,sys.argv[1:])
out.mkdir(exist_ok=True,parents=True)
with wave.open(str(source),'rb') as w:
    assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(48000,1,2)
    pcm=np.frombuffer(w.readframes(w.getnframes()),'<i2').astype('<f4')/32768
pcm=np.pad(pcm,(0,(-len(pcm))%960))
n=len(pcm)//960
bank=np.load(Path(__file__).resolve().parents[1]/'assets/hrir_kemar_h0.npz',allow_pickle=False)
parts=[]
for direction in [0,30,-30,90,-90,180,999]:
    result=np.zeros(((n+45)*960,2))
    smoothed=90 if direction==999 else direction
    for i,b in enumerate(pcm.reshape(-1,960)):
        ang=90-180*i/n if direction==999 else direction
        smoothed+=.24*math.remainder(ang-smoothed,360)
        k=np.argmin(abs((bank["az"]-smoothed+180)%360-180))
        for ear in range(2):
            v=np.convolve(b,bank["hrir"][k,:,ear])*.8
            result[i*960:i*960+len(v),ear]+=v
    parts.append(result)
before=np.concatenate(parts)
oldhall=before.copy()
a=np.zeros(4201);b=np.zeros(2837)
for i,x in enumerate(before.mean(axis=1)):
    u,v=a[i%len(a)],b[i%len(b)]
    oldhall[i,0]+=.18*u+.1*v;oldhall[i,1]+=.1*u+.18*v
    a[i%len(a)]=x+u*.39;b[i%len(b)]=x+v*.31
clips={'01-before':before,'03-hall-before':oldhall}
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'in.pcm';dst=Path(d)/'out.pcm'
    pcm.tofile(src)
    for name in ['02-headphones','04-hall-headphones','05-hall-speakers']:
        subprocess.run([exe,'--render',src,dst,name],check=True)
        clips[name]=np.fromfile(dst,'<f4').reshape(-1,2)
# Shared gain, so the loudness difference is preserved.
factor=.82/max(np.max(abs(y)) for y in clips.values())
for name,data in sorted(clips.items()):
    assert data.shape==before.shape and np.all(np.isfinite(data)) and data.any()
    with wave.open(str(out/(name+'.wav')),'wb') as w:
        w.setparams((2,2,48000,0,'NONE',''))
        w.writeframes(np.rint(data*factor*32767).astype('<i2').tobytes())
print('Seconds per direction:',(n+45)*.02,'total:',len(before)/48000)
