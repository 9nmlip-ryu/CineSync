import {readFileSync} from "node:fs";
import {verify,createHash,createPublicKey} from "node:crypto";
import assert from "node:assert/strict";
const data=readFileSync(process.argv[2]);
assert.equal(data.subarray(0,4).toString(),"CSA1");
const n=data.readUInt32BE(4);
assert(n>0&&n<=65536);
const {body,sig}=JSON.parse(data.subarray(8,8+n));
const raw=Buffer.from(body,"base64");
const publicKey=readFileSync(new URL("../desktop/addon_keys.h",import.meta.url),"utf8").match(/id=="library".*?fromHex\("([0-9a-f]{64})"/)[1];
const key=createPublicKey({type:"spki",format:"der",key:Buffer.from("302a300506032b6570032100"+publicKey,"hex")});
assert(verify(null,raw,key,Buffer.from(sig,"base64")));
const doc=JSON.parse(raw);
assert.equal(doc.id,"library");
assert.equal(doc.abi,"qt-mingw64-v2");
assert.equal(doc.api,2);
// Only the default library and its documented runtime may ship with the host.
const expected=new Set(["provider.dll","addon/NOTICE.txt",...[
    "CineSyncTransfer.exe","libtorrent-rasterbar.dll","libgcc_s_seh-1.dll",
    "libstdc++-6.dll","libwinpthread-1.dll","libssl-4-x64.dll","libcrypto-4-x64.dll"
].map(name=>"addon/worker/"+name)]);
let pos=8+n;
for(const file of doc.files){
    assert(expected.delete(file.name),"Unexpected or repeated file in bundled library");
    assert(Number.isSafeInteger(file.bytes)&&file.bytes>0&&file.bytes<=data.length-pos);
    assert.equal(createHash("sha256").update(data.subarray(pos,pos+file.bytes)).digest("hex"),file.sha256);
    pos+=file.bytes;
}
assert.equal(expected.size,0,"Incomplete bundled library");
assert.equal(pos,data.length);
