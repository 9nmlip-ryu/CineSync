import QtQuick
import QtQuick.Controls.Basic

// What one can do about somebody in the voice channel. One menu for the window:
// the chat, the cards and the list of channels open it by a right click.
ActionMenu {
    id:menu
    required property var shell
    property int peer:-1
    property var stamp:undefined
    readonly property var talk:shell.talk
    // The number of somebody who left may be given to the next one.
    readonly property var person:talk.all.find(u=>u.id===peer&&u.serial===stamp)||({})
    readonly property bool known:person.id!==undefined
    function show(id){
        const one=talk.online?talk.all.find(u=>u.id===id):null
        if(!one||id===talk.session)return false
        peer=id;stamp=one.serial
        popup()
        return true
    }
    function act(op){if(known)voice.action(op,peer)}
    MenuItem {objectName:"voiceOpenPrivateChat";text:"发送私信";onTriggered:if(menu.known)menu.shell.openTalk("private",menu.peer)}
    MenuItem {text:"成员音量与座位";onTriggered:if(menu.known)voice.memberVolume(menu.peer)}
    MenuItem {text:menu.person.muted?"恢复成员音量":"本地静音";onTriggered:menu.act("mute")}
    MenuItem {text:menu.person.ignored?"恢复接收文字":"忽略成员文字";onTriggered:menu.act("ignore")}
    MenuItem {text:"切换到密语";enabled:!menu.talk.guard;onTriggered:{menu.act("whisper");menu.shell.openPage(3)}}
    MenuItem {text:"跟随加入频道";enabled:menu.person.channel!==menu.talk.channel;onTriggered:menu.act("follow")}
    MenuItem {text:"成员详情与管理…";onTriggered:menu.act("person")}
}
