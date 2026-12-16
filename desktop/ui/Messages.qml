import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ListView {
    id:feed
    clip:true;spacing:12
    property string emptyHint:"还没有消息"
    property bool follow:true
    onMovementEnded:follow=atYEnd
    onCountChanged:if(follow)Qt.callLater(positionViewAtEnd)
    onVisibleChanged:if(visible&&follow)Qt.callLater(positionViewAtEnd)
    ScrollBar.vertical:ScrollBar {interactive:true;onPressedChanged:if(!pressed)feed.follow=feed.atYEnd}
    Txt {visible:!feed.count;anchors.centerIn:parent;text:feed.emptyHint;color:Theme.dim}
    delegate:Item {
        id:msg
        required property var modelData
        readonly property bool mine:!!modelData.mine
        width:feed.width-10;height:body.height
        Rectangle {
            x:msg.mine?parent.width-32:2;width:32;height:32;radius:16;color:msg.mine?Theme.deep:"#205e60"
            Txt {anchors.centerIn:parent;color:"white";text:(msg.modelData.name||"影").slice(0,1)}
        }
        Column {
            id:body
            x:msg.mine?6:42;width:parent.width-48;spacing:4
            Txt {text:(msg.modelData.name||"房间")+"   "+(msg.modelData.stamp||"");color:Theme.dim;font.pixelSize:12;width:parent.width;horizontalAlignment:msg.mine?Text.AlignRight:Text.AlignLeft}
            Rectangle {
                visible:!!content.text;radius:10;color:msg.mine?Theme.selected:Theme.bubble
                x:msg.mine?parent.width-width:0;width:Math.min(parent.width,content.implicitWidth+28);height:content.height+16
                TextEdit {
                    id:content;readOnly:true;selectByMouse:true;text:msg.modelData.text||msg.modelData.body||""
                    textFormat:TextEdit.PlainText;wrapMode:TextEdit.WrapAnywhere
                    color:Theme.ink;font.pixelSize:14;x:14;y:8;width:parent.width-28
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
