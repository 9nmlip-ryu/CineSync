import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ListView {
    id:feed
    clip:true;spacing:12
    property string emptyHint:"还没有消息"
    required property var entries
    property string conversation:""
    model:StableRows {id:lines;entries:feed.entries;keyField:"lineId"}
    // A new line at the bottom fades and rises in; history loads stay still.
    add:Transition {
        enabled:!Theme.still&&feed.follow&&feed.count>1
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"scale";from:.97;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    property bool follow:true
    function followLatest(){
        if(follow&&visible&&!moving&&!bar.pressed)positionViewAtEnd()
    }
    onConversationChanged:{follow=true;Qt.callLater(followLatest)}
    onMovementStarted:follow=false
    onMovementEnded:follow=atYEnd
    onEntriesChanged:if(follow)Qt.callLater(followLatest)
    onVisibleChanged:if(visible&&follow)Qt.callLater(followLatest)
    ScrollBar.vertical:Scroll {id:bar;interactive:true;onPressedChanged:feed.follow=!pressed&&feed.atYEnd}
    Txt {visible:!feed.count;anchors.centerIn:parent;text:feed.emptyHint;color:Theme.dim}
    delegate:Item {
        id:msg
        required property string rowKey
        readonly property var modelData:lines.byKey[rowKey]||{}
        readonly property bool mine:!!modelData.mine
        required property int index
        readonly property var person:voice.info.all?.find(u=>u.name===modelData.name)||modelData
        readonly property var before:index>0?feed.entries[index-1]:null
        readonly property bool joined:!!before&&before.name===modelData.name&&!!before.mine===mine&&before.stamp===modelData.stamp
        width:feed.width-10;height:body.height-(joined?8:0)
        Rectangle {
            visible:!msg.joined
            x:msg.mine?parent.width-32:2;width:32;height:32;radius:Theme.cornerCard;color:msg.mine?Theme.deep:Theme.avatarColor(msg.person,voice.info)
            Txt {anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?12:14;text:Theme.avatarText(msg.person,voice.info)}
        }
        Column {
            id:body
            x:msg.mine?6:42;y:msg.joined?-8:0;width:parent.width-48;spacing:4
            Txt {visible:!msg.joined;text:(msg.modelData.name||"房间")+"   "+(msg.modelData.stamp||"");color:Theme.dim;font.pixelSize:Theme.textCaption;width:parent.width;horizontalAlignment:msg.mine?Text.AlignRight:Text.AlignLeft}
            Rectangle {
                visible:!!content.text;radius:Theme.cornerControl;color:msg.mine?Theme.selected:Theme.bubble
                x:msg.mine?parent.width-width:0;width:Math.min(parent.width,content.implicitWidth+28);height:content.height+16
                TextEdit {
                    id:content;readOnly:true;selectByMouse:true;text:msg.modelData.text||msg.modelData.body||""
                    textFormat:TextEdit.PlainText;wrapMode:TextEdit.WrapAnywhere
                    color:Theme.ink;font.pixelSize:Theme.textBody;x:14;y:8;width:parent.width-28
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:copyMenu.popup()}
                    ActionMenu {
                        id:copyMenu
                        MenuItem {text:"复制";onTriggered:{if(!content.selectedText)content.selectAll();content.copy()}}
                        MenuItem {text:"全选";onTriggered:content.selectAll()}
                    }
                }
            }
            Image {
                property string jpeg:msg.modelData.image||""
                visible:!!jpeg;source:jpeg?"data:image/jpeg;base64,"+jpeg:""
                width:parent.width;height:visible?145:0;fillMode:Image.PreserveAspectFit
                horizontalAlignment:msg.mine?Image.AlignRight:Image.AlignLeft
                sourceSize.width:450
                MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:desk.viewPicture(parent.jpeg)}
            }
        }
    }
}
