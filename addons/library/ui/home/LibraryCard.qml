import QtQuick
import QtQuick.Controls.Basic
import "qrc:/ui"
FocusScope {
    id:box
    objectName:"libraryModuleCard"
    readonly property var rows:provider?.homeRows??[]
    required property var provider
    required property bool awake
    required property bool simple
    readonly property var room:screening.info
    signal open()
    readonly property var works:{
        let m=new Map()
        for(let r of rows){
            let k=r.groupId||String(r.ident)
            if(!m.has(k))m.set(k,{title:r.homeTitle||r.displayTitle||r.work||r.title,id:k,items:[]})
            const localName=r.homeTitle||r.displayTitle
            if(/[\u3400-\u9fff]/.test(localName||"")&&!/[\u3400-\u9fff]/.test(m.get(k).title||""))m.get(k).title=localName
            if(r.web&&r.parts?.length){for(let p of r.parts)m.get(k).items.push(Object.assign({},r,{ep:p.episode,url:p.url}))}
            else m.get(k).items.push(r)
        }
        return Array.from(m.values())
    }
    property string key:""
    property string choice:""
    readonly property bool staleChoice:!!work&&!!choice&&selected<0
    function identity(f){return String(f.ident)+"/"+(f.url||f.sample||"")}
    readonly property int selected:choice&&work?work.items.findIndex(f=>identity(f)===choice):0
    readonly property int index:Math.max(0,works.findIndex(w=>w.id===key))
    readonly property var work:works[index]
    readonly property var file:work?.items[selected]
    property real shift:0
    function step(n){
        if(works.length<2)return
        key=works[(index+n+works.length)%works.length].id;choice=""
        if(awake){slide.from=n>0?1:-1;slide.restart();glint.restart();reveal.restart()}
        cycle.elapsed=0
    }
    onWorksChanged:{
        if(!works.length){key="";choice="";return}
        if(!works.some(w=>w.id===key)){choice="";key=works[simple?0:Math.floor(Math.random()*works.length)].id}
        // Keep a removed selection invalid until a new episode is picked.
    }
    onVisibleChanged:if(visible&&!simple&&!Theme.still&&works.length>1)step(1+Math.floor(Math.random()*(works.length-1)))
    readonly property bool compact: width<=295
    readonly property int inset: compact?14:19
    readonly property bool episodic: staleChoice||!!file&&(work.items.length>1||!!file.ep)
    readonly property string episodeLabel:{
        if(staleChoice)return "请重新选集"
        const code=file?.ep||""
        const match=/^S(\d+)E(\d+)$/i.exec(code)
        if(!match||+match[2]===0)return code
        return (+match[1]>1?"第 "+Number(match[1])+" 季 ":"")+"第 "+Number(match[2])+" 集"
    }
    function ease(n){let v=Math.max(0,Math.min(1,n));return v*v*(3-2*v)}
    property real shine:1
    NumberAnimation {id:slide;target:box;property:"shift";to:0;duration:416;easing.type:Easing.OutCubic}
    SequentialAnimation {
        id:glint
        PropertyAction {target:box;property:"shine";value:0}
        PauseAnimation {duration:105}
        NumberAnimation {target:box;property:"shine";from:0;to:1;duration:840}
    }
    onAwakeChanged:if(!awake){
        slide.stop();glint.stop();reveal.stop()
        shift=0;shine=1;details.opacity=1;liftTitle.y=0
    }
    HoverHandler{id:hover}
    Timer {
        id:cycle;property int elapsed:0;interval:1000;repeat:true
        running:box.awake&&!box.staleChoice&&!hover.hovered&&!episodes.visible&&!box.activeFocus&&box.works.length>1
        onRunningChanged:elapsed=0
        onTriggered:if(++elapsed>=8)box.step(1)
    }

    // Only project the forward stack and the cover crossing the right edge.
    // No off-screen artwork is needed, even for a large catalogue.
    Item {
        id:stack
        anchors.fill:parent
        visible:!box.simple
        readonly property int bw:Math.round(Math.min(height*.485,width*.354))
        readonly property int bh:Math.round(bw*1.49)
        readonly property real gap:Math.min(42,width*.108)
        readonly property real rightGutter:Math.min(26,Math.max(11.5,width*.04))
        Rectangle {
            anchors.fill:parent;radius:16
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop{position:.17;color:"transparent"}
                GradientStop{position:1;color:Theme.day?"#1a3594a9":"#26317894"}
            }
        }
        Repeater {
            model:box.simple||!box.works.length?0:Math.min(7,box.works.length+1)
            Item {
                id:pack
                required property int index
                readonly property int count:Math.max(1,box.works.length)
                readonly property int slot:(box.index+index-1+count)%count
                readonly property var item:box.works[slot]
                readonly property real depth:index-1+box.shift
                readonly property real back:Math.max(0,depth)
                readonly property real front:Math.max(0,-depth)
                readonly property real beyond:Math.max(0,back-2)
                readonly property real retreat:stack.gap*(Math.min(back,2)+beyond*(.9-.055*beyond))
                readonly property real slideAway:.36*front+.64*box.ease(front)
                readonly property real lift:.115*back+.006*back*(back-1)+.014*beyond*beyond
                readonly property int spine:stack.width<=360?8:10
                readonly property color sleeve:["#081d39","#153b43","#17112b","#462115","#0f2844","#143a4b","#182631","#211835"][slot%8]
                readonly property color paint:["#516eb1","#168573","#9e315d","#b54c1d","#24779f","#1f7557","#9d532f","#794275"][slot%8]
                width:stack.bw;height:stack.bh
                x:stack.width-width-stack.rightGutter-retreat+(width+stack.rightGutter+13)*slideAway
                y:(stack.height-height)*.47+height*(lift+.025*slideAway)
                z:10-index
                visible:depth>-.95&&depth<count&&x+width>0&&y<stack.height
                opacity:(1-box.ease((front-.47)/.48))*(1-box.ease(back-count+1))
                scale:1-.014*back-.014*beyond-.065*slideAway
                rotation:6-9*back+1.33*beyond*beyond+7.3*slideAway
                transform:Rotation {
                    origin.x:pack.width/2;origin.y:pack.height/2
                    axis{x:-.16;y:1;z:0}
                    angle:12+1.63*pack.back+20*pack.slideAway
                }
                Repeater {
                    model:3
                    Rectangle {
                        required property int index
                        x:-2-index*2;y:3-index*2
                        width:pack.width+index*4;height:pack.height+index*4
                        radius:5+index*2;color:"#050a11";opacity:(Theme.day?.14:.31)/(1+index)
                    }
                }
                Rectangle {
                    anchors.fill:parent;radius:5
                    gradient:Gradient {
                        GradientStop{position:0;color:pack.sleeve}
                        GradientStop{position:.53;color:Theme.mix(pack.sleeve,pack.paint,.34)}
                        GradientStop{position:1;color:pack.sleeve}
                    }
                }
                Rectangle {
                    y:1;height:parent.height-2;width:pack.spine+1;radius:3
                    border.color:"#55ffffff"
                    gradient:Gradient {
                        orientation:Gradient.Horizontal
                        GradientStop{position:0;color:"#99061220"}
                        GradientStop{position:.17;color:"#44ffffff"}
                        GradientStop{position:.4;color:"#00ffffff"}
                        GradientStop{position:.68;color:"transparent"}
                        GradientStop{position:.91;color:"#80020715"}
                        GradientStop{position:1;color:"#77ffffff"}
                    }
                }
                Rectangle {
                    id:face
                    x:pack.spine;width:parent.width-x;height:parent.height;radius:4;clip:true
                    gradient:Gradient {
                        orientation:Gradient.Horizontal
                        GradientStop{position:0;color:"#536075"}
                        GradientStop{position:.23;color:pack.sleeve}
                        GradientStop{position:.81;color:"#253244"}
                        GradientStop{position:1;color:"#727e8d"}
                    }
                    Text {
                        objectName:"homeCaseTitle"
                        anchors.centerIn:parent
                        width:Math.max(1,parent.width*.77);height:parent.height*.73
                        text:pack.item?.title?.trim()||""
                        visible:text.length>0&&poster.status!==Image.Ready
                        textFormat:Text.PlainText;renderType:Text.QtRendering
                        color:"#f1f5fd";font.weight:Font.DemiBold
                        font.pixelSize:Math.max(12,Math.min(23,Math.round(parent.width*.17)))
                        fontSizeMode:Text.Fit;minimumPixelSize:11
                        horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                        wrapMode:Text.Wrap;maximumLineCount:6;elide:Text.ElideRight
                    }
                    Icon {
                        anchors.centerIn:parent;name:"film";size:29;tint:"#bbdfeaf6"
                        visible:!pack.item?.title?.trim()&&poster.status!==Image.Ready
                    }
                    Image {
                        id:poster
                        x:1;y:2;width:parent.width-4;height:parent.height-4
                        asynchronous:true;fillMode:Image.PreserveAspectCrop;sourceSize.width:320
                        source:box.provider?.artwork?.[pack.item?.id]?.poster||pack.item?.items[0]?.poster||""
                    }
                    Rectangle {
                        width:parent.width*2;height:parent.height*1.5;rotation:38
                        x:-width*.42;y:-height*.35
                        gradient:Gradient {
                            GradientStop{position:0;color:"#22ffffff"}
                            GradientStop{position:.47;color:"#11ffffff"}
                            GradientStop{position:.475;color:"#00ffffff"}
                        }
                    }
                    Rectangle {
                        anchors.fill:parent;radius:4;border.color:"#55ffffff"
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop{position:0;color:"#63071628"}
                            GradientStop{position:.04;color:"transparent"}
                            GradientStop{position:.82;color:"#00ffffff"}
                            GradientStop{position:.92;color:"#0deaf6ff"}
                            GradientStop{position:.97;color:"#55ffffff"}
                            GradientStop{position:.99;color:"#33173759"}
                        }
                    }
                    Rectangle {
                        readonly property real phase:pack.front>.07?.22+.78*pack.slideAway:box.shine
                        visible:phase>0&&phase<1&&pack.back<1.75
                        opacity:visible?.19*Math.sin(Math.PI*phase)*(1-box.ease(pack.back/1.75)):0
                        width:parent.width;height:parent.height*1.7;y:-parent.height*.35
                        x:parent.width*(phase*3-2);rotation:25
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop{position:0;color:"#00ffffff"}
                            GradientStop{position:.53;color:"#ffffff"}
                            GradientStop{position:1;color:"#00ffffff"}
                        }
                    }
                    Rectangle {
                        anchors.right:parent.right;anchors.rightMargin:1.6;width:2.1;height:parent.height;radius:1
                        gradient:Gradient {
                            GradientStop{position:0;color:"#00ffffff"}
                            GradientStop{position:.12;color:"#88f5fdff"}
                            GradientStop{position:.35;color:"#caffffff"}
                            GradientStop{position:.49;color:"#91ffffff"}
                            GradientStop{position:.85;color:"#6ff4faff"}
                            GradientStop{position:1;color:"#00ffffff"}
                        }
                    }
                }
                Rectangle {anchors.fill:parent;radius:5;color:Theme.card;opacity:Math.min(.64,pack.back*.075+Math.max(0,pack.back-1)*.057)}
            }
        }
        Rectangle {
            anchors.fill:parent;visible:!!box.work;radius:16;z:11
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop{position:.08;color:Theme.card}
                GradientStop{position:.26;color:Qt.alpha(Theme.card,.99)}
                GradientStop{position:box.compact?.38:.37;color:Qt.alpha(Theme.card,box.compact?.93:.82)}
                GradientStop{position:.55;color:Qt.alpha(Theme.card,.16)}
                GradientStop{position:.64;color:Qt.alpha(Theme.card,0)}
            }
        }
        Image {
            id:emptyCase
            // Beside the words on a wide card, below them on a tall one.
            readonly property real tall:box.ease((stack.height/Math.max(1,stack.width)-.62)/.42)
            readonly property real wideW:Math.min(stack.height*.9,stack.width*.565,stack.width-106)
            readonly property real tallW:Math.min(stack.width*.8,(stack.height-160)*265/224)
            width:Math.max(1,wideW+(tallW-wideW)*tall)
            height:width*224/265
            x:(stack.width*(box.compact?.975:.96)-width)*(1-tall)+(stack.width-width)/2*tall
            y:(stack.height*(box.compact?.53:.5)-height/2)*(1-tall)+(88+Math.max(0,stack.height-88-66-height)/2)*tall
            opacity:box.work?0:1;visible:opacity>0;scale:box.work?.91:1
            Behavior on opacity {enabled:box.awake;NumberAnimation {duration:260}}
            Behavior on scale {enabled:box.awake;NumberAnimation {duration:460;easing.type:Easing.OutBack;easing.overshoot:1.2}}
            sourceSize.width:530
            source:visible?"data:image/svg+xml;charset=utf-8,"+encodeURIComponent(drawing):""
            readonly property string drawing:`<svg width="265" height="224" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 265 224" xmlns="http://www.w3.org/2000/svg" fill="none">
               <defs>
                <linearGradient id="lx-plastic" x1="0%" y1="0%" x2="100%" y2="85%">
                 <stop stop-color="${Theme.day?"#92bddf":"#3d759d"}" stop-opacity=".5"/>
                 <stop offset=".35" stop-color="${Theme.day?"#f6fcff":"#d6edff"}" stop-opacity=".55"/>
                 <stop offset=".36" stop-color="${Theme.day?"#92bddf":"#3d759d"}" stop-opacity=".26"/>
                 <stop offset="1" stop-color="${Theme.day?"#92bddf":"#3d759d"}" stop-opacity=".52"/>
                </linearGradient>
                <linearGradient id="lx-hinge">
                 <stop stop-color="${Theme.day?"#557c9d":"#83b1d9"}"/><stop offset=".2" stop-color="${Theme.day?"#f6fcff":"#d6edff"}"/>
                 <stop offset=".47" stop-color="${Theme.day?"#92bddf":"#3d759d"}"/><stop offset=".8" stop-color="${Theme.day?"#92bddf":"#3d759d"}"/>
                 <stop offset="1" stop-color="${Theme.day?"#557c9d":"#83b1d9"}"/>
                </linearGradient>
                <linearGradient id="lx-well" x1="0%" y1="0%" x2="30%" y2="100%">
                 <stop stop-color="${Theme.day?"#557c9d":"#83b1d9"}" stop-opacity=".48"/>
                 <stop offset=".15" stop-color="${Theme.day?"#92bddf":"#3d759d"}" stop-opacity=".23"/>
                 <stop offset="1" stop-color="${Theme.day?"#f6fcff":"#d6edff"}" stop-opacity=".32"/>
                </linearGradient>
                <g id="lx-tab">
                 <rect x="7" y="-13" width="10" height="26" rx="2" fill="url(#lx-hinge)" stroke="${Theme.day?"#557c9d":"#83b1d9"}"/>
                 <path d="M10 -10V10" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                </g>
               </defs>
               <g stroke="${Theme.day?"#557c9d":"#83b1d9"}" stroke-linejoin="round" stroke-linecap="round">
                <g transform="matrix(.735 .22 -.061 1 16 5)">
                 <rect x="-2" y="3" width="130" height="181" rx="6" fill="${Theme.day?"#92bddf":"#3d759d"}" opacity=".56"/>
                 <rect width="130" height="181" rx="5" stroke-width="2" fill="url(#lx-plastic)"/>
                 <rect x="3" y="3" width="123" height="175" rx="3" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                 <rect x="6" y="6" width="117" height="169" rx="2" stroke-width="1.4"/>
                 <path d="M8 171V8H120M9 112L96 9H118L9 138Z" stroke="${Theme.day?"#f6fcff":"#d6edff"}" fill="${Theme.day?"#f6fcff":"#d6edff"}" opacity=".22"/>
                 <use xlink:href="#lx-tab" y="44"/><use xlink:href="#lx-tab" y="137"/>
                 <path d="M8 14H30M8 167H30M100 14H119M100 167H119" stroke-width="2"/>
                </g>
                <g transform="matrix(1 -.035 -.061 1 111.5 33.5)">
                 <rect width="16" height="182" rx="1" stroke-width="1.2" fill="url(#lx-hinge)"/>
                 <path d="M3 4V176M13 4V176" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                 <path d="M5 8H11M5 174H11M5 12H11M5 170H11"/>
                </g>
                <g transform="matrix(.964 -.163 -.061 1 127.5 33)">
                 <rect x="3" y="3" width="132" height="181" rx="5" fill="${Theme.day?"#92bddf":"#3d759d"}" stroke-width="2"/>
                 <rect width="132" height="181" rx="5" fill="url(#lx-plastic)" stroke-width="2"/>
                 <rect x="3" y="3" width="126" height="175" rx="3" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                 <rect x="5.5" y="5.5" width="121" height="170" rx="2"/>
                 <path d="M18 29V15H48M84 15H114V29M18 152V166H48M84 166H114V152" stroke-width="2.3" opacity=".7"/>
                 <g transform="translate(66 91)">
                  <circle cy="2" r="58" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="3"/>
                  <circle r="58" fill="url(#lx-well)" stroke-width="2.5"/>
                  <circle r="54" stroke-width="1.2" opacity=".74"/>
                  <path d="M-36 39A53 53 0 0 0 44 29" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                  <path d="M-47 -33A57 57 0 0 1 35 -45" stroke-width="3"/>
                  <path d="M-11 -58Q0 -72 11 -58M-11 58Q0 72 11 58" fill="${Theme.day?"#92bddf":"#3d759d"}" stroke-width="1.5"/>
                  <circle r="20" fill="url(#lx-plastic)" stroke-width="1.6"/>
                  <circle cy="-1" r="17" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                  <g stroke-linecap="butt">
                   <circle cy="1" r="12" stroke-width="9" stroke-dasharray="4.3 1.98"/>
                   <circle cy="-1" r="12" stroke-width="7" stroke-dasharray="3.6 2.68" stroke="${Theme.day?"#f6fcff":"#d6edff"}"/>
                  </g>
                  <circle r="7.5" stroke-width="2.5" fill="${Theme.day?"#92bddf":"#3d759d"}"/>
                  <circle r="5" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                 </g>
                 <path d="M129 10V46M129 66V115M129 138V167" stroke="${Theme.day?"#f6fcff":"#d6edff"}" stroke-width="2"/>
                </g>
               </g>
              </svg>`
        }
        MouseArea {
            x:stack.width*.44;width:stack.width-x;height:stack.height;z:12
            enabled:box.works.length>1
            cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
            preventStealing:true;property real start
            onPressed:m=>start=m.y
            onPositionChanged:m=>{if(pressed&&Math.abs(m.y-start)>40){box.step(m.y<start?1:-1);start=m.y}}
            onWheel:w=>box.step(w.angleDelta.y<0?1:-1)
        }
    }

    Txt {
        id:heading;x:box.inset;y:box.compact||box.simple?15:18
        text:"影视库";font.pixelSize:13;color:Theme.dim
    }
    Txt {
        x:box.work?heading.x+heading.width+(box.compact?5:8):heading.x
        y:box.work?heading.y+1:heading.y+heading.height+8
        text:box.work?"·  已收录 "+box.works.length+" 部":"暂无收录"
        font.pixelSize:box.work?12:19;font.bold:!box.work;color:box.work?Theme.dim:Theme.ink
    }
    Column {
        id:details
        visible:!!box.work
        x:box.inset
        width:Math.max(1,box.simple?box.width-2*x:Math.max(box.width*.54,box.width-stack.bw-stack.rightGutter-22)-x)
        y:Math.round((heading.y+heading.height+play.y-height)*.5)
        spacing:3
        transform:Translate {id:liftTitle}
        ParallelAnimation {
            id:reveal
            NumberAnimation {target:details;property:"opacity";from:.32;to:1;duration:185;easing.type:Easing.OutQuad}
            NumberAnimation {target:liftTitle;property:"y";from:4;to:0;duration:185;easing.type:Easing.OutQuad}
        }
        Txt {
            objectName:"homeLibraryTitle";text:box.work?.title||"";width:parent.width
            font.pixelSize:box.compact||box.simple?19:21;font.bold:true
            wrapMode:Text.Wrap;maximumLineCount:box.height<222?1:2
            HoverHandler {id:nameHover}
            ToolTip.visible:truncated&&nameHover.hovered
            ToolTip.text:text
        }
        Txt {
            visible:!box.episodic; width:parent.width;height:box.simple?22:30
            text:(box.file?.web?"网页视频":"电影")+(box.file?.duration>0?" · "+Math.round(box.file.duration/60)+" 分钟":"")
            color:Theme.dim;font.pixelSize:box.compact?12:13
        }
        Btn {
            id:episodePicker
            visible:box.episodic
            implicitWidth:episodeCopy.implicitWidth+chooseText.width+23
            width:Math.min(parent.width,implicitWidth)
            height:box.simple?22:30;pixels:box.compact?12:13
            text:(box.episodeLabel?box.episodeLabel+" · ":"")+"选集"
            contentItem:Item {
                Txt {
                    id:episodeCopy
                    text:box.episodeLabel;color:Theme.dim;font.pixelSize:episodePicker.pixels
                    width:Math.max(0,parent.width-chooseText.width-23);height:parent.height
                }
                Txt {
                    id:chooseText
                    x:episodeCopy.width+(episodeCopy.text?7:0);height:parent.height
                    text:"选集";color:Theme.accent;font.pixelSize:episodePicker.pixels
                }
                Icon {x:chooseText.x+chooseText.width+3;anchors.verticalCenter:parent.verticalCenter;name:"down";size:12;tint:Theme.accent}
            }
            onClicked:episodes.popup()
            ActionMenu {id:episodes
                Instantiator {model:episodes.visible?(box.work?.items||[]):[]
                    delegate:MenuItem {required property var modelData;required property int index;text:modelData.ep||modelData.title;onTriggered:box.choice=box.identity(modelData)}
                    onObjectAdded:(i,o)=>episodes.insertItem(i,o)
                    onObjectRemoved:(i,o)=>episodes.removeItem(o)
                }
            }
        }
    }
    Btn {
        id:play
        x:box.inset;y:libraryEntry.y-height-(box.simple?3:7);width:box.compact?89:100;height:37
        objectName:"homeLibraryPlay"
        readonly property bool sync:!!box.room.online&&!!box.room.leading&&!box.file?.web&&Qt.platform.os==="windows"&&!box.room.utc
        readonly property bool replacing:sync&&!!(box.room.film||box.room.local||box.room.mediaPath)&&box.file?.path!==box.room.mediaPath
        readonly property int seconds:Math.floor(Number(box.file?.position)||0)
        visible:!!box.file;kind:"primary";symbol:text.length>3?"":"play";size:15;pixels:13
        text:sync?(replacing?"全厅换片":"全厅放映"):box.room.online&&!box.file?.web?"本机播放":
            seconds>0&&!box.file?.web?"续播 · "+Math.floor(seconds/60)+":"+String(seconds%60).padStart(2,"0"):"播放"
        tip:sync?"向全厅同步片源信息":box.room.online&&!box.file?.web?"仅在本机打开片源":text
        onClicked:if(box.file?.web&&box.file.parts?.length)box.provider.webPart(box.file.ident,box.file.url,"open");else if(box.file)box.provider.action(box.file.position?"resume":"play",box.file.ident)
    }
    Btn {
        visible:box.simple&&box.works.length>1;text:"下一部";pixels:13;x:play.x+play.width+7
        y:play.y;height:play.height;ink:Theme.dim;onClicked:box.step(1)
    }
    Btn {
        id:libraryEntry
        x:box.inset;y:box.height-height-(box.work?12:19);height:box.work?31:37
        text:"打开影视库";kind:box.work?"flat":"normal";pixels:13;implicitWidth:box.work?83:108
        ink:box.work?(hovered?Theme.accent:Theme.dim):Theme.ink
        contentItem:Row {
            leftPadding:box.work?0:11;spacing:3
            Txt {text:libraryEntry.text;font.pixelSize:13;color:libraryEntry.ink;height:libraryEntry.height}
            Icon {name:"right";size:14;tint:libraryEntry.ink;anchors.verticalCenter:parent.verticalCenter}
        }
        onClicked:box.open()
    }
}
