import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// The episodes of the chosen season: one line, or unfolded all of them.
Item {
    id:reel
    required property var page       // Library.qml
    property Flickable view:null     // what the unfolded ones are scrolled in
    property bool low:false
    property bool unfolded:false
    readonly property bool overlong:line.contentWidth>width+1
    readonly property int cardW:low?178:204
    readonly property int cardH:low?100:115
    readonly property int space:11
    readonly property bool online:page.webParts.length>0
    readonly property var entries:online?page.webParts.map(p=>({key:p.url,part:p})):page.picked?page.picked.season.entries:[]
    readonly property string art:{const a=page.work?page.currentArt(page.work):null;return a?a.still||a.banner||a.cover:""}
    property int currentIndex:-1
    clip:true;height:unfolded?all.height:cardH+25;activeFocusOnTab:true
    Behavior on height {id:glide;enabled:false;NumberAnimation {duration:260;easing.type:Easing.OutCubic;onRunningChanged:if(!running)glide.enabled=false}}
    onUnfoldedChanged:Qt.callLater(unfolded?all.place:centre)
    onEntriesChanged:Qt.callLater(all.place)
    function turn(){glide.enabled=!B.Theme.still;unfolded=!unfolded}
    function current(e){return online?page.webEntry?.url===e.key:page.picked?.episode.key===e.key}
    function centre(){
        const n=entries.findIndex(e=>current(e))
        if(n>=0)line.positionViewAtIndex(n,ListView.Contain)
        currentIndex=n
    }
    function menu(){more.popup()}
    Component.onCompleted:Qt.callLater(centre)
    Keys.onPressed:e=>{
        const by=({[Qt.Key_Left]:-1,[Qt.Key_Right]:1})[e.key]||(unfolded?({[Qt.Key_Up]:-all.columns,[Qt.Key_Down]:all.columns})[e.key]:0)
        if(by){
            const n=currentIndex+by
            if(n<0||n>=entries.length)return
            currentIndex=n
            if(unfolded)all.show(n);else line.positionViewAtIndex(n,ListView.Contain)
        }else if(e.key===Qt.Key_Return||e.key===Qt.Key_Enter){
            const item=unfolded?all.cardAt(currentIndex):line.itemAtIndex(currentIndex)
            if(!item)return
            item.run()
        }else return
        e.accepted=true
    }
    ListView {
        id:line;objectName:"episodeLine"
        width:parent.width;height:reel.cardH+25;visible:!reel.unfolded;keyNavigationEnabled:false
        orientation:ListView.Horizontal;spacing:reel.space;boundsBehavior:Flickable.StopAtBounds
        interactive:reel.overlong;cacheBuffer:400
        readonly property real start:originX
        readonly property real end:originX+contentWidth-width
        function go(x){slide.stop();const to=Math.max(start,Math.min(end,x));if(B.Theme.still)contentX=to;else{slide.to=to;slide.start()}}
        onMovementStarted:slide.stop()
        NumberAnimation {id:slide;target:line;property:"contentX";duration:320;easing.type:Easing.OutCubic}
        model:StableRows {id:rows;entries:reel.entries;keyField:"key"}
        delegate:EpisodeCard {
            required property string rowKey
            required index
            host:reel;entry:rows.byKey[rowKey]||({files:[],label:""})
            sighted:line.visible&&x+width>line.contentX&&x<line.contentX+line.width
        }
    }
    // The one place where the wheel does not move the page: it goes along the episodes. At
    // their end it has to rest for a moment before the page moves.
    MouseArea {
        anchors.fill:line;enabled:!reel.unfolded&&reel.overlong;acceptedButtons:Qt.NoButton
        property double held:0
        onWheel:w=>{
            const by=w.pixelDelta.y||w.pixelDelta.x||(w.angleDelta.y||w.angleDelta.x)*(reel.cardW+reel.space)/120
            const from=slide.running?slide.to:line.contentX,now=Date.now()
            if(!by||w.modifiers&Qt.ControlModifier){w.accepted=false;return}
            if(by<0?from>=line.end-1:from<=line.start+1){w.accepted=now<held;return}
            held=now+300
            if(w.pixelDelta.y||w.pixelDelta.x){slide.stop();line.contentX=Math.max(line.start,Math.min(line.end,line.contentX-by))}
            else line.go(from-by)
        }
    }
    // Only the cards in sight exist, a season may have hundreds. While the page is scrolled
    // those that left at one end come back at the other.
    Item {
        id:all;objectName:"allEpisodes";visible:reel.unfolded;width:parent.width
        readonly property int columns:Math.max(1,Math.floor((width+reel.space)/(reel.cardW*.86+reel.space)))
        readonly property int cell:Math.floor((width-(columns-1)*reel.space)/columns)
        readonly property int step:Math.round(cell*reel.cardH/reel.cardW)+25+10
        property int first:0
        readonly property int pool:!reel.unfolded?0:Math.min(reel.entries.length,columns*(Math.ceil((reel.view?.height||600)/step)+2))
        height:Math.max(1,Math.ceil(reel.entries.length/columns))*step-10
        function place(){
            if(!reel.unfolded||!reel.view)return
            const over=reel.view.contentY-mapToItem(reel.view.contentItem,0,0).y
            first=columns*Math.max(0,Math.floor(over/step))
        }
        function show(n){
            const y=mapToItem(reel.view.contentItem,0,0).y+Math.floor(n/columns)*step,v=reel.view
            v.contentY=Math.max(0,Math.min(v.contentHeight-v.height,Math.max(y+step+8-v.height,Math.min(v.contentY,y-8))))
        }
        function cardAt(n){for(let i=0;i<cards.count;++i)if(cards.itemAt(i).index===n)return cards.itemAt(i);return null}
        onStepChanged:Qt.callLater(place)
        Connections {target:reel.unfolded?reel.view:null;function onContentYChanged(){all.place()}function onHeightChanged(){all.place()}}
        Repeater {
            id:cards;model:all.pool
            EpisodeCard {
                required property int modelData
                index:all.first+((modelData-all.first)%all.pool+all.pool)%all.pool
                host:reel;entry:reel.entries[index]||({files:[],label:""});wide:all.cell
                visible:index<reel.entries.length;sighted:reel.unfolded&&visible
                x:index%all.columns*(all.cell+reel.space);y:Math.floor(index/all.columns)*all.step
            }
        }
    }
    B.ActionMenu {
        id:more
        readonly property bool absent:!!reel.page.file?.absent
        Controls.MenuItem {text:more.absent?"搜索资源":"播放";enabled:!more.absent||reel.page.searchEnabled;onTriggered:reel.page.play()}
        Controls.MenuItem {visible:reel.online;height:visible?implicitHeight:0;text:reel.page.webEntry?.watched?"撤销已看过":"标为已看过"
            onTriggered:reel.page.provider.webPart(reel.page.file.ident,reel.page.webEntry.url,reel.page.webEntry.watched?"undo":"mark")}
        Controls.MenuItem {visible:reel.online;height:visible?implicitHeight:0;text:"修正分集…";onTriggered:Qt.callLater(()=>reel.page.provider.webPart(reel.page.file.ident,reel.page.webEntry.url,"edit"))}
        Controls.MenuItem {visible:reel.online;height:visible?implicitHeight:0;text:"复制地址";onTriggered:reel.page.provider.webPart(reel.page.file.ident,reel.page.webEntry.url,"copy")}
        Controls.MenuItem {visible:!reel.online&&!more.absent;height:visible?implicitHeight:0;text:"打开所在文件夹";onTriggered:reel.page.action("folder",reel.page.selectedId)}
        Controls.MenuItem {visible:!reel.online&&!more.absent;height:visible?implicitHeight:0;text:"管理这一集…";onTriggered:reel.page.manageFile(reel.page.selectedId)}
    }
    HoverHandler {id:near}
    component Arrow:B.Btn {
        property int way:1
        width:32;height:48;y:(reel.cardH-height)/2;rounding:9;kind:"normal";size:16;focusPolicy:Qt.NoFocus;z:2
        fill:B.Theme.day?"#f2ffffff":"#e6171c28";symbol:way>0?"right":"left"
        opacity:near.hovered?1:0;visible:opacity>0&&!reel.unfolded&&reel.overlong&&(way>0?!line.atXEnd:!line.atXBeginning)
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
        onClicked:line.go(line.contentX+way*line.width*.8)
    }
    Arrow {way:-1;x:4}
    Arrow {x:reel.width-width-4}
}
