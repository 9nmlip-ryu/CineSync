import QtQuick
import QtQuick.Controls.Basic
Window {
    id:book
    title:"日志";objectName:"logWindow"
    width:680;height:450;minimumWidth:370;minimumHeight:220;color:Theme.bg
    flags:Qt.Window|Qt.WindowTitleHint|Qt.WindowCloseButtonHint|Qt.WindowMaximizeButtonHint
    property var lines:[]
    property string lastMovie
    property string lastVoice
    function add(msg){
        if(!msg)return
        let text=String(msg).replace(/(?:https?|cinesync):\/\/[^\s]+/gi,"[链接]").replace(/[\r\n]+/g," ").slice(0,300)
        lines=lines.slice(-499).concat([Qt.formatTime(new Date(),"hh:mm:ss")+"  "+text])
        if(visible)refresh()
    }
    function refresh(){
        let bottom=output.cursorPosition===output.length
        let at=output.cursorPosition
        output.text=lines.join("\n")
        output.cursorPosition=bottom?output.length:Math.min(output.length,at)
    }
    Connections {
        target:screening
        function onEvent(message){book.add("观影 · "+message)}
        function onChanged(){
            let s=screening.info.status
            if(s&&s!==book.lastMovie)book.add(s)
            book.lastMovie=s
        }
    }
    Connections {
        target:voice
        function onEvent(message){book.add("语音 · "+message)}
        function onChanged(){
            let s=voice.info.notice
            if(s&&s!==book.lastVoice)book.add(s)
            book.lastVoice=s
        }
    }
    onVisibleChanged:if(visible)refresh()
    Shortcut {sequence:"Escape";onActivated:book.close()}
    Rectangle {
        anchors.fill:parent;anchors.margins:12;radius:8;color:Theme.day?"#f5f7fb":"#15181e"
        ScrollView {
            anchors.fill:parent;anchors.margins:6;clip:true
            ScrollBar.vertical.interactive:true
            TextArea {
                id:output;readOnly:true;selectByMouse:true;wrapMode:TextEdit.Wrap
                color:Theme.ink;font.pixelSize:14;background:null;textFormat:TextEdit.PlainText
                placeholderText:"暂无连接记录";placeholderTextColor:Theme.dim
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:commands.popup()}
                Menu {
                    id:commands
                    MenuItem {text:"复制";enabled:!!output.selectedText;onTriggered:output.copy()}
                    MenuItem {text:"全选";onTriggered:output.selectAll()}
                    MenuItem {text:"清空";onTriggered:{book.lines=[];book.refresh()}}
                }
            }
        }
    }
}
