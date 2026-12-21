import QtQuick
import QtQuick.Controls.Basic
Window {
    id:book
    title:"日志";objectName:"logWindow"
    width:680;height:450;minimumWidth:370;minimumHeight:220;color:Theme.bg
    flags:Qt.Window|Qt.FramelessWindowHint
    MouseArea {width:parent.width;height:46;onPressed:book.startSystemMove();onDoubleClicked:book.visibility===Window.Maximized?book.showNormal():book.showMaximized()}
    Txt {x:18;y:12;text:"日志";font.pixelSize:18}
    Btn {x:book.width-81;y:7;symbol:book.visibility===Window.Maximized?"restore":"maximize";onClicked:book.visibility===Window.Maximized?book.showNormal():book.showMaximized()}
    Btn {x:book.width-44;y:7;symbol:"close";onClicked:book.close()}
    MouseArea {anchors.right:parent.right;anchors.bottom:parent.bottom;width:12;height:12;cursorShape:Qt.SizeFDiagCursor;onPressed:book.startSystemResize(Qt.RightEdge|Qt.BottomEdge)}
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
        function onViewChanged(){
            let s=voice.info.notice
            if(s&&s!==book.lastVoice)book.add(s)
            book.lastVoice=s
        }
    }
    onVisibleChanged:if(visible){refresh();opening.restart()}
    NumberAnimation {id:opening;target:book.contentItem;property:"opacity";from:.35;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    Shortcut {sequence:"Escape";onActivated:book.close()}
    Rectangle {
        anchors.fill:parent;anchors.margins:12;anchors.topMargin:48;radius:10;color:Theme.day?"#eaeef3":"#15181e"
        ScrollView {
            anchors.fill:parent;anchors.margins:6;clip:true
            ScrollBar.vertical.interactive:true
            TextArea {
                id:output;readOnly:true;selectByMouse:true;wrapMode:TextEdit.Wrap
                color:Theme.ink;font.pixelSize:14;background:null;textFormat:TextEdit.PlainText
                placeholderText:"暂无连接记录";placeholderTextColor:Theme.dim
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:commands.popup()}
                ActionMenu {
                    id:commands
                    MenuItem {text:"复制";enabled:!!output.selectedText;onTriggered:output.copy()}
                    MenuItem {text:"全选";onTriggered:output.selectAll()}
                    MenuItem {text:"清空";onTriggered:{book.lines=[];book.refresh()}}
                }
            }
        }
    }
}
