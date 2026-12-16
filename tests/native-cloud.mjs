import {start,config} from "../server/src/server.js";
import {once} from "node:events";
import {spawn} from "node:child_process";
const service=start(config({PUBLIC_ORIGIN:"http://127.0.0.1",PORT:"0",REQUIRE_CODE:"false",QUIET:"true"}));
try{
    if(!service.server.listening)await once(service.server,"listening");
    service.cfg.origin+=":"+service.server.address().port;
    const child=spawn(process.argv[2],["--cloud",service.cfg.origin],{stdio:"inherit",windowsHide:true,timeout:26000});
    process.exitCode=(await once(child,"exit"))[0]??1;
}finally{await service.stop()}
