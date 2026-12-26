import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
Rectangle {
    id:search;required property var feed
    objectName:"historySearch";color:Theme.card;z:26;visible:false
    readonly property bool room:!!feed.room
    property string person:""
    property string day:""
    property string film:""
    property string archive:""
    property int cursor:-1
    property int request:0
    property int limit:60
    property var matches:({hits:[],total:0})
    property bool busy:false
    property var archives:[]
    readonly property bool filtered:!!(q.text.trim()||person||day||film)
    function run(more){
        busy=true
        limit=more?limit+60:60
        request=desk.findChat(room,archive,q.text.trim(),person,day,film,limit)
        if(!more)hits.positionViewAtBeginning()
    }
    function open(keep){
        if(!keep){reset();archives=room?screening.chatArchives():[];run(false)}
        visible=true;q.forceActiveFocus()
        if(!Theme.still)intro.restart()
    }
    function reset(){
        debounce.stop();request=0;visible=false;cursor=-1;q.clear()
        person="";day="";film="";archive="";matches={hits:[],total:0}
        filters.item?.close()
    }
    function jump(i){
        if(i<0||i>=matches.hits.length)return
        cursor=i;visible=false;feed.locate(matches.hits[i].lineId,matches.hits[i])
        if(i===matches.hits.length-1&&matches.total>matches.hits.length)run(true)
    }
    function encodeText(s){return s.replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;")}
    function highlight(s){
        const word=q.text.trim()
        if(!word)return encodeText(s)
        let out="",pos=0
        while(pos<s.length){
            let i=s.toLowerCase().indexOf(word.toLowerCase(),pos)
            if(i<0)return out+encodeText(s.slice(pos))
            out+=encodeText(s.slice(pos,i))+"<span style='background-color:"+Theme.selected+";color:"+Theme.accent+"'>"+encodeText(s.slice(i,i+word.length))+"</span>"
            pos=i+word.length
        }
        return out
    }
    Connections {
        target:desk
        function onFoundChat(id,result){
            if(search.request!==id)return
            if(result.invalidated&&search.visible){search.run(false);return}
            if(!result.invalidated)search.matches=result
            search.busy=false
        }
    }
    ParallelAnimation {
        id:intro
        NumberAnimation{target:search;property:"x";from:18;to:0;duration:185;easing.type:Easing.OutCubic}
        NumberAnimation{target:search;property:"opacity";from:0;to:1;duration:185;easing.type:Easing.OutCubic}
    }
    Timer {id:debounce;interval:130;onTriggered:search.run(false)}
    Shortcut {sequence:"Escape";enabled:search.visible&&!filters.item?.visible;onActivated:search.reset()}
    ColumnLayout {
        anchors.fill:parent;spacing:4
        RowLayout {
            Layout.fillWidth:true;spacing:3
            TextField {
                id:q;objectName:"historyQuery";Layout.fillWidth:true;Layout.minimumWidth:32;Layout.preferredHeight:32
                placeholderText:"查找聊天记录";color:Theme.ink;selectByMouse:true;placeholderTextColor:Theme.dim;maximumLength:128
                background:Rectangle {color:Theme.field;border.color:Theme.edge;radius:8}
                onTextEdited:debounce.restart()
                onAccepted:search.run(false)
            }
            Btn {symbol:"close";tip:"退出查找";onClicked:search.reset()}
        }
        Flickable {
            Layout.fillWidth:true;Layout.preferredHeight:32;clip:true;contentWidth:chips.width
            Row {
                id:chips;spacing:4
                Repeater {
                    model:search.room?(search.archives.length?["成员","日期","影片","场次"]:["成员","日期","影片"]):["成员","日期"]
                    Btn {
                        required property int index;required property string modelData
                        readonly property string key:["person","day","film","archive"][index]
                        checked:!!search[key];text:checked?(index===3?"历史场次":search[key])+" ×":modelData
                        pixels:12;width:Math.min(100,implicitWidth);height:30
                        onClicked:{
                            if(checked){search[key]="";search.run(false);return}
                            const panel=filters.need()
                            panel.type=index
                            if(index===1)panel.month=new Date((search.matches.dates?.slice(-1)[0]||Qt.formatDate(new Date(),"yyyy-MM-dd"))+"T12:00:00")
                            panel.present(search.width/2,68)
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true;spacing:6
            LoadingMark {side:20;running:search.filtered&&search.busy}
            Txt {
                Layout.fillWidth:true;font.pixelSize:12;color:Theme.dim;wrapMode:Text.WrapAnywhere
                text:search.matches.error?"以前的聊天记录读不出来，原文件已保留。新消息照常保存。":
                    !search.filtered?"输入文字，或选择成员、日期、影片":search.busy?"正在查找…":search.matches.total?"找到 "+search.matches.total+" 条":"没有找到相符的消息"
            }
            Btn {objectName:"retrySearch";visible:!!search.matches.error&&!search.busy;text:"重试";pixels:12;onClicked:search.run(false)}
        }
        Btn {visible:search.filtered&&!search.busy&&!search.matches.total;text:"清除条件";onClicked:search.open(false)}
        ListView {
            id:hits;clip:true;Layout.fillWidth:true;Layout.fillHeight:true;spacing:5
            model:search.matches.hits
            delegate:Rectangle {
                required property var modelData;required property int index
                width:hits.width;height:details.implicitHeight+16;radius:8;color:Theme.btn
                Rectangle {
                    x:6;y:9;width:26;height:26;radius:13;color:Theme.deep
                    Txt {anchors.centerIn:parent;text:Theme.avatarText(modelData,voice.info);color:"white"}
                }
                Column {
                    id:details;x:38;y:8;width:parent.width-46;spacing:4
                    Txt {width:parent.width;text:[modelData.name,modelData.date,modelData.stamp].filter(Boolean).join("  ");color:Theme.dim;font.pixelSize:12}
                    Txt {visible:!!modelData.movie;width:parent.width;text:(modelData.movie||"")+" "+feed.filmStamp(modelData);color:Theme.dim;font.pixelSize:12}
                    Txt {width:parent.width;textFormat:Text.RichText;text:search.highlight(modelData.body||modelData.text||"[图片]");wrapMode:Text.WrapAnywhere;maximumLineCount:6}
                }
                TapHandler {onTapped:search.jump(index)}
            }
            footer:Btn {text:"加载更多";visible:search.matches.hits.length<search.matches.total;enabled:!search.busy;onClicked:search.run(true)}
            ScrollBar.vertical:Scroll {}
        }
    }
    Later {
        id:filters;owner:search
        ChatPopup {
            id:panel;objectName:"searchFilters";view:search.feed;property int type:0
            property date month:new Date()
            desiredHeight:type===1?230:185
            readonly property var choices:type===0?search.matches.people||[]:type===2?search.matches.films||[]:search.archives
            function select(value){search[["person","day","film","archive"][type]]=value;close();search.run(false)}
            ListView {
                visible:panel.type!==1;anchors.fill:parent;clip:true;model:panel.choices
                delegate:Btn {required property var modelData;width:ListView.view.width;text:modelData.label||modelData;onClicked:panel.select(modelData.id||modelData)}
            }
            Flickable {
                anchors.fill:parent;visible:panel.type===1;contentHeight:212;clip:true
                RowLayout {
                    width:parent.width
                    Btn {text:"‹";onClicked:panel.month=new Date(panel.month.getFullYear(),panel.month.getMonth()-1,1)}
                    Txt {Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter;text:Qt.formatDate(panel.month,"yyyy 年 M 月")}
                    Btn {text:"›";onClicked:panel.month=new Date(panel.month.getFullYear(),panel.month.getMonth()+1,1)}
                }
                Grid {
                    width:parent.width;columns:7;y:36
                    Repeater {
                        model:42
                        Btn {
                            required property int index
                            readonly property date dateValue:{
                                const m=panel.month
                                return new Date(m.getFullYear(),m.getMonth(),index+1-new Date(m.getFullYear(),m.getMonth(),1).getDay())
                            }
                            readonly property string value:Qt.formatDate(dateValue,"yyyy-MM-dd")
                            width:parent.width/7;height:29;text:dateValue.getMonth()===panel.month.getMonth()?dateValue.getDate():""
                            enabled:!!text&&!!search.matches.dates?.includes(value)
                            ink:enabled?Theme.accent:Theme.dim;onClicked:panel.select(value)
                        }
                    }
                }
            }
        }
    }
}
