const tls=require('node:tls'),fs=require('node:fs'),cp=require('node:child_process');
const data=JSON.parse(fs.readFileSync(0,'utf8').trim());
let rejectedIdentity;
const peer=tls.createServer({
 requestCert:true,rejectUnauthorized:false, // Local fixture uses its own disposable client certificate.
 cert:'-----BEGIN CERTIFICATE-----\n'+data.cert+'\n-----END CERTIFICATE-----',
 key:'-----BEGIN PRIVATE KEY-----\n'+data.key+'\n-----END PRIVATE KEY-----'
},s=>{
 let buf=Buffer.alloc(0);
 const send=(type,p)=>s.write(Buffer.from([0,type,0,0,p.length>>8,p.length&255,...p]));
 s.on('data',chunk=>{
   buf=Buffer.concat([buf,chunk]);
   while(buf.length>=6){
     const n=buf.readUInt32BE(2);
     if(buf.length<6+n)return;
     const kind=buf.readUInt16BE(0),b=buf.subarray(6,6+n);buf=buf.subarray(6+n);
     if(kind===2){
        if(!s.getPeerCertificate()?.raw){s.destroy();continue;}
        if(b.includes(Buffer.from("incorrect"))){send(4,[8,4]);continue;}
        if(b.includes(Buffer.from("bad-user"))){rejectedIdentity=s.getPeerCertificate().fingerprint256;send(4,[8,3]);continue;}
        if(!rejectedIdentity||rejectedIdentity===s.getPeerCertificate().fingerprint256){send(4,[8,3]);continue;}
        send(7,[8,0,26,4,82,111,111,116]);send(7,[8,3,26,3,78,101,119]);
        send(9,[8,1,26,3,79,110,101,40,0]);
        send(9,[8,2,26,3,84,119,111,40,0]);send(5,[8,1]);
     }
     if(kind===1&&b.length>7)send(1,[128,2,...b.subarray(1)]);
     if(kind===26&&b.includes(Buffer.from("cinesync/1"))&&b.includes(Buffer.from("ping"))){
       const pong=[26,4,...Buffer.from("pong"),34,10,...Buffer.from("cinesync/1")];
       send(26,[8,3,...pong]); // Unknown session.
       send(26,[8,2,...pong.slice(0,-1),50]); // Another plugin.
       send(26,[8,2,...pong]);
     }
     if(kind===11&&b[0]===16){
       send(11,[8,2,16,1,42,2,79,75]);setTimeout(()=>send(9,[8,1,40,3]),150);
     }else if(kind===11)send(11,[8,2,26,1,0,42,2,79,75]);
   }
 });
 s.on('error',()=>{});
});
peer.listen(0,'127.0.0.1',()=>{
 const client=cp.spawn(process.argv[2],['--voice',String(peer.address().port)],{stdio:'inherit',windowsHide:true});
 client.once('exit',code=>{peer.close();process.exitCode=code??1});
});
