"""Rebuild the 48 kHz horizontal KEMAR bank. Offline only, Python + NumPy."""
from pathlib import Path
import numpy as np

assets=Path(__file__).resolve().parents[1]/'assets'
N=8192
def spectrum(h):
    return (abs(np.fft.rfft(h,n=N,axis=1))**2).mean(axis=(0,2))

def main():
    with np.load(assets/'hrir_kemar_h0.npz',allow_pickle=False) as model:
        az,h=model['az'],model['hrir'].astype(float)
    assert h.shape==(72,512,2)
    # The filters share a time origin. Use the same windowed sinc on both ears.
    delta=np.arange(560)[:,None]*44100/48000-np.arange(512)
    kernel=np.sinc(delta)*np.sinc(delta/48)*(abs(delta)<48)
    h=np.einsum("ij,ajk->aik",kernel,h,optimize=True)*44100/48000
    f=np.fft.rfftfreq(N,1/48000)
    power=spectrum(h)
    # Horizontal diffuse-field average. Smooth in fractional octave bands.
    lo=np.searchsorted(f,f/2**(1/6))
    hi=np.searchsorted(f,f*2**(1/6),side='right')
    cum=np.r_[0,np.cumsum(power)]
    smooth=(cum[hi]-cum[lo])/(hi-lo)
    band=(f>=100)&(f<=12000)
    db=10*np.log10(np.maximum(smooth,1e-12))
    target=(db[band].max()+db[band].min())/2-1.6
    gain=np.clip(target-db,-12,12)
    gain*=np.clip((f-45)/30,0,1)*np.clip((16000-f)/3000,0,1)
    # Minimum phase by folding the real cepstrum. Preserve interaural delay.
    cep=np.fft.irfft(gain*np.log(10)/20)
    cep[1:N//2]*=2
    cep[N//2+1:]=0
    eq=np.exp(np.fft.rfft(cep))
    h=np.fft.irfft(np.fft.rfft(h,n=N,axis=1)*eq[None,:,None],axis=1)[:,:640,:].copy()
    h[:,-40:]*=np.cos(np.linspace(0,np.pi/2,40))[None,:,None]**2
    # Equal RMS to bypass for frontal, speech-band (300..3400 Hz) white noise.
    h/=np.sqrt(spectrum(h[az==0])[(f>=300)&(f<=3400)].mean())
    p=spectrum(h)
    bands=100*2**(np.arange(22)/3)
    levels=np.array([10*np.log10(p[(f>=b/2**(1/6))&(f<b*2**(1/6))].mean()) for b in bands])
    print('1/3 octave dB relative to band mean',np.round(levels-levels.mean(),2))
    print('front RMS',np.sqrt(spectrum(h[az==0])[(f>=300)&(f<=3400)].mean()))
    print('ITD',np.argmax(np.correlate(*h[az==90][0].T,'full'))-(h.shape[1]-1))
    assert np.max(abs(levels-levels.mean()))<2
    assert abs(np.argmax(np.correlate(*h[az==90][0].T,'full'))-(h.shape[1]-1)+38)<=1
    np.savez_compressed(assets/'hrir_kemar_48.npz',az=np.ascontiguousarray(az,dtype='<f8'),hrir=np.ascontiguousarray(h,dtype='<f4'))

if __name__=='__main__':main()
