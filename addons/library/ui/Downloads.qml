import QtQuick
import QtQuick.Controls.Basic as C
import CineSync.Frames 1.0
import "qrc:/ui" as B
import "Releases.js" as Releases
import "Asks.js" as Asks

// 下载中心: the whole speed with its wave on top, below it what runs, waits, is paused
// and has ended.
Item {
    id:root;objectName:"downloadsPage"
    required property var page       // Library.qml
    property var desk:null           // src/downloads.h
    readonly property var rows:desk?.rows||[]
    readonly property var totals:desk?.totals||({})
    readonly property bool watching:visible&&page.visible&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    onWatchingChanged:desk?.watch(watching)
    onDeskChanged:desk?.watch(watching)
    Component.onCompleted:desk?.watch(watching)
    Component.onDestruction:desk?.watch(false)
    readonly property var parts:[{name:"下载中",key:"run"},{name:"排队中",key:"queue"},{name:"已暂停",key:"pause"},{name:"已结束",key:"end"}]
    function of(key){return rows.filter(r=>key==="end"?!["run","queue","pause"].includes(r.state):r.state===key)}
    readonly property var none:({id:0,name:"",state:"",size:0,received:0,fraction:0})
    readonly property bool narrow:width<720
    readonly property bool tiny:width<560
    function rowHeight(job){return job?.state==="run"?(narrow?80:96):58}
    readonly property color plate:wash(B.Theme.day?.05:.06)
    // A little of the ink colour. Not Theme.over(): that one turns solid on a ground without glass.
    function wash(strength){const c=B.Theme.ink;return Qt.rgba(c.r,c.g,c.b,strength)}
    readonly property color warm:B.Theme.day?"#9a5b00":"#f0b45a"
    // ---- names and pictures. Parsed once for every name.
    Covers {id:covers;desk:root.page.provider?.covers??null}
    property var kept:({})
    function read(name){
        const had=kept[name]
        if(had)return had
        const r=Releases.parse({title:name}),a=Asks.read(r)
        return kept[name]={title:r.title,series:r.series,facts:[a.res[0],a.src[0]].filter(t=>!!t).join(" · ")}
    }
    function nameOf(job){return page.shelf?page.shelf.nameOf({title:job.name}):({title:job.name,work:null})}
    function pictureOf(known,job){
        if(known.work){const a=page.currentArt(known.work);return a.still||a.banner||a.cover||""}
        const seen=read(job.name)
        return covers.look(seen.title,"",seen.series).cover||""
    }
    function facts(job){return [read(job.name).facts,job.site].filter(t=>!!t).join(" · ")}
    function sizes(job){return job.size>0?(job.received>0?Asks.big(job.received):"0")+" / "+Asks.big(job.size):""}
    // ---- the page
    Flickable {
        id:view;objectName:"downloadList";anchors.fill:parent;contentHeight:sheet.height+30;clip:true;boundsBehavior:Flickable.StopAtBounds
        C.ScrollBar.vertical:B.Scroll {}
        Column {
            id:sheet;x:root.narrow?14:20;width:view.width-2*x;spacing:root.narrow?14:20
            Rectangle {
                id:board;objectName:"downloadBoard";width:parent.width;height:root.narrow?124:148;radius:16;color:B.Theme.over?B.Theme.over(B.Theme.card,.74):B.Theme.card;border.color:B.Theme.line
                readonly property bool busy:!!root.totals.running
                readonly property bool moving:busy&&root.totals.speed>5000
                Rectangle {anchors.fill:parent;anchors.margins:1;radius:15;visible:board.busy;gradient:Gradient {orientation:Gradient.Horizontal;GradientStop {position:0;color:"#3d2c6fc6"}GradientStop {position:.55;color:"#002c6fc6"}}}
                Item {
                    id:plot;x:Math.max(root.narrow?176:200,board.busy?0:speed.x+number.width+16);width:parent.width-x-82;height:root.narrow?66:84;anchors.bottom:parent.bottom;anchors.bottomMargin:16;opacity:board.busy?1:.35;visible:width>60
                    readonly property var line:root.desk?.curve||[]
                    readonly property real peak:Asks.axis(Math.max(0,...line))
                    function rise(v){return height-2-v/peak*(height-8)}
                    Repeater {
                        model:3
                        Item {
                            required property int index
                            readonly property real value:plot.peak*(2-index)/2
                            y:Math.round(plot.rise(value));width:plot.width
                            Row {spacing:4;clip:true;width:parent.width;Repeater {model:Math.max(0,Math.ceil(plot.width/8));Rectangle {width:4;height:1;color:root.wash(.15)}}}
                            B.Txt {x:plot.width+10;y:-height/2;height:16;font.pixelSize:12;color:B.Theme.dim;text:!parent.value?"0":parent.value<.1?Math.round(parent.value*1000)+" KB/s":parent.value+" MB/s"}
                        }
                    }
                    Canvas {
                        id:wave;objectName:"speedWave";anchors.fill:parent;renderStrategy:Canvas.Cooperative
                        Connections {target:root.desk;function onTicked(){if(root.watching)wave.requestPaint()}}
                        onWidthChanged:requestPaint()
                        onPaint:{
                            const c=getContext("2d"),v=plot.line,n=v.length;c.reset()
                            if(n<2||!v.some(s=>s>0))return
                            const X=i=>i*width/(n-1),Y=i=>plot.rise(v[i]/Asks.MB)
                            const path=()=>{c.moveTo(0,Y(0));for(let i=1;i<n-1;++i)c.quadraticCurveTo(X(i),Y(i),(X(i)+X(i+1))/2,(Y(i)+Y(i+1))/2);c.lineTo(X(n-1),Y(n-1))}
                            const g=c.createLinearGradient(0,0,0,height);g.addColorStop(0,"#664f9cff");g.addColorStop(1,"#0a4f9cff")
                            c.beginPath();path();c.lineTo(width,height);c.lineTo(0,height);c.closePath();c.fillStyle=g;c.fill()
                            c.beginPath();path();c.strokeStyle=B.Theme.day?"#2f7fe0":"#73b6ff";c.lineWidth=1.8;c.stroke()
                        }
                    }
                }
                Column {
                    id:speed;x:root.narrow?18:22;anchors.bottom:parent.bottom;anchors.bottomMargin:root.narrow?12:18
                    readonly property var word:Asks.rate(root.totals.speed||0)
                    Row {
                        id:number;spacing:6
                        Searching {running:board.busy&&!board.moving;side:26;y:3}
                        B.Txt {id:figure;objectName:"wholeSpeed";font.bold:true;font.pixelSize:board.moving?(root.narrow?38:46):root.narrow?18:22;height:board.moving?(root.narrow?44:52):32
                            text:board.moving?speed.word[0]:board.busy?"正在连接":root.totals.paused&&root.totals.open?"已全部暂停":root.of("queue").length?"等待继续":"没有正在下载的资源"}
                        B.Txt {visible:board.moving;text:speed.word[1];font.pixelSize:17;color:B.Theme.dim;anchors.baseline:figure.baseline}
                    }
                    B.Txt {objectName:"wholeLeft";visible:board.moving&&root.totals.left>=0;anchors.right:number.right;height:22;font.pixelSize:15;text:"全部剩余 "+Asks.wait(root.totals.left)}
                }
                Row {
                    anchors {right:parent.right;top:parent.top;rightMargin:12;topMargin:8}
                    spacing:4
                    Row {
                        spacing:18;rightPadding:10;height:32
                        Repeater {
                            model:[{t:"峰值",v:Asks.rate(root.totals.peak||0).join(" ")},{t:"上传",v:Asks.rate(root.totals.up||0).join(" ")},{t:"可用空间",v:root.totals.free>=0?Asks.big(root.totals.free):""}]
                            Row {required property var modelData;required property int index;visible:!!modelData.v&&(!root.narrow||index===2);spacing:6
                                B.Txt {height:32;text:modelData.t;font.pixelSize:12;color:B.Theme.dim}B.Txt {height:32;text:modelData.v;font.pixelSize:12}}
                        }
                    }
                    B.Btn {objectName:"pauseAll";visible:!!root.totals.open;width:32;height:32;symbol:root.totals.paused?"play":"pause";size:15;tip:root.totals.paused?"全部继续":"全部暂停";onClicked:root.desk.pauseAll(!root.totals.paused)}
                    B.Btn {objectName:"downloadSettings";width:32;height:32;symbol:"settings";size:17;tip:"下载设置";onClicked:options.open()}
                }
            }
            Repeater {
                model:root.parts
                Column {
                    id:part
                    required property var modelData
                    readonly property var jobs:root.of(modelData.key)
                    objectName:"part-"+modelData.key;visible:jobs.length>0;width:sheet.width;spacing:6
                    Item {
                        width:parent.width;height:30
                        B.Txt {id:head;height:30;text:part.modelData.name;font.pixelSize:15;font.bold:true}
                        B.Txt {id:count;x:head.implicitWidth+8;height:30;text:part.jobs.length;font.pixelSize:13;color:B.Theme.dim}
                        Rectangle {x:count.x+count.implicitWidth+12;width:parent.width-x-(clearAll.visible?clearAll.width+8:0);height:1;anchors.verticalCenter:parent.verticalCenter;color:B.Theme.line}
                        B.Btn {id:clearAll;objectName:"clearEnded";visible:part.modelData.key==="end";anchors.right:parent.right;height:30;pixels:13;ink:B.Theme.dim;text:"全部清除";onClicked:root.desk.forgetAll()}
                    }
                    Repeater {
                        model:part.jobs.length
                        // Records of a month can be many: only rows in sight or one page away are made.
                        Loader {
                            id:place
                            required property int index
                            readonly property real from:part.y+y-view.contentY
                            width:part.width;height:root.rowHeight(part.jobs[index]);active:from<2*view.height&&from+height>-view.height
                            sourceComponent:Job {index:place.index;list:part.jobs}
                        }
                    }
                }
            }
            Column {
                visible:!root.rows.length;width:parent.width;topPadding:50
                B.Btn {objectName:"downloadsToSearch";visible:root.page.searchEnabled;anchors.horizontalCenter:parent.horizontalCenter;kind:"normal";height:36;symbol:"chatFind";size:16;text:"搜索资源";onClicked:root.page.switchPage(0)}
            }
        }
    }
    // One menu for all rows: with a month of records it would be hundreds of entries.
    B.ActionMenu {
        id:jobMenu;objectName:"jobMenu"
        property int of:0
        readonly property var job:root.rows.find(j=>j.id===of)||root.none
        readonly property bool run:job.state==="run"
        readonly property bool ended:!["run","queue","pause"].includes(job.state)
        function show(id,at){of=id;if(at)popup(at,0,at.height+2);else popup()}
        onJobChanged:if(job===root.none)close()
        Entry {on:jobMenu.job.state==="done";text:"播放";onTriggered:root.desk.run(jobMenu.job.id,"open")}
        Entry {on:jobMenu.job.state==="queue"&&jobMenu.job.place>0;text:"上移";onTriggered:root.desk.move(jobMenu.job.id,-1)}
        Entry {on:jobMenu.job.state==="queue"&&jobMenu.job.place<jobMenu.job.last;text:"下移";onTriggered:root.desk.move(jobMenu.job.id,1)}
        Entry {on:jobMenu.run||!!jobMenu.job.seeding;text:"重新连接";onTriggered:root.desk.run(jobMenu.job.id,"announce")}
        Entry {on:!!jobMenu.job.bare;text:"补充种子文件…";onTriggered:root.desk.run(jobMenu.job.id,"torrent")}
        Entry {on:jobMenu.job.state==="done"&&!jobMenu.job.seeding;text:"开始做种";onTriggered:root.desk.resume(jobMenu.job.id)}
        Entry {on:jobMenu.job.state==="done"||jobMenu.job.state==="pause"||jobMenu.job.state==="fail";enabled:!jobMenu.job.seeding;text:"重新校验";onTriggered:root.desk.run(jobMenu.job.id,"verify")}
        Entry {on:jobMenu.job.state!=="stop";text:"限速…";onTriggered:root.desk.run(jobMenu.job.id,"limits")}
        Entry {on:jobMenu.job.state!=="stop";text:"打开保存目录";onTriggered:root.desk.run(jobMenu.job.id,"folder")}
        Entry {on:!!jobMenu.job.identity;text:"复制磁力链接";onTriggered:root.desk.run(jobMenu.job.id,"magnet")}
        C.MenuSeparator {}
        Entry {on:!jobMenu.ended;text:"取消下载，保留文件";onTriggered:root.desk.cancel(jobMenu.job.id,true)}
        Entry {on:!jobMenu.ended;text:"取消下载并删除文件";onTriggered:root.desk.cancel(jobMenu.job.id,false)}
        Entry {on:jobMenu.ended&&jobMenu.job.state!=="stop";text:"移除并清理下载文件…";onTriggered:root.desk.run(jobMenu.job.id,"erase")}
        Entry {on:jobMenu.job.state==="stop";text:"删除这条记录";onTriggered:root.desk.forget(jobMenu.job.id)}
    }
    component Entry:C.MenuItem {property bool on:true;visible:on;height:on?implicitHeight:0}
    component Job:Rectangle {
        id:row
        property int index:0
        property var list:[]
        readonly property var job:list[index]||root.none
        readonly property var known:root.nameOf(job)
        readonly property bool run:job.state==="run"
        readonly property bool ended:!["run","queue","pause"].includes(job.state)
        readonly property color tone:({done:B.Theme.day?"#138a54":"#4fd69a",gone:B.Theme.day?"#6b7482":"#a3acbb",fail:B.Theme.day?"#c93f33":"#ff8f84",stop:root.warm})[job.state]||B.Theme.dim
        readonly property bool moving:run&&job.speed>5000
        objectName:"job"+job.id;radius:12;clip:ended
        color:run?B.Theme.mix(B.Theme.card,"#2f7fe0",over.hovered?.33:.25):over.hovered?B.Theme.hover:root.plate
        border.color:run?"#3d4f9cff":"transparent";border.width:run?1:0
        HoverHandler {id:over}
        MouseArea {
            anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;cursorShape:row.known.work?Qt.PointingHandCursor:Qt.ArrowCursor
            onClicked:m=>{if(m.button===Qt.RightButton)jobMenu.show(row.job.id);else if(row.known.work)root.page.choose(row.known.work.id)}
        }
        Rectangle {visible:row.ended;width:4;height:parent.height;color:row.tone;topLeftRadius:12;bottomLeftRadius:12}
        Item {
            id:thumb;visible:!(row.run&&root.tiny);x:row.run?12:row.ended?14:8;anchors.verticalCenter:parent.verticalCenter
            width:!visible?0:row.run?(root.narrow?92:128):root.tiny?60:78;height:Math.round(width*9/16);opacity:row.job.state==="gone"?.55:row.job.state==="fail"||row.job.state==="stop"?.75:1
            Rectangle {anchors.fill:parent;radius:8;visible:!photo.ready;gradient:Gradient {GradientStop {position:0;color:"#3b4a66"}GradientStop {position:1;color:"#232c3f"}}
                B.Icon {anchors.centerIn:parent;name:"film";size:parent.height*.4;tint:"#c8d2e6"}}
            RoundPicture {id:photo;anchors.fill:parent;radius:8;grey:row.job.state==="gone";source:root.pictureOf(row.known,row.job)}
        }
        Column {
            x:thumb.x+thumb.width+(root.narrow?11:14);width:side.x-x-10;anchors.verticalCenter:parent.verticalCenter;spacing:row.run?3:1
            B.Txt {
                id:title;width:parent.width;text:row.known.title;font.pixelSize:row.run?16:14;font.weight:Font.DemiBold;height:row.run?23:21
                HoverHandler {id:nameOver}
                C.ToolTip.visible:nameOver.hovered;C.ToolTip.delay:650;C.ToolTip.text:row.job.name
            }
            Row {
                width:parent.width;height:18
                B.Txt {id:warn;visible:!!text&&!row.ended;height:18;width:Math.min(implicitWidth,parent.width);text:row.job.warn||"";font.pixelSize:12;color:root.warm}
                B.Txt {
                    height:18;width:parent.width-(warn.visible?warn.width:0);font.pixelSize:12;color:row.run?B.Theme.mix(B.Theme.card,B.Theme.ink,.74):B.Theme.dim
                    text:(warn.visible?" · ":"")+(row.ended?[Asks.when(row.job.at),row.job.size>0?Asks.big(row.job.size):"",root.facts(row.job),row.job.seeding?"正在做种":row.job.note||""]
                        :[row.job.note||"",root.sizes(row.job),row.run&&row.job.peers?"节点 "+row.job.peers:"",root.facts(row.job)]).filter(t=>!!t).join(" · ")
                }
            }
            Item {
                visible:row.run;width:parent.width;height:20
                Rectangle {
                    y:8;width:parent.width-46;height:5;radius:2.5;color:root.wash(.16)
                    Rectangle {height:5;radius:2.5;width:parent.width*row.job.fraction;color:B.Theme.brand}
                }
                B.Txt {anchors.right:parent.right;height:20;font.pixelSize:12;text:Math.floor(100*row.job.fraction)+"%"}
            }
        }
        Row {
            id:side;anchors.right:parent.right;anchors.rightMargin:10;height:parent.height;spacing:4
            Column {
                visible:row.run;width:root.narrow?108:138;anchors.verticalCenter:parent.verticalCenter
                readonly property var word:Asks.rate(row.job.speed||0)
                Row {
                    anchors.right:parent.right;spacing:5
                    B.Txt {id:fast;height:row.moving?34:24;text:row.moving?parent.parent.word[0]:row.job.note||"正在连接";visible:row.moving||!row.job.note;font.bold:true;font.pixelSize:row.moving?(root.narrow?23:27):15}
                    B.Txt {visible:row.moving;text:parent.parent.word[1];font.pixelSize:13;color:B.Theme.dim;anchors.baseline:fast.baseline}
                }
                B.Txt {visible:row.moving&&row.job.left>=0;anchors.right:parent.right;height:20;font.pixelSize:13;text:"剩余 "+Asks.wait(row.job.left)}
            }
            Item {width:row.run?10:0;height:1}
            Row {
                visible:row.ended;width:root.narrow?126:176;anchors.verticalCenter:parent.verticalCenter;spacing:7
                B.Icon {name:({done:"check",gone:"trash",fail:"info",stop:"close"})[row.job.state]||"";size:15;tint:row.tone;y:3}
                Column {
                    width:parent.width-22
                    B.Txt {objectName:"endWord";height:20;font.pixelSize:13;font.weight:Font.DemiBold;color:row.tone;text:({done:"下载完成",gone:"完成后已删除",fail:"下载失败",stop:"已取消"})[row.job.state]||""}
                    B.Txt {visible:!!text;width:parent.width;height:17;font.pixelSize:12;color:B.Theme.dim;text:row.job.warn||""
                        HoverHandler {id:whyOver}
                        C.ToolTip.visible:whyOver.hovered;C.ToolTip.delay:500;C.ToolTip.text:text}
                }
            }
            // The words of the ended ones stand in one line below each other.
            Item {visible:row.ended;height:1;width:Math.max(0,(root.narrow?116:160)-(again.visible?again.width+4:0)-(more.visible?36:0)-(gone.visible?36:0))}
            B.Btn {objectName:"jobFirst";visible:row.job.state==="queue"&&row.job.place>0&&!root.tiny;anchors.verticalCenter:parent.verticalCenter;height:32;pixels:13;kind:"normal";text:"排到最前";onClicked:root.desk.move(row.job.id,-2)}
            B.Btn {
                id:again;objectName:"jobAgain";visible:["gone","fail","stop"].includes(row.job.state);anchors.verticalCenter:parent.verticalCenter;height:32;pixels:13;kind:"normal"
                text:row.job.state==="fail"?"重试":"重新下载";onClicked:root.desk.again(row.job.id)
            }
            B.Btn {objectName:"jobResume";visible:row.job.state==="pause";anchors.verticalCenter:parent.verticalCenter;height:32;pixels:13;size:14;kind:"normal";symbol:"play";text:"继续";onClicked:root.desk.resume(row.job.id)}
            B.Btn {objectName:"jobPause";visible:row.run||row.job.state==="queue"||!!row.job.seeding;anchors.verticalCenter:parent.verticalCenter;width:32;height:32;symbol:"pause";size:15;tip:row.job.seeding?"停止做种":"暂停";onClicked:root.desk.pause(row.job.id)}
            B.Btn {id:more;objectName:"jobMore";visible:row.job.state!=="stop";anchors.verticalCenter:parent.verticalCenter;width:32;height:32;symbol:"more";size:16;ink:B.Theme.dim;tip:"更多";onClicked:jobMenu.show(row.job.id,more)}
            B.Btn {id:gone;objectName:"jobForget";visible:row.ended&&!row.job.seeding;anchors.verticalCenter:parent.verticalCenter;width:32;height:32;symbol:"close";size:15;ink:B.Theme.dim;tip:"删除这条记录";onClicked:root.desk.forget(row.job.id)}
        }
    }
    LoadOptions {id:options;desk:root.desk;provider:root.page.provider}
    Rectangle {
        id:undo;objectName:"downloadUndo";property bool on:false
        visible:on;anchors.bottom:parent.bottom;anchors.bottomMargin:14;anchors.horizontalCenter:parent.horizontalCenter;width:undoRow.implicitWidth+32;height:48;radius:10;color:B.Theme.btn;border.color:B.Theme.edge
        Connections {target:root.desk;function onUndone(open){undo.on=open}}
        Row {id:undoRow;anchors.centerIn:parent;spacing:16;B.Txt {anchors.verticalCenter:parent.verticalCenter;text:"已删除下载记录"}B.Btn {kind:"primary";height:30;text:"撤销";onClicked:root.desk.undo()}}
    }
}
