// node tools/build-feed.mjs <clean deployed folder> <empty output folder> <version> <beta deployment>
// Read the publisher PEM from stdin. Do not put the key in the checkout.
import {createPrivateKey,createPublicKey,sign} from "node:crypto";
import {componentsFor,branchComponents} from "./feed-components.mjs";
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
const revision=Number(process.env.CINESYNC_DESKTOP_REVISION??0);
if(!Number.isInteger(revision)||revision<0||revision>999999)throw Error("Invalid desktop build revision");
const artifact=version+(revision?"-r"+revision:"");
const root=join(output,"win-x64"),archives=join(root,"v"+artifact);
mkdirSync(archives,{recursive:true});
function signed(channel,components){
    const data=Buffer.from(JSON.stringify({product:"CineSync",edition:"desktop",platform:"win-x64",version,revision,channel,components}));
    if(data.length>1024*1024)throw Error("Manifest exceeds the client limit");
    const sig=sign(null,data,key).toString("base64");
    return {data,signature:{key:"cinesync-release-20261217",sig}};
}
let components;
for(const channel of ["stable","beta"]){
    components=componentsFor(channel==="beta"?resolve(betaDir):source,archives,artifact,components);
    const branch=signed(channel,branchComponents(components,artifact));
    const document={...branch.signature,body:branch.data.toString("base64")};
    writeFileSync(join(root,channel+".json"),JSON.stringify(document),{flag:"wx"});
}
