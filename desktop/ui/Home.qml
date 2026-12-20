import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// Home page: voice channel card first, then the room card and
// quick actions, then the running modules.
Flickable {
    id:home
    required property var shell
    property real patternPhase:0
    Timer {
        objectName:"patternClock";interval:50;repeat:true
        running:home.visible&&home.Window.active&&!Theme.still&&!home.shell.settingsShown
                &&home.contentY<cards.y+cards.height+26&&home.contentY+home.height>cards.y+26
        onTriggered:home.patternPhase=(home.patternPhase+1/120)%1
    }
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    readonly property var here:talk.online?talk.all.filter(u=>u.channel===talk.channel):[]
    readonly property int columns:width>=1040?3:width>=660?2:1
    // 继续观看 comes from the library module's diary when it is installed.
    readonly property var diary:shell.hasLibrary&&desk.workspace&&desk.workspace.diary?desk.workspace.diary:null
    readonly property var recent:{diary?diary.revision:0;return diary&&visible?diary.recent(8):[]}
    function clock(value){
        const sec=Math.max(0,Math.floor(value||0))
        return [Math.floor(sec/3600),Math.floor(sec/60)%60,sec%60].map(n=>("0"+n).slice(-2)).join(":")
    }
    function greeting(){
        const h=new Date().getHours()
        return h<5?"夜深了":h<11?"早上好":h<13?"中午好":h<18?"下午好":"晚上好"
    }
    contentHeight:page.height+56;clip:true
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:Scroll {}

    component Card:Rectangle {
        radius:18;color:Theme.card;border.color:Theme.line
        Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredHeight:Math.max(236,implicitHeight)
        Layout.minimumWidth:0
    }
    component Caption:Txt {font.pixelSize:Theme.textCaption;color:Theme.dim}

    ColumnLayout {
        id:page;x:24;y:26;width:home.width-48;spacing:20

        ColumnLayout {
            spacing:4
            Txt {objectName:"homeGreeting";text:home.greeting();font.pixelSize:28;font.bold:true}
            Txt {
                color:Theme.dim
                text:home.talk.online&&home.room.online?"语音和观影房间都已连接"
                    :home.talk.online?"语音已连接 · "+home.here.length+" 人在 "+(home.talk.room||"当前频道")
                    :home.room.online?"观影房间已连接 · "+home.room.members.length+" 人"
                    :"还没有连接"
            }
        }

        // First run: the four things that make CineSync useful, each with its own step.
        // Hidden once all are done, or when the user closes it.
        Card {
            id:setupCard;objectName:"homeSetup"
            readonly property var steps:[
                {key:"voice",icon:"talk",label:"添加语音服务器",done:!home.shell.hasVoice||voice.profiles.length>0||home.talk.online,run:()=>desk.shellOptions("addServer")},
                {key:"library",icon:"library",label:"添加影视库目录",done:!home.shell.hasLibrary||(desk.workspace?.hasDirectories??((desk.workspace?.movies?.length||0)>0)),run:()=>home.shell.openPage(0)},
                {key:"player",icon:"play",label:"设置 PotPlayer",done:Qt.platform.os!=="windows"||desk.playerInstalled(),run:()=>Qt.callLater(desk.action,"player",0)},
                {key:"browser",icon:"browser",label:"连接浏览器扩展",done:!home.shell.hasSync||webPlayer.linked||!!webPlayer.extensionVersion,run:()=>home.shell.preferences(13)}]
            readonly property int remaining:steps.filter(s=>!s.done).length
            property bool closed:false
            visible:remaining>0&&!closed&&!desk.setting("homeSetupHidden")
            Layout.fillWidth:true;Layout.preferredHeight:setupColumn.implicitHeight+36
            ColumnLayout {
                id:setupColumn;x:20;y:18;width:parent.width-40;spacing:10
                RowLayout {
                    Layout.fillWidth:true
                    Txt {text:"开始使用";font.pixelSize:Theme.textTitle;font.bold:true}
                    Txt {text:(4-setupCard.remaining)+" / 4";color:Theme.dim;font.pixelSize:Theme.textSmall;Layout.fillWidth:true}
                    Btn {symbol:"close";size:14;tip:"不再显示";onClicked:{desk.preference("homeSetupHidden",true);setupCard.closed=true}}
                }
                Repeater {
                    model:setupCard.steps
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth:true;spacing:12
                        Rectangle {
                            width:22;height:22;radius:11
                            color:modelData.done?Theme.greenSoft:"transparent";border.width:modelData.done?0:1.5;border.color:Theme.edge
                            Icon {anchors.centerIn:parent;visible:modelData.done;name:"check";size:13;tint:Theme.green}
                        }
                        Icon {name:modelData.icon;size:18;tint:modelData.done?Theme.dim:Theme.ink}
                        Txt {text:modelData.label;Layout.fillWidth:true;color:modelData.done?Theme.dim:Theme.ink;font.strikeout:false}
                        Btn {visible:!modelData.done;kind:"normal";text:"去设置";pixels:Theme.textSmall;implicitHeight:Theme.controlSmall;onClicked:modelData.run()}
                    }
                }
            }
        }

        GridLayout {
            id:cards
            columns:home.columns;columnSpacing:16;rowSpacing:16;Layout.fillWidth:true

            component Pattern:Canvas {
                required property int kind
                readonly property bool lit:kind===1&&home.room.online
                readonly property bool light:Theme.day&&!lit
                readonly property color primary:lit?"#bce7ff":Theme.accent
                readonly property color secondary:light?"#067e88":"#55e0ce"
                readonly property real phase:home.patternPhase
                readonly property bool busy:kind===0?!!home.here.length:lit
                anchors.fill:parent;enabled:false
                opacity:busy?.24:light?.73:.91
                onPrimaryChanged:requestPaint()
                onLightChanged:requestPaint()
                onPhaseChanged:if(visible)requestPaint()
                onVisibleChanged:if(visible)requestPaint()
                onWidthChanged:requestPaint()
                onHeightChanged:requestPaint()
                onPaint:{
                    const c=getContext("2d"),w=width,h=height,a=phase*2*Math.PI
                    if(w<10||h<10)return
                    c.reset()
                    c.beginPath();c.roundedRect(1,1,w-2,h-2,17,17);c.clip()
                    c.lineCap="round"
                    const y=Math.round(h*.536)
                    const size=Math.min(1.3,w/280,h/236)
                    const ink=primary,mint=secondary
                    function circle(x,y,r,col,alpha){
                        c.globalAlpha=alpha;c.fillStyle=col
                        c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.fill()
                    }
                    function glow(x,y,r,col,alpha){
                        const g=c.createRadialGradient(x,y,0,x,y,r)
                        g.addColorStop(0,col);g.addColorStop(1,"transparent")
                        c.globalAlpha=alpha;c.fillStyle=g;c.fillRect(x-r,y-r,r*2,r*2)
                    }
                    function stroke(col,width,alpha){
                        c.strokeStyle=col;c.lineWidth=width;c.globalAlpha=alpha;c.stroke()
                    }
                    const mix=c.createLinearGradient(0,0,w,0)
                    mix.addColorStop(0,ink);mix.addColorStop(.64,mint);mix.addColorStop(1,ink)
                    if(kind===0){
                        // Phase-shifted sound waves taper out before the edges.
                        glow(w*(.56+.15*Math.sin(a)),y,116,mint,.12)
                        for(let k=0;k<13;k++){
                            c.beginPath()
                            for(let i=0;i<=106;i++){
                                const t=i/106,envelope=Math.sin(t*Math.PI)
                                const f=Math.sin(12*t+a+.19*k)*.68+Math.sin(21*t-2*a+.09*k)*.32
                                const yy=y+size*(envelope*f*37+(k-6)*1.3)
                                if(!i)c.moveTo(0,yy);else c.lineTo(t*w,yy)
                            }
                            stroke(mix,k%6?1:1.65,k%6?.28:.85)
                        }
                    }else if(kind===1){
                        // A curved silver screen with a travelling reflection.
                        c.translate(w*.55,y);c.scale(size,size)
                        glow(19*Math.sin(a),-11,78,ink,.22)
                        c.beginPath();c.moveTo(-71,-27);c.quadraticCurveTo(0,-41,71,-27)
                        c.lineTo(71,9);c.quadraticCurveTo(0,0,-71,9);c.closePath()
                        const sheen=c.createLinearGradient(-71,0,71,0)
                        sheen.addColorStop(0,ink);sheen.addColorStop(.51+.39*Math.sin(a),mint);sheen.addColorStop(1,ink)
                        c.fillStyle=sheen;c.globalAlpha=.23;c.fill();stroke(sheen,1.25,.86)
                        c.beginPath();c.moveTo(-5,-23);c.lineTo(8,-14);c.lineTo(-5,-5);c.closePath()
                        c.fillStyle=mint;c.globalAlpha=.9;c.fill()
                        for(let row=0;row<3;row++)for(let j=0;j<8+row;j++){
                            const x=(j-3.5-row/2)*17
                            c.fillStyle=ink;c.globalAlpha=.35+.18*Math.cos(.036*x-a+row*.48)
                            c.beginPath();c.roundedRect(x-7,11+row*10+x*x/1090,14,7,3,3);c.fill()
                        }
                    }else{
                        // Quick actions: accelerating lights along the header, clear of the buttons.
                        const span=Math.min(202,w-102)
                        if(span<82)return
                        c.translate(w-span-12,23)
                        c.scale(span/200,.77*Math.min(1,span/169))
                        c.lineJoin="round"
                        function lane(t,j){
                            return 4.6-8*t+Math.sin(t*6.5-.58-.26*Math.cos(a))*5.6
                                  +j*(1.1+1.65*Math.sin(t*Math.PI)+.78*Math.sin(t*6.28+a))
                                  +1.6*Math.sin(8.4*t+a+j*.25)
                        }
                        function segment(start,end,j,col,weight,alpha){
                            const count=Math.ceil((end-start)*65)
                            if(count<1)return
                            c.beginPath()
                            c.moveTo(start*200,lane(start,j))
                            for(let n=1;n<=count;n++){
                                const t=start+(end-start)*n/count
                                c.lineTo(t*200,lane(t,j))
                            }
                            stroke(col,weight,alpha)
                        }
                        const gradient=c.createLinearGradient(0,0,200,0)
                        const clearInk=Qt.rgba(ink.r,ink.g,ink.b,0)
                        gradient.addColorStop(0,clearInk)
                        gradient.addColorStop(.32,Qt.rgba(ink.r,ink.g,ink.b,.74))
                        gradient.addColorStop(.81,mint)
                        gradient.addColorStop(1,Qt.rgba(mint.r,mint.g,mint.b,0))
                        glow(142+14*Math.cos(a),-1,52,ink,.13)
                        for(let j=-3;j<=3;j++){
                            segment(0,1,j,gradient,j===0?1.35:1,j===0?.54:.31)
                        }
                        for(let j=0;j<3;j++){
                            const t=(2*phase+.215*j+.08)%1
                            const x=.27*t+.73*t*t,track=2*j-2
                            const opacity=Math.pow(Math.sin(t*Math.PI),.67)
                            const start=Math.max(0,x-.36),finish=lane(x,track)
                            const trail=c.createLinearGradient(200*start,0,Math.max(.1,x*200),0)
                            trail.addColorStop(0,clearInk);trail.addColorStop(.64,ink);trail.addColorStop(1,mint)
                            segment(start,x,track,trail,j===1?1.7:1.25,opacity*.94)
                            glow(x*200,finish,j===1?15:10,j===1?mint:ink,.39*opacity)
                            circle(x*200,finish,j===1?2.1:1.54,mint,.96*opacity)
                        }
                    }
                }
            }
            // Voice channel card.
            Card {
                Pattern {kind:0}
                id:voiceCard;objectName:"homeVoiceCard";visible:home.shell.hasVoice
                Layout.columnSpan:home.columns===3?1:home.columns;Layout.preferredWidth:3
                implicitHeight:voiceBody.implicitHeight+40
                gradient:Gradient {
                    orientation:Gradient.Horizontal
                    GradientStop {position:0;color:Theme.card}
                    GradientStop {position:1;color:Qt.tint(Theme.card,Qt.rgba(Theme.brand.r,Theme.brand.g,Theme.brand.b,.16))}
                }
                ColumnLayout {
                    id:voiceBody;x:20;y:20;width:parent.width-40;height:parent.height-40;spacing:12
                    RowLayout {
                        Layout.fillWidth:true
                        Caption {text:home.talk.online?"语音频道 · 已连接":home.talk.busy?"语音频道 · 正在连接…":"语音频道";Layout.fillWidth:true}
                        Caption {visible:home.talk.online;color:Theme.green;text:(home.talk.udp?"UDP":"TCP")+" · "+Math.max(0,home.talk.rtt||0)+" ms"}
                    }
                    Txt {
                        Layout.fillWidth:true;elide:Text.ElideRight;font.pixelSize:24;font.bold:true
                        text:home.talk.online?(home.talk.title||home.talk.host)+" / "+(home.talk.room||""):"未连接语音服务器"
                    }
                    Flow {
                        visible:home.here.length>0;Layout.fillWidth:true;spacing:16
                        // Keyed rows: speaking changes update avatars in place instead of rebuilding them.
                        Repeater {
                            id:hereRow
                            model:StableRows {entries:home.here.slice(0,12).map(u=>Object.assign({key:String(u.id)},u));keyField:"key"}
                            Column {
                                required property string rowKey
                                readonly property var modelData:hereRow.model.byKey[rowKey]||({})
                                width:56;spacing:6
                                Rectangle {
                                    width:50;height:50;radius:25;anchors.horizontalCenter:parent.horizontalCenter
                                    color:modelData.id===home.talk.session?Theme.deep:["#396a68","#695386","#466089","#665986"][Number(modelData.id||0)%4]
                                    border.width:modelData.talking?3:0;border.color:Theme.green
                                    Txt {anchors.centerIn:parent;text:(modelData.name||"").slice(0,1);color:"#eef2f6";font.pixelSize:Theme.textTitle}
                                    Image {
                                        anchors.fill:parent;anchors.margins:parent.border.width;visible:!!modelData.avatar
                                        source:modelData.avatar?"data:image/jpeg;base64,"+modelData.avatar:""
                                        fillMode:Image.PreserveAspectCrop;sourceSize.width:100;sourceSize.height:100
                                    }
                                }
                                Txt {
                                    width:parent.width;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
                                    text:modelData.name||"";font.pixelSize:Theme.textCaption
                                    color:modelData.talking?Theme.green:Theme.ink
                                }
                            }
                        }
                    }
                    Item {Layout.fillHeight:true}
                    Flow {
                        Layout.fillWidth:true;spacing:8
                        Btn {
                            objectName:"homeOpenVoice";visible:home.talk.online||home.talk.busy
                            kind:"primary";text:"打开语音聊天";implicitHeight:Theme.controlLarge
                            onClicked:home.shell.openPage(3)
                        }
                        Btn {
                            objectName:"homeSyncHere";visible:home.talk.online&&!home.room.online&&home.shell.hasSync
                            kind:"outline";fill:"transparent";text:"在当前频道同步";implicitHeight:Theme.controlLarge
                            onClicked:home.shell.connection(true)
                        }
                        Btn {
                            visible:home.talk.online&&home.room.online
                            kind:"normal";text:"回到同步观影";implicitHeight:Theme.controlLarge
                            onClicked:home.shell.openPage(2)
                        }
                        Repeater {
                            model:!home.talk.online&&!home.talk.busy?voice.profiles.slice(0,2):[]
                            Btn {
                                required property var modelData
                                required property int index
                                kind:index===0?"primary":"normal";implicitHeight:Theme.controlLarge
                                text:"连接 "+modelData.title
                                onClicked:voice.server("join",modelData.id)
                            }
                        }
                        Btn {
                            visible:!home.talk.online&&!home.talk.busy&&!voice.profiles.length
                            kind:"primary";text:"添加语音服务器";implicitHeight:Theme.controlLarge
                            onClicked:desk.shellOptions("addServer")
                        }
                    }
                }
            }

            // Room card: art background while a room is running.
            Card {
                Pattern {kind:1}
                id:roomCard;objectName:"homeRoomCard";visible:home.shell.hasSync
                Layout.preferredWidth:2
                implicitHeight:roomBody.implicitHeight+40
                border.width:home.room.online?0:1
                gradient:Gradient {
                    GradientStop {position:0;color:home.room.online?Qt.darker(Theme.brand,1.6):Theme.card}
                    GradientStop {position:1;color:home.room.online?"#1a1430":Theme.card}
                }
                readonly property var time:home.room.online?screening.timeline:({})
                ColumnLayout {
                    id:roomBody;x:20;y:20;width:parent.width-40;height:parent.height-40;spacing:6
                    Caption {
                        color:home.room.online?Qt.rgba(1,1,1,.85):Theme.dim
                        text:home.room.online?"进行中的房间 · "+(home.room.route||""):"同步观影"
                    }
                    Txt {
                        Layout.fillWidth:true;elide:Text.ElideRight;font.bold:true
                        font.pixelSize:home.room.online?22:20;color:home.room.online?"#ffffff":Theme.ink
                        text:home.room.online?(home.room.demo?"周末放映室":"观影房间")
                            :home.room.connecting?"正在连接…":"没有进行中的房间"
                    }
                    Txt {
                        visible:home.room.online;Layout.fillWidth:true;elide:Text.ElideRight;color:Qt.rgba(1,1,1,.92)
                        text:home.room.film?(roomCard.time.playing?"正在放映":"已暂停")+"《"+home.room.film+(home.room.ep?" "+home.room.ep:"")+"》":"还没有选片"
                    }
                    Txt {
                        visible:home.room.online&&(roomCard.time.duration||0)>0
                        font.pixelSize:Theme.textSmall;color:Qt.rgba(1,1,1,.85)
                        text:home.clock(roomCard.time.position)+" / "+home.clock(roomCard.time.duration)
                    }
                    Rectangle {
                        visible:home.room.online;Layout.topMargin:4
                        implicitWidth:where.implicitWidth+16;implicitHeight:where.implicitHeight+4;radius:6;color:Qt.rgba(.03,.04,.06,.55)
                        Txt {
                            id:where;anchors.centerIn:parent;font.pixelSize:Theme.textCaption;color:"#ffffff"
                            text:webPlayer.selected?"浏览器":(Qt.platform.os==="osx"?"本地播放":"PotPlayer")
                        }
                    }
                    Item {Layout.fillHeight:true}
                    Flow {
                        Layout.fillWidth:true;spacing:8
                        Btn {
                            visible:home.room.online;text:"回到房间";implicitHeight:38
                            fill:"#ffffff";ink:"#11151d";onClicked:home.shell.openPage(2)
                        }
                        Btn {
                            visible:home.room.online;text:"房间与连接";implicitHeight:38
                            fill:Qt.rgba(1,1,1,.16);ink:"#ffffff";onClicked:home.shell.connection()
                        }
                        Btn {
                            objectName:"homeCreateRoom";visible:!home.room.online
                            kind:"primary";text:"创建或加入房间";implicitHeight:Theme.controlLarge
                            onClicked:home.shell.connection()
                        }
                    }
                }
            }

            // Quick actions.
            Card {
                Layout.preferredWidth:2
                Layout.preferredHeight:Math.max(home.columns>1?236:0,implicitHeight)
                Pattern {kind:2}
                implicitHeight:quick.implicitHeight+32
                ColumnLayout {
                    id:quick;x:16;y:16;width:parent.width-32;spacing:6
                    Caption {text:"快速开始";Layout.leftMargin:4;Layout.bottomMargin:4}
                    Repeater {
                        model:[
                            {label:"添加语音服务器",icon:"plus",on:home.shell.hasVoice,run:()=>desk.shellOptions("addServer")},
                            {label:"从 Mumble 导入…",icon:"copy",on:home.shell.hasVoice&&Qt.platform.os==="windows",run:()=>voice.importMumble()},
                            {label:home.room.online?"房间与连接":"创建或加入房间",icon:"film",on:home.shell.hasSync,run:()=>home.shell.connection()},
                            {label:"打开影视库",icon:"library",on:home.shell.hasLibrary,run:()=>home.shell.openPage(0)}
                        ].filter(q=>q.on)
                        Btn {
                            required property var modelData
                            Layout.fillWidth:true;implicitHeight:44;alignLeft:true
                            kind:"normal";symbol:modelData.icon;text:modelData.label
                            onClicked:modelData.run()
                        }
                    }
                }
            }
        }

        // Continue watching.
        ColumnLayout {
            objectName:"homeRecent";visible:home.recent.length>0
            Layout.fillWidth:true;spacing:12
            RowLayout {
                spacing:12
                Txt {text:"继续观看";font.pixelSize:Theme.textTitle;font.bold:true}
                Txt {text:"打开影视库";color:Theme.accent;font.pixelSize:Theme.textSmall
                    MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:home.shell.openPage(0)}}
            }
            GridLayout {
                id:recentGrid
                Layout.fillWidth:true;columnSpacing:14;rowSpacing:14
                columns:Math.max(2,Math.floor((page.width+14)/(200+14)))
                readonly property real tileWidth:(page.width-columnSpacing*(columns-1))/columns
                Repeater {
                    model:home.recent.slice(0,Math.max(1,recentGrid.columns)*(home.columns>1?1:2))
                    ColumnLayout {
                        id:tile
                        required property var modelData
                        Layout.preferredWidth:recentGrid.tileWidth;Layout.maximumWidth:recentGrid.tileWidth;spacing:6
                        Accessible.role:Accessible.Button;Accessible.name:modelData.title+" "+modelData.note
                        Rectangle {
                            Layout.fillWidth:true;Layout.preferredHeight:width*10/16;radius:12;clip:true
                            color:Qt.hsla((modelData.title.charCodeAt(0)%360)/360,.35,Theme.day?.78:.24,1)
                            Image {
                                anchors.fill:parent;fillMode:Image.PreserveAspectCrop;asynchronous:true
                                source:modelData.banner||modelData.poster||"";visible:status===Image.Ready
                            }
                            Rectangle {anchors.fill:parent;gradient:Gradient {
                                GradientStop {position:.45;color:"transparent"}
                                GradientStop {position:1;color:Qt.rgba(0,0,0,.62)}}}
                            Txt {x:10;width:parent.width-20;anchors.bottom:parent.bottom;anchors.bottomMargin:8
                                text:tile.modelData.title;color:"#ffffff";font.pixelSize:Theme.textTitle;font.bold:true;elide:Text.ElideRight}
                            Rectangle {anchors.fill:parent;radius:12;color:"transparent";border.color:hit.containsMouse?Theme.accent:"transparent";border.width:2}
                            MouseArea {
                                id:hit;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor
                                onClicked:desk.workspace.action(tile.modelData.resume?"resume":"play",tile.modelData.ident)
                            }
                        }
                        Rectangle {
                            Layout.fillWidth:true;implicitHeight:4;radius:2;color:Theme.btn
                            Rectangle {width:parent.width*(tile.modelData.progress||0);height:4;radius:2;color:Theme.accent}
                        }
                        Txt {Layout.fillWidth:true;text:tile.modelData.note;color:Theme.dim;font.pixelSize:Theme.textCaption;elide:Text.ElideRight}
                    }
                }
            }
        }

        // Modules and extensions.
        Flow {
            objectName:"homeModules";Layout.fillWidth:true;spacing:8
            visible:modules.count>0
            Caption {text:"模组与扩展";height:30;verticalAlignment:Text.AlignVCenter;font.pixelSize:Theme.textSmall}
            Repeater {
                id:modules
                model:(home.shell.hasLibrary?[{page:0,label:desk.workspace?.label||"影视库",running:true}]:[])
                    .concat(home.shell.providers.map(p=>({page:p.page,label:p.plugin?.label||p.label||p.id,running:!!p.plugin?.panel})))
                Btn {
                    required property var modelData
                    kind:"normal";implicitHeight:30;pixels:Theme.textSmall
                    text:"      "+modelData.label+(modelData.running?" 运行中":" 未启动")
                    onClicked:home.shell.openPage(modelData.page)
                    Rectangle {
                        x:12;anchors.verticalCenter:parent.verticalCenter;width:8;height:8;radius:4
                        color:modelData.running?Theme.green:Theme.dim
                    }
                }
            }
        }
    }
}
