import QtQuick
import QtQuick.Controls.Basic as Controls
import CineSync.Frames 1.0
import "qrc:/ui" as B

// The episodes of the chosen season in one line. A click plays, a right click only
// chooses, for its versions, subtitles and files.
ListView {
    id:line
    required property var page
    property bool low:false
    readonly property int cardW:low?178:204
    readonly property int cardH:low?100:115
    readonly property bool online:page.webParts.length>0
    readonly property var entries:online?page.webParts.map(p=>({key:p.url,part:p})):page.picked?page.picked.season.entries:[]
    readonly property string art:{const a=page.work?page.currentArt(page.work):null;return a?a.still||a.banner||a.cover:""}
    orientation:ListView.Horizontal;spacing:11;height:cardH+25;clip:true;boundsBehavior:Flickable.StopAtBounds
    interactive:contentWidth>width;activeFocusOnTab:true;cacheBuffer:400
    function centre(){const n=entries.findIndex(e=>current(e));if(n>=0)positionViewAtIndex(n,ListView.Contain);currentIndex=n}
    function current(e){return online?page.webEntry?.url===e.key:page.picked?.episode.key===e.key}
    function go(x){slide.stop();const to=Math.max(originX,Math.min(originX+contentWidth-width,x));if(B.Theme.still)contentX=to;else{slide.to=to;slide.start()}}
    NumberAnimation {id:slide;target:line;property:"contentX";duration:320;easing.type:Easing.OutCubic}
    Component.onCompleted:Qt.callLater(centre)
    Keys.onReturnPressed:currentItem?.run()
    model:StableRows {id:rows;entries:line.entries;keyField:"key"}
    delegate:Item {
        id:card
        required property string rowKey
        required property int index
        readonly property var entry:rows.byKey[rowKey]||({files:[],label:""})
        readonly property var part:entry.part||null
        readonly property bool now:line.current(entry)
        readonly property var file:entry.files?.find(f=>f.ident===line.page.selectedId)||entry.files?.[0]||null
        readonly property bool seen:part?!!part.watched:!!entry.seen
        readonly property real share:part||seen?0:Math.max((entry.files||[]).reduce((m,f)=>Math.max(m,line.page.progress[f.ident]||0),0),file?.position>0&&file?.duration>0?Math.min(1,file.position/file.duration):0)
        readonly property var caption:part?({count:0}):line.page.subtitleStatus(entry)
        objectName:"episode"+index;width:line.cardW;height:line.height
        Accessible.role:Accessible.Button;Accessible.name:"播放"+word.text
        function choose(){if(part)line.page.webSelection=part.url;else line.page.fileId=entry.files[0].ident;line.currentIndex=index}
        function run(){choose();line.page.play()}
        Rectangle {
            width:parent.width;height:line.cardH;radius:9;color:B.Theme.btn
            RoundPicture {anchors.fill:parent;radius:9;source:line.art;zoom:[1.5,2.1,1.8,2.4,1.7,2,2.25,1.6][card.index%8];keep:[.6,.3,.8,1,.45,.7,.1,.9][card.index%8];opacity:card.seen&&!card.now?.55:1}
            Rectangle {anchors.fill:parent;radius:9;color:"#77000000";opacity:over.hovered?1:0;Behavior on opacity {NumberAnimation {duration:B.Theme.fast}}
                B.Icon {anchors.centerIn:parent;name:"play";size:22;tint:"white"}}
            Rectangle {
                visible:card.seen;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:7;width:20;height:20;radius:10;color:"#b0000000"
                B.Icon {anchors.centerIn:parent;name:"check";size:13;tint:"#5fd69a"}
            }
            B.Txt {
                visible:card.caption.count>0;x:8;y:8;text:"CC";font.pixelSize:10;font.bold:true;color:card.caption.chinese?"#8ec5ff":"#d8dee6"
            }
            B.Txt {visible:(card.entry.files?.length||0)>1;anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:8;text:card.entry.files?.length+" 个版本";font.pixelSize:11;color:"#e9eef7"}
            Rectangle {
                visible:card.share>0;x:7;y:parent.height-11;width:parent.width-14;height:4;radius:2;color:"#b0000000"
                Rectangle {objectName:"episodeProgress"+card.index;readonly property real ratio:card.share;height:4;radius:2;width:Math.max(4,parent.width*ratio);color:"#4f9cff"}
            }
            Rectangle {anchors.fill:parent;radius:9;color:"transparent";border.width:card.now||line.activeFocus&&line.currentIndex===card.index?2.5:1;border.color:card.now?B.Theme.accent:line.activeFocus&&line.currentIndex===card.index?B.Theme.ink:"#24ffffff"}
        }
        B.Marquee {
            id:word;y:line.cardH+5;width:parent.width;height:19;font.pixelSize:13;color:card.now?B.Theme.accent:B.Theme.ink
            text:card.part?(card.part.episode||(card.part.extra?"附加":card.part.candidate?"第 "+card.part.candidate+" 集候选":"待核对"))+" · P"+card.part.part:
                (card.entry.num>0&&!card.entry.kind?String(card.entry.num):card.entry.label||"")+(card.file?.episodeTitle?"  "+card.file.episodeTitle:"")
        }
        HoverHandler {id:over}
        MouseArea {
            anchors.fill:parent;cursorShape:Qt.PointingHandCursor;acceptedButtons:Qt.LeftButton|Qt.RightButton
            onClicked:m=>{if(m.button===Qt.LeftButton)card.run();else{card.choose();more.popup()}}
        }
        Controls.ToolTip.visible:over.hovered&&!!card.caption.tip;Controls.ToolTip.delay:650;Controls.ToolTip.text:card.caption.tip||""
    }
    B.ActionMenu {
        id:more
        Controls.MenuItem {text:"播放";onTriggered:line.page.play()}
        Controls.MenuItem {visible:line.online;height:visible?implicitHeight:0;text:line.page.webEntry?.watched?"撤销已看过":"标为已看过"
            onTriggered:line.page.provider.webPart(line.page.file.ident,line.page.webEntry.url,line.page.webEntry.watched?"undo":"mark")}
        Controls.MenuItem {visible:line.online;height:visible?implicitHeight:0;text:"修正分集…";onTriggered:Qt.callLater(()=>line.page.provider.webPart(line.page.file.ident,line.page.webEntry.url,"edit"))}
        Controls.MenuItem {visible:line.online;height:visible?implicitHeight:0;text:"复制地址";onTriggered:line.page.provider.webPart(line.page.file.ident,line.page.webEntry.url,"copy")}
        Controls.MenuItem {visible:!line.online;height:visible?implicitHeight:0;text:"打开所在文件夹";onTriggered:line.page.action("folder",line.page.selectedId)}
        Controls.MenuItem {visible:!line.online;height:visible?implicitHeight:0;text:"管理这一集…";onTriggered:line.page.manageFile(line.page.selectedId)}
    }
    HoverHandler {id:near}
    component Arrow:B.Btn {
        property int way:1
        parent:line;width:32;height:48;y:(line.cardH-height)/2;rounding:9;kind:"normal";size:16;focusPolicy:Qt.NoFocus;z:2
        fill:B.Theme.day?"#f2ffffff":"#e6171c28";symbol:way>0?"right":"left"
        opacity:near.hovered?1:0;visible:opacity>0&&line.contentWidth>line.width+1&&(way>0?!line.atXEnd:!line.atXBeginning)
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
        onClicked:line.go(line.contentX+way*line.width*.8)
    }
    Arrow {way:-1;x:4}
    Arrow {x:line.width-width-4}
}
