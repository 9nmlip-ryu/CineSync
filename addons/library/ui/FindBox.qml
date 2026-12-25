import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// Search among the works on this computer. How they are sorted and narrowed is in here too.
FocusScope {
    id:box
    property var shelf:null
    property alias text:query.text
    signal accepted()
    signal down()
    implicitHeight:36;implicitWidth:230
    function selectAll(){query.selectAll()}
    function commit(){
        delay.stop()
        if(!query.inputMethodComposing&&shelf&&shelf.query!==query.text)shelf.query=query.text
    }
    onShelfChanged:if(shelf&&query.text!==shelf.query)query.text=shelf.query
    Connections {target:box.shelf;function onQueryChanged(){if(query.text!==box.shelf.query)query.text=box.shelf.query}}
    Rectangle {anchors.fill:parent;radius:10;color:B.Theme.over?B.Theme.over(B.Theme.field,.6):B.Theme.field;border.color:query.activeFocus?B.Theme.accent:B.Theme.edge}
    B.Icon {x:11;anchors.verticalCenter:parent.verticalCenter;name:"chatFind";size:15;tint:B.Theme.dim}
    TextInput {
        id:query;objectName:"libraryQuery";focus:true
        anchors {fill:parent;leftMargin:35;rightMargin:clear.visible?60:36}
        clip:true;font.pixelSize:13;color:B.Theme.ink;verticalAlignment:TextInput.AlignVCenter;selectByMouse:true;selectionColor:B.Theme.deep
        Accessible.name:"搜索本地资源"
        onTextChanged:if(!inputMethodComposing){if(!activeFocus||!text)box.commit();else delay.restart()}
        onInputMethodComposingChanged:if(inputMethodComposing)delay.stop();else delay.restart()
        onAccepted:if(!inputMethodComposing){box.commit();box.accepted()}
        Keys.onDownPressed:box.down()
        Keys.onEscapePressed:e=>{if(text)clear();else e.accepted=false}
        B.Txt {anchors.fill:parent;text:"搜索片名、年份、地区";color:B.Theme.dim;font.pixelSize:13;visible:!query.text&&!query.preeditText}
    }
    Timer {id:delay;interval:130;onTriggered:box.commit()}
    B.Btn {id:clear;visible:!!query.text;anchors.right:order.left;anchors.verticalCenter:parent.verticalCenter;width:26;height:28;symbol:"close";size:13;ink:B.Theme.dim;tip:"清除搜索";onClicked:{query.clear();query.forceActiveFocus()}}
    B.Btn {
        id:order;objectName:"libraryOrder";anchors.right:parent.right;anchors.rightMargin:4;anchors.verticalCenter:parent.verticalCenter;width:28;height:28;rounding:7
        readonly property bool narrowed:!!box.shelf&&(box.shelf.kind!=="全部"||(box.shelf.provider?.filter||"全部影片")!=="全部影片")
        symbol:"drops";size:16;tip:"排序和筛选";ink:narrowed?B.Theme.accent:B.Theme.dim;fill:narrowed?B.Theme.selected:"transparent"
        onClicked:orders.popup(0,height+5)
        B.ActionMenu {
            id:orders
            Head {text:"排序"}
            Repeater {model:box.shelf?.sorts||[];Pick {required property string modelData;required property int index;text:modelData;on:box.shelf?.sort===index;onTriggered:box.shelf.sort=index}}
            Head {text:"只看"}
            Repeater {model:box.shelf?.kinds||[];Pick {required property string modelData;text:modelData;on:box.shelf?.kind===modelData;onTriggered:box.shelf.kind=modelData}}
            Controls.MenuSeparator {}
            Controls.MenuItem {text:"更多筛选…";onTriggered:Qt.callLater(()=>box.shelf.provider.action("filter",0))}
        }
    }
    component Head:Controls.MenuItem {
        enabled:false;height:27
        contentItem:B.Txt {text:parent.text;color:B.Theme.dim;font.pixelSize:12;leftPadding:6}
        background:Item {}
    }
    component Pick:Controls.MenuItem {
        id:pick
        property bool on:false
        contentItem:Item {
            B.Icon {x:2;anchors.verticalCenter:parent.verticalCenter;name:"check";size:15;tint:B.Theme.accent;visible:pick.on}
            B.Txt {x:26;height:parent.height;text:pick.text}
        }
    }
}
