import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Sheet {
    id:sheet;objectName:"scheduleWindow";title:"定时播放"
    property string error:""
    property string original
    function stamp(t){
        t=Math.floor(t)
        return [Math.floor(t/3600),Math.floor(t/60)%60,t%60].map(n=>(n<10?"0":"")+n).join(":")
    }
    function setup(){
        original=screening.inviteUrl();error="";code.clear()
        at.text=Qt.formatDateTime(new Date(screening.info.utc?screening.info.utc*1000:Date.now()+120000),"yyyy-MM-dd hh:mm:ss")
        offset.text=stamp(screening.info.utc?screening.info.at:screening.timeline.position)
        present();at.forceActiveFocus()
    }
    function fill(){
        let m=/^T-(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d)(\d\d)Z-(\d{1,7})$/.exec(code.text.trim())
        if(!m){error="约定码格式无效";return}
        let d=new Date(Date.UTC(+m[1],+m[2]-1,+m[3],+m[4],+m[5],+m[6]))
        if(d.getTime()<=Date.now()){error="约定时间已过";return}
        at.text=Qt.formatDateTime(d,"yyyy-MM-dd hh:mm:ss");offset.text=stamp(Number(m[7]));error=""
    }
    function save(){
        let m=/^(\d{4})-(\d\d)-(\d\d) (\d\d):(\d\d):(\d\d)$/.exec(at.text)
        if(!m){error="请按年-月-日 时:分:秒填写";return}
        let d=new Date(+m[1],+m[2]-1,+m[3],+m[4],+m[5],+m[6])
        if(Qt.formatDateTime(d,"yyyy-MM-dd hh:mm:ss")!==at.text||d.getTime()<=Date.now()){error="请选择有效的未来时间";return}
        let s=/^(\d{1,4}):([0-5]\d):([0-5]\d)$/.exec(offset.text)
        if(!s){error="开始进度应为 时:分:秒";return}
        if(!screening.info.online||screening.inviteUrl()!==original||!screening.info.canControl){error="当前房间或控制权限已改变";return}
        screening.scheduleAt(d.getTime()/1000,Number(s[1])*3600+Number(s[2])*60+Number(s[3]));close()
    }
    Txt {text:"本地开播时间  ·  "+Qt.formatDateTime(new Date(),"t");color:Theme.dim}
    Field {id:at;Layout.fillWidth:true;inputMask:"9999-99-99 99:99:99"}
    Txt {text:"起始进度";color:Theme.dim}
    Field {id:offset;Layout.fillWidth:true;maximumLength:10}
    RowLayout {
        Layout.fillWidth:true
        Field {id:code;Layout.fillWidth:true;placeholderText:"粘贴约定码";maximumLength:48;onAccepted:sheet.fill()}
        Btn {kind:"normal";text:"填入";onClicked:sheet.fill()}
    }
    Txt {text:sheet.error;color:Theme.red;Layout.fillWidth:true}
    Btn {objectName:"saveTime";kind:"primary";text:"保存定时";Layout.fillWidth:true;onClicked:sheet.save()}
}
