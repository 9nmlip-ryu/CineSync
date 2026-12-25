import QtQuick

// The messages and the field of one conversation outside the cards and pages: the
// channel's, the room's or a private one. Each keeps its own field and drafts.
Item {
    id:pane
    required property var shell
    property string key:""           // "voice", "room", "private" or nothing
    property Item sheet:pane
    property color ground:Theme.card
    property string feedName:""
    readonly property var talk:shell.talk
    readonly property var chat:key==="private"?privately.item:key==="room"?roomTalk.item:key==="voice"?channelTalk.item:null
    readonly property bool typing:chat?.typing??false
    readonly property bool holds:chat?.holds??false
    signal submitted()
    function type(){chat?.positionViewAtEnd();chat?.type()}
    // Made when first needed.
    component Talk:Loader {
        property bool mine:false
        property bool wanted:false
        onMineChanged:if(mine)wanted=true
        anchors.fill:parent;active:wanted;visible:mine;enabled:mine
    }
    Talk {
        id:privately;mine:pane.key==="private"
        sourceComponent:CardChat {
            objectName:privately.mine?pane.feedName:"";sheet:pane.sheet;ground:pane.ground;shy:false;talk:pane.talk;beside:true
            entries:privately.mine?voice.besideMessages:[];drafts:pane.shell.voiceDrafts;hint:"写私信";onSubmitted:pane.submitted()
        }
    }
    Talk {
        id:channelTalk;mine:pane.key==="voice"
        sourceComponent:CardChat {
            objectName:channelTalk.mine?pane.feedName:"";sheet:pane.sheet;ground:pane.ground;shy:false;talk:pane.talk;channelOnly:true
            entries:channelTalk.mine?voice.channelMessages:[];drafts:pane.shell.voiceDrafts;hint:"发到语音频道";onSubmitted:pane.submitted()
        }
    }
    Talk {
        id:roomTalk;mine:pane.key==="room"
        sourceComponent:CardChat {
            objectName:roomTalk.mine?pane.feedName:"";sheet:pane.sheet;ground:pane.ground;shy:false;talk:pane.talk;line:pane.shell.roomTalk
            entries:roomTalk.mine?screening.messages:[];hint:"发到影厅";onSubmitted:pane.submitted()
        }
    }
}
