"""Restore the isolated MSYS2 UCRT64 C++ toolchain from pinned upstream archives."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import subprocess
import sys
import time
import urllib.request

tools=Path(__file__).resolve().parent
dev=tools.parents[3]/'Dev'
cache=dev/'deps'
cache.mkdir(parents=True,exist_ok=True)
packages=json.loads((tools/'ucrt64.lock.json').read_text('utf8'))
source_name='libtorrent-rasterbar-2.1.3.tar.gz'
source_url='https://github.com/arvidn/libtorrent/releases/download/v2.1.3/libtorrent-rasterbar-2.1.3.tar.gz'
source_sha='de05681acc564651211b4351af7d633a7a225587f0604611d657729dec299ae6'
def get(pair):
    name,sha=pair
    if not (name.startswith('mingw-w64-ucrt-x86_64-') or name==source_name) or Path(name).name!=name:
        raise ValueError(name)
    p=cache/name
    if p.exists() and hashlib.sha256(p.read_bytes()).hexdigest()==sha: return p
    if '--fetch' not in sys.argv: raise FileNotFoundError(p)
    for attempt in range(3):
        try:
            url=source_url if name==source_name else 'https://repo.msys2.org/mingw/ucrt64/'+name
            with urllib.request.urlopen(url,timeout=90) as resp:
                data=resp.read()
            if hashlib.sha256(data).hexdigest()!=sha: raise ValueError('hash mismatch: '+name)
            p.write_bytes(data)
            return p
        except OSError:
            if attempt==2: raise
            time.sleep(2)
print('Verified', get((source_name,source_sha)).name, flush=True)
if '--source-only' in sys.argv:
    sys.exit(0)
with ThreadPoolExecutor(6) as pool:
    jobs=[pool.submit(get,entry) for entry in packages.values()]
    for key,job in zip(packages,jobs):
        archive=job.result()
        print('Verified',archive.name,flush=True)
        if key=='qt-openssl':
            out=dev/key
            out.mkdir(exist_ok=True)
            subprocess.run(['tar','-xf',str(archive),'-C',str(out),'ucrt64/bin/libcrypto-3-x64.dll',
                            'ucrt64/bin/libssl-3-x64.dll','ucrt64/share/licenses/openssl/LICENSE'],check=True)
            continue
        subprocess.run(['tar','-xkf',str(archive),'-C',str(dev),'ucrt64'],check=True)
