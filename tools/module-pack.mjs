// Offline packaging. The private Ed25519 key is supplied by the packager, never by a client.
import {createHash, createPrivateKey, createPublicKey, generateKeyPairSync, sign} from "node:crypto";
import {readFileSync as read, writeFileSync as write, existsSync, mkdirSync, readdirSync} from "node:fs";
import {join, resolve, dirname} from "node:path";
import {fileURLToPath} from "node:url";
import {deflateSync} from "node:zlib";

const [keyPath, output, app, version="1.0.0", tool, platform="win-x64"]=process.argv.slice(2);
const repo=resolve(dirname(fileURLToPath(import.meta.url)), "..");
if (!keyPath) throw Error("module-pack.mjs KEY [OUTPUT APP VERSION [PRIVATE_DIR|-] [PLATFORM]]");
if (!existsSync(keyPath) && !output) {
    const {privateKey}=generateKeyPairSync("ed25519");
    write(keyPath,privateKey.export({format:"pem",type:"pkcs8"}),{flag:"wx",mode:0o600});
}
const key=createPrivateKey(read(keyPath));
if(key.asymmetricKeyType!=="ed25519")throw Error("Expected Ed25519");
const pub=createPublicKey(key).export({format:"der",type:"spki"}).subarray(-32).toString("hex");
if(!output){console.log(pub);process.exit(0)}
if(!read(join(repo,"desktop/module_key.h"),"utf8").includes(pub))throw Error("Signing key does not match client");
if(!/^\d+\.\d+\.\d+$/.test(version))throw Error("Use a numeric three-part version");
const digest=data=>createHash("sha256").update(data).digest("hex");
const envelope=meta=>{
    const body=Buffer.from(JSON.stringify(meta));
    return Buffer.from(JSON.stringify({body:body.toString("base64"),sig:sign(null,body,key).toString("base64")}));
};
const u32=n=>{const b=Buffer.alloc(4);b.writeUInt32BE(n);return b};
const catalog={format:"cine-catalog/1",platform,api:1,modules:{}};
mkdirSync(output,{recursive:true});
function pack(id,label,files) {
    const meta={format:"cine-module/1",id,label,version,platform,api:1,files:[]};
    const chunks=[];
    for(const [name,path] of files){
        const data=read(path), zipped=deflateSync(data,{level:6});
        meta.files.push({name,bytes:data.length,packed:zipped.length,sha256:digest(data)});
        chunks.push(zipped);
    }
    const signed=envelope(meta);
    const contents=Buffer.concat([Buffer.from("CSM1"),u32(signed.length),signed,...chunks]);
    write(join(output,id+".csmodule"),contents);
    catalog.modules[id]={label,version,bytes:contents.length,sha256:digest(contents)};
    console.log(id, version, contents.length);
}
const assets=names=>names.split(" ").map(n=>[n,join(repo,"assets",n)]);
if(app!=="-"){
    pack("library","影视库",assets("Library.qml DragBar.qml Art.qml Series.js series-aliases.json images.json organize.json"));
    const worker=join(app,"worker");
    const files=readdirSync(worker,{withFileTypes:true}).filter(x=>x.isFile()&&/^(CineSyncTransfer(\.exe)?|.*\.dll)$/.test(x.name)).map(x=>["worker/"+x.name,join(worker,x.name)]);
    if(!files.some(x=>x[0].includes("CineSyncTransfer")))throw Error("Missing packaged transfer worker");
    pack("search","资源搜索与下载",[...assets("Search.qml Releases.js Collection.qml DragBar.qml Art.qml feeds.json"),...files]);
    if(platform==="win-x64")pack("voice","语音聊天",["rnnoise.dll","livekit_ffi.dll"].map(n=>[n,join(app,n)]));
}
if(tool&&tool!=="-"){
    if(platform!=="win-x64")throw Error("Windows only");
    const config=JSON.parse(read(join(tool,"info.json"),"utf8"));
    pack("tool",config.label,["Panel.qml","Bridge.exe","info.json"].map(n=>[n,join(tool,n)]));
}
write(join(output,"catalog.json"),envelope(catalog));
