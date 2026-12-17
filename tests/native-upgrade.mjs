// node Source/tests/native-upgrade.mjs <deployed client folder> <CineSyncDesktopTests.exe>
// Test fixture only. No release key, network or persistent installation.
import {generateKeyPairSync,sign} from "node:crypto";
import {writeFileSync,mkdtempSync,rmSync} from "node:fs";
import {join,resolve,sep} from "node:path";
import {execFileSync} from "node:child_process";
import {tmpdir} from "node:os";
import {componentsFor} from "../tools/feed-components.mjs";
if(process.argv.length!==4)throw Error("expected deployed directory and test executable");
const source=resolve(process.argv[2]), runner=resolve(process.argv[3]);
const stage=mkdtempSync(join(tmpdir(),"cinesync-upgrade-"));
try{
  const version="3.0.0-beta.2.8";
  const components=componentsFor(source,stage,version);
  const data=JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",channel:"beta",version,components});
  const {publicKey,privateKey}=generateKeyPairSync("ed25519");
  const sig=sign(null,Buffer.from(data),privateKey).toString("base64");
  writeFileSync(join(stage,"test.pub"),Buffer.from(publicKey.export({format:"jwk"}).x,"base64url"));
  writeFileSync(join(stage,"beta.json"),data);
  writeFileSync(join(stage,"beta.json.sig"),JSON.stringify({key:"cinesync-release-20261217",sig}));
  execFileSync(runner,["--test-upgrade",stage],{stdio:"inherit",windowsHide:true,timeout:60000});
}finally{
  if(resolve(stage).startsWith(resolve(tmpdir())+sep+"cinesync-upgrade-"))
    rmSync(stage,{recursive:true,force:true});
}
