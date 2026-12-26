// The & of M&C while something is on its way: written again and again on a canvas.
// Same outlines and times as desktop/brand.cpp. It shows up after a quarter of a second
// and stays long enough to be seen. Nothing runs while it is not on screen.
function cineSign(canvas){
  const lim=(x,a=0,b=1)=>Math.max(a,Math.min(b,x)),at=(t,a,b)=>lim((t-a)/(b-a));
  const measured=q=>{let s=0;return q.map((p,i)=>(i&&(s+=Math.hypot(p[0]-q[i-1][0],p[1]-q[i-1][1])),[p[0],p[1],s]));};
  function curved(q){
    const out=[q[0]];
    for(let i=1;i<q.length;i+=3)for(let j=1;j<=26;j++){
      const u=j/26,v=1-u,[a,b,c,d]=[q[i-1],q[i],q[i+1],q[i+2]];
      out.push([0,1].map(k=>v**3*a[k]+3*v*v*u*b[k]+3*v*u*u*c[k]+u**3*d[k]));
    }
    return measured(out);
  }
  const point=(line,s)=>{
    let i=1;while(i<line.length-1&&line[i][2]<s)i++;
    const a=line[i-1],b=line[i],f=(s-a[2])/(b[2]-a[2]);
    return [a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f,Math.atan2(b[1]-a[1],b[0]-a[0])];
  };
  // cubic-bezier(.6,0,.1,1)
  function pace(u){
    if(u<=0||u>=1)return lim(u);
    const f=(p,q,t)=>3*p*t*(1-t)**2+3*q*t*t*(1-t)+t**3;
    let lo=0,hi=1;for(let i=0;i<24;i++){const m=(lo+hi)/2;if(f(.6,.1,m)<u)lo=m;else hi=m;}
    return f(0,1,lo);
  }
  // Built with the first sign: most pages never show one.
  const art=cineSign.art||=(()=>{
    const leg=curved([[95,114],[75,91.3],[55,68.7],[35,46],[28.5,38.5],[23.5,32.5],[23.5,24.5],[23.5,15],[31,8.5],[41.5,8.5],[41.8,8.5],[42.2,8.5],[42.5,8.5]]);
    const bow=curved([[42.4,8.5],[51,8.5],[58,13],[58,20.5],[58,29],[48,34],[34,41.5],[20,49],[9,55.5],[9,69],[9,82],[20.5,91.5],[38,91.5],[61,91.5],[79,72],[81,47],[81.2,44],[81.4,41],[81.6,37]]);
    const first=leg.at(-1)[2],paths=cineSign.shapes.map(d=>{const p=new Path2D();p.addPath(new Path2D(d),new DOMMatrix([1,0,0,1,-113,0]));return p;});
    return {leg,bow,paths,foot:17,from:first-17,length:first-17+bow.at(-1)[2]};
  })();
  const still=matchMedia('(prefers-reduced-motion:reduce)'),light=matchMedia('(prefers-color-scheme:light)');
  let on=false,clock=0,begun=-1,ended=-1,last=0,frame=0;
  function piece(x,line,a,b,width,tip){
    const n=line.at(-1)[2];a=lim(a,0,n);b=lim(b,0,n);
    if(b-a<.5)return;
    const r=Math.min(3,(b-a)/2),start=a>0?a+r:a-3,stop=b<n?b-r:b+3;
    if(stop>start){
      x.lineWidth=width;x.beginPath();x.moveTo(...point(line,start).slice(0,2));
      for(const q of line)if(q[2]>start&&q[2]<stop)x.lineTo(q[0],q[1]);
      x.lineTo(...point(line,stop).slice(0,2));x.stroke();
    }
    for(const [s,open,head] of [[a,a>0,false],[b,b<n,true]])if(open){
      const p=point(line,s);x.save();x.translate(p[0],p[1]);x.rotate(p[2]);
      x.beginPath();x.roundRect(head?-7:0,-tip/2,7,tip,head?[0,r,r,0]:[r,0,0,r]);x.restore();x.fill();
    }
  }
  function draw(t,strength){
    const dpr=devicePixelRatio||1,w=canvas.clientWidth,h=canvas.clientHeight;
    if(!w||!h)return;
    if(canvas.width!==Math.round(w*dpr)||canvas.height!==Math.round(h*dpr)){canvas.width=Math.round(w*dpr);canvas.height=Math.round(h*dpr);}
    const x=canvas.getContext('2d'),z=h*.84/100;
    x.globalCompositeOperation='source-over';x.setTransform(dpr,0,0,dpr,0,0);x.clearRect(0,0,w,h);
    if(strength<=0)return;
    x.translate(w/2,h/2);x.scale(z,z);x.translate(-45.5,-50);
    x.fillStyle=x.strokeStyle=light.matches?'#14181f':'#f4f6fa';
    const {leg,bow,paths:[green,blue,underGreen,underBlue],foot,from,length}=art;
    const u=((t-1.1)%1.65)/1.65,parts=t<0?[[0,1]]:t<1.1?[[0,pace(t/1.1)]]:[[0,pace(at(u,.2,1))],[pace(at(u,0,.8)),1]];
    if(parts.some(p=>p[0]<=0&&p[1]>=1)){x.fill(blue);x.fill(green);}
    else{
      const run=(line,off,width,tip,more=0)=>{for(const p of parts)if(p[1]-p[0]>.002)
        piece(x,line,p[0]*length-off-(p[0]<=0?99:more),p[1]*length-off+(p[1]>=1?99:more),width,tip);};
      // The bit under the other stroke first, then the upper stroke takes it away and the gap opens.
      for(const [bit,line,off,top,topOff,box] of [
        [underGreen,bow,from,leg,-foot,[[-13,59],[107,59],[107,120],[-13,120]]],
        [underBlue,leg,-foot,bow,from,[[-13,19],[37,19],[62,45],[62,59],[-13,59]]]]){
        x.save();x.beginPath();box.forEach(q=>x.lineTo(...q));x.closePath();x.clip();
        x.save();x.clip(bit);run(line,off,24,18);x.restore();
        x.globalCompositeOperation='destination-out';run(top,topOff,34.6,26,5);x.restore();
      }
      x.save();x.clip(blue);run(leg,-foot,24,18);x.restore();
      x.save();x.clip(green);run(bow,from,24,18);x.restore();
    }
    const seam=from/length;
    if(parts.some(p=>p[0]<seam-.01&&p[1]>seam+.01))x.fillRect(42.1,-.35,.6,17.8);
    if(strength<1){x.setTransform(1,0,0,1,0,0);x.globalCompositeOperation='destination-in';x.fillStyle='rgba(0,0,0,'+strength+')';x.fillRect(0,0,canvas.width,canvas.height);}
  }
  function step(now){
    frame=0;
    if(!canvas.isConnected||!on&&begun<0){draw(0,0);last=0;return;}
    clock+=last?Math.min(.1,(now-last)/1000):0;last=now;
    if(on&&begun<0&&clock>=.25)begun=clock;
    if(!on&&ended<0&&clock>=begun+.35)ended=clock;
    if(!on&&ended>=0&&clock>=ended+.18){begun=ended=-1;draw(0,0);last=0;return;}
    if(begun>=0&&canvas.clientWidth)
      draw(still.matches?-1:clock-begun,Math.min(1,(clock-begun)/.12)*(ended<0?1:1-lim((clock-ended)/.18)));
    frame=requestAnimationFrame(step);
  }
  return value=>{
    value=!!value;if(value===on)return;
    on=value;if(on){clock=0;begun=ended=-1;}
    if(!frame){last=0;frame=requestAnimationFrame(step);}
  };
}
// Green, blue, and the pieces of both that only show while they are written.
cineSign.shapes=[
  'M117.38 84.45L118.35 85.90L119.40 87.29L120.41 88.48L121.63 89.77L122.92 90.98L124.27 92.12L125.70 93.19L127.17 94.18L128.73 95.12L130.34 95.97'+
    'L132.01 96.76L133.70 97.46L135.46 98.10L137.26 98.66L139.10 99.14L140.93 99.55L142.90 99.89L144.87 100.16L146.97 100.35L149.02 100.47L151.12 100.50'+
    'L153.65 100.43L155.33 100.31L157.75 100.03L159.42 99.77L161.84 99.28L164.39 98.62L165.96 98.15L168.25 97.34L170.20 96.54L170.87 96.09L171.36 95.54'+
    'L171.58 95.16L171.76 94.68L171.85 94.25L171.88 93.81L171.84 93.37L171.74 92.94L171.58 92.53L171.36 92.15L162.60 82.19L161.99 81.67L161.53 81.42'+
    'L161.11 81.28L160.68 81.20L160.17 81.19L159.66 81.26L157.03 81.91L154.49 82.30L151.87 82.49L148.94 82.44L146.34 82.20L143.95 81.79L141.72 81.21'+
    'L139.76 80.50L138.86 80.11L137.67 79.49L136.86 79.01L135.87 78.33L135.19 77.80L134.39 77.07L133.84 76.49L133.21 75.73L132.78 75.12L132.27 74.26'+
    'L131.85 73.37L131.53 72.51L131.33 71.80L131.13 70.80L131.03 69.79L131.00 68.97L131.09 67.38L131.33 66.00L131.80 64.55L132.37 63.34L133.26 61.96'+
    'L134.22 60.78L135.44 59.53L136.84 58.30L138.09 57.32L139.90 56.03L141.42 55.04L143.62 53.68L147.90 51.25L157.30 46.19L161.09 44.08L164.68 41.95'+
    'L167.51 40.12L169.22 38.90L170.69 37.76L171.84 36.79L173.19 35.54L174.29 34.40L175.44 33.05L176.30 31.91L177.06 30.74L177.94 29.17L178.72 27.41'+
    'L179.30 25.66L179.72 23.76L179.95 21.89L179.99 19.98L179.85 18.03L179.52 16.10L179.01 14.28L178.42 12.71L177.58 11.01L176.56 9.38L175.45 7.93'+
    'L174.16 6.54L172.58 5.14L171.06 4.03L169.53 3.09L167.77 2.20L165.79 1.38L163.89 0.76L161.73 0.22L159.46 -0.17L157.36 -0.39L155.00 -0.50L155.00 17.53'+
    'L156.65 17.62L158.28 17.90L159.73 18.33L160.39 18.61L160.90 18.90L161.33 19.20L161.64 19.48L161.85 19.75L161.95 20.01L162.00 20.43L161.97 20.79'+
    'L161.82 21.16L161.57 21.55L161.15 22.09L160.63 22.65L159.38 23.76L157.37 25.24L155.24 26.63L153.27 27.81L150.51 29.38L139.95 35.08L135.81 37.40'+
    'L131.79 39.83L128.57 41.99L126.71 43.36L125.37 44.43L123.73 45.85L122.46 47.05L120.93 48.64L119.89 49.84L118.87 51.14L117.93 52.47L116.91 54.11'+
    'L115.86 56.10L115.07 57.89L114.31 60.05L113.79 61.98L113.43 63.77L113.13 66.13L113.01 68.22L113.05 70.66L113.21 72.53L113.52 74.56L114.05 76.89'+
    'L114.67 78.83L115.34 80.55L116.35 82.66ZM181.12 61.62L180.97 62.33L181.00 63.06L181.20 63.76L181.53 64.33L190.35 74.34L190.73 74.67L191.17 74.94'+
    'L191.65 75.12L192.15 75.23L192.66 75.24L193.17 75.17L193.66 75.01L194.11 74.77L194.63 74.36L195.07 73.78L196.20 71.71L197.32 69.44L197.97 67.98'+
    'L198.93 65.62L199.48 64.14L200.29 61.70L201.05 59.06L201.45 57.46L202.03 54.75L202.48 52.08L202.71 50.36L202.72 49.86L202.60 49.14L202.27 48.41'+
    'L201.81 47.84L201.23 47.40L200.63 47.14L199.91 47.01L187.51 47.00L186.78 47.12L186.04 47.45L185.63 47.75L185.28 48.13L184.99 48.56L184.78 49.03'+
    'L184.13 52.45L183.39 55.39L182.49 58.21L181.81 59.99Z',
  'M155.40 -0.49L153.20 -0.47L151.61 -0.38L149.74 -0.16L148.18 0.11L146.38 0.53L144.87 0.97L143.16 1.59L141.87 2.14L140.48 2.83L138.96 3.70L137.65 4.58'+
    'L136.52 5.42L135.21 6.55L134.08 7.66L133.14 8.71L132.07 10.08L131.15 11.44L130.29 12.95L129.66 14.24L129.04 15.73L128.49 17.41L128.13 18.82'+
    'L127.82 20.42L127.60 22.22L127.51 23.92L127.53 25.79L127.70 27.86L127.97 29.57L128.33 31.24L128.79 32.84L128.98 33.24L129.23 33.61L129.82 34.17'+
    'L130.46 34.53L131.25 34.73L131.99 34.73L132.70 34.54L138.00 31.59L144.17 28.26L144.52 28.00L144.88 27.63L145.17 27.21L145.36 26.81L145.49 26.39'+
    'L145.56 25.89L145.50 24.54L145.54 23.64L145.77 22.44L146.05 21.68L146.37 21.06L146.83 20.40L147.36 19.83L148.07 19.25L148.79 18.80L149.74 18.35'+
    'L150.71 18.01L151.75 17.75L152.91 17.58L154.18 17.50L155.40 17.54ZM148.80 55.33L148.29 55.75L147.92 56.21L147.63 56.80L147.48 57.37L147.45 57.95'+
    'L147.54 58.60L147.75 59.15L148.10 59.71L182.74 98.97L183.15 99.36L183.51 99.60L183.97 99.82L184.47 99.95L184.90 100.00L201.04 100.00L201.69 99.92'+
    'L202.31 99.70L202.87 99.35L203.34 98.88L203.62 98.46L203.83 97.99L203.96 97.49L204.00 96.98L203.95 96.47L203.82 95.98L203.61 95.51L203.32 95.09'+
    'L163.53 50.00L163.16 49.65L162.47 49.23L161.70 49.01L160.89 49.01L160.18 49.20L151.79 53.69Z',
  'M158.50 81.58L158.68 81.96L159.00 82.24L159.40 82.37L159.82 82.35L160.23 82.29L160.57 82.30L160.83 82.35L161.09 82.43L161.36 82.58L161.83 82.98'+
    'L170.46 92.80L170.59 93.01L170.69 93.27L170.78 93.82L170.70 94.37L170.58 94.69L170.46 94.89L170.14 95.25L169.68 95.56L167.86 96.31L167.50 96.55'+
    'L167.26 96.90L167.17 97.32L167.25 97.71L169.71 96.76L172.14 95.66L174.49 94.44L176.77 93.10L178.98 91.65L181.10 90.08L183.14 88.40L185.10 86.63'+
    'L186.97 84.75L188.74 82.79L190.43 80.73L192.02 78.59L193.52 76.37L194.92 74.07L196.21 71.69L196.82 70.48L197.67 68.65L197.28 68.55L196.86 68.61'+
    'L196.49 68.82L196.23 69.16L195.22 71.20L194.14 73.18L193.84 73.58L193.51 73.85L193.23 73.99L192.92 74.09L192.60 74.14L192.28 74.13L191.96 74.06'+
    'L191.66 73.95L191.38 73.78L191.13 73.56L182.43 63.68L182.22 63.33L182.09 62.88L182.07 62.42L182.17 61.95L182.94 60.12L183.01 59.70L182.92 59.28'+
    'L182.67 58.93L182.31 58.70L181.42 60.91L180.62 62.64L179.74 64.32L179.28 65.14L178.32 66.73L177.29 68.25L176.75 68.99L175.63 70.41L174.46 71.77'+
    'L173.86 72.41L172.61 73.66L171.32 74.83L170.66 75.38L169.30 76.44L167.90 77.41L167.18 77.87L165.72 78.72L164.22 79.49L163.46 79.85L161.91 80.49'+
    'L160.33 81.05Z',
  'M152.60 64.82L152.89 64.45L152.98 64.05L152.92 63.63L152.71 63.27L148.98 59.05L148.74 58.66L148.61 58.32L148.55 57.90L148.57 57.54L148.67 57.19'+
    'L148.85 56.80L149.08 56.53L149.42 56.24L152.31 54.66L160.59 50.23L161.03 50.11L161.55 50.11L162.02 50.25L162.49 50.53L162.74 50.77L175.06 64.73'+
    'L175.43 65.00L175.88 65.10L176.30 65.02L176.61 64.82L154.78 40.08L151.81 36.60L149.80 34.10L148.74 32.66L147.84 31.32L147.11 30.07L146.44 28.71'+
    'L146.03 27.67L145.71 26.49L145.53 25.32L145.51 24.23L145.05 24.34L144.71 24.59L144.50 24.96L144.44 25.37L144.46 25.84L144.41 26.15L144.33 26.41'+
    'L144.21 26.66L144.03 26.93L143.79 27.17L143.58 27.33L137.48 30.62L132.28 33.51L131.85 33.63L131.39 33.63L130.87 33.50L130.48 33.28L130.07 32.89'+
    'L129.94 32.69L129.82 32.45L129.42 31.03L129.22 30.66L128.90 30.38L128.49 30.25L128.11 30.27L128.47 31.75L128.94 33.33L129.50 34.86L130.19 36.47'+
    'L131.05 38.22L131.86 39.68L132.87 41.32L134.05 43.05L135.18 44.60L136.43 46.22L137.96 48.10L139.56 50.00L141.25 51.95Z'
];
