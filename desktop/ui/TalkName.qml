import QtQuick

// Whose conversation it is: the sign of a shared one, or the face, the name and a word
// for what only the two of us can read.
Item {
    id:line
    required property var talk
    property string key:""
    property int peer:-1
    property int room:width          // what the name may take
    readonly property bool secret:key==="private"
    readonly property var person:secret?talk.all?.find(p=>p.id===peer)??null:null
    readonly property string title:secret?person?.name||"":key==="room"?"影厅聊天":(talk.all?.length?talk.room:"")||"语音频道"
    property string nameId:""
    height:26
    Rectangle {
        visible:line.secret;width:26;height:26;radius:13;color:Theme.avatarColor(line.person,line.talk)
        Txt {anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?10:12;text:Theme.avatarText(line.person,line.talk)}
    }
    Sign {visible:!line.secret;x:1;y:2;size:22;film:line.key==="room"}
    Txt {
        id:name;objectName:line.nameId;x:line.secret?35:32;height:parent.height;text:line.title;font.pixelSize:14;font.bold:true;elide:Text.ElideRight
        width:Math.max(0,Math.min(implicitWidth,line.room-x-(tag.visible?tag.width+8:0)))
    }
    Rectangle {
        id:tag;visible:line.secret;x:name.x+name.width+8;y:4;width:word.implicitWidth+12;height:18;radius:5;color:Qt.alpha(Theme.whisper,.18)
        Txt {id:word;anchors.centerIn:parent;font.pixelSize:11;text:"私信";color:Theme.whisper}
    }
}
