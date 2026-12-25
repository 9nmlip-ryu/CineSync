import QtQuick
import QtQuick.Controls.Basic
import "qrc:/ui" as B

// The library in the side bar of the shell. Folded it is one row like the folded cards
// of voice and film, and says only what matters most just now.
FocusScope {
    id:side
    objectName:"librarySide"
    property var provider:null
    property bool folded:false
    property bool onPage:false       // the page of the library is open, the list cannot fold
    property bool quiet:false        // no posters come out: beside the film, in the small window
    property bool awake:true
    readonly property var shelf:provider&&visible_?provider.shelf:null
    property bool visible_:false
    signal open(string id)           // a work, "" the page itself
    signal section(string name)      // downloads
    signal fold(bool on)
    onProviderChanged:{attach();count()}
    function attach(){
        if(!provider)return
        if(!provider.shelf)provider.shelf=Qt.createComponent("qrc:/Shelf.qml").createObject(provider,{provider:provider})
        visible_=true
    }
    property bool counted:false
    readonly property bool wants:visible&&visible_
    onWantsChanged:count()
    function count(){if(!provider?.shelf||wants===counted)return;counted=wants;provider.shelf.users+=wants?1:-1}
    Component.onCompleted:{attach();count()}
    Component.onDestruction:{if(counted&&provider?.shelf)--provider.shelf.users;if(provider?.shelf)provider.shelf.listed=false}
    Binding {target:side.shelf;when:!!side.shelf;property:"listed";value:side.visible&&!side.folded&&side.onPage}
    Connections {target:side.shelf;function onFocusList(){side.focusSearch()}}
    function focusSearch(){query.forceActiveFocus();query.selectAll()}
    readonly property var groups:{
        if(!shelf||folded)return []
        const names=["番剧","剧集","电影","其他"],by=({})
        for(const w of shelf.items){const g=shelf.groupOf(w);(by[g]=by[g]||[]).push(w)}
        const out=[]
        if(shelf.kept?.length){names.push("已归档");by["已归档"]=shelf.kept}
        for(const g of names)if(by[g]){
            const shut=!!shelf.folded[g]&&!shelf.query
            out.push({key:"g/"+g,head:g,count:by[g].length,shut:shut})
            if(!shut)for(const w of by[g])out.push({key:"w/"+w.id,work:w})
        }
        return out
    }
    KeptMenu {id:keptMenu;provider:side.provider;onOpen:id=>side.open(id)}
    // ---- one row
    B.Btn {
        id:row;objectName:"librarySideRow"
        anchors.fill:parent;rounding:16;visible:opacity>0;enabled:side.folded;opacity:side.folded?1:0;fill:"transparent"
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:side.folded?230:120}}
        Accessible.name:"展开影视库，"+(side.shelf?.word||"")
        onClicked:side.fold(false)
        contentItem:Item {
            B.Icon {x:15;anchors.verticalCenter:parent.verticalCenter;name:"library";size:22;tint:B.Theme.dim}
            Column {
                x:49;anchors.verticalCenter:parent.verticalCenter;width:parent.width-x-fan.width-22;spacing:1
                B.Txt {text:"影视库";font.pixelSize:15;font.bold:true}
                B.Txt {width:parent.width;text:side.shelf?.word||"";font.pixelSize:13;color:B.Theme.dim}
            }
            Item {
                id:fan;width:66;height:46;anchors.right:parent.right;anchors.rightMargin:12;anchors.verticalCenter:parent.verticalCenter
                visible:side.width>250
                Repeater {
                    model:side.folded&&side.shelf?.works?side.shelf.works.filter(w=>!w.absent&&!!side.shelf.artOf(w).cover).sort((a,b)=>b.latest-a.latest).slice(0,3).reverse():[]
                    Picture {
                        required property var modelData
                        required property int index
                        readonly property real way:index-1
                        x:19+way*(row.hovered?19:16);y:2-(row.hovered?1:0);width:28;height:42;radius:4;transformOrigin:Item.Bottom;antialiasing:true
                        rotation:way*(row.hovered?16:12)+1
                        Behavior on x {enabled:!B.Theme.still;NumberAnimation {duration:230;easing.type:Easing.OutCubic}}
                        Behavior on rotation {enabled:!B.Theme.still;NumberAnimation {duration:230;easing.type:Easing.OutCubic}}
                        art:side.shelf?side.shelf.artOf(modelData):null
                    }
                }
            }
            Rectangle {
                visible:!!side.shelf?.running.length;x:14;width:parent.width-28;height:2.5;radius:1.2;anchors.bottom:parent.bottom;color:B.Theme.edge
                Rectangle {height:parent.height;radius:1.2;color:B.Theme.brand;width:parent.width*(side.shelf?.loaded||0)}
            }
        }
    }
    // ---- the list
    Item {
        id:body;anchors.fill:parent;anchors.margins:9;visible:opacity>0;opacity:side.folded?0:1;enabled:!side.folded
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:side.folded?120:260}}
        HoverHandler {id:near}
        Item {
            id:head;width:parent.width;height:36
            Row {
                x:10;height:parent.height;spacing:7
                B.Txt {objectName:"librarySideTitle";text:"影视库";font.pixelSize:16;font.bold:true;height:parent.height}
                B.Txt {text:"·  本地资源";color:B.Theme.dim;height:parent.height}
            }
            TapHandler {enabled:!side.onPage;onDoubleTapped:side.fold(true)}
            B.Btn {
                objectName:"foldLibrary";anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;width:28;height:28
                visible:!side.onPage;opacity:near.hovered||visualFocus?1:0;symbol:"up";size:15;ink:B.Theme.dim
                tip:"折叠卡片，也可以双击卡片顶端";onClicked:side.fold(true)
            }
        }
        B.Btn {
            id:homeKey;objectName:"libraryHome";y:42;width:parent.width;height:38;alignLeft:true
            readonly property bool now:side.onPage&&!!side.shelf&&!side.shelf.chosen&&side.shelf.atHome
            symbol:"layout";text:"主页";fill:now?B.Theme.selected:"transparent";ink:now?B.Theme.accent:B.Theme.ink
            onClicked:{if(side.shelf)side.shelf.chosen="";side.open("")}
        }
        FindBox {id:query;objectName:"librarySideQuery";y:86;width:parent.width;shelf:side.shelf
            onAccepted:{const first=side.shelf?.items[0]||side.shelf?.kept?.[0];if(first)side.open(first.id)}
            onDown:{list.forceActiveFocus();if(list.currentIndex<0)list.currentIndex=0}
        }
        ListView {
            id:list;objectName:"librarySideList"
            anchors {top:query.bottom;topMargin:4;left:parent.left;right:parent.right;bottom:loads.top;bottomMargin:4}
            clip:true;boundsBehavior:Flickable.StopAtBounds;activeFocusOnTab:true
            ScrollBar.vertical:B.Scroll {}
            onContentYChanged:side.hush()
            Keys.onPressed:e=>{
                const n=groupsModel.count
                if(e.key===Qt.Key_Down||e.key===Qt.Key_Up){
                    const to=currentIndex+(e.key===Qt.Key_Down?1:-1)
                    if(to<0){query.forceActiveFocus();currentIndex=-1}else if(to<n)currentIndex=to
                }else if(e.key===Qt.Key_Return||e.key===Qt.Key_Enter||e.key===Qt.Key_Space)currentItem?.act()
                else return
                e.accepted=true
            }
            model:StableRows {id:groupsModel;entries:side.groups;keyField:"key"}
            delegate:Item {
                id:line
                required property string rowKey
                required property int index
                readonly property var entry:groupsModel.byKey[rowKey]||{}
                readonly property var work:entry.work||null
                readonly property bool here:!!work&&side.onPage&&work.id===side.shelf?.chosen
                readonly property var now:work&&!work.absent&&side.shelf?side.shelf.nowOf(work):null
                readonly property bool fresh:!!work&&!!side.shelf?.fresh[work.id]
                width:list.width;height:work?42:32
                objectName:work?"librarySideWork"+index:"librarySideGroup"+index
                readonly property bool under:over.hovered&&!grip.moved
                onUnderChanged:{
                    if(!line.work||!side.shelf)return
                    if(under){side.shelf.lit=line.work.id;side.deal(line,line.work)}
                    else{if(side.shelf.lit===line.work.id)side.shelf.lit="";side.gone(line)}
                }
                HoverHandler {id:over}
                Accessible.role:Accessible.ListItem;Accessible.name:work?work.title:entry.head||""
                function act(){
                    if(work){side.hush(true);side.open(work.id);return}
                    const next=Object.assign({},side.shelf.folded);next[entry.head]=!next[entry.head];side.shelf.folded=next
                }
                Rectangle {
                    anchors.fill:parent;radius:9;visible:!!line.work;color:line.here?B.Theme.selected:line.under?B.Theme.hover:"transparent"
                    border.color:B.Theme.accent;border.width:list.activeFocus&&list.currentIndex===line.index?1:0
                    Behavior on color {ColorAnimation {duration:B.Theme.fast}}
                }
                Row {
                    visible:!line.work;x:9;height:parent.height;spacing:7
                    B.Icon {anchors.verticalCenter:parent.verticalCenter;name:line.entry.shut?"right":"down";size:13;tint:B.Theme.dim}
                    B.Txt {height:parent.height;text:line.entry.head||"";font.pixelSize:12;color:over.hovered?B.Theme.ink:B.Theme.dim}
                    B.Txt {height:parent.height;text:String(line.entry.count||"");font.pixelSize:12;color:B.Theme.dim;opacity:.75}
                }
                Picture {x:9;y:3;width:24;height:36;radius:4;visible:!!line.work;grey:!!line.work?.absent;opacity:grey?.8:1;art:line.work&&side.shelf?side.shelf.artOf(line.work):null}
                B.Marquee {
                    visible:!!line.work;x:44;height:parent.height;width:parent.width-x-10-(tail.width?tail.width+8:0)-(line.fresh?15:0)
                    text:line.work?.title||"";color:line.here?B.Theme.accent:line.work?.absent?B.Theme.dim:B.Theme.ink;font.pixelSize:14
                }
                Rectangle {visible:line.fresh;width:7;height:7;radius:3.5;color:B.Theme.brand;anchors.verticalCenter:parent.verticalCenter;x:parent.width-width-11-(tail.width?tail.width+8:0)}
                B.Txt {
                    id:tail;visible:!!text;anchors.right:parent.right;anchors.rightMargin:11;height:parent.height;font.pixelSize:12;color:B.Theme.dim
                    text:!line.now||!(line.now.left||line.fresh)?"":line.now.label||(line.now.share>0?Math.round(100*line.now.share)+"%":"")
                }
                MouseArea {
                    anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;cursorShape:Qt.PointingHandCursor
                    onClicked:m=>{
                        if(m.button===Qt.LeftButton){line.act();return}
                        if(line.work?.absent){side.hush(true);keptMenu.present(line.work)}
                        else if(line.work){side.hush(true);side.provider.request("work",line.work.id,line.work.files[0].ident)}
                    }
                }
            }
            Column {
                id:none;anchors.horizontalCenter:parent.horizontalCenter;y:28;visible:!list.count;spacing:10
                // Beside its page the sign is there already.
                readonly property bool reading:!side.shelf?.works.length&&!!side.provider?.working
                Searching {running:none.visible&&none.reading&&!side.onPage;side:30;anchors.horizontalCenter:parent.horizontalCenter}
                B.Txt {color:B.Theme.dim;font.pixelSize:13;text:side.shelf?.works.length?"没有匹配的作品":none.reading?"正在识别作品":"还没有作品"}
            }
        }
        // A drag looks for nothing under the pointer, and lets go of what it had found. It is
        // watched from above the rows, whose own click would keep the press to itself.
        Item {
            anchors.fill:list
            PointHandler {
                id:grip
                readonly property bool dragging:active&&(list.dragging||Math.abs(point.position.x-point.pressPosition.x)+Math.abs(point.position.y-point.pressPosition.y)>Application.styleHints.startDragDistance)
                property bool moved:false
                onDraggingChanged:if(dragging)moved=true
                onActiveChanged:if(!active)moved=false
                onMovedChanged:if(moved)side.hush(true)
            }
        }
        // Only as long as something is coming in, and not beside the page that shows it.
        Column {
            id:loads;objectName:"librarySideLoads"
            anchors {left:parent.left;right:parent.right;bottom:add.top;bottomMargin:4}
            readonly property var all:side.folded||side.onPage&&side.shelf?.onDownloads?[]:side.shelf?.loads||[]
            visible:all.length>0;height:visible?implicitHeight:0;spacing:2
            Rectangle {width:parent.width;height:1;color:B.Theme.line}
            Item {width:1;height:3}
            Repeater {
                model:loads.all.length>3?2:loads.all.length
                B.Btn {
                    id:job
                    required property int index
                    readonly property var row:loads.all[index]||({})
                    readonly property var known:side.shelf&&row.title?side.shelf.nameOf(row):({title:"",work:null})
                    width:loads.width;height:44;Accessible.name:known.title
                    onClicked:known.work?side.open(known.work.id):side.section("downloads")
                    contentItem:Item {
                        B.Icon {x:11;anchors.verticalCenter:parent.verticalCenter;name:"importFile";size:16;tint:B.Theme.accent}
                        B.Txt {x:38;y:5;width:parent.width-x-54;text:job.known.title;font.pixelSize:13}
                        Rectangle {x:38;y:29;width:parent.width-x-54;height:3;radius:1.5;color:B.Theme.edge
                            Rectangle {height:3;radius:1.5;color:B.Theme.brand;width:parent.width*(job.row.fraction||0)}}
                        B.Txt {anchors.right:parent.right;anchors.rightMargin:11;height:parent.height;font.pixelSize:12;color:B.Theme.dim
                            text:job.row.active?Math.floor(100*(job.row.fraction||0))+"%":job.row.queuePosition?"等待":"已暂停"}
                    }
                }
            }
            B.Btn {visible:loads.all.length>3;width:parent.width;height:28;alignLeft:true;pixels:12;ink:B.Theme.dim;text:"还有 "+(loads.all.length-2)+" 项";onClicked:side.section("downloads")}
        }
        B.Btn {
            id:add;objectName:"librarySideAdd";anchors.bottom:parent.bottom;width:parent.width;height:38;alignLeft:true
            symbol:"plus";text:"添加资源或目录";onClicked:addMenu.popup(0,-addMenu.implicitHeight-4)
            AddMenu {id:addMenu;provider:side.provider}
        }
    }
    // ---- the drawn card: comes out of the side bar face down and turns over. It can only
    // be looked at, the pointer goes through it.
    property var hot:null
    property Item hotRow:null
    function deal(row,work){
        cool.stop();if(hot===work)return
        if(quiet||!awake||side.onPage&&shelf?.chosen===work.id){hush(true);return}
        warm.row=row;warm.work=work;warm.interval=hot?45:130;warm.restart()
    }
    // The next row may have been entered before this one was left.
    function gone(row){if(!warm.running||warm.row===row)hush()}
    function hush(now){warm.stop();if(now){hot=null;cool.stop()}else if(hot)cool.restart()}
    onVisibleChanged:if(!visible)hush(true)
    Timer {id:warm;property Item row;property var work;onTriggered:{side.hotRow=warm.row;side.hot=warm.work}}
    Timer {id:cool;interval:30;onTriggered:side.hot=null}
    Item {
        id:deck;parent:side.Overlay.overlay?.parent??null;z:9;clip:true;visible:!!side.hot||away.running
        readonly property point edge:{const h=side.hot;return visible&&parent?side.mapToItem(parent,side.width+11,0):Qt.point(0,0)}
        x:edge.x;y:0;width:300;height:parent?.height||0
        property var shown:null
        property real t:0
        property real at:0            // level with the row
        property real rest:0          // where it stays
        Connections {
            target:side
            function onHotChanged(){
                if(side.hot){
                    away.stop();deck.shown=side.hot
                    const at=side.hotRow?.mapToItem(deck.parent,0,side.hotRow.height/2).y||0
                    // Every row has its own height for it: beside the row in the middle of the
                    // window, drawn in little by little towards the edges.
                    const top=48,room=Math.max(286,deck.height-12-top)
                    deck.at=at-142
                    deck.rest=at-285*Math.max(0,Math.min(1,(at-top)/room))
                    if(B.Theme.still)deck.t=1;else come.restart()
                }else{come.stop();if(B.Theme.still)deck.t=0;else away.restart()}
            }
        }
        NumberAnimation {id:come;target:deck;property:"t";from:0;to:1;duration:500;easing.type:Easing.OutCubic}
        NumberAnimation {id:away;target:deck;property:"t";to:0;duration:130;easing.type:Easing.InCubic}
        Item {
            id:flying;objectName:"librarySidePoster";x:14-215*(1-deck.t);y:deck.rest+(deck.at-deck.rest)*(1-deck.t);width:190;height:285
            readonly property real angle:away.running?0:-180*(1-Math.max(0,Math.min(1,(deck.t-.3)/.7)))
            rotation:-7*(1-deck.t);scale:.88+.12*deck.t
            transform:Rotation {origin.x:95;origin.y:142;axis {x:0;y:1;z:0}angle:flying.angle}
            Rectangle {x:-4;y:4;width:parent.width+8;height:parent.height+6;radius:15;color:"#000000";opacity:.3}
            Picture {anchors.fill:parent;radius:11;visible:flying.angle>-90;art:deck.shown&&side.shelf?side.shelf.artOf(deck.shown):null}
            Rectangle {
                anchors.fill:parent;radius:11;visible:flying.angle<=-90;border.color:"#2bffffff"
                gradient:Gradient {GradientStop {position:0;color:"#24344f"}GradientStop {position:1;color:"#121a29"}}
                Rectangle {anchors.fill:parent;anchors.margins:9;radius:6;color:"transparent";border.color:"#30ffffff"}
                B.Icon {anchors.centerIn:parent;name:"library";size:64;tint:"#ebf4f6fa"}
            }
        }
    }
}
