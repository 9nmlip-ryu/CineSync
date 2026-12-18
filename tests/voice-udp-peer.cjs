// Local Mumble peer with UDP voice: TLS control plus OCB2-AES128 datagrams on the
// same port. Echoes the client's voice back over UDP as session 2. Disposable
// certificate and random keys only; no real server, account or microphone.
const tls=require('node:tls'),dgram=require('node:dgram'),fs=require('node:fs'),cp=require('node:child_process'),crypto=require('node:crypto');
const data=JSON.parse(fs.readFileSync(0,'utf8').trim());

// Port of native/ocb.cpp and MumbleCipher (desktop/datagram.cpp).
const aes=(key,block,decrypt)=>{
  const c=(decrypt?crypto.createDecipheriv:crypto.createCipheriv)('aes-128-ecb',key,null);
  c.setAutoPadding(false);return Buffer.concat([c.update(block),c.final()]);
};
const xor=(a,b)=>{const o=Buffer.alloc(16);for(let i=0;i<16;i++)o[i]=a[i]^b[i];return o;};
const twice=b=>{
  const o=Buffer.alloc(16),carry=b[0]>>7;
  for(let i=0;i<15;i++)o[i]=((b[i]<<1)|(b[i+1]>>7))&255;
  o[15]=((b[15]<<1)^(carry*0x87))&255;return o;
};
const zero=Buffer.alloc(15);
function ocb(key,nonce,input,decrypt){
  let delta=aes(key,nonce,false),sum=Buffer.alloc(16),pos=0,size=input.length;
  const out=Buffer.alloc(size);
  while(size>16){
    const x=Buffer.from(input.subarray(pos,pos+16));
    if(!decrypt&&size<=32&&x.subarray(0,15).equals(zero))x[0]^=1;
    delta=twice(delta);
    const y=xor(aes(key,xor(x,delta),decrypt),delta);
    sum=xor(sum,decrypt?y:x);
    y.copy(out,pos);pos+=16;size-=16;
  }
  delta=twice(delta);
  const length=Buffer.from(delta);length[15]^=size*8;
  const pad=aes(key,length,false),x=Buffer.from(pad);
  input.copy(x,0,pos,pos+size);
  for(let i=0;i<size;i++){out[pos+i]=x[i]^pad[i];if(decrypt)x[i]=out[pos+i];}
  if(decrypt&&x.subarray(0,15).equals(delta.subarray(0,15)))return null;
  sum=xor(xor(sum,x),delta);
  delta=twice(delta);
  return {out,tag:aes(key,xor(sum,delta),false)};
}
const next=(nonce,delta)=>{
  const n=Buffer.from(nonce);
  for(let i=0;i<16&&delta;i++){const v=n[i]+delta;n[i]=v&255;delta=v<0?-1:v>255?1:0;}
  return n;
};
const state={key:crypto.randomBytes(16),tx:crypto.randomBytes(16),rx:crypto.randomBytes(16)};
const seal=plain=>{
  state.tx=next(state.tx,1);
  const r=ocb(state.key,state.tx,plain,false);
  return Buffer.concat([Buffer.from([state.tx[0],r.tag[0],r.tag[1],r.tag[2]]),r.out]);
};
const open=raw=>{
  if(raw.length<5)return null;
  const gap=((raw[0]-state.rx[0])<<24)>>24;
  if(!gap||gap< -30)return null;
  const nonce=next(state.rx,gap),r=ocb(state.key,nonce,raw.subarray(4),true);
  if(!r||r.tag[0]!==raw[1]||r.tag[1]!==raw[2]||r.tag[2]!==raw[3])return null;
  if(gap>0)state.rx=nonce;
  return r.out;
};
const field=(n,b)=>Buffer.concat([Buffer.from([n*8+2,b.length]),b]);

let udpVoice=0,tcpVoice=0;
const udp=dgram.createSocket('udp4');
udp.on('message',(raw,from)=>{
  const plain=open(raw);
  if(!plain)return;
  if(plain[0]===32){udp.send(seal(plain),from.port,from.address);return;} // ping
  if((plain[0]>>5)===4){
    ++udpVoice;
    udp.send(seal(Buffer.concat([Buffer.from([128,2]),plain.subarray(1)])),from.port,from.address);
  }
});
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
        send(0,[8,128,138,4]); // 1.5.0
        send(15,[...field(1,state.key),...field(2,state.rx),...field(3,state.tx)]);
        send(7,[8,0,26,4,82,111,111,116]);
        send(9,[8,1,26,3,79,110,101,40,0]);
        send(9,[8,2,26,3,84,119,111,40,0]);send(5,[8,1]);
     }
     // An empty CryptSetup asks for our current encrypt nonce.
     if(kind===15&&n===0)send(15,[...field(3,state.tx)]);
     if(kind===1)++tcpVoice;
   }
 });
 s.on('error',()=>{});
});
peer.listen(0,'127.0.0.1',()=>{
 const port=peer.address().port;
 udp.bind(port,'127.0.0.1',()=>{
   const client=cp.spawn(process.argv[2],['--voice-udp',String(port)],{stdio:'inherit',windowsHide:true});
   client.once('exit',code=>{
     peer.close();udp.close();
     // Speech goes over UDP once the path is up; only end-of-speech frames may use TLS.
     if(!code&&udpVoice<2){console.error('voice-udp-peer: expected UDP voice, got',udpVoice);code=1;}
     process.exitCode=code??1;
   });
 });
});
