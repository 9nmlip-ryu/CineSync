pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A shortcut within the current voice server. Never join a channel on hover,
// wheel or keyboard navigation, even if the server updates the roster mid-gesture.
AbstractButton {
    id:picker
    objectName:"channelPicker"
    required property var shell
    property int pixels:20
    property color ink:Theme.ink
    readonly property var talk:shell.talk
    readonly property bool menuVisible:panel.visible
    readonly property bool shared:!!shell.room.online&&!!shell.room.mumble&&shell.room.mumbleChannel===talk.channel
    readonly property bool available:!!talk.online&&!talk.syncOnly&&!talk.guard&&!talk.moving&&!!talk.channels?.length
    text:talk.room||""
    implicitWidth:title.implicitWidth+23
    implicitHeight:Math.max(28,title.implicitHeight+2)
    containmentMask:Item {width:Math.min(picker.width,picker.implicitWidth);height:picker.height}
    padding:0
    hoverEnabled:true
    Accessible.name:text+"，切换语音频道"
    Accessible.description:menuVisible?"上下选择，回车切换，Esc 关闭":"展开当前服务器的频道列表"
    background:Rectangle {
        radius:Theme.cornerSmall;color:"transparent"
        border.color:picker.visualFocus?Theme.accent:"transparent"
    }
    contentItem:Item {
        Marquee {
            id:title
            width:Math.max(0,Math.min(implicitWidth,parent.width-(picker.available?23:0)))
            height:parent.height;text:picker.text;font.bold:true;font.pixelSize:picker.pixels;color:picker.ink
        }
        Icon {
            visible:picker.available&&parent.width>=23
            anchors.verticalCenter:parent.verticalCenter;x:title.width+5
            name:"down";size:17;tint:Theme.accent
            rotation:picker.menuVisible?180:0
            Behavior on rotation {NumberAnimation{duration:Theme.fast}}
        }
    }
    HoverHandler {cursorShape:picker.available?Qt.PointingHandCursor:Qt.ArrowCursor}
    // Let a wheel over the title scroll the open list, never the page
    // underneath it. Neither this nor ListView's own scrolling selects a row.
    WheelHandler {
        enabled:panel.visible
        target:null
        onWheel:event=>{
            const delta=event.pixelDelta.y||event.angleDelta.y*panel.rowHeight/120
            const bottom=list.originY+Math.max(0,list.contentHeight-list.height)
            list.contentY=Math.max(list.originY,Math.min(bottom,list.contentY-delta))
            event.accepted=true
        }
    }

    function openMenu(pinned=true){
        showDelay.stop();dismiss.stop()
        if(!visible||!enabled||!available)return
        panel.pinned=pinned
        if(panel.visible)return
        panel.origin=talk.channelTarget
        panel.open()
    }
    function closeMenu(){
        showDelay.stop();dismiss.stop()
        if(panel.visible)panel.close()
    }
    function select(row){
        if(!panel.visible||!row||!available||talk.channelTarget!==panel.origin)return
        const current=talk.channels.find(c=>c.id===row.id)
        if(!current||current.name!==row.name||current.parent!==row.parent)return
        closeMenu()
        if(current.id!==talk.channel)voice.changeChannel(current.id)
    }
    onClicked:if(menuVisible&&panel.pinned)closeMenu();else openMenu()
    Keys.onDownPressed:openMenu()
    Keys.onReturnPressed:openMenu()
    Keys.onEnterPressed:openMenu()
    onVisibleChanged:if(!visible)closeMenu()
    onEnabledChanged:if(!enabled)closeMenu()
    onAvailableChanged:if(!available)closeMenu()
    onTalkChanged:if(menuVisible&&talk.channelTarget!==panel.origin)closeMenu()
    onHoveredChanged:{
        if(hovered){
            dismiss.stop()
            if(!menuVisible&&available)showDelay.restart()
        }else{
            showDelay.stop()
            if(menuVisible&&!panel.pinned)dismiss.restart()
        }
    }
    Timer {id:showDelay;interval:160;onTriggered:if(picker.hovered)picker.openMenu(false)}
    Timer {
        id:dismiss;interval:260
        onTriggered:if(!picker.hovered&&!inside.hovered&&!panel.pinned&&!list.dragging&&!scroll.pressed)picker.closeMenu()
    }

    // Preserve the server's sibling order, including pins. Missing parents and
    // cyclic trees during a server refresh must not hide channels or loop.
    function channels(){
        const rows=[],all=talk.channels||[],byId=new Map(),children=new Map(),seen=new Set()
        for(const c of all)byId.set(c.id,{id:c.id,name:c.name,parent:c.parent,allowed:c.allowed,
                                        count:c.count,people:[]})
        for(const member of talk.all||[]){
            const dest=byId.get(member.channel)
            if(dest&&dest.people.length<4)dest.people.push(member)
        }
        const roots=[]
        for(const c of byId.values()){
            const owner=byId.get(c.parent)
            if(owner&&owner!==c){
                if(!children.has(owner.id))children.set(owner.id,[])
                children.get(owner.id).push(c)
            }
            else roots.push(c)
        }
        function branch(c,depth){
            if(seen.has(c.id)||depth>48)return
            seen.add(c.id)
            c.depth=depth
            rows.push(c)
            for(const child of children.get(c.id)||[])branch(child,depth+1)
        }
        for(const c of roots)branch(c,0)
        for(const c of byId.values())if(!seen.has(c.id))branch(c,0)
        return rows
    }
    Popup {
        id:panel;objectName:"channelPickerPopup"
        // Quick popups live on the overlay, outside card clips. An embedded
        // native player additionally needs its own popup window above it.
        popupType:desk.embedding.active?Popup.Window:Popup.Item
        property string origin:""
        property bool pinned:false
        readonly property int rowHeight:42
        readonly property int headerHeight:34
        readonly property int hintHeight:picker.shared?30:0
        readonly property int desiredHeight:16+headerHeight+(picker.talk.channels?.length||0)*rowHeight+hintHeight
        focus:true
        closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutsideParent
        padding:8;margins:8
        x:-8;y:picker.height+3
        width:Math.min(334,Math.max(0,(picker.Window.width||350)-16))
        height:Math.min(374,Math.max(0,(picker.Window.height||390)-16),desiredHeight)
        background:Rectangle {radius:14;color:Theme.card;border.color:Theme.edge}
        enter:Transition {NumberAnimation{property:"opacity";from:0;to:1;duration:Theme.fast}}
        onOpened:{
            list.currentIndex=Math.max(0,rows.order.indexOf(String(picker.talk.channel)))
            list.positionViewAtIndex(list.currentIndex,ListView.Contain)
            list.forceActiveFocus()
        }
        onClosed:{pinned=false;dismiss.stop()}
        contentItem:Item {
            HoverHandler {
                id:inside;blocking:false;margin:panel.padding+5
                onHoveredChanged:if(hovered)dismiss.stop();else if(panel.visible&&!panel.pinned)dismiss.restart()
            }
            RowLayout {
                id:header;x:9;width:parent.width-18;height:panel.headerHeight;spacing:7
                Icon {name:"network";size:15;tint:Theme.dim}
                Txt {Layout.fillWidth:true;text:picker.talk.title||"";font.bold:true;font.pixelSize:Theme.textSmall}
                Txt {text:list.count+" 个频道";color:Theme.dim;font.pixelSize:Theme.textCaption}
            }
            ListView {
                id:list;objectName:"channelPickerList"
                anchors.top:header.bottom;anchors.bottom:hint.top;width:parent.width
                clip:true;boundsBehavior:Flickable.StopAtBounds
                keyNavigationEnabled:true
                highlightMoveDuration:0
                ScrollBar.vertical:Scroll {id:scroll}
                function confirm(){picker.select(rows.byKey[rows.order[currentIndex]])}
                Keys.onReturnPressed:confirm()
                Keys.onEnterPressed:confirm()
                Keys.onSpacePressed:confirm()
                Keys.onEscapePressed:picker.closeMenu()
                Keys.onPressed:e=>{if(e.key===Qt.Key_Down||e.key===Qt.Key_Up)panel.pinned=true}
                model:StableRows {id:rows;entries:panel.visible?picker.channels():[]}
                delegate:AbstractButton {
                    id:option
                    required property string rowKey
                    readonly property var channel:rows.byKey[rowKey]||({})
                    readonly property bool current:channel.id===picker.talk.channel
                    readonly property bool cinema:current&&picker.shared
                    property var pressedRow
                    objectName:"channelPickerRow"+rowKey
                    // ScrollBar.size reads ListView's delegate geometry.
                    // Derive its gutter from the known row height instead.
                    width:panel.availableWidth-(panel.desiredHeight>panel.height?9:0);height:panel.rowHeight
                    hoverEnabled:true;focusPolicy:Qt.NoFocus
                    text:channel.name||""
                    Accessible.name:text+(current?"，当前语音频道":"")+(cinema?"，影厅":"")+"，"+(channel.count||0)+" 人"
                    onPressed:pressedRow=channel
                    onClicked:picker.select(pressedRow)
                    ToolTip.visible:hovered&&(label.truncated||channel.allowed===false)
                    ToolTip.text:text+(channel.allowed===false?" · 受限":"")
                    ToolTip.delay:550
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                    background:Rectangle {
                        radius:Theme.cornerControl
                        color:option.current?Theme.greenSoft:option.hovered?Theme.hover:"transparent"
                        border.color:panel.pinned&&option.ListView.isCurrentItem?Theme.accent:"transparent"
                    }
                    contentItem:RowLayout {
                        spacing:6
                        Icon {
                            Layout.leftMargin:8+Math.min(3,option.channel.depth||0)*10
                            name:"speaker";size:16;tint:option.current?Theme.green:Theme.dim
                        }
                        Txt {
                            id:label;Layout.fillWidth:true;text:option.text
                            color:option.current?Theme.green:Theme.ink;font.bold:option.current
                        }
                        Rectangle {
                            visible:option.cinema;implicitWidth:38;implicitHeight:21;radius:6;color:Theme.selected
                            Txt {anchors.centerIn:parent;text:"影厅";font.pixelSize:Theme.textCaption;color:Theme.accent}
                        }
                        Row {
                            spacing:-5
                            Repeater {
                                model:Math.min(option.channel.people?.length||0,option.width<270?2:option.cinema?3:4)
                                Rectangle {
                                    required property int index
                                    readonly property var member:option.channel.people?.[index]||({})
                                    width:23;height:23;radius:12;color:Theme.avatarColor(member,picker.talk)
                                    border.color:member.talking?Theme.speakerInk(member.id,picker.talk.session):option.current?Theme.greenSoft:Theme.card
                                    border.width:member.talking?2:1
                                    Txt {anchors.centerIn:parent;visible:photo.status!==Image.Ready;text:Theme.avatarText(parent.member,picker.talk);color:"white";font.pixelSize:text.length>1?9:12}
                                    Image {id:photo;anchors.centerIn:parent;width:15;height:15;sourceSize.width:40;source:parent.member.avatar?"data:image/jpeg;base64,"+parent.member.avatar:""}
                                }
                            }
                        }
                        Txt {
                            Layout.rightMargin:10;text:(option.channel.count||0)+" 人"
                            font.pixelSize:Theme.textSmall;color:option.current?Theme.green:Theme.dim
                        }
                    }
                }
            }
            Txt {
                id:hint;visible:picker.shared;x:8;width:parent.width-16;height:panel.hintHeight
                anchors.bottom:parent.bottom;text:"切换频道会离开当前影厅，在新频道寻找房间"
                color:Theme.dim;font.pixelSize:Theme.textCaption
            }
        }
    }
}
