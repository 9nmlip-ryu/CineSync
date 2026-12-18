import {strict as assert} from 'node:assert';
import {mkdtempSync,writeFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
const dir=mkdtempSync(resolve(tmpdir(),'CineSync-share-'));
const worker=process.argv[2]||resolve("../Dev/library-build/transfer/CineSyncTransfer.exe");
const hash=createHash('sha1').update('CineSync').digest();
for(const privateItem of [false,true]){
  const file=resolve(dir,privateItem?'private.torrent':'public.torrent');
  const info=Buffer.concat([Buffer.from('d6:lengthi8e4:name8:test.mkv12:piece lengthi16384e6:pieces20:'),hash,Buffer.from(privateItem?'7:privatei1ee':'e')]);
  const tracker='https://example.invalid/private-token';
  writeFileSync(file,Buffer.concat([Buffer.from('d8:announce'+tracker.length+':'+tracker+'4:info'),info,Buffer.from('e')]));
  const r=spawnSync(worker,[],{windowsHide:true,timeout:8000,input:JSON.stringify({share:file})+'\n'});
  if(privateItem)assert.equal(r.status,4);
  else{
    assert.equal(r.status,0);
    assert.deepEqual(r.stdout,Buffer.concat([Buffer.from('d4:info'),info,Buffer.from('e')]));
  }
}
console.log('Public torrent stripped, private torrent rejected');
