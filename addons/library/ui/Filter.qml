import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B
import "Asks.js" as Asks

// 筛选: everything the releases can be asked for, ticked group by group. The page behind
// follows at once.
C.Popup {
    id:box;objectName:"filterSheet"
    required property var host       // Result.qml
    readonly property var groups:visible?Asks.groups(host.all,host.st,host.own):[]
    readonly property bool wide:width>560
    // Two groups to a column, the traits in the last one.
    readonly property var columns:{
        const at={res:0,src:0,sub:1,aud:1,cod:2,team:2,on:3},out=[[],[],[],[]]
        for(const g of groups)out[at[g.key]].push(g)
        const full=out.filter(c=>c.length)
        return wide?full:full.reduce((two,c,i)=>{two[i%2]=two[i%2].concat(c);return two},[[],[]])
    }
    property bool adding:false
    parent:C.Overlay.overlay;anchors.centerIn:parent;modal:true;focus:true;padding:20;width:Math.min(740,(parent?.width||700)-24)
    onAboutToShow:adding=false
    enter:Transition {NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion}}
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}}
    background:Rectangle {color:B.Theme.card;radius:18;border.color:B.Theme.edge}
    C.Overlay.modal:Rectangle {color:"#8c050911"}
    contentItem:Column {
        spacing:12
        Item {
            width:parent.width;height:32
            B.Txt {height:32;text:"筛选";font.pixelSize:18;font.bold:true}
            B.Btn {anchors.right:parent.right;width:32;height:32;symbol:"close";size:16;tip:"关闭";onClicked:box.close()}
        }
        Flickable {
            id:sheet;width:parent.width;height:Math.min(contentHeight,Math.max(140,(box.parent?.height||600)-190));contentHeight:cols.height;clip:true;boundsBehavior:Flickable.StopAtBounds
            C.ScrollBar.vertical:B.Scroll {}
            Row {
                id:cols;width:parent.width;spacing:20
                readonly property real cell:(width-spacing*(box.columns.length-1)-6)/Math.max(1,box.columns.length)
                Repeater {
                    model:box.columns.length
                    Column {
                        id:col
                        required property int index
                        width:cols.cell;spacing:12
                        Repeater {
                            model:box.columns[col.index]?.length||0
                            Column {
                                id:part
                                required property int index
                                readonly property var group:box.columns[col.index]?.[index]||({items:[]})
                                width:col.width
                                B.Txt {text:part.group.name||"";height:28;font.pixelSize:13;font.bold:true;color:B.Theme.dim}
                                Repeater {
                                    model:part.group.items.length
                                    C.AbstractButton {
                                        id:tick
                                        required property int index
                                        readonly property var item:part.group.items[index]||({value:"",left:0,on:false})
                                        objectName:"ask-"+item.value;width:part.width;height:30;hoverEnabled:true;enabled:item.on||item.left>0;opacity:enabled?1:.42
                                        Accessible.role:Accessible.CheckBox;Accessible.name:item.value;Accessible.checked:item.on
                                        HoverHandler {cursorShape:Qt.PointingHandCursor}
                                        background:Rectangle {radius:8;color:tick.hovered?B.Theme.hover:"transparent";border.color:tick.visualFocus?B.Theme.accent:"transparent"}
                                        contentItem:Item {
                                            Rectangle {x:4;anchors.verticalCenter:parent.verticalCenter;width:18;height:18;radius:5;color:tick.item.on?B.Theme.brand:"transparent";border.color:tick.item.on?B.Theme.brand:B.Theme.dim
                                                B.Icon {anchors.centerIn:parent;visible:tick.item.on;name:"check";size:13;tint:B.Theme.onBrand}}
                                            B.Txt {x:30;height:parent.height;width:parent.width-x-34;text:tick.item.value;font.pixelSize:14}
                                            B.Txt {visible:!drop.visible;anchors.right:parent.right;anchors.rightMargin:6;height:parent.height;text:tick.item.left;font.pixelSize:12;color:B.Theme.dim}
                                        }
                                        onClicked:box.host.turn(part.group.key,item.value)
                                        B.Btn {id:drop;visible:!!tick.item.own&&tick.hovered;anchors.right:parent.right;width:26;height:26;y:2;symbol:"close";size:12;tip:"删除标签";onClicked:box.host.dropOwn(tick.item.value)}
                                    }
                                }
                                B.Btn {objectName:"addTag";visible:part.group.key==="on"&&!box.adding;height:30;pixels:13;size:14;symbol:"plus";text:"添加标签";ink:B.Theme.accent;onClicked:{box.adding=true;own.clear();own.forceActiveFocus()}}
                                B.Field {
                                    id:own;objectName:"ownTag";visible:part.group.key==="on"&&box.adding;width:parent.width;height:32;maximumLength:20;placeholderText:"标签名";font.pixelSize:13
                                    function finish(){if(!box.adding)return;box.adding=false;box.host.addOwn(text)}
                                    onAccepted:finish()
                                    onActiveFocusChanged:if(!activeFocus)finish()
                                    Keys.onEscapePressed:box.adding=false
                                }
                            }
                        }
                    }
                }
            }
        }
        Item {
            width:parent.width;height:36
            B.Btn {height:36;kind:"normal";text:"清除筛选";enabled:box.host.any;onClicked:box.host.wipe()}
            B.Btn {objectName:"filterDone";anchors.right:parent.right;height:36;kind:"primary";text:box.host.base.length?"显示 "+box.host.base.length+" 个资源":"没有符合的资源";onClicked:box.close()}
        }
    }
}
