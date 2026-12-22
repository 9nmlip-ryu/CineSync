pragma ComponentBehavior: Bound
import QtQuick

// The last messages of the current conversation and a field to answer in,
// sized for a card.
Item {
    id:chat
    required property var talk
    property var entries:[]
    readonly property alias typing:entry.activeFocus
    ActivityGroup {id:grouped;entries:chat.entries}
    ListView {
        id:feed
        anchors {left:parent.left;right:parent.right;top:parent.top;bottom:entry.top;bottomMargin:10}
        clip:true;boundsBehavior:Flickable.StopAtBounds;spacing:0
        // The newest stands at the bottom, right above the field.
        verticalLayoutDirection:ListView.BottomToTop
        model:StableRows {id:lines;keyField:"lineId";entries:grouped.rows.slice(-40).reverse()}
        add:Transition {
            enabled:!Theme.still&&feed.count>1
            NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        }
        addDisplaced:Transition {NumberAnimation {property:"y";duration:Theme.motion;easing.type:Easing.OutCubic}}
        Txt {visible:!feed.count;anchors.centerIn:parent;text:"还没有消息";color:Theme.dim;font.pixelSize:13}
        delegate:Loader {
            id:line
            required property string rowKey
            required property int index
            readonly property var words:lines.byKey[rowKey]||({})
            readonly property var above:lines.entries[index+1]||null
            readonly property bool mine:!!words.mine
            readonly property bool joined:!!above&&!above.system&&above.name===words.name&&!!above.mine===mine&&above.stamp===words.stamp
            readonly property var person:chat.talk.all?.find(u=>u.name===words.name)||words
            readonly property int head:joined?4:29
            width:ListView.view.width
            sourceComponent: line.words.system ? statusRow : messageRow
            Component {
                id:statusRow
                ChannelNotice {entry:line.words;view:feed;compact:true}
            }
            Component {
                id:messageRow
                Item {
                    implicitHeight:line.head+bubble.height
                    Txt {
                        visible:!line.joined;y:8;x:line.mine?parent.width-width:32;font.pixelSize:11;color:Theme.dim
                        width:Math.min(implicitWidth,parent.width-32);text:line.mine?line.words.stamp||"":(line.words.name||"")+"  "+(line.words.stamp||"")
                    }
                    Rectangle {
                        visible:!line.joined&&!line.mine;y:10;width:24;height:24;radius:12;color:Theme.avatarColor(line.person,chat.talk)
                        Txt {anchors.centerIn:parent;color:"#fff";text:Theme.avatarText(line.person,chat.talk);font.pixelSize:text.length>1?9:12}
                    }
                    Rectangle {
                        id:bubble;y:line.head;radius:10;color:line.mine?Theme.selected:Theme.bubble
                        width:Math.min(parent.width-32,(picture.visible?88:Math.ceil(content.implicitWidth))+22);height:(picture.visible?picture.height:content.height)+11
                        x:line.mine?parent.width-width:32
                        Txt {id:content;visible:!picture.visible;x:11;y:5;width:bubble.width-22;wrapMode:Text.WrapAnywhere;elide:Text.ElideNone;lineHeight:1;font.pixelSize:13;text:line.words.text||line.words.body||""}
                        Image {id:picture;visible:!!line.words.image;x:11;y:5;width:88;height:visible?60:0;fillMode:Image.PreserveAspectFit;sourceSize.width:176
                            source:line.words.image?"data:image/jpeg;base64,"+line.words.image:""
                            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:desk.viewPicture(line.words.image)}}
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.top:feed.top;x:-6;width:parent.width+12;height:22;visible:feed.contentHeight>feed.height
        gradient:Gradient {GradientStop {position:0;color:Theme.card}GradientStop {position:1;color:Qt.alpha(Theme.card,0)}}
    }
    Field {
        id:entry;objectName:"cardMessage";anchors.bottom:parent.bottom;width:parent.width;height:36;rightPadding:over?84:38
        readonly property bool over:length>1000
        font.pixelSize:13;placeholderText:"回复…";enabled:chat.talk.peer!==-2
        // One draft per conversation: a reply must not end up somewhere else.
        property var drafts:({})
        property string target:""
        readonly property string goal:chat.talk.online?chat.talk.destination||"":""
        onGoalChanged:{
            if(target)drafts[target]=text
            if(!goal)drafts={}
            target=goal;text=drafts[goal]||""
        }
        function send(){if(!over&&!inputMethodComposing&&text.trim()&&voice.submit(text))clear()}
        onAccepted:send()
        Txt {anchors.right:parent.right;anchors.rightMargin:8;anchors.verticalCenter:parent.verticalCenter;visible:entry.over;text:"限 1000 字";font.pixelSize:12;color:Theme.dangerInk}
        Btn {visible:!entry.over;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;anchors.rightMargin:2;width:34;height:32;symbol:"send";size:18;ink:Theme.accent;tip:"发送";onClicked:entry.send()}
    }
}
