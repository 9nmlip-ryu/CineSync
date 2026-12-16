// node Source/tests/native-upgrade.mjs <deployed client folder> <CineSyncDesktopTests.exe>
// Test fixture only. No release key, network or persistent installation.
import {createHash,generateKeyPairSync,sign} from "node:crypto";
import {readFileSync,writeFileSync,mkdtempSync,rmSync,readdirSync,statSync} from "node:fs";
import {join,resolve,sep} from "node:path";
import {execFileSync} from "node:child_process";
import {tmpdir} from "node:os";
if(process.argv.length!==4)throw Error("expected deployed directory and test executable");
const source=resolve(process.argv[2]), runner=resolve(process.argv[3]);
const stage=mkdtempSync(join(tmpdir(),"cinesync-upgrade-"));
const hash=data=>createHash("sha256").update(data).digest("hex");
try{
  const files={};
  for(const path of readdirSync(source,{recursive:true}).sort()){
    const src=join(source,path);
    if(statSync(src).isFile())files[path.split(sep).join("/")]=hash(readFileSync(src));
  }
  const digest=hash(Object.keys(files).sort().map(p=>p+"\t"+files[p]).join("\n"));
  const archive=join(stage,"update.zip");
  execFileSync("pwsh.exe",["-NoProfile","-NonInteractive","-Command",
    // Like the release builder, archive manifest files only. windeployqt also
    // creates empty QML directories that aren't part of the signed payload.
    "$ErrorActionPreference='Stop';Add-Type -AssemblyName System.IO.Compression.FileSystem;"+
    "$a=[System.IO.Compression.ZipFile]::Open($env:CINE_FIXTURE_ZIP,'Create');"+
    "try{foreach($f in Get-ChildItem -LiteralPath $env:CINE_FIXTURE_SOURCE -File -Force -Recurse){"+
    "$path=[IO.Path]::GetRelativePath($env:CINE_FIXTURE_SOURCE,$f.FullName).Replace([char]92,[char]47);"+
    "$null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($a,$f.FullName,$path,[System.IO.Compression.CompressionLevel]::Fastest)}}finally{$a.Dispose()}"],
    {env:{...process.env,CINE_FIXTURE_SOURCE:source,CINE_FIXTURE_ZIP:archive},windowsHide:true});
  const zip=readFileSync(archive);
  const data=JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",channel:"beta",
    version:"3.0.0-beta.2.8",components:{app:{files,digest,sha256:hash(zip),size:zip.length,url:"update.zip"}}});
  const {publicKey,privateKey}=generateKeyPairSync("ed25519");
  const sig=sign(null,Buffer.from(data),privateKey).toString("base64");
  writeFileSync(join(stage,"test.pub"),Buffer.from(publicKey.export({format:"jwk"}).x,"base64url"));
  writeFileSync(join(stage,"beta.json"),data);
  writeFileSync(join(stage,"beta.json.sig"),JSON.stringify({key:"cinesync-2026-12",sig}));
  execFileSync(runner,["--test-upgrade",stage],{stdio:"inherit",windowsHide:true,timeout:60000});
}finally{
  if(resolve(stage).startsWith(resolve(tmpdir())+sep+"cinesync-upgrade-"))
    rmSync(stage,{recursive:true,force:true});
}
