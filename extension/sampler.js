class CineSampler extends AudioWorkletProcessor {
  constructor(){super();this.i=0;this.data=new Int16Array(800);}
  process(inputs){
    const a=inputs[0];
    if(a?.length)for(let j=0;j<a[0].length;j++){
      let v=0;
      for(const ch of a)v+=ch[j];
      this.data[this.i++]=Math.max(-32768,Math.min(32767,v*32767/a.length));
      if(this.i===800){this.port.postMessage(this.data);this.i=0;}
    }
    return true;
  }
}
registerProcessor('cine-sampler',CineSampler);
