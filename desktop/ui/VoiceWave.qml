import QtQuick
import CineSync.Frames 1.0

// Shared by the dashboard and the voice page. A handshake can take arbitrarily
// long. Only the real change of channel state releases the joining impulse.
Item {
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
    property real taper:0            // the line fades out over this length at its right end
    property int person:-1
    property real phase:0
    property real elapsed:10
    property real flow:0
    property real originPull:0
    property real originCharge:0
    property int transitionKind:0
    readonly property bool ready:previousStage!==""
    // The two ends have the colours of the logo, voice at the left. A connected line is
    // green all over.
    readonly property color warm:Theme.logoGreen
    readonly property color cool:Theme.logoBlue
    readonly property color steady:Theme.logoGreen
    readonly property color tone:person<0?steady:Theme.speakerInk(person,info.session)
    opacity:background ? .64:1

    // What the previous state was still doing when the stage changed. It is
    // allowed to run out instead of being dropped.
    property var tail:null          // voices ringing out
    property int tailPerson:-1
    property var link:null          // a joining impulse cut short by a departure
    property real exitAge:-1        // a departure cut short by a new attempt
    property var shape:null         // the 26 strands as last painted while waiting
    property var seam:null          // after a failure: old minus new shape
    property bool seamFresh:false   // still the old shape, not yet the difference
    function release(){tail=null;link=null;exitAge=-1;seam=null}
    // Past every animation there are only the waiting strands or the connected
    // line. They have a painter of their own: one picture and one frame per
    // update. The canvas draws everything else and gives way without a gap in
    // either direction.
    readonly property bool plain:!joining&&elapsed>=1.21
    property bool sheeted:false     // the canvas is the one to look at
    onPlainChanged:{if(plain)sheeted=false;requestPaint()}
    function requestPaint(){
        if(!plain){sheet.redraw();return}
        if(!online){plainLine.wait(live?phase:0);return}
        let peak=0
        for(const a of tracks)peak=Math.max(peak,a.level)
        plainLine.show(live?phase:0,.88*(1-ramp(.01,.24,peak)),hush,
                    peak<.003?[]:inked(tracks,person).map(a=>({id:a.id,at:a.at,level:a.level,share:a.share,color:shade(Theme.speakerInk(a.id,info.session))})))
    }
    // Keep draw cost bounded in a large channel. All envelopes participate in
    // lead selection. The lead and up to three strongest peers get ink, the lead
    // on top of the others.
    function inked(voices,lead){
        if(voices.length>4)voices.sort((a,b)=>a.id===lead?-1:b.id===lead?1:(b.share+b.mean)-(a.share+a.mean))
        const top=voices.slice(0,4),main=top.findIndex(a=>a.id===lead)
        if(main>=0)top.push(top.splice(main,1)[0])
        return top
    }
    // Colours are held back a little where the line lies behind other things.
    function shade(color){
        const c=typeof color==="string"?Qt.color(color):color
        if(!background)return c
        const grey=.2126*c.r+.7152*c.g+.0722*c.b,mix=x=>grey+(x-grey)*.54
        return Qt.rgba(mix(c.r),mix(c.g),mix(c.b),1)
    }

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
        // The change of stage comes right after and still needs the voices.
        if(live&&previousStage==="online"&&!info.online)return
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
        const exiting=transitionKind===-1&&elapsed<1.21
        const lastPull=originPull*(1-ramp(0,.169,elapsed)),lastCharge=originCharge*(1-ramp(0,.156,elapsed))
        const wasOnline=previousStage==="online", wasWaiting=previousStage==="joining"||previousStage==="retry"
        const wait=wasWaiting?Math.min(1,elapsed/.68):0
        originPull=wasWaiting?1-Math.pow(1-wait,3):0
        originCharge=wasWaiting?1-Math.exp(-elapsed/1.23):0
        const failure=!!info.notice&&info.notice!=="已断开"&&!info.pending&&!info.passwordNeeded&&!info.syncOnly
        transitionKind=stage==="online"?1:wasOnline?(stage==="retry"||failure?-2:-1):(wasWaiting&&failure?-2:0)
        previousStage=stage
        const age=elapsed,left=exiting
        release()
        if(live){
            if(wasOnline&&tracks.length){tail=tracks.map(a=>Object.assign({},a));tailPerson=person}
            if(wasOnline&&transitionKind===-1&&age<.855)link={age:age,lock:Math.min(1,age/.65),pull:lastPull,charge:lastCharge}
            if(left&&transitionKind!==-1)exitAge=age
            if(wasWaiting&&transitionKind===-2&&shape){seam=shape;seamFresh=true}
        }
        shape=null
        elapsed=live?0:10
        clearSpeakers();members.clear();roster()
        requestPaint()
    }
    function ramp(a,b,t){const x=Math.max(0,Math.min(1,(t-a)/(b-a)));return x*x*(3-2*x)}
    onLiveChanged:{
        if(!live){transitionKind=0;elapsed=10;hush=0;release()}
        roster();requestPaint()
    }
    onInfoChanged:if(ready&&live&&(online||activeCount))roster()
    onToneChanged:requestPaint()
    onWarmChanged:requestPaint()
    onCoolChanged:requestPaint()
    onSteadyChanged:requestPaint()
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
        interval:42;repeat:true
        running:wave.live&&wave.resting
        property double last:0
        onRunningChanged:last=Date.now()
        onTriggered:{
            const now=Date.now(),dt=Math.max(.001,Math.min(.1,(now-last)/1000))
            last=now;wave.phase+=dt
            wave.requestPaint()
        }
    }
    readonly property bool voiced:online&&elapsed>=1.21&&activeCount>0
    // Connected and nobody talking: the line breathes a little. A few pictures
    // a second do, and none while another window is in front.
    property real hush:0
    function breathe(dt){
        const to=online&&elapsed>=1.21?1:0
        hush+=(to-hush)*(1-Math.exp(-dt/(to?.7:.045)))
    }
    function swell(x,t){
        const tau=2*Math.PI,e=Math.min(1,Math.min(x,1-x)/.24)
        return e*e*(3-2*e)*(.64*Math.sin(tau*(1.15*x-t/3.6))+.36*Math.sin(tau*(2.2*x+t/5.1)))
    }
    Timer {
        interval:42;repeat:true
        running:wave.live&&wave.online&&wave.elapsed>=1.21&&!wave.activeCount&&wave.Window.active
        property double last:0
        onRunningChanged:last=Date.now()
        onTriggered:{
            const now=Date.now(),dt=Math.max(.001,Math.min(.1,(now-last)/1000))
            last=now;wave.phase+=dt;wave.breathe(dt)
            wave.requestPaint()
        }
    }
    FrameAnimation {
        running:wave.live&&(wave.joining||wave.elapsed<1.21||wave.voiced)
        property int waited:0
        onTriggered:{
            const dt=Math.min(frameTime,.1)
            wave.phase+=dt
            wave.breathe(dt)
            if(wave.voiced){
                // Real frame time, an even pace: every refresh up to 75 Hz,
                // every second one up to 165 Hz, every third one at 240 Hz.
                wave.advance(dt)
                if(++waited>=Math.max(1,Math.round(1/75/Math.max(.001,smoothFrameTime)))){waited=0;wave.requestPaint()}
                return
            }
            wave.elapsed+=dt
            if(wave.joining)wave.flow+=dt*(.70-.52*Math.exp(-wave.elapsed/1.23))
            if(wave.elapsed>=1.21)wave.transitionKind=0
            if(wave.activeCount)wave.advance(dt)
            if(wave.tail){
                const f=Math.exp(-dt/.112);let top=0
                for(const a of wave.tail){a.level*=f;top=Math.max(top,a.level)}
                if(top<.003)wave.tail=null
            }
            wave.requestPaint()
        }
    }
    // Sample the shared curve once. A frame needs only a phase shift and
    // linear interpolation, even when four independent voices overlap.
    property var basis:null
    property var grid:null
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
    VoiceLine {
        id:plainLine;objectName:"voiceLine"
        x:sheet.x;y:sheet.y;width:sheet.width;height:sheet.height
        visible:!wave.sheeted
        area:Qt.size(wave.width,wave.height)
        large:wave.background;taper:wave.taper;focusX:wave.focusX;gain:wave.layoutGain
        calm:wave.shade(wave.steady);cool:wave.shade(wave.cool);warm:wave.shade(wave.warm)
    }
    Canvas {
        id:sheet;objectName:"voiceSheet"
        visible:wave.sheeted
        // Whole device pixels. The curve keeps its exact place inside them, so
        // it is never resampled on its way to the screen.
        readonly property real dpr:Screen.devicePixelRatio
        x:Math.floor(wave.x*dpr+1e-6)/dpr-wave.x
        y:Math.floor(wave.y*dpr+1e-6)/dpr-wave.y
        width:Math.ceil((wave.width-x)*dpr)/dpr;height:Math.ceil((wave.height-y)*dpr)/dpr
        renderStrategy:Canvas.Threaded
        // Two pictures at most: one being drawn, one waiting. With only one
        // the finished picture is reported a refresh too late and every
        // second refresh would go without a new one.
        property int inFlight:0
        property bool again:false
        property double asked:0
        function redraw(){
            if(inFlight>1&&Date.now()-asked<120){again=true;return}
            again=false;requestPaint()
        }
        property bool drawn:false
        onPainted:{
            inFlight=Math.max(0,inFlight-1)
            if(again&&wave.live)redraw()
            if(drawn&&!wave.plain)wave.sheeted=true
        }
        onVisibleChanged:{inFlight=0;again=false}
        onAvailableChanged:{inFlight=0;if(available)wave.requestPaint()}
        onPaint:{
            drawn=!wave.plain
            if(!drawn)return
            const g=getContext("2d"),width=wave.width,height=wave.height
            g.reset()
            // At fractional scale a resize can leave a partly cleared last
            // column of the previous frame. Clear past the rounded backing size
            // and keep round stroke caps inside the card's one-pixel border.
            g.clearRect(-1,-1,sheet.width+2,sheet.height+2)
            g.translate(-x,-y)
            if(width<4||height<2)return
            sheet.inFlight=sheet.inFlight>1?1:sheet.inFlight+1
            sheet.asked=Date.now()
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
            g.save()
            try{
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
            const config={curve:43,force:19,voice:39},seam=transitionKind===-2&&age<.14?wave.seam:null
            const ink=wave.shade
            const translucent=(c,a)=>Qt.rgba(c.r,c.g,c.b,sat(a))
            const C={warm:ink(warm),cool:ink(cool),on:ink(steady),duo:ink(Theme.day?"#2391a6":"#8fe3ea"),
                glow:ink(Theme.day?"#0c9a58":"#6df2b4"),spark:ink(Theme.day?"#fffef9":"#f0fff7"),
                bad:ink(Theme.day?"#ce382d":"#ff5969")}
            function line(paint,thick,alpha=1){
                if(alpha<.002)return
                g.strokeStyle=paint;g.globalAlpha=sat(alpha);g.lineWidth=thick*strokeScale;g.stroke();g.globalAlpha=1
            }
            // A connected line with nobody talking.
            function rest(a){
                if(wave.hush<.002)return bar(0,w,C.on,1.52,a)
                const A=wave.hush*(background?1.15:1.7)
                g.beginPath();g.moveTo(0,cy)
                for(let i=1;i<=72;i++)g.lineTo(w*i/72,cy+A*wave.swell(i/72,phase))
                line(C.on,1.52,a)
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
                const left=side<0,c=left?C.warm:C.cool,own=Theme.day?c:Theme.mix(c,"#ffffff",.22),start=left?0:w,dir=-side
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
                // How much of the strand can be seen, from the edge inwards.
                let limit=1
                // Terms that depend only on the position along the strand are worked
                // out once per side; terms that depend only on the strand number
                // once per strand. Thirteen strands then cost eight multiply-adds
                // per point. This is an algebraic regrouping, not an approximation.
                const q0=kick*(1-ramp(.065,.368,part)),span0=reach+.017*focus+.018*wait*flex
                const U=span0*(1-q0)+cut*q0,free0=1-gather
                const upFront=u>0?ramp(0,.065,u):0
                let R0,R1,R2,R3,R4,R5,R6,R7,R8,R9,px=0,py=0
                function row(r){
                    const spread=ramp(.37,.99,r),fan=r*r*spread
                    const fall=r*r/(1+inflect*(1-r)),bend=(config.curve+1.4*sin(phase+1.7*r))*fall
                    const hump=sin(r*PI)
                    let P,Q,R
                    const flowBand=wait?ramp(0,.43,r)*(.9+.5*cos(r*5-t*4.1)):0
                    const preload=wait?wait*(flowBand*(1.7+1.26*sin(8.6*r-t*4.4))+fall*(2.2*swish-3.3*charge)):0
                    P=bend;Q=free0;R=preload
                    if(!trail){
                        if(u>0){
                            const z=(u-(.109+.63*r**.89))/.135,keep=1-ramp(-.68,.67,z)
                            const bendWave=8.9*bell((z+.9)*1.39)-config.force*bell((z-.59)*1.72)+3.35*bell((z-1.29)*2.5)
                            P=bend*keep+ramp(0,.21,r)*(.6+.4*r)*bendWave*upFront
                            Q=free0*(1-.98*focus)*keep;R=preload*keep
                        }
                        if(kick>0){
                            const lag=part-.207*(1-r),progress=max(0,lag),tips=ramp(0,.28,r)*(.38+.62*r)
                            const s=sat((lag-.064)/.269),release=1-(1-s)**3*(1+3*s)
                            const rebound=(-14.5*bell((progress-.061)/.045)+7*bell((progress-.212)/.056)-3.6*bell((progress-.337)/.067)+1.63*bell((progress-.442)/.06))*ramp(0,.032,lag)
                            P=mix(P,bend*release,kick);Q=mix(Q,fanOut,kick);R=mix(R,tips*rebound*spasm,kick)
                        }
                    }
                    const m=r*Q,a=phase*2+r*8,b=r*15-phase
                    R0=P+R;R1=P;R2=(.82+1.7*hump*hump+fan*11.2)*Q/6
                    R3=.67*sin(a)*m;R4=.67*cos(a)*m;R5=.36*cos(b)*m;R6=.36*sin(b)*m;R7=1.38*fan*Q
                    R8=r*U;R9=r*spread*(1-q0)
                }
                const twist=1-focus,lean=.058*widthFactor
                const settle=seam&&!trail?1-ramp(0,.14,elapsed):0
                // One free point: particles, tips and glows.
                function put(r,k){
                    row(r)
                    const T=twist*(.022*sin((k*.668+phase)*2.67)+.014*cos(k*3.71+phase))
                    const H=R0+T*R1+k*R2+cos(.48*k)*R3+sin(.48*k)*R4+cos(.57*k)*R5-sin(.57*k)*R6+sin(k*2.1-phase)*R7
                    px=start+dir*(R8+lean*sin(.57*k+phase*.34)*R9)*w;py=cy+side*H
                }
                function sample(r,k){
                    put(r,k)
                    if(settle>0){
                        // Lights and specks ride on the strand while it settles.
                        const q=min(1,r/limit)*64,j=min(63,q|0),f=q-j,z=((left?0:13)+6)*130+2*j
                        px+=mix(seam[z],seam[z+2],f)*settle*w;py+=mix(seam[z+1],seam[z+3],f)*settle
                    }
                    return [px,py]
                }
                if(trail){
                    // Which point of the strand is that far from the edge? The
                    // light is in the middle exactly at the crossing and at the
                    // very tip at the end.
                    const lean0=lean*sin(phase*.34),far=r=>r*(U+lean0*ramp(.37,.99,r))
                    const goal=trail.x<.5?trail.x:mix(.5,far(1),trail.blend)
                    if(trail.blend<1){
                        let lo=0
                        for(let i=0;i<24;i++){const m=(lo+limit)/2;if(far(m)<goal)lo=m;else limit=m}
                    }
                }
                const n=Math.max(24,Math.min(480,Math.ceil(reach*w*unit*limit/((u>0||kick>0||trail?3:6)*(background?1.5:1)))))
                if(!wave.grid||wave.grid.length<10*(n+1))wave.grid=new Float64Array(10*(n+1))
                const G=wave.grid
                if(!trail?.probe)for(let i=0,o=0;i<=n;i++,o+=10){
                    row(limit*i/n)
                    G[o]=R0;G[o+1]=R1;G[o+2]=R2;G[o+3]=R3;G[o+4]=R4;G[o+5]=R5;G[o+6]=R6;G[o+7]=R7;G[o+8]=R8;G[o+9]=R9
                }
                // Leaving: the strands lie where they rest from the first frame on
                // and are only uncovered. What moves is the light, on a path of its
                // own: along the strand, off it to meet the other light in the
                // middle, and back onto it.
                function lift0(x){
                    const d=abs(x-start)/w
                    return d<.5?1-ease((d-.26)/.24):1-(1-sat((d-.5)/.2))**2
                }
                function path(r){put(r,0);return [px,cy+(py-cy)*lift0(px)]}
                function uncover(){
                    const [x,y]=path(limit),off=1-lift0(x)
                    trail.tips.push([x,y])
                    if(trail.probe)return
                    const rest=ease(trail.blend),done=trail.blend>=1
                    // The open end is soft: short on the strand, longer while the
                    // light is off it.
                    const soft=.05+.11*off
                    function trace(k,stop){
                        const T=twist*(.022*sin((k*.668+phase)*2.67)+.014*cos(k*3.71+phase))
                        const c1=cos(.48*k),s1=sin(.48*k),c2=cos(.57*k),s2=sin(.57*k),s3=sin(k*2.1-phase),X=lean*sin(.57*k+phase*.34)
                        g.beginPath()
                        for(let i=0,o=0;i<=n&&limit*(i-1)/n<stop;i++,o+=10){
                            const x=start+dir*(G[o+8]+X*G[o+9])*w
                            const y=cy+side*(G[o]+T*G[o+1]+k*G[o+2]+c1*G[o+3]+s1*G[o+4]+c2*G[o+5]-s2*G[o+6]+s3*G[o+7])
                            if(i)g.lineTo(x,y);else g.moveTo(x,y)
                        }
                    }
                    for(let k=-6;k<=6;k++){
                        const main=k===0,bold=abs(k)===2,tail=.69+.024*cos(k*2.12+phase)
                        const stop=limit-.045*off*ramp(.2,.4,limit)-.1*(1-rest)*abs(k)/6
                        const from=max(0,stop-soft-(main?0:.06*(1-rest)))
                        if(stop<.002)continue
                        const stops=[[0,.94],[.42,1],[tail,.84+.15*inkTension],[.855,.52+.47*inkTension],[1,.93*inkTension]]
                        const tone=r=>{
                            let i=1
                            while(i<4&&r>stops[i][0])i++
                            const a=stops[i-1],b=stops[i]
                            return mix(a[1],b[1],(r-a[0])/(b[0]-a[0]))
                        }
                        put(1,k)
                        const ink=g.createLinearGradient(start,0,px,0)
                        for(const [r,a] of stops)if(done||r<from)ink.addColorStop(r,translucent(c,a))
                        if(!done)for(let i=0;i<=4;i++){
                            const r=mix(from,stop,i/4)
                            ink.addColorStop(sat(r),translucent(c,tone(r)*(1-ease(i/4))))
                        }
                        trace(k,stop)
                        line(ink,main?1.65:bold?1.21:.77,(main ? .84:bold ? .55:.27)*opacity)
                    }
                    if(trail.heat>.002){
                        trace(0,limit)
                        for(const [color,wide,a] of [[own,8,.11],[own,3.4,.74],[C.spark,1.42,.93]]){
                            const ink=g.createLinearGradient(start,0,x,0)
                            ink.addColorStop(0,color);ink.addColorStop(sat(1-soft/limit),color)
                            ink.addColorStop(sat(1-.045*off/limit),translucent(color,0))
                            line(ink,wide,trail.heat*a)
                        }
                    }
                    const power=trail.light*mix(1,.6,ramp(.012,.2,trail.sinceCross))*(1-ramp(.4,.92,trail.age))
                    if(power>=.002){
                        const length=min(.052+.102*trail.speed,limit)
                        g.beginPath()
                        for(let i=0;i<=48;i++){
                            const [xx,yy]=path(limit-length*(1-i/48))
                            if(i)g.lineTo(xx,yy);else g.moveTo(xx,yy)
                        }
                        const glare=g.createLinearGradient(x-dir*length*reach*w,y,x,y)
                        glare.addColorStop(0,translucent(own,0))
                        glare.addColorStop(.69,translucent(own,.42))
                        glare.addColorStop(1,own)
                        line(glare,2.05,power)
                        glow(x,y,15+13*trail.speed,10,own,.31*power)
                        glow(x,y,9.2,8.8,own,.61*power)
                        dot(x,y,3.32,own,power)
                        dot(x,y,1.38,C.spark,.94*power)
                    }
                    if(trail.sinceCross>0&&trail.sinceCross<.91)sparks()
                }
                if(trail){uncover();if(trail.probe)return}
                // While waiting, remember where the strands are. A failure starts
                // from there and lets the difference fade within .14 s.
                const keep=waiting&&!trail
                if(keep&&!wave.shape)wave.shape=new Float32Array(26*65*2)
                if(!trail)for(let k=-6;k<=6;k++){
                    const main=k===0,bold=abs(k)===2,slot=((left?0:13)+k+6)*130
                    const T=twist*(.022*sin((k*.668+phase)*2.67)+.014*cos(k*3.71+phase))
                    const c1=cos(.48*k),s1=sin(.48*k),c2=cos(.57*k),s2=sin(.57*k),s3=sin(k*2.1-phase),X=lean*sin(.57*k+phase*.34)
                    const px=o=>(start+dir*(G[o+8]+X*G[o+9])*w)/w
                    const py=o=>side*(G[o]+T*G[o+1]+k*G[o+2]+c1*G[o+3]+s1*G[o+4]+c2*G[o+5]-s2*G[o+6]+s3*G[o+7])
                    if(settle>0&&wave.seamFresh)for(let i=0;i<=64;i++){
                        const o=Math.round(i/64*n)*10
                        seam[slot+2*i]-=px(o);seam[slot+2*i+1]-=py(o)
                    }
                    let x=0,y=0
                    g.beginPath()
                    for(let i=0,o=0;i<=n;i++,o+=10){
                        x=start+dir*(G[o+8]+X*G[o+9])*w
                        y=cy+side*(G[o]+T*G[o+1]+k*G[o+2]+c1*G[o+3]+s1*G[o+4]+c2*G[o+5]-s2*G[o+6]+s3*G[o+7])
                        if(settle>0){
                            const q=i/n*64,j=min(63,q|0),f=q-j,z=slot+2*j
                            x+=mix(seam[z],seam[z+2],f)*settle*w;y+=mix(seam[z+1],seam[z+3],f)*settle
                        }
                        if(i)g.lineTo(x,y);else g.moveTo(x,y)
                    }
                    if(keep)for(let i=0;i<=64;i++){
                        const o=Math.round(i/64*n)*10,z=slot+2*i
                        wave.shape[z]=px(o);wave.shape[z+1]=py(o)
                    }
                    const ink=g.createLinearGradient(start,0,x,0)
                    const tail=.69+.024*cos(k*2.12+phase)
                    if(opening&&left&&part<.265){
                        const marker=1-out(part/.265)
                        ink.addColorStop(0,C.on);ink.addColorStop(marker,C.on);ink.addColorStop(marker,c)
                    }else{
                        ink.addColorStop(0,translucent(c,.94));ink.addColorStop(.42,c)
                        ink.addColorStop(tail,translucent(c,.84+.15*inkTension))
                        ink.addColorStop(.855,translucent(c,.52+.47*inkTension))
                    }
                    ink.addColorStop(1,translucent(c,.93*inkTension))
                    const amplitude=(main ? .84:bold ? .55:.27)*(1-.56*focus)
                    const alpha=amplitude*opacity*(main?1:1-.77*kick*(1-fanOut))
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
                            alpha*(.27+.39*(i%4)/3)*ramp(59,49,abs(y-cy))*(trail?mix(ramp(.005,.16,limit-location),1,ease(trail.blend)):1))
                    }
                }
                if(wait>.008&&!calm()){
                    const pos=frac(.69*t),at=.045+.94*pos
                    if(!trail||at<limit){
                        const [x,y]=sample(at,0)
                        glow(x,y,32,6.4,c,.21*wait*sin(PI*pos))
                        dot(x,y,1.68,c,.82*wait*sin(PI*pos));dot(x,y,.88,C.spark,.84*wait*sin(PI*pos))
                    }
                }
                if(u>0&&u<1){
                    const front=ramp(.21,.84,u),[x,y]=sample(min(.99,front),0)
                    glow(x,y,36,11,c,.15*sin(PI*front)*opacity)
                }
                function sparks(){
                    const age=trail.sinceCross,origin=.5/reach
                    const spread=out(age/.58)
                    const plume=ramp(.003,.088,age)
                    // Sample the original outgoing arc. A fixed seed per speck keeps the
                    // paths stable during resizing, slow playback and frame-rate changes.
                    for(let i=0;i<32;i++){
                        const k=i+1+(left?0:41),bright=i%5===0
                        const seed=frac(k*.618033989),speed=frac(k*.414213562)
                        const end=.29+.28*frac(k*.754877666)
                        const opacity=plume*(1-ramp(end*.29,end,age))*trail.gain
                        if(opacity<.002)continue
                        const lane=bright ? .85+.24*speed:.46+.60*speed
                        const r=mix(origin,limit,lane)
                        const [x0,y0]=path(min(1,r))
                        const angle=k*2.39996323+age*.35
                        const ahead=spread*(bright?5:12)*cos(angle)
                        const fan=spread*(bright?7:14)*sin(angle)*(.4+.6*frac(k*.32471796))
                        const x=x0+dir*ahead,y=y0+side*fan
                        const alpha=opacity*(bright ? .96:.44+.44*seed)*ramp(61,49,abs(y-cy))
                        const radius=(bright?1.24+.41*seed:.56+.63*seed)*(.72+.28*opacity)
                        if(bright){
                            const lag=min(r-origin,.0025+.0085*(1-sat(age/.45)))
                            const [xx,yy]=path(r-lag);g.beginPath()
                            g.moveTo(xx+dir*ahead,yy+side*fan*.93);g.lineTo(x,y)
                            line(own,radius*.92,alpha*.58)
                            glow(x,y,4.7,3.9,own,alpha*.25)
                        }
                        dot(x,y,radius,own,alpha)
                        if(bright)dot(x,y,radius*.43,C.spark,alpha*.85)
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
            function returnToIdle(age,t,base,gain=1){
                const meet=.24,travel=.70,sinceCross=age-meet,u=sat(age/meet),v=sat(sinceCross/travel)
                // Short, fast approach. A brief impulse joins the long release without
                // a stationary frame or a jump in velocity at the point of impact.
                const launch=.9,peak=(2-launch)*.5/meet,impulse=.22
                const exponent=(peak*travel/.308-2*(1-impulse))/impulse
                const blend=1-mix((1-v)**2,(1-v)**exponent,impulse)
                const distance=sinceCross<0 ? .5*u*(launch+(1-launch)*u):.5+.308*blend
                const speed=sinceCross<0?(launch+2*(1-launch)*u)/(2-launch):
                    mix(2*(1-v),exponent*(1-v)**(exponent-1),impulse)*.308/(travel*peak)
                const trail={age,x:distance,blend,sinceCross,speed,tips:[],gain,heat:flare(sinceCross)*gain,
                    light:ramp(0,.035,age)*(1-ramp(.72,.94,age))*gain}
                let tilt=0
                if(distance<.5&&u>.0001){
                    // The rest of the line hangs between the two lights.
                    trail.probe=true;strand(-1,base,t,1,trail);strand(1,base,t,1,trail);trail.probe=false
                    const [[x1,y1],[x2,y2]]=trail.tips.splice(0)
                    tilt=x2-x1>1?(y2-y1)/(x2-x1):0
                }
                if(distance<.5){
                    g.save()
                    g.beginPath();g.rect(w*distance,0,w*(1-2*distance),h);g.clip()
                    // Context2D.transform() multiplies in the wrong order once the
                    // context is scaled, so the whole matrix is written out.
                    if(tilt)g.setTransform(unit,unit*tilt,0,unit,-sheet.x,-sheet.y-unit*tilt*w/2)
                    if(link){
                        // The impulse that was still closing goes on closing
                        // between the two lights, straight before they meet.
                        const lock=mix(link.lock,1,out(age/.2)),merge=ramp(.886,.982,lock),remaining=1-ramp(0,.1,age)
                        const q={lock,pull:link.pull*remaining,charge:link.charge*remaining,part:-1}
                        if(merge<1){strand(-1,q,t,1-merge);strand(1,q,t,1-merge)}
                        if(tail)speaking(t,merge,tail);else rest(.88*merge)
                        flash(link.age+age-contact,C.glow,null,1-ramp(0,.12,age))
                    }else if(tail)speaking(t,1,tail)
                    else rest(.88)
                    if(trail.heat>0)streak(C.duo,trail.heat)
                    g.restore()
                }
                if(u>.0001){
                    strand(-1,base,t,1,trail);strand(1,base,t,1,trail)
                }
                flash(sinceCross,C.duo,trail.tips,gain,true)
            }
            function flare(at){return ramp(-.041,.006,at)*(1-ramp(.057,finish-contact,at))}
            function streak(color,level){
                bar(0,w,color,8,level*.11)
                bar(0,w,color,3.4,level*.74)
                bar(0,w,C.spark,1.42,level*.93)
            }
            // `apart`: the hot line is drawn with the strands it follows.
            function flash(at,color,tips,gain=1,apart=false){
                const level=flare(at)*gain
                if(level<=.001)return
                const amount=sat(at/.18),s=.158+.342*(1-(1-amount)**2)
                glow(.5*w,cy,.8*w,29,color,level*.23)
                if(!apart)streak(color,level)
                for(const [x,y] of tips||[[w*s,cy],[w*(1-s),cy]]){
                    glow(x,y,.15*w,16,color,level*.67)
                    glow(x,y,.09*w,3.8,C.spark,level)
                    dot(x,y,2.36,C.spark,level)
                }
            }
            // `ringing`: the voices of a session that has just ended. `bare`: over
            // the recoil of a failure, without the straight line under them.
            function speaking(t,spread,ringing=null,bare=false){
                if(spread<.001)return
                const tracks=ringing||wave.tracks,person=ringing?tailPerson:wave.person
                const count=ringing?ringing.length:online?activeCount:0
                let peak=0
                for(let i=0;i<count;i++)peak=max(peak,tracks[i].level)
                if(!bare)rest(.88*(1-ramp(.01,.24,peak))*spread)
                if(peak<.003)return
                if(!basis)basis=curveTable()
                const data=basis,shift=background?max(-.24,min(.24,focusX-.5)):0
                const n=Math.min(480,Math.ceil(width/4))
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
                for(const a of wave.inked(tracks,person))draw(a)
            }
            if(transitionKind===-1&&live&&age<1.21){
                returnToIdle(age,t,{lock:0,pull:0,charge:0,part:-1})
                return
            }
            // A new attempt while the lights are still travelling: they run out
            // within .26 s, the new state's strands start underneath at once.
            if(exitAge>=0&&live&&age<.26){
                returnToIdle(mix(exitAge,1.21,out(age/.26)),t,p,1-ramp(0,.16,age))
                return
            }
            const merge=online?ramp(.886,.982,p.lock):0
            if(merge<1){
                strand(-1,p,t,1-merge)
                strand(1,p,t,1-merge)
            }
            wave.seamFresh=false
            if(!online){if(tail&&live)speaking(t,1,tail,true);return}
            speaking(t,merge)
            if(live&&age>contact-.041&&age<finish)flash(age-contact,C.glow)
            }finally{
                g.restore()
                if(wave.taper>0){
                    const veil=g.createLinearGradient(width-wave.taper,0,width,0)
                    veil.addColorStop(0,"#00000000");veil.addColorStop(1,"#ff000000")
                    g.globalCompositeOperation="destination-out";g.fillStyle=veil
                    g.fillRect(width-wave.taper,0,wave.taper+2,height+2)
                }
            }
        }
    }
}
