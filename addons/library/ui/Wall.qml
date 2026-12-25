import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// The start page of the library: what came out this week, and every work as a poster.
FocusScope {
    id:wall
    required property var page       // Library.qml
    readonly property var shelf:page.shelf
    readonly property var items:page.items
    readonly property bool named:!shelf?.listed
    property alias view:grid
    property var picks:({})
    function reveal(id){const n=items.findIndex(w=>w.id===id);if(n<0)return;grid.positionViewAtIndex(n,GridView.Contain);grid.scrolled=!grid.atYBeginning}
    function tileOf(id){
        const n=items.findIndex(w=>w.id===id),cell=n<0?null:grid.itemAtIndex(n)
        if(!cell)return null
        const y=cell.mapToItem(wall,0,0).y
        return y>-cell.height*.8&&y<wall.height-20?cell.poster:null
    }
    GridView {
        id:grid;objectName:"libraryWall"
        readonly property int side:wall.width<560?14:22
        readonly property int columns:Math.max(2,Math.floor((wall.width-2*side+14)/146))
        x:side;width:wall.width-side-8;height:wall.height
        topMargin:14;bottomMargin:26;clip:true;boundsBehavior:Flickable.StopAtBounds;activeFocusOnTab:true
        cellWidth:Math.floor((wall.width-2*side+14)/columns);cellHeight:Math.round((cellWidth-14)*1.5)+16+(wall.named?46:0)
        Controls.ScrollBar.vertical:B.Scroll {}
        keyNavigationEnabled:true
        // The news come a moment later and stand above the first row: whoever has not
        // scrolled yet still sees the top.
        property bool scrolled:false
        onMovementEnded:scrolled=!atYBeginning
        function toTop(){if(!scrolled)positionViewAtBeginning()}
        Connections {target:grid.headerItem;function onHeightChanged(){Qt.callLater(grid.toTop)}}
        model:StableRows {id:rows;entries:wall.items}
        Keys.onPressed:e=>{
            const w=wall.items[currentIndex];if(!w)return
            if(e.key===Qt.Key_Menu||e.key===Qt.Key_F10&&(e.modifiers&Qt.ShiftModifier))wall.page.manageWork(w)
            else if(e.key===Qt.Key_Enter||e.key===Qt.Key_Return)wall.page.activate(w,currentItem?.poster)
            else return
            e.accepted=true
        }
        header:Column {
            width:grid.width-14;spacing:0;bottomPadding:4
            Column {
                id:newsBox;objectName:"libraryNews"
                readonly property var news:wall.shelf?.news||({})
                readonly property var list:(news.rows||[]).slice(0,4)
                visible:list.length>0||!!news.failed;width:parent.width;bottomPadding:18;spacing:9
                B.Txt {text:"追番更新";font.pixelSize:15;font.bold:true;height:32}
                Rectangle {
                    visible:!newsBox.list.length&&!!newsBox.news.failed;width:parent.width;height:48;radius:12;color:"#1f6e82a0"
                    B.Icon {x:14;anchors.verticalCenter:parent.verticalCenter;name:"info";size:17;tint:B.Theme.dim}
                    B.Txt {x:42;height:parent.height;text:"暂时取不到更新时间";color:B.Theme.dim}
                    B.Btn {anchors.right:parent.right;anchors.rightMargin:10;anchors.verticalCenter:parent.verticalCenter;height:29;kind:"normal";pixels:12;text:"重试";onClicked:wall.page.diary.refresh()}
                }
                Grid {
                    id:newsGrid;width:parent.width;spacing:10
                    columns:width>=1010?4:width>600?2:1
                    Repeater {
                        model:newsBox.list.length
                        Rectangle {
                            id:item
                            required property int index
                            objectName:"news"+index
                            readonly property var row:newsBox.list[index]||({})
                            readonly property var work:wall.shelf?.byId[row.group]||null
                            readonly property bool slim:newsGrid.columns===4
                            width:(newsGrid.width-newsGrid.spacing*(newsGrid.columns-1))/newsGrid.columns;height:item.slim?72:79;radius:12
                            color:newsHover.hovered?"#336e82a0":"#1f6e82a0"
                            Behavior on color {ColorAnimation {duration:B.Theme.fast}}
                            HoverHandler {id:newsHover;cursorShape:item.work?Qt.PointingHandCursor:Qt.ArrowCursor}
                            TapHandler {onTapped:if(item.work)wall.page.activate(item.work)}
                            Picture {
                                x:8;y:8;width:item.slim?84:112;height:parent.height-16;radius:7;rim:false
                                art:{const a=item.work?wall.shelf.artOf(item.work):null;return ({title:"",cover:a?.still||a?.cover||""})}
                                opacity:item.row.how==="wait"||item.row.how==="find"?.6:1
                            }
                            Column {
                                x:item.slim?102:133;width:parent.width-x-12-(key.visible?key.width+8:say.visible?say.width+8:0);anchors.verticalCenter:parent.verticalCenter;spacing:1
                                B.Txt {width:parent.width;text:item.work?.title||item.row.title||"";font.pixelSize:15;font.bold:true}
                                B.Txt {width:parent.width;text:"第 "+item.row.episode+" 集";font.pixelSize:13}
                                B.Txt {width:parent.width;text:item.row.when||"";font.pixelSize:12;color:B.Theme.dim}
                            }
                            B.Btn {
                                id:key;anchors.right:parent.right;anchors.rightMargin:12;anchors.verticalCenter:parent.verticalCenter
                                visible:item.row.how==="play"||item.row.how==="find"&&wall.page.searchEnabled;height:29;kind:"normal";pixels:12;size:13
                                symbol:item.row.how==="play"?"play":"";text:item.row.how==="play"?"播放":"搜索资源"
                                onClicked:if(item.row.how==="play")wall.page.playEpisode(item.row.group,item.row.ident,item.row.season,item.row.episode);else wall.page.seek(item.row.title,item.row.season,item.row.episode,item.row.group)
                            }
                            B.Txt {id:say;visible:item.row.how==="load";anchors.right:parent.right;anchors.rightMargin:14;height:parent.height;font.pixelSize:12;color:B.Theme.accent
                                text:wall.shelf?.listed?"正在下载":"下载 "+Math.floor(100*(item.row.share||0))+"%"}
                        }
                    }
                }
            }
            Row {
                spacing:9;height:38
                B.Txt {objectName:"wallTitle";text:!wall.shelf||wall.shelf.kind==="全部"?wall.page.filterName==="全部影片"?"全部作品":wall.page.filterName:wall.shelf.kind;font.pixelSize:15;font.bold:true;height:30}
                B.Txt {text:String(wall.items.length);color:B.Theme.dim;height:30}
                B.Btn {visible:wall.page.filterName!=="全部影片";text:"清除筛选";pixels:12;height:29;ink:B.Theme.dim;onClicked:wall.page.action("clearFilter",0)}
                Searching {objectName:"libraryWaiting";running:wall.page.working&&wall.items.length>0;side:22;y:4}
                B.Txt {objectName:"libraryStatus";text:wall.items.length||!wall.page.working?wall.page.status:"";color:B.Theme.dim;font.pixelSize:12;height:30;width:Math.min(implicitWidth,Math.max(0,grid.width-260))}
            }
        }
        delegate:Item {
            id:cell
            required property string rowKey
            required property int index
            readonly property var work:rows.byKey[rowKey]||null
            property alias poster:poster
            width:grid.cellWidth;height:grid.cellHeight;z:poster.taken?1:0
            Poster {
                id:poster;objectName:"tile"+cell.index
                width:grid.cellWidth-14;activeFocusOnTab:false
                readonly property var now:cell.work&&wall.shelf?wall.shelf.nowOf(cell.work):null
                art:cell.work&&wall.shelf?wall.page.currentArt(cell.work):null
                say:cell.work?.title||"";name:wall.named?say:"";sub:wall.named&&cell.work?[cell.work.year,cell.work.series?cell.work.episodes+" 集":cell.work.web?"在线":cell.work.category].filter(t=>!!t).join(" · "):""
                share:now?.share||0;fresh:!!wall.shelf?.fresh[cell.rowKey]
                lit:wall.shelf?.lit===cell.rowKey||grid.activeFocus&&grid.currentIndex===cell.index
                peek:wall.page.peek;subject:cell.work
                onPicked:{grid.currentIndex=cell.index;wall.page.activate(cell.work,poster)}
                onMenu:wall.page.manageWork(cell.work)
            }
        }
        Column {
            anchors.horizontalCenter:parent.horizontalCenter;y:Math.max(120,grid.height*.36);visible:!wall.items.length;spacing:14
            readonly property bool narrowed:!!wall.page.committedQuery||wall.page.filterName!=="全部影片"||wall.shelf?.kind!=="全部"
            // The first directory is being read: nothing to show yet, but it is coming.
            readonly property bool reading:!narrowed&&wall.page.working
            Searching {objectName:"libraryReading";running:parent.reading;side:52;anchors.horizontalCenter:parent.horizontalCenter}
            B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:parent.narrowed?"没有匹配的作品":parent.reading?wall.page.status:"还没有作品";font.pixelSize:parent.reading?15:18;font.bold:!parent.reading}
            B.Btn {
                objectName:"emptyLibraryKey";visible:!parent.reading;anchors.horizontalCenter:parent.horizontalCenter;kind:parent.narrowed?"normal":"primary";text:parent.narrowed?"显示全部作品":"添加目录"
                onClicked:if(!parent.narrowed)wall.page.action("add",0);else{wall.shelf.query="";wall.shelf.kind="全部";if(wall.page.filterName!=="全部影片")wall.page.action("clearFilter",0)}
            }
        }
    }
}
