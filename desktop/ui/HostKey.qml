pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

// The word 主控 in a card. For whoever leads it opens a small menu: who may
// control the film, and handing the lead on. It never leaves the card.
Item {
    id:key
    required property var room
    required property var talk
    property Item sheet:null         // the card
    property bool motion:true
    readonly property alias opened:menu.opened
    readonly property int spread:motion&&!Theme.still?165:0
    implicitWidth:button.implicitWidth-10;implicitHeight:24
    function close(){menu.close()}
    Btn {
        id:button;objectName:"cardHostKey"
        x:-5;implicitWidth:word.width+28;height:parent.height
        text:"主控";menu:true;pixels:13;ink:Theme.green;checked:false
        fill:menu.visible?Theme.hover:"transparent"
        tip:menu.visible?"":"主控权限："+(key.room.locked?"仅主控":"全员可控")
        TextMetrics {id:word;font.pixelSize:13;text:"主控"}
        Accessible.role:Accessible.ButtonMenu
        onClicked:if(menu.visible)menu.close();else{menu.byKeys=visualFocus;menu.open()}
    }
    Popup {
        id:menu;objectName:"cardHostMenu"
        popupType:desk.embedding.active?Popup.Window:Popup.Item
        property bool byKeys:false
        property string step:""      // "", who, sure
        property string targetUid
        property string targetName
        property point from
        readonly property var others:(key.room.members||[]).filter(p=>p.uid&&p.uid!==key.room.me&&p.uid!==key.room.leader)
        readonly property real below:(key.sheet?.height??400)-from.y-button.height-13
        readonly property bool upward:below<contentHeight+10&&from.y-13>below
        readonly property real free:Math.max(60,upward?from.y-13:below)
        function place(){if(key.sheet)from=button.mapToItem(key.sheet,0,0)}
        focus:true;padding:5
        closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutsideParent
        width:Math.min(216,(key.sheet?.width??230)-14)
        height:Math.min(free,contentHeight+10)
        x:Math.max(7,Math.min(from.x-3,(key.sheet?.width??230)-width-7))-from.x
        y:upward?-height-5:button.height+5
        contentHeight:step==="who"?30+36*others.length:step==="sure"?confirm.implicitHeight:72
        Behavior on contentHeight {enabled:menu.opened&&key.spread>0;NumberAnimation {duration:key.spread;easing.type:Easing.OutCubic}}
        background:Rectangle {radius:11;color:Theme.card;border.color:Theme.edge}
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:key.spread;easing.type:Easing.OutCubic}
            NumberAnimation {property:"scale";from:.985;to:1;duration:key.spread;easing.type:Easing.OutCubic}
        }
        exit:Transition {NumberAnimation {property:"opacity";to:0;duration:key.spread*2/3}}
        onAboutToShow:{step="";place()}
        onOpened:settle()
        onClosed:{step="";if(byKeys)button.forceActiveFocus(Qt.TabFocusReason)}
        onStepChanged:if(visible)Qt.callLater(settle)
        // The person may have left in the meantime.
        onOthersChanged:if(step==="sure"&&!others.some(p=>p.uid===targetUid)||step==="who"&&!others.length)step=""
        function rows(){
            const out=[],walk=item=>{for(const c of item.children){if(!c.visible||!c.enabled)continue;if(c.pickable)out.push(c);else walk(c)}}
            walk(pages);return out
        }
        function settle(){
            const all=rows(),at=step==="sure"?all.find(p=>p===no):all[0]
            if(at)at.forceActiveFocus(byKeys?Qt.TabFocusReason:Qt.OtherFocusReason)
        }
        function go(way){
            const all=rows(),i=all.findIndex(p=>p.activeFocus)
            byKeys=true
            if(all.length)all[(i+way+all.length)%all.length].forceActiveFocus(Qt.TabFocusReason)
        }
        contentItem:Item {
            id:pages;clip:true
            Keys.onDownPressed:menu.go(1)
            Keys.onUpPressed:menu.go(-1)
            Keys.onRightPressed:menu.go(1)
            Keys.onLeftPressed:menu.go(-1)
            component Choice:AbstractButton {
                id:entry
                property bool pickable:true
                property alias label:said.text
                property real inset:9
                width:parent?.width??0;height:36;opacity:enabled?1:.46
                Accessible.name:label
                Keys.onReturnPressed:click()
                Keys.onEnterPressed:click()
                HoverHandler {cursorShape:Qt.PointingHandCursor}
                background:Rectangle {radius:8;color:entry.hovered||entry.down||entry.visualFocus?Theme.hover:"transparent";border.width:entry.visualFocus?1:0;border.color:Theme.accent}
                Txt {id:said;x:entry.inset;height:36;width:parent.width-x-54+(entry.inset>9?44:0);font.pixelSize:13;elide:Text.ElideRight}
            }
            // Each look of the menu fades in where the last one stood.
            component Look:Item {
                property string name
                width:pages.width;visible:menu.step===name
                NumberAnimation on opacity {id:rise;running:false;from:0;to:1;duration:key.spread}
                onVisibleChanged:if(visible&&menu.opened&&key.spread)rise.restart();else opacity=1
            }
            Look {
                name:"";height:72
                Choice {
                    objectName:"hostEverybody";label:"全员可控";checkable:false
                    Accessible.role:Accessible.CheckBox;Accessible.checked:!key.room.locked
                    ToolTip.visible:hovered;ToolTip.delay:650;ToolTip.text:key.room.locked?"只有主控能播放、暂停和拖动进度":"大家都能播放、暂停和拖动进度"
                    onClicked:screening.setLocked(!key.room.locked)
                    SwitchBar {anchors.right:parent.right;anchors.rightMargin:8;y:7;checkable:false;checked:!key.room.locked;focusPolicy:Qt.NoFocus;onClicked:parent.clicked()}
                }
                Choice {
                    objectName:"hostHandOver";y:36;label:"转交主控";enabled:menu.others.length>0
                    onClicked:{menu.byKeys=visualFocus;menu.step="who"}
                    Icon {anchors.right:parent.right;anchors.rightMargin:9;y:11;name:"right";size:14;tint:Theme.dim}
                }
            }
            Look {
                name:"who";height:pages.height
                Txt {x:9;height:28;text:"转交给谁";font.pixelSize:12;color:Theme.dim}
                Flickable {
                    id:list;y:30;width:parent.width;height:Math.max(0,parent.height-30);clip:true;contentHeight:names.height;boundsBehavior:Flickable.StopAtBounds
                    ScrollBar.vertical:Scroll {}
                    Column {
                        id:names;width:parent.width
                        Repeater {
                            model:StableRows {id:heirs;keyField:"uid";entries:menu.others}
                            Choice {
                                id:heir
                                required property string rowKey
                                readonly property var who:heirs.byKey[rowKey]||({})
                                objectName:"hostHeir";inset:41;label:who.name||""
                                onClicked:{menu.byKeys=visualFocus;menu.targetUid=who.uid;menu.targetName=who.name||"";menu.step="sure"}
                                onActiveFocusChanged:if(activeFocus)list.contentY=Math.max(0,Math.min(Math.max(0,list.contentHeight-list.height),Math.max(y+36-list.height,Math.min(list.contentY,y))))
                                Portrait {x:7;y:4;scale:.86;member:Theme.roomIdentity(heir.who,key.room,key.talk);talk:key.talk;motion:false}
                            }
                        }
                    }
                }
            }
            Look {
                name:"sure";height:confirm.height
                Column {
                    id:confirm;width:parent.width;topPadding:7;bottomPadding:5;spacing:5
                    Txt {x:9;width:parent.width-18;text:"将主控交给 "+menu.targetName+"？";font.pixelSize:14;font.bold:true;wrapMode:Text.Wrap;elide:Text.ElideNone}
                    Txt {x:9;width:parent.width-18;text:"之后由对方决定谁能操控。";font.pixelSize:12;color:Theme.dim;wrapMode:Text.Wrap;elide:Text.ElideNone}
                    Item {
                        width:parent.width;height:40
                        Btn {
                            id:no;objectName:"hostKeep";property bool pickable:true
                            anchors.right:yes.left;anchors.rightMargin:8;y:6;height:32;width:60;kind:"normal";pixels:13;text:"取消"
                            Keys.onReturnPressed:click()
                            Keys.onEnterPressed:click()
                            onClicked:{menu.byKeys=visualFocus;menu.close()}
                        }
                        Btn {
                            id:yes;objectName:"hostGive";property bool pickable:true
                            anchors.right:parent.right;anchors.rightMargin:5;y:6;height:32;width:60;kind:"primary";pixels:13;text:"转交"
                            Keys.onReturnPressed:click()
                            Keys.onEnterPressed:click()
                            onClicked:{const uid=menu.targetUid;menu.byKeys=false;menu.close();screening.give(uid)}
                        }
                    }
                }
            }
        }
    }
    onVisibleChanged:if(!visible)menu.close()
    Connections {
        target:key.sheet;enabled:menu.visible
        function onWidthChanged(){menu.place()}
        function onHeightChanged(){menu.place()}
    }
}
