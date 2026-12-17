// node tools/build-feed.mjs <clean deployed folder> <empty output folder> <version> <beta deployment>
// Read the publisher PEM from stdin. Do not put the key in the checkout.
import {createPrivateKey,createPublicKey,sign} from "node:crypto";
import {componentsFor} from "./feed-components.mjs";
import {mkdirSync,readdirSync,readFileSync,writeFileSync} from "node:fs";
import {join,resolve,sep} from "node:path";

const [src,dst,version,betaDir]=process.argv.slice(2);
if(!src||!dst||!betaDir||!/^\d+\.\d+\.\d+$/.test(version||""))throw Error("Expected source, output, release version and beta deployment");
const source=resolve(src),output=resolve(dst);
const key=createPrivateKey(readFileSync(0));
const publicKey=createPublicKey(key).export({format:"jwk"});
if(publicKey.crv!=="Ed25519"||Buffer.from(publicKey.x,"base64url").toString("base64")!=="ftvtbaH2+s9FDgW6MxkFccmyHV5R2hgeAwp9uKQZKPY=")
    throw Error("Unexpected release key");
mkdirSync(output,{recursive:true});
if(output===source||output.startsWith(source+sep)||readdirSync(output).length)throw Error("Use an empty, separate output directory");
let components;
for(const channel of ["stable","beta"]){
    components=componentsFor(channel==="beta"?resolve(betaDir):source,output,version,components);
    const data=Buffer.from(JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",version,channel,components}));
    if(data.length>1024*1024)throw Error("Manifest exceeds the client limit");
    const sig=sign(null,data,key).toString("base64");
    writeFileSync(join(output,channel+".json"),data,{flag:"wx"});
    writeFileSync(join(output,channel+".json.sig"),JSON.stringify({key:"cinesync-release-20261217",sig}),{flag:"wx"});
}
