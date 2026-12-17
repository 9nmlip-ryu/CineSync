// Sign library assets and public subtitle adapters. The host owns HTTPS and file access.
import { readFileSync as read, writeFileSync as write, mkdirSync } from "node:fs";
import { createPrivateKey, createPublicKey, createHash, sign, verify } from "node:crypto";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { deflateSync, inflateSync } from "node:zlib";
import assert from "node:assert/strict";
const repo=resolve(dirname(fileURLToPath(import.meta.url)),"..");
const [secret,dir,version]=process.argv.slice(2);
assert(secret && dir && /^1\.\d{1,4}\.\d{1,4}$/.test(version), "library-pack.mjs KEY OUTPUT VERSION");
const key=createPrivateKey(read(secret));
const pub=createPublicKey(key);
assert(key.asymmetricKeyType==="ed25519" && read(join(repo,"desktop/module_key.h"),"utf8")
    .includes(pub.export({format:"der",type:"spki"}).subarray(-32).toString("hex")));
const digest=data=>createHash("sha256").update(data).digest("hex");
function signed(object){
    const body=Buffer.from(JSON.stringify(object)),sig=sign(null,body,key);
    assert(verify(null,body,pub,sig));
    return Buffer.from(JSON.stringify({body:body.toString("base64"),sig:sig.toString("base64")}));
}
const base={platform:"win-x64",api:2,id:"library",version};
const files=[],parts=[];
for (const name of ["Library.qml","LibraryCaptions.qml","Series.js","series-aliases.json","Art.qml","DragBar.qml","SubtitleProviders.js","Search.qml","Releases.js","Collection.qml","feeds.json","images.json","organize.json"]) {
    const data=read(join(repo,"assets",name)),compressed=deflateSync(data,{level:9});
    assert(data.length>0 && data.length<=2**20 && inflateSync(compressed).equals(data));
    assert(!/-----BEGIN .*PRIVATE KEY|[a-z]:\\Users\\|module-signing|v1\/sub\/search\?token=|private-build\.json|runtime-approval\.json|provider\.dll|\.dpapi/i.test(data.toString()));
    files.push({name,bytes:data.length,packed:compressed.length,sha256:digest(data)});
    parts.push(compressed);
}
const header=signed({...base,format:"cine-module/1",files});
const size=Buffer.alloc(4);size.writeUInt32BE(header.length);
const pkg=Buffer.concat([Buffer.from("CSM1"),size,header,...parts]);
const name="library-"+version+".csmodule";
const meta=signed({...base,format:"cine-library/1",bytes:pkg.length,sha256:digest(pkg)});
mkdirSync(dir,{recursive:true});
write(join(dir,name),pkg,{flag:"wx"});
write(join(dir,"library.json"),meta,{flag:"wx"});
console.log(name,pkg.length,digest(pkg),files.map(f=>f.name));
