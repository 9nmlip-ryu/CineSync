import QtQuick

// Shared by the dashboard and the voice page. A handshake can take arbitrarily
// long. Only the real change of channel state releases the joining impulse.
Canvas {
    id:wave
    required property var info
    property bool background:false
    property bool animate:true
    readonly property bool live:visible&&animate&&!Theme.still&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    readonly property bool online:!!info.online
    readonly property bool joining:!!info.busy&&!online&&!info.syncOnly
    readonly property string stage:info.online?"online":info.retrying?"retry":info.busy&&!info.syncOnly?"joining":"idle"
    property string previousStage:""
    // Layout changes never retrigger the channel animation.
    property real focusX:.5
    property real layoutGain:1
    property int person:-1
    property real phase:0
    property real elapsed:10
    property real flow:0
    property real originPull:0
    property real originCharge:0
    property int transitionKind:0
    readonly property bool ready:previousStage!==""
    readonly property color warm:Theme.brand
    readonly property color cool:Theme.day?"#107f83":"#47dbcf"
    readonly property color tone:person<0?cool:Theme.speakerInk(person,info.session)
    opacity:background ? .64:1

    // One envelope per audible session. Keep only scalar levels here, never audio.
    property var members:new Map()
    property var tracks:[]
    property int activeCount:0
    property int challenger:-1
    property real challengeAt:0
    property real switchedAt:-1
    property int channelId:-1
    function clearSpeakers(){
        tracks.length=0
        activeCount=0;person=-1;challenger=-1;switchedAt=-1
    }
    function permitted(m){
        return m && !m.mute && !m.muted && !m.deaf && m.volume!==0 &&
               (m.id!==info.session || info.mic && !info.guard && !info.blocked)
    }
    function roster(){
        if(!ready)return
        if(!live||!online||info.deaf||info.channel!==channelId){
            clearSpeakers()
            members.clear()
            channelId=info.channel??-1
            if(!live||!online||info.deaf){requestPaint();return}
        }
        const before=members,now=new Map()
        for(const member of info.members||[]){
            if(permitted(member))now.set(member.id,member)
        }
        members=now
        for(let i=tracks.length-1;i>=0;--i){
            const a=tracks[i],m=now.get(a.id)
            if(!m||m.serial!==a.serial)tracks.splice(i,1)
            else if(!m.talking)a.target=0
        }
        if(!now.has(person))person=-1
        if(activeCount!==tracks.length){activeCount=tracks.length;requestPaint()}
        // The first packet can precede the talking flag. Use the fresh level
        // supplied with that change, but don't replay it on unrelated updates.
        for(const m of now.values()){
            const old=before.get(m.id)
            if(!m.talking||old?.talking&&old.serial===m.serial)continue
            sampleLevel(m.id,m.id===info.session?Math.sqrt(voice.inputLevel)*10:m.amplitude)
        }
    }
    function sampleLevel(id,value){
        const m=members.get(id)
        if(!m||!m.talking||!(value>0))return
        let a=tracks.find(x=>x.id===id)
        if(!a){
            a={id:id,serial:m.serial,at:phase,level:0,target:0,mean:0,share:0,last:phase}
            tracks.push(a);activeCount=tracks.length
            if(person<0){person=id;a.share=1}
        }
        a.last=phase
        a.target=Math.min(1,value/90)
    }
    function advance(dt){
        let best=null,lead=null
        const attack=1-Math.exp(-dt/.039),release=1-Math.exp(-dt/.112)
        const smooth=1-Math.exp(-dt/.16),crossfade=1-Math.exp(-dt/.095)
        for(let i=tracks.length-1;i>=0;--i){
            const a=tracks[i],age=phase-a.last
            if(age>.115)a.target=0
            a.level+=(a.target-a.level)*(a.target>a.level?attack:release)
            a.mean+=(a.level-a.mean)*smooth
            if(!a.target&&(age>.43||a.level<.003)){tracks.splice(i,1);continue}
            if(!best||best.mean<a.mean)best=a
            if(a.id===person)lead=a
        }
        if(activeCount!==tracks.length)activeCount=tracks.length
        if(!best){person=-1;challenger=-1;return}
        // A brief interruption shouldn't steal the lead colour.
        if(best!==lead&&(!lead||best.mean>lead.mean*1.13||lead.level<.058)){
            if(challenger!==best.id){challenger=best.id;challengeAt=phase}
            if(!lead||lead.level<.058||phase-challengeAt>.19&&phase-switchedAt>.46){
                person=best.id;switchedAt=phase;challenger=-1
            }
        }else challenger=-1
        for(const a of tracks)a.share+=((a.id===person?1:0)-a.share)*crossfade
    }
    Component.onCompleted:{previousStage=stage;roster();requestPaint()}
    onStageChanged:{
        if(!ready)return
        const wasOnline=previousStage==="online", wasWaiting=previousStage==="joining"||previousStage==="retry"
        const wait=wasWaiting?Math.min(1,elapsed/.68):0
        originPull=wasWaiting?1-Math.pow(1-wait,3):0
        originCharge=wasWaiting?1-Math.exp(-elapsed/1.23):0
        const failure=!!info.notice&&info.notice!=="已断开"&&!info.pending&&!info.passwordNeeded&&!info.syncOnly
        transitionKind=stage==="online"?1:wasOnline?(stage==="retry"||failure?-2:-1):(wasWaiting&&failure?-2:0)
        previousStage=stage
        elapsed=live?0:10
        clearSpeakers();members.clear();roster()
        requestPaint()
    }
    onLiveChanged:{
        if(!live){transitionKind=0;elapsed=10}
        roster();requestPaint()
    }
    onInfoChanged:if(ready&&live&&(online||activeCount))roster()
    onToneChanged:requestPaint()
    onWarmChanged:requestPaint()
    onCoolChanged:requestPaint()
    onFocusXChanged:if(activeCount)requestPaint()
    onLayoutGainChanged:if(activeCount)requestPaint()
    Connections {
        target:wave.live&&wave.online&&!wave.info.deaf?voice:null
        function onSpeakerLevel(session,strength){wave.sampleLevel(session,strength)}
        function onMeter(){if(wave.info.mic)wave.sampleLevel(wave.info.session,Math.sqrt(voice.inputLevel)*10)}
    }
    // The slow idle drift needs fewer redraws than the impulse or speech. A
    // connected, quiet channel needs no continuous clock at all.
    readonly property bool resting:!online&&!joining&&elapsed>=1.21
    Timer {
        // Pause completely between updates instead of continuously submitting
        // frames to the scene graph on displays above 60 Hz.
        interval:wave.resting?42:wave.activeCount>2?20:16
        repeat:true
        running:wave.live&&(wave.resting||wave.online&&wave.elapsed>=1.21&&wave.activeCount>0)
        property double last:0
        onRunningChanged:last=Date.now()
        onTriggered:{
            const now=Date.now(),dt=Math.max(.001,Math.min(.1,(now-last)/1000))
            last=now;wave.phase+=dt
            if(wave.activeCount)wave.advance(dt)
            wave.requestPaint()
        }
    }
    FrameAnimation {
        running:wave.live&&(wave.joining||wave.elapsed<1.21)
        onTriggered:{
            const dt=Math.min(frameTime,.1)
            wave.phase+=dt;wave.elapsed+=dt
            if(wave.joining)wave.flow+=dt*(.70-.52*Math.exp(-wave.elapsed/1.23))
            if(wave.elapsed>=1.21)wave.transitionKind=0
            if(wave.activeCount)wave.advance(dt)
            wave.requestPaint()
        }
    }
    // Sample the shared curve once. A frame needs only a phase shift and
    // linear interpolation, even when four independent voices overlap.
    property var basis:null
    function curveTable(){
        const data=new Float32Array(4*769)
        const bell=x=>Math.exp(-x*x)
        for(let i=0;i<=768;i++){
            const z=i/512-.25
            data[4*i]=.55*bell((z-.169)/.074)-bell((z-.309)/.084)-.58*bell((z-.487)/.092)+.953*bell((z-.627)/.079)
            data[4*i+1]=.74*bell((z-.24)/.078)-.79*bell((z-.399)/.106)+.78*bell((z-.55)/.082)-.59*bell((z-.71)/.077)
            data[4*i+2]=Math.sin(24*z)
            data[4*i+3]=Math.cos(24*z)
        }
        return data
    }
    onPaint:{
        const g=getContext("2d")
        g.reset()
        // At fractional scale a resize can leave a partly cleared last
        // column of the previous frame. Clear past the rounded backing size
        // and keep round stroke caps inside the card's one-pixel border.
        g.clearRect(-1,-1,Math.ceil(width)+2,Math.ceil(height)+2)
        if(width<4||height<2)return
        g.beginPath()
        g.rect(1,0,Math.floor(width)-2,Math.ceil(height))
        g.clip()
        const sin=Math.sin,cos=Math.cos,exp=Math.exp,PI=Math.PI,abs=Math.abs,max=Math.max,min=Math.min,tau=PI*2
        const sat=x=>max(0,min(1,x)),ease=x=>{x=sat(x);return x*x*(3-2*x)}
        const ramp=(a,b,t)=>ease((t-a)/(b-a)),mix=(a,b,f)=>a+(b-a)*f,bell=t=>exp(-t*t)
        const out=x=>1-(1-sat(x))**3,frac=x=>x-Math.floor(x)
        // Same virtual drawing grid as the approved mid-wave preview. Scale
        // the reach and amplitude up on the page without thickening the ink.
        const unit=background?min(height/133,max(1.76,width/235)):min(1,height/121)
        const w=width/unit,h=height/unit,cy=h/2
        const strokeScale=min(1,1.26/unit),amplitudeScale=background?1.22:1
        g.scale(unit,unit)
        g.lineCap="round";g.lineJoin="round"
        const now=phase,t=live?now:0,age=elapsed
        const calm=()=>!wave.live
        const duration=.65,contact=.607,finish=.855
        const lock=online?sat(age/duration):0
        const waiting=joining&&transitionKind!==-2
        const p={lock,
            pull:waiting?mix(originPull,1,out(age/.68)):originPull*(1-ramp(0,online ? .169:.46,age)),
            charge:waiting?mix(originCharge,1,1-exp(-age/1.23)):originCharge*(1-ramp(0,online ? .156:.46,age)),
            part:transitionKind===-2&&age<.71?age:-1}
        const config={curve:43,force:19,voice:39}
        function ink(color){
            const c=typeof color==="string"?Qt.color(color):color
            if(!background)return c
            const grey=.2126*c.r+.7152*c.g+.0722*c.b
            return Qt.rgba(mix(grey,c.r,.54),mix(grey,c.g,.54),mix(grey,c.b,.54),1)
        }
        const translucent=(c,a)=>Qt.rgba(c.r,c.g,c.b,sat(a))
        const C={warm:ink(warm),cool:ink(cool),
            glow:ink(Theme.day?"#009e88":"#59ffda"),spark:ink(Theme.day?"#fffef9":"#efffff"),
            bad:ink(Theme.day?"#ce382d":"#ff5969"),beacon:ink(Theme.day?"#e1372e":"#ff564c"),
            hot:ink(Theme.day?"#fff0dd":"#fff0e7")}
        function line(paint,thick,alpha=1){
            if(alpha<.002)return
            g.strokeStyle=paint;g.globalAlpha=sat(alpha);g.lineWidth=thick*strokeScale;g.stroke();g.globalAlpha=1
        }
        function bar(x1,x2,c,thick,a=1){
            g.beginPath();g.moveTo(x1,cy);g.lineTo(x2,cy);line(c,thick,a)
        }
        function dot(x,y,r,c,a){if(amplitudeScale!==1)r*=Math.max(.6,Math.sqrt(strokeScale))
            if(a<.004)return
            g.beginPath();g.arc(x,y,r,0,tau);g.fillStyle=c;g.globalAlpha=sat(a);g.fill();g.globalAlpha=1
        }
        function glow(x,y,rx,ry,c,a){if(amplitudeScale!==1)ry*=.76
            if(a<.004)return
            g.save();g.translate(x,y);g.scale(rx,ry)
            const halo=g.createRadialGradient(0,0,0,0,0,1)
            halo.addColorStop(0,c);halo.addColorStop(.44,translucent(c,.39));halo.addColorStop(1,translucent(c,0))
            g.globalAlpha=sat(a);g.fillStyle=halo;g.fillRect(-1,-1,2,2);g.restore()
        }
        function strand(side,p,t,opacity,trail=null){
            const left=side<0,c=left?C.warm:C.cool,start=left?0:w,dir=-side
            const angle=t*tau/7.2,phase=angle+(left?0:1.31)
            const u=p.lock,wait=p.pull,charge=p.charge
            const reach=.808+.013*sin(phase),inflect=.82+config.curve*.023
            const focus=ramp(.01,.34,u),free=1-ramp(0,.52,u)
            const a=elapsed,opening=p.part>=0&&!calm()
            const part=opening?p.part*(transitionKind===-2?1.24:1):1
            const kick=opening?(1-ramp(.49,.68,part))*(1-ramp(0,.16,u)):0
            const error=transitionKind===-2&&!calm()?(1-ramp(.14,.55,a))*ramp(0,.042,a):0
            const fanOut=opening?1-kick*(1-ramp(.18,.58,part)):1
            const gather=wait*(.56+.14*charge+.07*cos(3.7*t))
            const widthFactor=(1-gather)*free*fanOut
            const flex=.55+.45*sin(t*3.6+.22)
            const swish=.5-.5*cos(t*4.1)
            const lift=opening?min(1,.9*part/.21):0
            const cut=opening ? .5-.058*out(part/.076)+.028*bell((part-.302)/.076):0
            const inkTension=1-(1-focus)*(1-gather*.76)*fanOut
            const spasm=transitionKind===-2?1.17:1
            // Track the actual tip on this side as the idle arcs drift.
            const limit=trail?sat((trail.x+(reach-.808)*ease(trail.blend))/reach):1
            const spreadBack=trail?ramp(.015,.45,trail.sinceCross):1
            // Both ends stay long. The impulse propagates from each root to its far tip.
            function sample(r,k){
                const spread=ramp(.37,.99,r),fan=r*r*spread,seed=k*.668+phase
                const wake=trail?1-(1-spreadBack)*ramp(limit-.175,limit,r):1
                const taper=1+(1-focus)*(.022*sin(seed*2.67)+.014*cos(k*3.71+phase))*wake
                const span=reach+.058*widthFactor*spread*sin(.57*k+phase*.34)*wake+.017*focus+.018*wait*flex
                const x=r*mix(span,cut,kick*(1-ramp(.065,.368,part)))
                const fall=r*r/(1+inflect*(1-r))
                const bend=(config.curve+1.4*sin(phase+1.7*r))*fall
                const shimmer=(.67*sin(phase*2+r*8+k*.48)+.36*cos(r*15-phase+k*.57))*r
                const offset=(k/6)*(.82+1.7*sin(r*PI)**2+fan*11.2)+shimmer+fan*1.38*sin(k*2.1-phase)
                const flowBand=wait?ramp(0,.43,r)*(.9+.5*cos(r*5-t*4.1)):0
                const preload=wait?wait*(flowBand*(1.7+1.26*sin(8.6*r-t*4.4))+fall*(2.2*swish-3.3*charge)):0
                let height=bend*taper+offset*(1-gather)+preload
                if(trail){
                    const separate=ramp(0,.286,trail.sinceCross)
                    height=separate*(bend*taper+offset*wake)
                }
                if(u>0){
                    const z=(u-(.109+.63*r**.89))/.135
                    const local=ramp(-.68,.67,z)
                    const bendWave=8.9*bell((z+.9)*1.39)-config.force*bell((z-.59)*1.72)+3.35*bell((z-1.29)*2.5)
                    const grip=taper*ramp(0,.21,r)*(.6+.4*r)
                    height=(bend*taper+offset*(1-gather)*(1-.98*focus)+preload)*(1-local)+grip*bendWave*ramp(0,.065,u)
                }
                if(kick>0){
                    // A short centre break releases a travelling spring. This is independent of the joining impulse.
                    const lag=part-.207*(1-r),progress=max(0,lag)
                    const tips=ramp(0,.28,r)*(.38+.62*r)
                    const s=sat((lag-.064)/.269)
                    const release=1-(1-s)**3*(1+3*s)
                    const rebound=(-14.5*bell((progress-.061)/.045)+7*bell((progress-.212)/.056)-3.6*bell((progress-.337)/.067)+1.63*bell((progress-.442)/.06))*ramp(0,.032,lag)
                    const flying=bend*taper*release+tips*rebound*spasm+offset*fanOut
                    height=mix(height,flying,kick)
                }
                return [start+dir*x*w,cy+side*height]
            }
            for(let k=-6;k<=6;k++){
                g.beginPath();const n=wave.resting?36:64,main=k===0,bold=abs(k)===2
                for(let i=0;i<=n;i++){
                    const [x,y]=sample(limit*i/n,k)
                    if(i)g.lineTo(x,y);else g.moveTo(x,y)
                }
                const ink=g.createLinearGradient(start,0,sample(trail?limit:1,k)[0],0)
                const tail=.69+.024*cos(k*2.12+phase)
                if(trail&&left&&trail.sinceCross<.268){
                    const restored=ramp(0,.268,trail.sinceCross)
                    ink.addColorStop(0,C.cool);ink.addColorStop(.79*(1-restored),C.cool);ink.addColorStop(.79*(1-restored),c);ink.addColorStop(.84,translucent(c,.96-.37*spreadBack))
                }else if(opening&&left&&part<.265){
                    const marker=1-out(part/.265)
                    ink.addColorStop(0,C.cool);ink.addColorStop(marker,C.cool);ink.addColorStop(marker,c)
                }else{
                    ink.addColorStop(0,translucent(c,.94));ink.addColorStop(.42,c)
                    ink.addColorStop(tail,translucent(c,.84+.15*inkTension))
                    ink.addColorStop(.855,translucent(c,.52+.47*inkTension))
                }
                ink.addColorStop(1,translucent(c,trail ? .91*(1-spreadBack):.93*inkTension))
                const amplitude=(main ? .84:bold ? .55:.27)*(1-.56*focus)
                const alpha=amplitude*opacity*(main?1:1-.77*kick*(1-fanOut))*(trail&&!main?ramp(.038,.327,trail.sinceCross):1)
                line(ink,(main?1.65:bold?1.21:.77)+focus*.36,alpha)
                if(main&&error>.005)line(C.bad,1.72,error*.83)
            }
            if(!calm()&&widthFactor>.001&&wait>.003){
                for(let i=0;i<63;i++){
                    const r=frac(i*.618034+(left ? .06:.17)+angle/tau*(1+i%3)+flow*(.78+.065*(i%7)))
                    const location=mix(.627+.382*r,.17+.826*r**1.41,wait)
                    if(trail&&location>limit)continue
                    const [x,y]=sample(location,5.7*sin(i*3.799+phase*.07))
                    const drift=(3.2+7*r)*(1-.76*wait),alpha=sin(PI*r)**1.32*free*fanOut*opacity*ramp(0,.63,wait)
                    dot(x+dir*drift*sin(1.98*i),y+drift*cos(3.3*i),.46+.73*(.5+.5*sin(2.64*i)),c,
                        alpha*(.27+.39*(i%4)/3)*ramp(59,49,abs(y-cy))*(trail?mix(ramp(.005,.16,limit-location),1,spreadBack):1))
                }
            }
            if(wait>.008&&!calm()){
                const pos=frac(.69*t)
                const [x,y]=sample(.045+.94*pos,0)
                glow(x,y,32,6.4,c,.21*wait*sin(PI*pos))
                dot(x,y,1.68,c,.82*wait*sin(PI*pos));dot(x,y,.88,C.spark,.84*wait*sin(PI*pos))
            }
            if(u>0&&u<1){
                const front=ramp(.21,.84,u),[x,y]=sample(min(.99,front),0)
                glow(x,y,36,11,c,.15*sin(PI*front)*opacity)
            }
            if(trail&&trail.light>.002){
                const power=trail.light*(1-ramp(.012,.113,trail.sinceCross))
                const [x,y]=sample(limit,0)
                trail.tips.push([x,y])
                g.beginPath();const length=min(.052+.102*trail.speed,limit)
                for(let i=0;i<=30;i++){
                    const [xx,yy]=sample(limit-length*(1-i/30),0)
                    if(i)g.lineTo(xx,yy);else g.moveTo(xx,yy)
                }
                const tail=g.createLinearGradient(x-dir*length*reach*w,y,x,y)
                tail.addColorStop(0,translucent(C.beacon,0))
                tail.addColorStop(.69,translucent(C.beacon,.42))
                tail.addColorStop(1,C.beacon)
                line(tail,2.05,power)
                glow(x,y,15+13*trail.speed,10,C.beacon,.31*power)
                glow(x,y,9.2,8.8,C.beacon,.61*power)
                dot(x,y,3.32,C.beacon,power)
                dot(x,y,1.38,C.hot,.94*power)
            }
            if(trail&&!calm()&&trail.sinceCross>0&&trail.sinceCross<.91){
                const age=trail.sinceCross,origin=.5/reach
                const spread=out(age/.58)
                const plume=ramp(.003,.088,age)
                // Sample the original outgoing arc. A fixed seed per speck keeps the
                // paths stable during resizing, slow playback and frame-rate changes.
                for(let i=0;i<32;i++){
                    const k=i+1+(left?0:41),bright=i%5===0
                    const seed=frac(k*.618033989),speed=frac(k*.414213562)
                    const end=.29+.28*frac(k*.754877666)
                    const opacity=plume*(1-ramp(end*.29,end,age))
                    if(opacity<.002)continue
                    const lane=bright ? .85+.24*speed:.46+.60*speed
                    const r=mix(origin,limit,lane)
                    const [x0,y0]=sample(min(1,r),0)
                    const angle=k*2.39996323+age*.35
                    const ahead=spread*(bright?5:12)*cos(angle)
                    const fan=spread*(bright?7:14)*sin(angle)*(.4+.6*frac(k*.32471796))
                    const x=x0+dir*ahead,y=y0+side*fan
                    const alpha=opacity*(bright ? .96:.44+.44*seed)*ramp(61,49,abs(y-cy))
                    const radius=(bright?1.24+.41*seed:.56+.63*seed)*(.72+.28*opacity)
                    if(bright){
                        const lag=min(r-origin,.0025+.0085*(1-sat(age/.45)))
                        const [xx,yy]=sample(r-lag,0);g.beginPath()
                        g.moveTo(xx+dir*ahead,yy+side*fan*.93);g.lineTo(x,y)
                        line(C.beacon,radius*.92,alpha*.58)
                        glow(x,y,4.7,3.9,C.beacon,alpha*.25)
                    }
                    dot(x,y,radius,C.beacon,alpha)
                    if(bright)dot(x,y,radius*.43,C.hot,alpha*.85)
                }
            }
            if(error>.003){
                const [x,y]=sample(transitionKind===-2?1:.91-.61*out(a/.52),0)
                glow(x,y,23,11,C.bad,.5*error);dot(x,y,2.15,C.bad,error)
                for(let j=0;j<7;j++){
                    const d=out(a/.46)*(7+j*3.2)
                    dot(x+side*d*(.25+.65*abs(cos(j*5))),y+d*sin(j*3.76),.94,C.bad,error*(1-lift*.4))
                }
            }
        }
        function returnToIdle(age,t,p){
            const meet=.24,travel=.70,sinceCross=age-meet,u=sat(age/meet),v=sat(sinceCross/travel)
            // Short, fast approach. A brief impulse joins the long release without
            // a stationary frame or a jump in velocity at the point of impact.
            const launch=.9,peak=(2-launch)*.5/meet,impulse=.22
            const exponent=(peak*travel/.308-2*(1-impulse))/impulse
            const blend=1-mix((1-v)**2,(1-v)**exponent,impulse)
            const distance=sinceCross<0 ? .5*u*(launch+(1-launch)*u):.5+.308*blend
            const speed=sinceCross<0?(launch+2*(1-launch)*u)/(2-launch):
                mix(2*(1-v),exponent*(1-v)**(exponent-1),impulse)*.308/(travel*peak)
            const base={lock:0,pull:0,charge:0,part:-1}
            const trail={age,x:distance,blend,sinceCross,speed,tips:[],light:ramp(0,.035,age)*(1-ramp(.72,.94,age))}
            if(distance<.5){
                g.save()
                g.beginPath();g.rect(w*distance,0,w*(1-2*distance),h);g.clip()
                bar(0,w,C.cool,1.52,.88)
                g.restore()
            }
            if(u>.0001){
                strand(-1,base,t,1,trail);strand(1,base,t,1,trail)
            }
            flash(sinceCross,C.beacon,trail.tips)
        }
        function flash(at,color,tips){
            const level=ramp(-.041,.006,at)*(1-ramp(.057,finish-contact,at))
            if(level<=.001)return
            const amount=sat(at/.18),s=.158+.342*(1-(1-amount)**2)
            glow(.5*w,cy,.8*w,29,color,level*.23)
            bar(0,w,color,8,level*.11)
            bar(0,w,color,3.4,level*.74)
            bar(0,w,C.spark,1.42,level*.93)
            for(const [x,y] of tips||[[w*s,cy],[w*(1-s),cy]]){
                glow(x,y,.15*w,16,color,level*.67)
                glow(x,y,.09*w,3.8,C.spark,level)
                dot(x,y,2.36,C.spark,level)
            }
        }
        function speaking(t,spread){
            if(spread<.001)return
            const count=online?activeCount:0
            let peak=0
            for(let i=0;i<count;i++)peak=max(peak,tracks[i].level)
            bar(0,w,C.cool,1.52,.88*(1-ramp(.01,.24,peak))*spread)
            if(peak<.003)return
            if(!basis)basis=curveTable()
            const data=basis,shift=background?max(-.24,min(.24,focusX-.5)):0
            const n=background?136:Math.min(120,Math.max(80,Math.round(width/6)))
            // Keep draw cost bounded in a large channel. All envelopes participate
            // in lead selection. The lead and up to three strongest peers get ink.
            const voices=tracks
            if(count>4)voices.sort((a,b)=>a.id===person?-1:b.id===person?1:(b.share+b.mean)-(a.share+a.mean))
            const layers=min(count,4)
            function draw(a){
                const strength=a.level
                if(strength<.003)return
                const front=a.share
                const color=ink(Theme.speakerInk(a.id,info.session))
                const gain=ramp(.005,.2,strength)*spread*mix(count>2?.51:.62,1,front)
                const slot=Math.abs(a.id)%4
                const angle=(t-a.at-.59)*(slot%2?3.96:4.32)+(slot===0?3.05:slot===1?1.88:slot===2?0:4.85)+Math.floor(a.id/4)*.73
                const drift=.029*sin(.75*angle)+.024*sin(.48*angle)+(slot===0?-.1:slot===1?.083:slot===2?-.013:.145)
                const lift=min(h*.37,amplitudeScale*config.voice*strength)*layoutGain*spread
                const height=lift*(.93+.07*cos(2.4*angle))*(.82+.18*front)
                // With several voices the quieter lines replace the single-voice wakes.
                const tails=count===1?3:count===2?1:0
                for(let k=tails;k>=0;--k){
                    const theta=angle+.17*k,amp=height*(k===0?1:k===1?.86:k===2?.70:.53)
                    const co=cos(theta),si=sin(theta),a1=.105*sin(.6*theta)
                    const ac=a1*cos(1.48*theta),asine=-a1*sin(1.48*theta)
                    g.beginPath();g.moveTo(0,cy)
                    for(let i=1;i<n;i++){
                        const x=i/n,u=shift?x-shift*sin(PI*x):x
                        const r=min(767.99,max(0,(u-drift+.037*k+.25)*512))
                        const index=r|0,base=index*4,f=r-index
                        const v0=data[base]*co+data[base+1]*si+data[base+2]*ac+data[base+3]*asine
                        const v1=data[base+4]*co+data[base+5]*si+data[base+6]*ac+data[base+7]*asine
                        const mask=u<.14?ease(u/.14):u>.71?ease((1-u)/.29):1
                        g.lineTo(w*x,cy+amp*mask*(v0+f*(v1-v0)))
                    }
                    g.lineTo(w,cy)
                    if(!k){
                        if(front>.15)line(color,5.2,gain*.078*front)
                        line(color,1.22+.93*front,gain*.98)
                    }else line(color,.92,gain*(k===1?.29:k===2?.18:.10))
                }
            }
            let main=null
            for(let i=0;i<layers;i++){
                if(voices[i].id===person)main=voices[i]
                else draw(voices[i])
            }
            if(main)draw(main)
        }
        if(transitionKind===-1&&live&&age<1.21){
            returnToIdle(age,t,p)
            return
        }
        const merge=online?ramp(.886,.982,p.lock):0
        if(merge<1){
            strand(-1,p,t,1-merge)
            strand(1,p,t,1-merge)
        }
        if(!online)return
        speaking(t,merge)
        if(live&&age>contact-.041&&age<finish)flash(age-contact,C.glow)
    }
}
