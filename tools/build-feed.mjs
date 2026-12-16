// node tools/build-feed.mjs <clean deployed folder> <empty output folder> <version>
// Read the publisher PEM from stdin. Do not put the key in the checkout.
import {createHash,createPrivateKey,createPublicKey,sign} from "node:crypto";
import {execFileSync} from "node:child_process";
import {lstatSync,mkdirSync,readdirSync,readFileSync,writeFileSync} from "node:fs";
import {join,resolve,sep} from "node:path";

const [src,dst,version]=process.argv.slice(2);
if(!src||!dst||!/^\d+\.\d+\.\d+$/.test(version||""))throw Error("Expected source, output and release version");
const source=resolve(src),output=resolve(dst);
const key=createPrivateKey(readFileSync(0));
const publicKey=createPublicKey(key).export({format:"jwk"});
if(publicKey.crv!=="Ed25519"||Buffer.from(publicKey.x,"base64url").toString("base64")!=="2falAWI0TI9CjpNAY16kZ20T1uP7/IlDmOWbckxcl6U=")
    throw Error("Unexpected release key");
mkdirSync(output,{recursive:true});
if(output===source||output.startsWith(source+sep)||readdirSync(output).length)throw Error("Use an empty, separate output directory");
const hash=data=>createHash("sha256").update(data).digest("hex");
const groups={app:{},runtime:{}};
for(const file of readdirSync(source,{recursive:true})){
    const path=join(source,file),stat=lstatSync(path),rel=file.split(sep).join("/");
    if(stat.isDirectory())continue;
    if(!stat.isFile()||/\.(ini|pem|key|sqlite|db|log|py|pyd|torrent|dmp|pdb)$/i.test(rel))throw Error("Unexpected file "+rel);
    const group=rel==="README.md"||rel==="imageformats/qwebp.dll"||(/\.exe$/i.test(rel)&&rel!=="ffmpeg.exe")?"app":"runtime";
    groups[group][rel]=hash(readFileSync(path));
}
if(!groups.app["CineSyncNative.exe"]||!groups.runtime["Qt6Core.dll"])throw Error("Incomplete deployment");
const components={};
for(const [name,files] of Object.entries(groups)){
    const paths=Object.keys(files).sort();
    const digest=hash(paths.map(p=>p+"\t"+files[p]).join("\n"));
    const url="CineSync-v"+version+"-"+name+".zip";
    const archive=join(output,url);
    execFileSync("pwsh.exe",["-NoProfile","-NonInteractive","-Command",
        "$ErrorActionPreference='Stop';$a=[IO.Compression.ZipFile]::Open($env:CINE_ZIP,'Create');"+
        "try{foreach($p in (ConvertFrom-Json ([Console]::In.ReadToEnd()))){"+
        "$null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($a,(Join-Path $env:CINE_DIR $p),$p,'Optimal')}}finally{$a.Dispose()}"],
        {env:{...process.env,CINE_DIR:source,CINE_ZIP:archive},windowsHide:true,input:JSON.stringify(paths)});
    const zip=readFileSync(archive);
    components[name]={files,digest,url,size:zip.length,sha256:hash(zip)};
    console.log(name,paths.length,"files",zip.length,"bytes");
}
for(const channel of ["stable","beta"]){
    const data=Buffer.from(JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",version,channel,components}));
    if(data.length>1024*1024)throw Error("Manifest exceeds the client limit");
    const sig=sign(null,data,key).toString("base64");
    writeFileSync(join(output,channel+".json"),data,{flag:"wx"});
    writeFileSync(join(output,channel+".json.sig"),JSON.stringify({key:"cinesync-2026-12",sig}),{flag:"wx"});
}
