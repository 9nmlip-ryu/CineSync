import {readFileSync as read, mkdirSync, writeFileSync, readdirSync, statSync} from "node:fs";
import {resolve, join} from "node:path";
import {createPrivateKey, createHash, sign, verify} from "node:crypto";
import {fileURLToPath} from "node:url";
const [build,worker,dev,dest]=process.argv.slice(2);
const source=fileURLToPath(new URL("../",import.meta.url));
const version=read(join(source,"CMakeLists.txt"),"utf8").match(/project\(CineSyncLibrary VERSION (\d+\.\d+\.\d+)/)[1];
const parts=version.split(".").map(Number);
if(parts.some(x=>x>999))throw Error("Version must use three fields 0-999");
// Reserve two digits for distinct signed builds of the same release.
const versionCode=parts.reduce((value,n)=>value*1000+n,0);
const revision=Number(process.env.CINESYNC_LIBRARY_REVISION??0);
if(!Number.isInteger(revision)||revision<0||revision>99)throw Error("Expected build revision 0-99");
const serial=versionCode>=1002000?versionCode*100+revision:versionCode;
const sha=data=>createHash("sha256").update(data).digest("hex");
const privateKey=createPrivateKey({key:Buffer.from(read(0,"utf8").trim(),"base64"),format:"der",type:"pkcs8"});
if(privateKey.asymmetricKeyType!=="ed25519")throw Error("Ed25519 key required");
const entries=[["provider.dll",read(resolve(build,"provider.dll"))]];
for(const exe of ["CineSyncTransfer.exe","libtorrent-rasterbar.dll","libgcc_s_seh-1.dll","libstdc++-6.dll","libwinpthread-1.dll","libssl-4-x64.dll","libcrypto-4-x64.dll"]){
    entries.push(["addon/worker/"+exe,read(join(worker,exe))]);
}
const notice=[];
function collect(path,name){
    if(statSync(path).isDirectory()){
        for(const part of readdirSync(path).sort())collect(join(path,part),name+"/"+part);
    }else notice.push(Buffer.from("\n\n=== "+name+" ===\n\n"),read(path));
}
for(const name of ["libtorrent-rasterbar","openssl","boost","json","libgcc","libwinpthread","libstdc++","crt"])
    collect(join(dev,"ucrt64/share/licenses",name),name);
notice.push(Buffer.from("\n\n"),read(join(worker,"runtime-notices.txt")));
entries.push(["addon/NOTICE.txt",Buffer.concat(notice)]);
const files=entries.map(([name,data])=>({name,bytes:data.length,sha256:sha(data)}));
const notesPath=join(source,"notes",version+".txt");
const notes=read(notesPath,"utf8").trim();
if(!notes||notes.length>500)throw Error("Provide 1-500 characters of plain-text release notes");
const body=Buffer.from(JSON.stringify({notes,providerPart:true,format:"cine-addon/1",platform:"win-x64",qt:"6.8.3",
    abi:"qt-mingw64-v2",slot:"workspace",api:2,id:"library",label:"影视库",version,serial,files}));
const sig=sign(null,body,privateKey);
if(!verify(null,body,privateKey,sig))throw Error("Could not verify release signature");
const header=Buffer.from(JSON.stringify({body:body.toString("base64"),sig:sig.toString("base64")}));
const prefix=Buffer.alloc(8);prefix.write("CSA1");prefix.writeUInt32BE(header.length,4);
const archive=Buffer.concat([prefix,header,...entries.map(([,data])=>data)]);
mkdirSync(dest,{recursive:true});
for(const [name,data] of [["library.csaddon",archive],["library.json",header],["library.provider",entries[0][1]],["SHA256SUMS.txt",
    sha(archive)+"  library.csaddon\n"+sha(header)+"  library.json\n"+files[0].sha256+"  library.provider\n"]])writeFileSync(join(dest,name),data,{flag:"wx"});
console.log("library",version,archive.length,sha(archive));
