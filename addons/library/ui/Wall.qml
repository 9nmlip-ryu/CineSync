import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// The start page of the library: what came out this week, and every work as a poster.
FocusScope {
    id:wall
    required property var page       // Library.qml
    readonly property var shelf:page.shelf
    readonly property var items:page.items
    readonly property var kept:page.kept     // their files are gone, they stand below the others
    readonly property bool named:!shelf?.listed
    // Without the list beside it the wall has the way to add something: an empty poster in
    // the first place, unless something is searched for.
    readonly property bool adds:named&&items.length+kept.length>0&&!page.committedQuery
    readonly property var cells:adds?[{id:"+"}].concat(items):items
    function focusSearch(){grid.scrolled=false;grid.toTop();grid.headerItem.field.forceActiveFocus();grid.headerItem.field.selectAll()}
    property alias view:grid
    property var picks:({})
    function reveal(id){const n=cells.findIndex(w=>w.id===id);if(n<0){grid.footerItem.show(kept.findIndex(w=>w.id===id));return}grid.positionViewAtIndex(n,GridView.Contain);grid.scrolled=!grid.atYBeginning}
    function tileOf(id){
        const n=cells.findIndex(w=>w.id===id),cell=n<0?grid.footerItem.cellOf(kept.findIndex(w=>w.id===id)):grid.itemAtIndex(n)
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
        model:StableRows {id:rows;entries:wall.cells}
        Keys.onPressed:e=>{
            if(e.key===Qt.Key_Down&&wall.kept.length&&Math.floor(currentIndex/columns)===Math.floor((count-1)/columns)){footerItem.enter();e.accepted=true;return}
            const w=wall.cells[currentIndex];if(!w)return
            if(w.id==="+"){if(e.key===Qt.Key_Enter||e.key===Qt.Key_Return){currentItem.add();e.accepted=true}return}
            if(e.key===Qt.Key_Menu||e.key===Qt.Key_F10&&(e.modifiers&Qt.ShiftModifier))wall.page.manageWork(w)
            else if(e.key===Qt.Key_Enter||e.key===Qt.Key_Return)wall.page.activate(w,currentItem?.poster)
            else return
            e.accepted=true
        }
        header:Column {
            property alias field:find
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
            Item {
                width:parent.width;height:wall.named?46:38
                FindBox {
                    id:find;objectName:"libraryFind";visible:wall.named;shelf:wall.shelf
                    anchors.right:parent.right;width:Math.max(150,Math.min(240,parent.width*.4))
                    onAccepted:{const first=wall.items[0]||wall.kept[0];if(first)wall.page.choose(first.id)}
                    onDown:{grid.currentIndex=wall.adds?1:0;grid.forceActiveFocus()}
                }
                Row {
                    spacing:9;y:wall.named?3:0
                    B.Txt {objectName:"wallTitle";text:[wall.page.filterName==="全部影片"?"":wall.page.filterName,!wall.shelf||wall.shelf.kind==="全部"?"":wall.shelf.kind,wall.shelf?.open?"没看完":""].filter(t=>!!t).join(" · ")||"全部作品";font.pixelSize:15;font.bold:true;height:30}
                    B.Txt {text:String(wall.items.length);color:B.Theme.dim;height:30}
                    B.Btn {objectName:"wallWiden";visible:!!wall.shelf?.narrowed;text:"清除筛选";pixels:12;height:29;ink:B.Theme.dim;onClicked:wall.shelf.widen()}
                    Searching {objectName:"libraryWaiting";running:wall.page.working&&wall.items.length>0;side:22;y:4}
                    B.Txt {objectName:"libraryStatus";text:wall.items.length||!wall.page.working?wall.page.status:"";color:B.Theme.dim;font.pixelSize:12;height:30;width:Math.min(implicitWidth,Math.max(0,grid.width-(wall.named?find.width+20:0)-260))}
                }
            }
        }
        // The works that are kept without their files. Only the rows in sight exist: this grid is
        // as high as the window at most and goes along with the page.
        footer:FocusScope {
            id:past;objectName:"wallKept"
            readonly property int lines:Math.ceil(wall.kept.length/grid.columns)
            readonly property int head:44
            width:grid.width;height:lines?head+lines*grid.cellHeight:0;visible:lines>0
            function enter(){old.currentIndex=Math.min(Math.max(0,grid.currentIndex)%grid.columns,wall.kept.length-1);old.forceActiveFocus();show(old.currentIndex)}
            function show(n){
                if(n<0)return
                const top=y+head+Math.floor(n/grid.columns)*grid.cellHeight
                grid.contentY=Math.max(Math.min(grid.contentY,top-14),top+grid.cellHeight-grid.height);grid.scrolled=true
            }
            function cellOf(n){return n<0?null:old.itemAtIndex(n)}
            Row {
                spacing:9;y:6;height:30
                B.Txt {text:"已归档";font.pixelSize:15;font.bold:true;height:30}
                B.Txt {objectName:"wallKeptCount";text:String(wall.kept.length);color:B.Theme.dim;height:30}
                B.Txt {text:"没有本地文件";color:B.Theme.dim;font.pixelSize:12;height:30}
            }
            GridView {
                id:old;objectName:"wallKeptGrid"
                readonly property real over:Math.max(0,Math.min(past.lines*cellHeight-height,grid.contentY-past.y-past.head))
                y:past.head+over;width:parent.width;height:Math.min(past.lines*cellHeight,grid.height+cellHeight);contentY:over
                cellWidth:grid.cellWidth;cellHeight:grid.cellHeight;interactive:false;cacheBuffer:0
                model:StableRows {id:oldRows;entries:wall.kept}
                Keys.onPressed:e=>{
                    const n=currentIndex+(({[Qt.Key_Left]:-1,[Qt.Key_Right]:1,[Qt.Key_Up]:-grid.columns,[Qt.Key_Down]:grid.columns})[e.key]||0),w=wall.kept[currentIndex]
                    if(n!==currentIndex){
                        if(n<0){grid.currentIndex=grid.count-1;grid.forceActiveFocus()}
                        else if(n<count){currentIndex=n;past.show(n)}
                    }else if(!w)return
                    else if(e.key===Qt.Key_Menu||e.key===Qt.Key_F10&&(e.modifiers&Qt.ShiftModifier))wall.page.manageWork(w)
                    else if(e.key===Qt.Key_Enter||e.key===Qt.Key_Return)wall.page.activate(w,currentItem?.poster)
                    else return
                    e.accepted=true
                }
                keyNavigationEnabled:false
                delegate:Item {
                    id:slot_
                    required property string rowKey
                    required property int index
                    readonly property var work:oldRows.byKey[rowKey]||null
                    property alias poster:oldPoster
                    width:grid.cellWidth;height:grid.cellHeight;z:oldPoster.taken?1:0
                    Poster {
                        id:oldPoster;objectName:"kept"+slot_.index;width:grid.cellWidth-14;activeFocusOnTab:false;grey:true;mark:"无本地文件"
                        art:slot_.work&&wall.shelf?wall.page.currentArt(slot_.work):null
                        say:slot_.work?.title||"";name:wall.named?say:"";sub:wall.named&&slot_.work?[slot_.work.year,slot_.work.series?slot_.work.episodes+" 集":slot_.work.category].filter(t=>!!t).join(" · "):""
                        lit:wall.shelf?.lit===slot_.rowKey||old.activeFocus&&old.currentIndex===slot_.index
                        peek:wall.page.peek;subject:slot_.work
                        onPicked:{old.currentIndex=slot_.index;wall.page.activate(slot_.work,oldPoster)}
                        onMenu:wall.page.manageWork(slot_.work)
                    }
                }
            }
        }
        delegate:Item {
            id:cell
            required property string rowKey
            required property int index
            readonly property bool adds:rowKey==="+"
            readonly property var work:adds?null:rows.byKey[rowKey]||null
            property alias poster:poster
            function add(){adding.item?.add()}
            width:grid.cellWidth;height:grid.cellHeight;z:poster.taken?1:0
            Loader {id:adding;active:cell.adds;sourceComponent:addTile}
            Poster {
                id:poster;objectName:"tile"+cell.index
                visible:!cell.adds;width:grid.cellWidth-14;activeFocusOnTab:false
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
            anchors.horizontalCenter:parent.horizontalCenter;y:Math.max(120,grid.height*.36);visible:!wall.items.length&&!wall.kept.length;spacing:14
            readonly property bool narrowed:!!wall.page.committedQuery||!!wall.shelf?.narrowed
            // The first directory is being read: nothing to show yet, but it is coming.
            readonly property bool reading:!narrowed&&wall.page.working
            Searching {objectName:"libraryReading";running:parent.reading;side:52;anchors.horizontalCenter:parent.horizontalCenter}
            B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:parent.narrowed?"没有匹配的作品":parent.reading?wall.page.status:"还没有作品";font.pixelSize:parent.reading?15:18;font.bold:!parent.reading}
            B.Btn {
                objectName:"emptyLibraryKey";visible:!parent.reading;anchors.horizontalCenter:parent.horizontalCenter;kind:parent.narrowed?"normal":"primary";text:parent.narrowed?"显示全部作品":"添加影片"
                onClicked:if(parent.narrowed){wall.shelf.query="";wall.shelf.widen()}else addMenu.popup(this,0,height+5)
            }
        }
    }
    Component {
        id:addTile
        B.Btn {
            id:slot;objectName:"addTile";width:grid.cellWidth-14;height:Math.round(width*1.5);rounding:9;focusPolicy:Qt.NoFocus
            fill:over.hovered?B.Theme.hover:"transparent";Accessible.name:"添加影片文件或目录"
            onClicked:add()
            HoverHandler {id:over}
            function add(){
                grid.currentIndex=0
                const at=over.hovered?over.point.position:Qt.point(12,12)
                addMenu.popup(slot,at.x,at.y)
            }
            contentItem:Item {
                Column {
                    anchors.centerIn:parent;spacing:6;width:parent.width-12
                    B.Icon {anchors.horizontalCenter:parent.horizontalCenter;name:"plus";size:28;tint:over.hovered?B.Theme.ink:B.Theme.dim}
                    B.Txt {width:parent.width;horizontalAlignment:Text.AlignHCenter;text:"添加影片";font.pixelSize:13;color:over.hovered?B.Theme.ink:B.Theme.dim}
                }
            }
            Rectangle {
                readonly property bool now:grid.activeFocus&&grid.currentIndex===0
                anchors.fill:parent;radius:9;color:"transparent";border.width:now?2.5:1;border.color:now?B.Theme.accent:B.Theme.edge
            }
        }
    }
    AddMenu {id:addMenu;provider:wall.page.provider}
}
