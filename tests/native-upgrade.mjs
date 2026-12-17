// node Source/tests/native-upgrade.mjs <deployed client folder> <CineSyncDesktopTests.exe>
// Test fixture only. No release key, network or persistent installation.
import {generateKeyPairSync,sign} from "node:crypto";
import {writeFileSync,mkdtempSync,rmSync,mkdirSync,renameSync} from "node:fs";
import {join,resolve,sep} from "node:path";
import {execFileSync} from "node:child_process";
import {tmpdir} from "node:os";
import {componentsFor,branchComponents} from "../tools/feed-components.mjs";
if(process.argv.length!==4)throw Error("expected deployed directory and test executable");
const source=resolve(process.argv[2]), runner=resolve(process.argv[3]);
const stage=mkdtempSync(join(tmpdir(),"cinesync-upgrade-"));
try{
  const version="3.0.0-beta.2.8";
  const archives=join(stage,"v"+version);
  mkdirSync(archives);
  const components=branchComponents(componentsFor(source,archives,version),version);
  // The disposable fixture is a beta-only feed. Its filename must match the real beta channel.
  const original=components.app.url;
  components.app.url=original.replace("-app.zip","-beta-app.zip");
  renameSync(join(stage,original),join(stage,components.app.url));
  const {publicKey,privateKey}=generateKeyPairSync("ed25519");
  writeFileSync(join(stage,"test.pub"),Buffer.from(publicKey.export({format:"jwk"}).x,"base64url"));
  function manifest(name,parts){
    const data=Buffer.from(JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",channel:"beta",version,components:parts}));
    const sig=sign(null,data,privateKey).toString("base64");
    writeFileSync(join(stage,name+".json"),JSON.stringify({key:"cinesync-release-20261217",sig,body:data.toString("base64")}));
  }
  manifest("beta",components);
  manifest("wrong-path",{...components,app:{...components.app,url:"../untrusted.zip"}});
  manifest("wrong-size",{...components,app:{...components.app,size:0}});
  execFileSync(runner,["--test-upgrade",stage],{stdio:"inherit",windowsHide:true,timeout:60000});
}finally{
  if(resolve(stage).startsWith(resolve(tmpdir())+sep+"cinesync-upgrade-"))
    rmSync(stage,{recursive:true,force:true});
}
