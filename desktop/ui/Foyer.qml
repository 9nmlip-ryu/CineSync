import QtQuick

Item {
    id: foyer
    objectName: "homeFoyer"
    required property bool inside
    required property bool showing
    required property bool active
    required property var art
    required property string sourceName
    property string filmTitle: ""
    property var sway: null            // PrintSway, how the poster leans
    property bool pending: false
    property bool webSource: false
    property bool available: true
    property string ticketAction: pending ? "取消加入" : hasInvite ? "加入影厅" : "创建影厅"
    property bool hasInvite: false
    property real offer: 1             // 0: the page beside has the key, the ticket has no stub
    // Display strings only. Never print the invitation or its credentials.
    property string ticketKind: hasInvite ? "邀请" : "自动选择"
    property string ticketIcon: hasInvite ? "film" : "network"
    property string ticketName: hasInvite ? "受邀影厅" : "我的影厅"
    property string ticketDetail: ""
    property real baseWidth: width
    // The full-height channel card can place the same artwork in its middle
    // band. Leave these unset to keep the home row's fixed right-hand anchor.
    property real posterWidth: 0
    property real rightInset: -1
    property real posterCenterY: -1
    property real ticketCenterY: -1
    // The hall and the picture on the wall, without the paper in front of them.
    property real wall: 1
    property real calm: 0
    signal joinRequested()
    function focusAction(){stub.forceActiveFocus()}

    // Measure against the unresized row. The ticket, poster and door jambs
    // share one fixed right-hand anchor, so dragging crops the left leaf.
    readonly property real pw: posterWidth>0 ? posterWidth : Math.round(Math.max(86, Math.min(132, (height-69)/1.5,
                                                 Math.max(baseWidth<370?86:105,baseWidth*.245))))
    property real posterHeight: -1
    readonly property real paperH: posterHeight>0 ? posterHeight : Math.round(pw*1.5)
    readonly property real stubH: 40
    readonly property real margin: rightInset>=0 ? rightInset : Math.round(Math.max(13, Math.min(38,baseWidth*.061)))
    readonly property real occupied: pw+margin
    readonly property real centerY: posterCenterY>=0 ? posterCenterY : height*.5
    readonly property real ticketMidY: ticketCenterY>=0 ? ticketCenterY :
        Math.max(paperH+stubH/2,Math.min(height-42, Math.round((height+paperH)*.5)+12))
    readonly property color ivory: Theme.mix(Theme.card,Theme.brand,.065)
    readonly property color passLine: Theme.mix(Theme.card,Theme.brand,.32)
    readonly property color metalLight: Theme.day?"#fffdf7":"#c2e8ff"

    // Admission tears the stub once. A departure retires the whole pass
    // in its current orientation; never run the tear or the flip backwards.
    property real stage: 0
    property real replacement: -1
    property real departureDoor: 0
    property real departureLight: 0
    property real departureVeil: 0
    // Entered again while the old pass still falls: the next sheet that comes in is
    // the poster itself. No second ticket is torn for a room that is already open.
    property bool returning: false
    property bool initialized: false
    readonly property bool motion: active && visible && !Theme.still
    readonly property bool replacing: replacement>=0
    readonly property bool retiring: replacing && replacement<1
    readonly property bool issuing: replacement>=1
    // Both pieces of paper drift off the same right-hand hinge under gravity.
    function drift(t) {return (-26*t+6*t*t)*pw/132}
    function tumble(t) {return -21*t+6*Math.sin(Math.PI*t)}
    function drop(top,t) {return Math.max(0,height+12-top)*t*t}
    readonly property real stubTop: ticketMidY-stubH/2
    readonly property real passTop: (stubTop-paperH)*(1-shift)+(centerY-paperH/2)*shift
        -1.3*Math.sin(Math.PI*peel)-2.8*Math.sin(Math.PI*flip)
    // Measure the fall from the actual sheet, including an interrupted tear.
    // Only once its top edge is below the clip can a new, intact pass enter.
    readonly property real ticketOffset: retiring ? drop(passTop,replacement) :
        issuing ? -(ticketMidY+stubH/2+10)*Math.pow(2-replacement,3) : 0
    readonly property real ticketOpacity: retiring ? 1-ramp(.59,1,replacement) :
        issuing ? ramp(1,1.34,replacement) : 1
    function settle() {
        admit.stop()
        exchange.stop()
        stage=inside?(showing?2:1):0
        replacement=-1;returning=false
    }
    function updatePass() {
        if(!initialized)return
        if(!motion){settle();return}
        // A second join while a pass is being issued uses the new ticket.
        // Read the latest room state when issuance finishes, not a timer snapshot.
        if(replacing){if(retiring)returning=inside;return}
        admit.stop()
        if(!inside){
            // A stub that is already coming down finishes its own fall.
            if(stage>.045&&stage<.695){stubStage=stage;stubFall.duration=Math.min(390,Math.round(695*(.695-stage)));stubFall.start()}
            departureDoor=door
            departureLight=backdrop
            departureVeil=veil
            replacement=0
            exchange.start()
            return
        }
        const goal=showing?2:1
        admit.from=stage
        admit.to=goal
        admit.duration=Math.round(695*Math.abs(goal-stage))
        admit.start()
    }
    Component.onCompleted: {settle();initialized=true;refreshPrint()}
    onInsideChanged: {updatePass();Qt.callLater(refreshPrint)}
    onShowingChanged: {if(inside)updatePass();Qt.callLater(refreshPrint)}
    onMotionChanged: if(initialized&&!motion)settle()
    NumberAnimation {id:admit;target:foyer;property:"stage"}
    property real stubStage:-1
    readonly property bool stubAlone:stubFall.running
    readonly property real tear:stubAlone?stubStage:stage
    readonly property real tearPeel:ramp(.045,.305,tear)
    readonly property real tearFall:Math.max(0,Math.min(1,(tear-.287)/.415))
    NumberAnimation {id:stubFall;target:foyer;property:"stubStage";to:.695}
    SequentialAnimation {
        id: exchange
        NumberAnimation {target:foyer;property:"replacement";from:0;to:1;duration:390}
        // Reuse the sheet only when the previous image has vanished.
        ScriptAction {script:{
            foyer.stage=foyer.returning?(foyer.showing?2:1):0
            if(foyer.returning)foyer.printed=foyer.showing?foyer.nextPrint:({})
        }}
        NumberAnimation {target:foyer;property:"replacement";from:1;to:2;duration:440}
        onFinished:{
            foyer.replacement=-1;foyer.returning=false
            if(foyer.inside||foyer.stage>0)foyer.updatePass()
        }
    }
    function ramp(a,b,n) {
        const r=Math.max(0,Math.min(1,(n-a)/(b-a)))
        return r*r*(3-2*r)
    }
    // The room and the catalog can notify in either order during teardown.
    // Commit a complete print only after both bindings settle. Keep that
    // banner alive across both halves of the exchange. Releasing it at
    // the paper hand-off would cut the crossfade halfway through.
    readonly property var nextPrint:({
        poster:art?.poster||"", banner:art?.banner||"",
        title:filmTitle, web:webSource,
        label:/bilibili|b23\.tv/i.test(sourceName)?"bilibili":/youtu/i.test(sourceName)?"YouTube":webSource?"网页视频":"本地影片"
    })
    property var printed:({})
    function refreshPrint(){
        if(replacing)return
        if(inside&&showing)printed=nextPrint
        else if(flip<.5)printed=({})
    }
    onNextPrintChanged:Qt.callLater(refreshPrint)
    onReplacingChanged:Qt.callLater(refreshPrint)
    onFlipChanged:if(flip===0)Qt.callLater(refreshPrint)
    readonly property real comeback: returning&&issuing ? ramp(1,2,replacement) : 0
    readonly property real door: replacing ? Math.min(1,departureDoor*(1-ramp(0,2,replacement))+comeback) : ramp(.04,.92,stage)
    readonly property real peel: ramp(.045,.305,stage)
    readonly property real fall: Math.max(0,Math.min(1,(stage-.287)/.415))
    readonly property real shift: ramp(.28,.694,stage)
    readonly property real fold: ramp(.43,.64,stage)
    // If the user leaves mid-flip, ease the visible face flat as it drops.
    // Freezing an edge-on sheet for the entire fall would hide the throw.
    readonly property real turn: ramp(1.025,1.975,stage)
    readonly property real flip: retiring ? turn+(Math.round(turn)-turn)*ramp(0,.42,replacement) : turn
    // The lighting follows the doors, not the last few frames of the fall.
    // Hold the edge mask until the picture itself has nearly disappeared.
    readonly property real light: replacing ? Math.min(1,departureLight*(1-ramp(.04,1.68,replacement))+(showing?comeback:0)) : ramp(1.085,1.89,stage)
    // A picture that comes in after the lights are up fades in instead of
    // popping. One that is there in time never touches this.
    property real arrived: 1
    NumberAnimation {id:arrive;target:foyer;property:"arrived";from:0;to:1;duration:180}
    readonly property bool bannerReady: banner.status===Image.Ready
    onBannerReadyChanged: {arrive.stop();if(bannerReady&&light>0&&motion&&!replacing)arrive.start();else arrived=1}
    readonly property real backdrop: bannerReady?light*ramp(0,1,arrived):0
    // Cover the outer image bounds before the artwork starts fading in.
    readonly property real veil: replacing ? Math.min(1,departureVeil*(1-ramp(.62,1.94,replacement))+(showing&&bannerReady?comeback:0)) :
        bannerReady?ramp(1.025,1.085,stage)*ramp(0,.3,arrived):0

    // One picture while it fades: the veils must not thin out before the image.
    Item {
        anchors.fill: parent
        opacity: foyer.wall;visible: opacity>0
        layer.enabled: foyer.wall>0&&foyer.wall<1
    // Clip the hall in its own coordinate system. A single horizon is used
    // for both the corridor and the two foreshortened door pulls.
    Canvas {
        id: hall
        x: Math.round(foyer.width-Math.max(10,foyer.margin-foyer.pw*.365)-width)
        y: (foyer.height-height)/2
        width: Math.ceil(564*1.16*foyer.pw/130)
        height: Math.min(foyer.height-4,293)
        // Leave the rounded corner and the card border untouched.
        clip: true
        opacity: 1-foyer.backdrop
        visible: opacity>0
        property real phase: foyer.door
        property color brand: Theme.brand
        property color surface: Theme.card
        property color rim: foyer.metalLight
        onPhaseChanged: requestPaint()
        onVisibleChanged: if(visible)requestPaint()
        onBrandChanged: requestPaint()
        onSurfaceChanged: requestPaint()
        onRimChanged: requestPaint()
        onXChanged: requestPaint()
        onYChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            if(!visible||!available||height<=0||foyer.width<36)return
            const c=getContext("2d")
            c.reset()
            c.save()
            c.beginPath()
            c.roundedRect(1-hall.x,1-hall.y,foyer.width-2,foyer.height-2,17,17)
            c.clip()
            c.scale(width/564,height/256)
            const ink=brand, paper=surface, q=phase
            c.lineCap="round"
            function tonal(g,color,stops){
                for(const pair of stops)g.addColorStop(pair[0],Qt.alpha(color,pair[1]))
                return g
            }
            function tint(x1,x2,color,stops){
                return tonal(c.createLinearGradient(x1,0,x2,0),color,stops)
            }
            function box(x,y,w,h,r,color){
                c.fillStyle=color
                c.beginPath()
                c.roundedRect(x,y,w,h,r,r)
                c.fill()
            }
            function ring(x,y,rx,ry,color){
                c.fillStyle=color
                c.beginPath()
                c.ellipse(x-rx,y-ry,rx*2,ry*2)
                c.fill()
            }
            function line(a,b,color,w){
                c.strokeStyle=color
                c.lineWidth=w
                c.beginPath()
                c.moveTo(a[0],a[1])
                c.lineTo(b[0],b[1])
                c.stroke()
            }
            function path(points,col){
                c.fillStyle=col
                c.beginPath()
                c.moveTo(points[0][0],points[0][1])
                for(let i=1;i<points.length;i++)c.lineTo(points[i][0],points[i][1])
                c.closePath()
                c.fill()
            }
            function leaf(mirror,amount){
                c.save()
                if(mirror){c.translate(440,0);c.scale(-1,1);c.globalAlpha=.29+.49*q}
                const angle=(1-Math.max(0,Math.min(1,amount)))*1.379
                const ca=Math.cos(angle),sa=Math.sin(angle)
                function project(x,y,z=0){
                    const k=640/(640+x*sa-z*ca)
                    return [220+(131-x*ca-z*sa)*k,87+(y-87)*k]
                }
                const free=project(130.72,0)[0], edge=free-1.9*sa
                const face=tint(free,351,ink,[[0,.156],[.04,.092],[.25,.047],[.72,.03],[.94,.059],[1,.1]])
                c.fillStyle=face;c.fillRect(free,0,351-free,256)
                c.fillStyle=tint(free,351,rim,[[0,0],[.18,.43*(.16+.5*sa)],[.49,.17*(.16+.5*sa)],[1,0]])
                c.fillRect(free,0,351-free,256)
                c.fillStyle=Qt.alpha(ink,.095+.13*sa);c.fillRect(edge,0,free+1-edge,256)
                line([edge,0],[edge,256],Qt.alpha(ink,.112+.131*sa),1.4)
                line([free+1.65,0],[free+1.65,256],Qt.alpha(rim,.57),1.15)
                line(project(130.72,212),project(0,212),Qt.alpha(ink,.152),1.05)
                line(project(130.72,214),project(0,214),Qt.alpha(rim,.6),1.3)
                path([project(130.72,213),project(0,213),[351,256],[free,256]],Qt.alpha(ink,.039))
                const x=94,depth=8.2,top=project(x,62,depth),bottom=project(x,191,depth)
                const z=(bottom[1]-top[1])/129, file=project(x,62)
                const flat=ca+sa*(project(x,80)[0]-220)/640
                const shadowX=file[0]-7+2*sa
                box(shadowX,file[1]+4,22*z,129*z,7,tint(shadowX,shadowX+22*z,ink,[[0,0],[.52,.14],[1,0]]))
                for(const h of [76,177]){
                    const a=project(x,h),b=project(x,h,depth)
                    ring(a[0],a[1],11*flat*z,11*z,Qt.alpha(ink,.34))
                    ring(a[0],a[1],9*flat*z,9*z,paper)
                    ring(a[0],a[1],8.9*flat*z,8.9*z,Qt.alpha(ink,.24))
                    ring(a[0],a[1],6.95*flat*z,6.95*z,Qt.alpha(paper,.85))
                    line(a,b,Qt.alpha(ink,.28+.24*sa),7.4)
                    line([a[0],a[1]-2],[b[0],b[1]-2],Qt.alpha(rim,.5*sa),1.45)
                }
                c.translate(top[0],top[1]);c.scale(z,z)
                box(-5.6,0,11.2,129,3.9,paper)
                box(-5.6,0,11.2,129,3.9,tint(-5.6,5.6,ink,[[0,.59],[.08,.42],[.22,.10],[.34,.24],[.57,.36],[.73,.44],[.9,.58],[1,.39]]))
                c.strokeStyle=Qt.alpha(ink,.49);c.lineWidth=1.13;c.stroke()
                const glint=-2.45+3.3*sa
                line([glint,4],[glint,125],Qt.alpha(rim,.53+.22*Math.sin(2*angle)),1.06)
                line([-3,2],[3,2],Qt.alpha(rim,.65),.93)
                line([-3,126],[3,126],Qt.alpha(ink,.22),1.1)
                c.restore()
                return mirror?440-edge:edge
            }
            for(const x of [89,351]){
                c.fillStyle=tint(x-12,x+12,ink,[[0,0],[.35,.048],[.51,.141],[.67,.05],[1,0]])
                c.fillRect(x-12,0,24,256)
                line([x,4],[x,252],Qt.alpha(ink,.095),1)
                line([x+2,4],[x+2,252],Qt.alpha(rim,.43),1)
            }
            const off=.047*Math.sin(Math.PI*q)
            const left=leaf(true,q+off),right=leaf(false,q-off)
            if(right>left+.4){
                c.save()
                c.beginPath();c.rect(left,0,right-left,256);c.clip()
                c.globalAlpha=1-q*q;c.translate(-3*q,0)
                function point(x,y,k){return [211+(x-211)*k,87+(y-87)*k]}
                function side(x,y,u,v,color){path([[211,87],point(x,y,7),point(u,v,7)],color)}
                side(182,60,246,60,Qt.alpha(ink,.119))
                side(182,113,246,113,Qt.alpha(ink,.052))
                for(const x of [182,246]){
                    side(x,60,x,113,Qt.alpha(ink,.147))
                    side(x,110,x,113,Qt.alpha(ink,.123))
                    side(x,109.6,x,110.25,Qt.alpha(rim,.94))
                    side(x,60,x,61.3,Qt.alpha(ink,.181))
                    side(x,61.3,x,61.9,Qt.alpha(rim,.79))
                    for(const k of [.96,1.24,1.63,2.14,2.86,3.78]){
                        const p=point(x,78,k)
                        box(p[0]-1.4*k,p[1]-.9*k,2.8*k,13.8*k,k,Qt.alpha(ink,.102))
                        box(p[0]-.59*k,p[1],1.18*k,12*k,.5*k,Qt.alpha(rim,.91))
                        const a=point(x,109,k),s=x===246?-1:1
                        path([a,[a[0]+s*3.5*k,a[1]+10*k],[a[0]+s*5.5*k,a[1]+10*k]],Qt.alpha(rim,.093))
                    }
                }
                for(const k of [1,1.41,1.98,2.78,3.91]){
                    const p=point(225,60,k)
                    ring(p[0],p[1],4.6*k,1.1*k,Qt.alpha(rim,.2))
                    ring(p[0],p[1],2.45*k,.52*k,Qt.alpha(rim,.94))
                }
                c.globalAlpha=1
                c.translate(211,87);c.scale(1,.82)
                c.fillStyle=tonal(c.createRadialGradient(0,0,0,0,0,127),paper,[[0,1],[.22,1],[.5,.77],[.82,.19],[1,0]])
                c.fillRect(-220,-200,440,460)
                c.restore()
            }
            c.fillStyle=tonal(c.createLinearGradient(0,0,0,256),paper,[[0,1],[.15,.62],[.33,.17],[.5,0],[.7,.16],[.91,.72],[1,1]])
            c.fillRect(0,0,564,256)
            c.restore()
        }
    }
    Image {
        id: banner
        anchors.fill: parent; anchors.margins: 7
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: 1450
        opacity: foyer.backdrop*(Theme.day?.76:.86)
        source:foyer.printed.banner||""
    }
    Rectangle {
        anchors.fill: parent; anchors.margins: 1; radius: 17
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {position:0;color:Theme.card}
            GradientStop {position:.16;color:Qt.alpha(Theme.card,.83+.13*foyer.backdrop)}
            GradientStop {position:.42;color:Qt.alpha(Theme.card,.41+.40*foyer.backdrop)}
            GradientStop {position:.61;color:Qt.alpha(Theme.card,.59*foyer.backdrop)}
            GradientStop {position:.76;color:Qt.alpha(Theme.card,.26*foyer.backdrop)}
            GradientStop {position:.83;color:Qt.alpha(Theme.card,.20*foyer.backdrop)}
            GradientStop {position:.89;color:Qt.alpha(Theme.card,.31*foyer.backdrop)}
            GradientStop {position:.94;color:Qt.alpha(Theme.card,.76*foyer.veil)}
            GradientStop {position:.975;color:Qt.alpha(Theme.card,foyer.veil)}
        }
    }
    Rectangle {
        anchors.fill: parent; anchors.margins: 1; radius: 17
        gradient: Gradient {
            GradientStop {position:.03;color:Qt.alpha(Theme.card,foyer.veil)}
            GradientStop {position:.08;color:Qt.alpha(Theme.card,.89*foyer.veil)}
            GradientStop {position:.17;color:Qt.alpha(Theme.card,.40*foyer.backdrop)}
            GradientStop {position:.25;color:Qt.alpha(Theme.card,.08*foyer.backdrop)}
            GradientStop {position:.32;color:Qt.alpha(Theme.card,0)}
            GradientStop {position:.66;color:Qt.alpha(Theme.card,0)}
            GradientStop {position:.74;color:Qt.alpha(Theme.card,.10*foyer.backdrop)}
            GradientStop {position:.86;color:Qt.alpha(Theme.card,.50+.17*foyer.backdrop)}
            GradientStop {position:.93;color:Qt.alpha(Theme.card,.79+.17*foyer.backdrop)}
            GradientStop {position:.97;color:Theme.card}
        }
    }
    // The light of the wall falls beside a poster at the edge. Behind one in the
    // middle, with names below, it steps back.
    Rectangle {
        anchors.fill: parent; anchors.margins: 1; radius: 17
        visible: foyer.calm>0; opacity: foyer.calm*(Theme.day?.9:.84); color: Theme.card
    }
    }

    // Paper, seat art and print are expressed in the same 132 × 198 frame
    // as the artwork on the reverse. Only the stub has its own hit area.
    Item {
        id: pass
        objectName: "homeTicketBody"
        x: foyer.width-foyer.occupied+(foyer.retiring?foyer.drift(foyer.replacement):0)
        transformOrigin: Item.TopRight
        rotation: foyer.retiring?foyer.tumble(foyer.replacement)-12*foyer.ramp(0,.48,foyer.replacement):0
        y: foyer.passTop+foyer.ticketOffset
        opacity: foyer.ticketOpacity
        width: foyer.pw; height: foyer.paperH
        // Keep the flip inside the throw. The reverse side must not mirror
        // the top-right pivot or reverse the direction in screen space.
        Item {
            id: sheetLayer
            // Room for the shadow and for one row of clear pixels around it.
            readonly property int rim: 20
            readonly property real leanX: foyer.sway&&foyer.flip===1?foyer.sway.x_:0
            readonly property real leanY: foyer.sway&&foyer.flip===1?foyer.sway.y_:0
            readonly property real leanK: foyer.sway&&foyer.flip===1?foyer.sway.k:0
            readonly property bool leans: leanK>0||leanX!==0||leanY!==0
            anchors.fill: parent;anchors.margins: -rim
            layer.enabled: foyer.moving||leans
            layer.smooth: true
            scale: 1+.025*leanK
        transform: [
            Rotation {
                origin.x: sheetLayer.width/2; origin.y: sheetLayer.height/2
                axis {x:0;y:1;z:0}
                angle: -180*foyer.flip
            },
            Rotation {
                origin.x: sheetLayer.width/2; origin.y: sheetLayer.height/2
                angle: .8*Math.sin(Math.PI*foyer.peel)-.72*Math.sin(Math.PI*foyer.shift)-1.2*Math.sin(Math.PI*foyer.flip)
            },
            Rotation {
                origin.x: sheetLayer.width/2; origin.y: sheetLayer.height/2
                axis {x:1;y:0;z:0}
                angle: -7*sheetLayer.leanY
            },
            Rotation {
                origin.x: sheetLayer.width/2; origin.y: sheetLayer.height/2
                axis {x:0;y:1;z:0}
                angle: 7*sheetLayer.leanX
            }
        ]
        Item {
            anchors.fill: parent;anchors.margins: sheetLayer.rim
        Repeater {
            model: 4
            Rectangle {
                required property int index
                anchors.fill: parent; anchors.margins: -index*2
                anchors.topMargin: 4-index*2
                anchors.bottomMargin: -4-index*2
                radius: 12+index*2
                transform: Translate {x:-6*sheetLayer.leanX;y:3*sheetLayer.leanK-4*sheetLayer.leanY}
                color: Qt.alpha("#000000",Theme.day?.014:.036)
            }
        }
        Item {
            id: face
            anchors.fill: parent
            visible: foyer.flip<.5
            Canvas {
                id: sheet
                anchors.fill: parent
                property color accent: Theme.accent
                property color paper: Theme.card
                property color ivory: foyer.ivory
                property color edge: foyer.passLine
                property real unfold: Math.max(foyer.fold,1-foyer.offer)
                property real turn: foyer.peel
                onAccentChanged: requestPaint()
                onPaperChanged: requestPaint()
                onIvoryChanged: requestPaint()
                onEdgeChanged: requestPaint()
                onUnfoldChanged: requestPaint()
                onTurnChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onVisibleChanged: if(visible)requestPaint()
                onPaint: {
                    const c=getContext("2d")
                    c.reset()
                    c.save();c.scale(width/132,height/198)
                    const notch=9*(1-unfold),k=10*unfold
                    const bottom=197, edgeY=bottom-notch-k, lip=1+notch+k
                    const fill=c.createLinearGradient(0,0,80,198)
                    fill.addColorStop(0,paper);fill.addColorStop(1,ivory)
                    c.fillStyle=fill;c.strokeStyle=edge;c.lineWidth=1.55
                    c.beginPath()
                    c.moveTo(12,1);c.lineTo(120,1);c.quadraticCurveTo(131,1,131,12)
                    c.lineTo(131,edgeY);c.quadraticCurveTo(131-notch,edgeY+k,132-lip,bottom)
                    for(let j=1;j<=35;++j)c.lineTo(132-lip-(132-2*lip)*j/35,bottom-(j%2)*1.1*turn*(1-unfold))
                    c.quadraticCurveTo(1+notch,edgeY+k,1,edgeY);c.lineTo(1,12);c.quadraticCurveTo(1,1,12,1)
                    c.closePath();c.fill();c.stroke()
                    c.strokeStyle=Qt.alpha(accent,.65*(1-turn)*(1-unfold));c.lineWidth=1.5
                    c.setLineDash([4,5]);c.beginPath();c.moveTo(14,197);c.lineTo(118,197);c.stroke()
                    c.restore()
                }
            }
            Item {
                id: printFace
                width: parent.width; height: parent.height
                opacity: 1-foyer.ramp(.41,.58,foyer.stage)
                visible: opacity>0
                y: -foyer.ramp(.25,.52,foyer.stage)*height*.12
                // Keep the selected destination on the pass through the tear,
                // even when the successful connection clears the draft.
                property var printed: ({})
                Binding on printed {
                    when: !foyer.retiring && (foyer.issuing || (!foyer.inside && !foyer.pending))
                    value: ({ kind: foyer.ticketKind, glyph: foyer.ticketIcon,
                              name: foyer.ticketName, detail: foyer.ticketDetail })
                    restoreMode: Binding.RestoreNone
                }
                Canvas {
                    anchors.fill: parent
                    property color accent: Theme.accent
                    onAccentChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onVisibleChanged: if(visible)requestPaint()
                    onPaint: {
                        const c=getContext("2d")
                        c.reset()
                        c.save();c.scale(width/132,height/198)
                        c.fillStyle=Qt.alpha(accent,.28)
                        c.fillRect(17,47,98,1.4)
                        c.fillStyle=Qt.alpha(accent,.62)
                        let x=18
                        const bars=[1,2,1,3,2,1,1,4,1,1,3,1,2,2,1,4,1,3,1,1,4,2,1,2,1,2]
                        for(let i=0;i<bars.length;++i){c.fillRect(x,162,bars[i],16);x+=bars[i]+(i%4?1.55:2.75)}
                        c.restore()
                    }
                }
                component TicketLine: Txt {
                    width: parent.width-12
                    anchors.horizontalCenter: parent.horizontalCenter
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 1
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 11
                }
                TicketLine {
                    objectName: "homeTicketKind"
                    y: Math.round(parent.height*.145-height/2)
                    text: printFace.printed.kind || ""
                    font.pixelSize: Math.max(11,Math.round(foyer.pw*.10))
                    font.letterSpacing: foyer.pw<105 ? .3 : 1.2
                    font.bold: true; color: Theme.accent
                }
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round(parent.height*.39-height/2)
                    size: Math.round(foyer.pw*.26)
                    name: Theme.bundledGlyph(printFace.printed.glyph) || "film"
                    tint: Theme.accent
                }
                TicketLine {
                    objectName: "homeTicketName"
                    y: Math.round(parent.height*.585-height/2)
                    text: printFace.printed.name || ""
                    font.pixelSize: Math.max(13,Math.round(foyer.pw*.137))
                    minimumPixelSize: 13
                    font.bold: true
                }
                TicketLine {
                    objectName: "homeTicketDetail"
                    y: Math.round(parent.height*.705-height/2)
                    text: printFace.printed.detail || ""
                    font.pixelSize: Math.max(11,Math.round(foyer.pw*.103))
                    color: Theme.dim
                }
            }
            Item {
                anchors.fill: parent; clip: true
                opacity: foyer.ramp(.41,.58,foyer.stage)
                visible: opacity>0
                Canvas {
                    anchors.fill: parent
                    property color accent: Theme.accent
                    onAccentChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onVisibleChanged: if(visible)requestPaint()
                    onPaint: {
                        const c=getContext("2d")
                        c.reset();c.save();c.scale(width/132,height/198)
                        c.strokeStyle=accent;c.fillStyle=Qt.alpha(accent,.04)
                        c.beginPath();c.moveTo(12,166);c.lineTo(29,39);c.lineTo(103,39);c.lineTo(120,166);c.fill()
                        c.lineWidth=2.2
                        c.beginPath();c.moveTo(28,41);c.quadraticCurveTo(66,35,104,41)
                        c.lineTo(104,83);c.quadraticCurveTo(66,77,28,83);c.closePath();c.stroke()
                        c.strokeStyle=Qt.alpha(accent,.36);c.lineWidth=1.7
                        c.beginPath();c.moveTo(28,89);c.quadraticCurveTo(66,83,104,89);c.stroke()
                        c.fillStyle=Qt.alpha(accent,.75)
                        c.beginPath();c.moveTo(61,51);c.lineTo(76,59);c.lineTo(61,68);c.fill()
                        c.restore()
                    }
                }
                Txt {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height*.595-height/2
                    font.pixelSize: Math.max(13,Math.round(foyer.pw*.122));font.bold: true
                    text: "暂无排片"
                }
                Repeater {
                    model: 4
                    Row {
                        id: seatRow
                        required property int index
                        property real reveal: foyer.ramp(.66+index*.064,.804+index*.064,foyer.stage)
                        // Inset the outer seats even at the start of the reveal.
                        property real stride: [13.2,14,16,19][index]*foyer.pw/132
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: (140+index*12.25+5*(1-reveal))*foyer.pw/132
                        opacity: [.17,.25,.39,.55][index]*reveal
                        spacing: stride*.2
                        Repeater {
                            model: [7,8,7,6][seatRow.index]
                            Rectangle {
                                width: seatRow.stride*.8; height: seatRow.stride*.6
                                radius: width*.21;color:Theme.brand
                            }
                        }
                    }
                }
            }
        }
        Item {
            anchors.fill: parent
            visible: foyer.flip>=.5
            clip: true
            transform: Scale {origin.x: pass.width/2;xScale:-1}
            Rectangle {anchors.fill:parent;color:foyer.ivory;radius:7}
            Item {
                // Crop under the rim, without scaling the print down to fit it.
                anchors.fill:parent;anchors.margins:2;clip:true
                Cover {
                    anchors.fill:parent;anchors.margins:-2
                    poster:foyer.printed.poster||"";still:foyer.printed.banner||"";title:foyer.printed.title||""
                    source:foyer.printed.web?foyer.printed.label||"":""
                }
            }
            PrintShine {visible:!!foyer.sway&&sheetLayer.leanK>0;sway:foyer.sway??({k:0,x_:0,y_:0})}
            Rectangle {
                width: parent.width; height:parent.height*1.3;y:-parent.height*.15
                x: parent.width*(1.5-2.85*foyer.flip)
                rotation: 18; opacity: Math.sin(Math.PI*foyer.flip)
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop {position:.18;color:"#00ffffff"}
                    GradientStop {position:.45;color:"#7fffffff"}
                    GradientStop {position:.65;color:"#00ffffff"}
                }
            }
            // A rounded mat covers all four image corners on the software
            // renderer as well as the GPU, without a shader or image readback.
            Rectangle {
                anchors.fill:parent;radius:7;color:"transparent";antialiasing:true
                border.width:2;border.color:foyer.ivory
            }
            Rectangle {
                anchors.fill:parent;radius:7;color:"transparent";antialiasing:true
                border.color:foyer.passLine
            }
        }
        }
        }
    }
    readonly property bool moving: motion&&(replacing||admit.running)
    readonly property bool settled: !replacing&&!admit.running
    Btn {
        id: stub
        objectName: "homeTicketJoin"
        implicitWidth: foyer.pw
        x: (foyer.stubAlone?foyer.width-foyer.occupied:pass.x)+foyer.drift(foyer.tearFall)
        y: foyer.stubTop+3.2*Math.sin(Math.PI*foyer.tearPeel)
             +Math.max(foyer.drop(foyer.stubTop,foyer.tearFall),foyer.tearFall*foyer.tearFall*122*width/132)
             +(foyer.stubAlone?0:foyer.ticketOffset)
        width: foyer.pw; height: foyer.stubH
        // Three clear pixels around the drawing: its turning edge is blended
        // by the picture itself. The button keeps its size.
        leftInset: -3; rightInset: -3; topInset: -3; bottomInset: -3
        transformOrigin: Item.TopRight
        rotation: -12*foyer.tearPeel+foyer.tumble(foyer.tearFall)
        opacity: foyer.stubAlone?1-foyer.ramp(.52,.695,foyer.tear):
            foyer.retiring?0:foyer.offer*foyer.ticketOpacity*(1-foyer.ramp(.52,.695,foyer.stage))
        visible: opacity>0
        enabled: !foyer.inside&&foyer.offer===1&&foyer.available&&!foyer.replacing&&foyer.stage<.01
        Accessible.description: [foyer.ticketKind,foyer.ticketName,foyer.ticketDetail].filter(Boolean).join(" · ")
        kind: "primary";text: foyer.ticketAction
        pixels: width<100&&text.length>4?11:width<100?13:14
        onClicked: foyer.joinRequested()
        background: Canvas {
            property color tint: stub.down?Theme.colors.pressed:stub.hovered?Theme.bright:Theme.brand
            property color border: stub.visualFocus?Theme.ink:tint
            onTintChanged: requestPaint()
            onBorderChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onVisibleChanged: if(visible)requestPaint()
            onPaint: {
                const c=getContext("2d")
                c.reset();c.save();c.translate(3,3);c.scale((width-6)/132,(height-6)/43)
                c.fillStyle=tint;c.strokeStyle=border;c.lineWidth=stub.visualFocus?3:1
                c.beginPath();c.moveTo(10,1);c.lineTo(122,1);c.quadraticCurveTo(122,8,131,9)
                c.lineTo(131,32);c.quadraticCurveTo(131,42,120,42);c.lineTo(12,42)
                c.quadraticCurveTo(1,42,1,32);c.lineTo(1,9);c.quadraticCurveTo(10,8,10,1)
                c.closePath();c.fill();c.stroke();c.restore()
            }
        }
        contentItem: Item {
            layer.enabled: foyer.moving||foyer.stubAlone
            layer.smooth: true
            Row {
                anchors.centerIn:parent;spacing:4
                Txt {text:stub.text;color:stub.ink;font.pixelSize:stub.pixels;font.bold:true}
                Icon {visible:!foyer.pending&&stub.text.length<=4;anchors.verticalCenter:parent.verticalCenter;name:"right";size:14;tint:stub.ink}
            }
        }
    }
}
