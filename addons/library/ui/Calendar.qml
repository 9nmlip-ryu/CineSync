import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// 追番日历: month grid with air dates and watch log, day details on the right.
Item {
    id:cal
    objectName:"calendarPage"
    property var library:null
    property var service:null
    property var tracking:null
    property bool canTrack:false
    // Kept off in the shipped UI. Integration tests explicitly opt in.
    property bool planEditing:false
    signal manageTracking()
    property bool readingLog:false
    function showLog(){readingLog=true;detailScroll.contentY=0}
    C.Popup {
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.fast}
            NumberAnimation {property:"scale";from:.96;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
        }
        exit:Transition {
            NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}
            NumberAnimation {property:"scale";to:.97;duration:B.Theme.fast}
        }
        id:history;modal:true;focus:true;anchors.centerIn:parent
        width:Math.min(cal.width-22,430);height:244;padding:18
        background:Rectangle{color:cal.panel;radius:15;border.color:cal.line}
        property string date
        property var choices:[]
        function show(){
            date=Qt.formatDate(new Date(cal.year,cal.month-1,cal.picked),"yyyy-MM-dd")
            let out=[]
            for(let row of (cal.library.provider?.homeRows||[])){
                const parts=row.web&&row.parts?.length?row.parts:[{}]
                for(let p of parts)out.push({id:row.ident,ep:row.ep||"",source:p.sourceId||"",label:(row.homeTitle||row.displayTitle||row.title)+"  "+(p.episode||row.ep||(parts.length>1?"分段 "+p.part:""))})
            }
            choices=out;choice.currentIndex=0;result.text="";open()
        }
        contentItem:ColumnLayout {
            Label {text:"补记观看   "+history.date;font.pixelSize:18;font.bold:true}
            C.ComboBox {id:choice;Layout.fillWidth:true;model:history.choices;textRole:"label";enabled:count>0}
            Label {text:!choice.count?"还没有可选作品。添加媒体目录后，回到这一天补记。":"仅添加这一条记录，保持自动记录开关和续播进度不变。";Layout.fillWidth:true;wrapMode:Text.Wrap}
            Label {id:result;color:cal.accent}
            RowLayout {
                Item{Layout.fillWidth:true}
                Btn{label:"取消";onGo:history.close()}
                Btn{label:"添加目录";visible:!choice.count;foreground:cal.accent;onGo:{history.close();cal.library.action("add",0)}}
                Btn{label:"保存";visible:choice.count>0;enabled:choice.currentIndex>=0;onGo:{
                    const e=history.choices[choice.currentIndex]
                    if(!e)return
                    result.text=cal.service.backdate(history.date,e.id,e.ep,e.source)
                    if(!result.text)history.close()
                }}
            }
        }
    }
    readonly property bool day:library?library.day:false
    readonly property color ink:day?"#1c2534":"#eef1f6"
    readonly property color dim:day?"#536073":"#9aa3b2"
    readonly property color panel:day?"#ffffff":"#161920"
    readonly property color line:day?"#d8dee6":"#2a2f3a"
    readonly property color accent:B.Theme.accent
    readonly property color updateBg:B.Theme.selected
    readonly property color seenBg:library.seenBg
    readonly property color seenInk:library.seenInk
    readonly property color warnBg:library.warnBg
    readonly property color warnInk:library.warnInk
    readonly property color dangerBg:B.Theme["dangerBg"]||B.Theme.btn
    readonly property color dangerInk:B.Theme["dangerInk"]||B.Theme.red
    readonly property bool stacked:width<760
    readonly property date now:new Date()
    property int year:now.getFullYear()
    property int month:now.getMonth()+1
    property int picked:now.getDate()
    readonly property int revision:service?service.revision:0
    readonly property var status:service?service.status:({})
    readonly property var view:{revision;return service&&visible?service.month(year,month):({days:{},follows:[],today:0})}
    readonly property var days:view.days||({})
    readonly property int today:view.today||0
    readonly property int length:new Date(year,month,0).getDate()
    // Monday-first offset of the 1st.
    readonly property int lead:(new Date(year,month-1,1).getDay()+6)%7
    readonly property int weeks:Math.ceil((lead+length)/7)
    readonly property var pickedDay:days[String(picked)]||({})
    readonly property var updates:pickedDay.updates||[]
    readonly property var watched:pickedDay.watched||[]
    readonly property string weekdays:"一二三四五六日"
    onVisibleChanged:if(visible&&service)service.refresh(false)
    function shift(step){
        let m=month+step,y=year
        if(m<1){m=12;y--}else if(m>12){m=1;y++}
        year=y;month=m
        picked=(y===now.getFullYear()&&m===now.getMonth()+1)?now.getDate():1
    }
    function goToday(){year=now.getFullYear();month=now.getMonth()+1;picked=now.getDate()}
    function run(item){
        if(item.act==="web")library.showDiaryItem(item.ident,"S"+item.season+"E"+item.episode)
        else if(item.act==="play")library.action("play",item.ident)
        else if(item.act==="downloads")library.switchPage(2)
    }

    function alpha(c:color,a:real):color {return Qt.rgba(c.r,c.g,c.b,a)}
    component Label: Text {
        color:cal.ink;font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI";font.pixelSize:13
        textFormat:Text.PlainText;elide:Text.ElideRight;verticalAlignment:Text.AlignVCenter
    }
    component Hit:MouseArea {anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor}
    component Btn:Rectangle {
        id:b
        property string label
        property int size:13
        property color fill:cal.panel
        property color foreground:cal.ink
        property color outline:cal.line
        signal go()
        implicitWidth:txt.implicitWidth+20;implicitHeight:30;radius:9
        opacity:enabled?1:.44
        color:hot.containsMouse?Qt.tint(fill,cal.alpha(foreground,.10)):fill;border.color:activeFocus?cal.accent:outline
        activeFocusOnTab:true
        Accessible.name:label;Accessible.role:Accessible.Button
        Keys.onReturnPressed:go()
        Keys.onEnterPressed:go()
        Keys.onSpacePressed:go()
        Label {id:txt;anchors.centerIn:parent;text:b.label;color:b.foreground;font.pixelSize:b.size;font.weight:Font.DemiBold}
        Hit {id:hot;onClicked:b.go()}
    }
    component Arrow:Rectangle {
        id:a
        property bool forward:false
        property string name
        signal go()
        width:32;height:32;radius:9
        color:hit.containsMouse?cal.line:"transparent"
        Accessible.name:name;Accessible.role:Accessible.Button
        Canvas {
            anchors.centerIn:parent;width:16;height:16
            property color tint:cal.ink
            onTintChanged:requestPaint()
            onPaint:{
                let c=getContext("2d");c.reset();c.strokeStyle=tint;c.lineWidth=2;c.lineCap="round";c.lineJoin="round"
                c.beginPath();if(a.forward){c.moveTo(6,3);c.lineTo(11,8);c.lineTo(6,13)}else{c.moveTo(10,3);c.lineTo(5,8);c.lineTo(10,13)}
                c.stroke()
            }
        }
        Hit {id:hit;onClicked:a.go()}
    }
    component Chip:Rectangle {
        property string text
        property bool seen:false
        property bool partial:false
        implicitHeight:18;radius:5
        implicitWidth:Math.min(chipText.implicitWidth+10,400)
        color:seen?cal.seenBg:partial?cal.warnBg:cal.updateBg
        Label {id:chipText;anchors.fill:parent;anchors.leftMargin:5;anchors.rightMargin:5;text:parent.text;font.pixelSize:11
            color:parent.seen?cal.seenInk:parent.partial?cal.warnInk:cal.accent}
    }
    component RemoveBtn:Btn {
        size:12;fill:cal.dangerBg;foreground:cal.dangerInk;outline:cal.alpha(foreground,.28)
    }
    component DiaryRow:FocusScope {
        id:record
        required property var modelData
        property bool following:false
        readonly property var dataRow:modelData
        readonly property bool deleting:!following&&!!dataRow.ticket
        readonly property bool actions:!deleting&&(hover.hovered||activeFocus)
        readonly property bool wrapActions:actions&&width<(following?314:284)
        Layout.fillWidth:true
        implicitHeight:Math.max(48,body.implicitHeight+12+(wrapActions?controls.implicitHeight+6:0))
        activeFocusOnTab:true
        Accessible.role:following?Accessible.Grouping:Accessible.Button
        Accessible.name:dataRow.title+" · "+dataRow.note
        C.ToolTip.visible:hover.hovered&&titleLabel.truncated
        C.ToolTip.text:dataRow.title
        C.ToolTip.delay:550
        function openEntry(){if(!following&&!deleting)cal.library.showDiaryItem(dataRow.id,dataRow.episode||"",dataRow.sourceId||"")}
        Keys.onReturnPressed:openEntry()
        Keys.onEnterPressed:openEntry()
        HoverHandler {id:hover}
        Rectangle {
            anchors.fill:parent;radius:9
            color:record.actions||record.deleting?B.Theme.hover:"transparent"
            border.color:record.activeFocus?cal.accent:"transparent"
        }
        Hit {enabled:!record.deleting&&!record.following;onClicked:record.openEntry()}
        Rectangle {
            visible:!record.following&&!record.deleting
            width:3;radius:2;x:4;y:6;height:body.height;color:record.dataRow.done?cal.seenInk:cal.warnInk
        }
        ColumnLayout {
            id:body;x:record.following?6:13;y:6;spacing:2
            width:Math.max(0,record.width-x-8-(record.wrapActions?0:controls.width+5))
            RowLayout {
                Layout.fillWidth:true;spacing:4
                Label {
                    id:titleLabel;Layout.maximumWidth:Math.max(0,body.width-(downloadTag.visible?downloadTag.width+4:0)-(chevron.visible?12:0))
                    Layout.minimumWidth:0;font.weight:Font.DemiBold
                    text:record.deleting?"已删除「"+record.dataRow.title+"」的观看记录":record.dataRow.title
                    color:record.deleting?cal.dim:cal.ink;wrapMode:Text.Wrap;maximumLineCount:2
                }
                Label {id:chevron;visible:hover.hovered&&!record.following&&!record.deleting;text:"›";color:cal.accent}
                Rectangle {
                    id:downloadTag;visible:record.following&&!!record.dataRow.rule
                    implicitWidth:tag.implicitWidth+10;implicitHeight:19;radius:5
                    color:record.dataRow.enabled?cal.updateBg:B.Theme.btn
                    Label {id:tag;anchors.centerIn:parent;font.pixelSize:11;color:record.dataRow.enabled?cal.accent:cal.dim
                        text:record.dataRow.enabled?"自动下载":"自动下载 · 已暂停"}
                }
                Item {Layout.fillWidth:true}
            }
            Label {
                visible:!record.deleting;Layout.fillWidth:true;Layout.minimumWidth:0
                text:record.dataRow.note;font.pixelSize:12;color:record.dataRow.unmatched?cal.warnInk:cal.dim
                wrapMode:Text.Wrap;maximumLineCount:2
            }
        }
        Row {
            id:controls;spacing:6;anchors.right:parent.right;anchors.rightMargin:5
            y:record.wrapActions?body.y+body.height+6:(parent.height-height)/2
            Chip {
                objectName:record.following?"":"watchStatus"
                visible:!record.following&&!record.deleting&&!record.actions
                text:record.dataRow.web?(record.dataRow.done?"已看过":"未看"):record.dataRow.done?"已看完":"未看完";seen:!!record.dataRow.done;partial:!seen
            }
            Btn {
                objectName:record.following?"":"undoWatch";visible:record.deleting
                label:"撤销";foreground:cal.accent;onGo:cal.service.undoWatch(record.dataRow.ticket)
            }
            Btn {
                objectName:record.following?"":"watchDone";visible:!record.following&&record.actions
                size:12;label:record.dataRow.web?(record.dataRow.done?"撤销已看过":"标为已看过"):record.dataRow.done?"标为未看完":"✓ 标为已看完"
                fill:record.dataRow.done?cal.warnBg:cal.seenBg;foreground:record.dataRow.done?cal.warnInk:cal.seenInk
                outline:cal.alpha(foreground,.28)
                onGo:{const w=record.dataRow;cal.service.setWatchDone(w.date,w.id,w.episode,!w.done,w.sourceId||"")}
            }
            RemoveBtn {
                objectName:record.following?"":"deleteWatch";visible:!record.following&&record.actions
                label:"删除";onGo:{const w=record.dataRow;cal.service.deferRemoval(w.date,w.id,w.episode,w.sourceId||"")}
            }
            Btn {objectName:record.following?"editFollow":"";visible:record.following&&cal.planEditing;label:"编辑";size:12;onGo:editor.show(record.dataRow.edit)}
            Btn {visible:record.following&&record.actions&&!!record.dataRow.unmatched;label:"重新匹配";size:12;onGo:cal.service.rematch(record.dataRow.key)}
            Btn {
                visible:record.following&&record.actions&&!record.dataRow.unmatched&&!!record.dataRow.rule&&!!cal.tracking
                label:record.dataRow.enabled?"暂停下载":"恢复下载";size:12
                onGo:cal.tracking.enable(record.dataRow.rule,!record.dataRow.enabled)
            }
            RemoveBtn {visible:record.following&&record.actions;label:"不再追";onGo:cal.service.hide(record.dataRow.key)}
        }
    }
    component Entry:RowLayout {
        id:entry
        property string title
        property string note
        property color mark
        property string action
        property var webItem:null
        signal go()
        spacing:10
        Rectangle {Layout.preferredWidth:4;Layout.fillHeight:true;radius:2;color:entry.mark}
        ColumnLayout {
            Layout.fillWidth:true;Layout.minimumWidth:0;spacing:1
            Label {Layout.fillWidth:true;text:entry.title;font.weight:Font.DemiBold}
            Label {Layout.fillWidth:true;text:entry.note;color:cal.dim;font.pixelSize:12;visible:text.length>0}
        }
        Btn {objectName:entry.webItem?"editAir":"";visible:cal.planEditing&&!!entry.webItem;label:"编辑";size:12;onGo:editor.show(entry.webItem.edit)}
        Btn {visible:!!entry.webItem?.canMark;label:"已看";size:12;Accessible.name:"标为已看";onGo:cal.library.provider.markWeb(entry.webItem.ident,entry.webItem.season,entry.webItem.episode)}
        Btn {visible:entry.action.length>0;label:entry.action;size:12;onGo:entry.go()}
    }

    component Input:ColumnLayout {
        id:input
        property string caption
        property alias value:field.text
        property alias name:field.objectName
        property alias hint:field.placeholderText
        property alias limit:field.maximumLength
        Layout.fillWidth:true;Layout.minimumWidth:0;spacing:5
        Label {text:input.caption;color:cal.dim;font.pixelSize:12;Layout.fillWidth:true}
        B.Field {
            id:field
            Accessible.name:input.caption
            Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
            maximumLength:10
        }
    }
    C.Popup {
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.fast}
            NumberAnimation {property:"scale";from:.96;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
        }
        exit:Transition {
            NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast}
            NumberAnimation {property:"scale";to:.97;duration:B.Theme.fast}
        }
        id:editor
        objectName:"diaryEditor"
        property var sourceRow:({})
        property string error:""
        readonly property string restorePrompt:"再点一次恢复，清除本季的手动排期"
        parent:C.Overlay.overlay
        anchors.centerIn:parent
        width:Math.min(440,parent.width-24)
        height:Math.min(body.implicitHeight+2*padding,parent.height-24)
        padding:20;modal:true;focus:true;closePolicy:C.Popup.CloseOnEscape
        background:Rectangle {radius:14;color:cal.panel;border.color:cal.line}
        function show(row){
            if(!cal.planEditing)return
            sourceRow=row;error=""
            titleInput.value=row.title
            dateInput.value=row.date
            episodeInput.value=String(row.episode)
            timeInput.value=row.time||""
            endInput.value=String(row.end||1)
            intervalInput.value=String(row.interval??7)
            scroll.contentY=0;open()
        }
        function save(restore){
            if(restore&&error!==restorePrompt){
                error=restorePrompt
                Qt.callLater(()=>scroll.contentY=Math.max(0,scroll.contentHeight-scroll.height))
                return
            }
            const fields={title:titleInput.value,date:dateInput.value,episode:episodeInput.value,
                time:timeInput.value,end:endInput.value,interval:intervalInput.value}
            error=cal.service.editPlan(sourceRow,fields,restore)
            if(error){Qt.callLater(()=>scroll.contentY=Math.max(0,scroll.contentHeight-scroll.height));return}
            if(!restore){
                const d=fields.date.split("-").map(Number)
                cal.year=d[0];cal.month=d[1];cal.picked=d[2]
            }
            close()
        }
        contentItem:Flickable {
            id:scroll;clip:true;boundsBehavior:Flickable.StopAtBounds
            contentHeight:body.implicitHeight;contentWidth:width
            // Older ABI 2 hosts do not export the desktop Scroll type.
            C.ScrollBar.vertical:C.ScrollBar {
                id:editorBar
                hoverEnabled:true;implicitWidth:10;padding:2;minimumSize:.08
                background:Item {}
                contentItem:Rectangle {
                    implicitWidth:editorBar.hovered||editorBar.pressed?6:4
                    radius:3;color:B.Theme.dim
                    opacity:editorBar.size>=1?0:editorBar.pressed?.55:editorBar.hovered?.42:editorBar.active?.28:0
                    Behavior on opacity {NumberAnimation {duration:B.Theme.motion}}
                }
            }
            ColumnLayout {
                id:body;width:scroll.width-6;spacing:13
                Label {
                    text:"编辑播出计划 · 第 "+editor.sourceRow.season+" 季"
                    font.pixelSize:18;font.bold:true
                }
                Input {id:titleInput;name:"diaryTitle";caption:"片名";limit:512}
                RowLayout {
                    Layout.fillWidth:true;spacing:12
                    Input {id:dateInput;name:"diaryDate";caption:"起播日期";hint:"YYYY-MM-DD"}
                    Input {id:timeInput;name:"diaryTime";caption:"本地时间（可选）";hint:"HH:mm";limit:5}
                }
                RowLayout {
                    Layout.fillWidth:true;spacing:12
                    Input {
                        id:episodeInput;name:"diaryEpisode";caption:"起始集";limit:4
                        onValueChanged:if(editor.opened&&editor.sourceRow.episode===editor.sourceRow.end)endInput.value=value
                    }
                    Input {id:endInput;name:"diaryEnd";caption:"结束集";limit:4}
                    Input {id:intervalInput;name:"diaryInterval";caption:"间隔天数";limit:3}
                }
                Label {
                    Layout.fillWidth:true;wrapMode:Text.Wrap;color:cal.dim;font.pixelSize:12
                    text:"起止集相同只改一集。间隔填 7 表示每周更新，填 0 表示同日播出。只修改日历，不改下载规则。"
                }
                Label {objectName:"diaryError";Layout.fillWidth:true;visible:!!text;text:editor.error;wrapMode:Text.Wrap;color:cal.warnInk}
                RowLayout {
                    Layout.fillWidth:true
                    B.Btn {
                        visible:!!editor.sourceRow.manual
                        objectName:"diaryRestore";text:"恢复本季自动排期";pixels:12
                        onClicked:editor.save(true)
                    }
                    Item {Layout.fillWidth:true}
                    B.Btn {text:"取消";onClicked:editor.close()}
                    B.Btn {objectName:"diarySave";kind:"primary";text:"保存";onClicked:editor.save(false)}
                }
            }
        }
    }

    GridLayout {
        anchors.fill:parent;anchors.margins:15;anchors.topMargin:12
        columns:cal.stacked?1:2;rowSpacing:12;columnSpacing:16
        Rectangle {
            objectName:"calendarCard"
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:300
            radius:14;color:cal.panel;border.color:cal.line
            ColumnLayout {
                anchors.fill:parent;anchors.margins:14;spacing:8
                RowLayout {
                    Layout.fillWidth:true;spacing:6
                    Arrow {name:"上个月";onGo:cal.shift(-1)}
                    Label {objectName:"calendarMonth";text:cal.year+" 年 "+cal.month+" 月";font.pixelSize:17;font.bold:true
                        Layout.minimumWidth:116;horizontalAlignment:Text.AlignHCenter}
                    Arrow {name:"下个月";forward:true;onGo:cal.shift(1)}
                    Btn {label:"今天";size:12;Layout.leftMargin:4;onGo:cal.goToday()}
                    Item {Layout.fillWidth:true}
                    Chip {text:"更新"}
                    Chip {text:"未看完";partial:true}
                    Chip {text:"已看完";seen:true}
                }
                Rectangle {
                    objectName:"calendarAlert"
                    visible:!!cal.status.failed
                    Layout.fillWidth:true;implicitHeight:38;radius:9;color:cal.warnBg
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:6;spacing:8
                        Label {Layout.fillWidth:true;text:"更新日期暂不可用";color:cal.warnInk;font.weight:Font.DemiBold}
                        Btn {objectName:"calendarRetry";label:cal.status.loading?"正在重试…":"重试";size:12
                            onGo:if(!cal.status.loading)cal.service.refresh(true)}
                    }
                }
                Row {
                    Layout.fillWidth:true
                    Repeater {
                        model:7
                        Label {required property int index;width:parent.width/7;horizontalAlignment:Text.AlignHCenter
                            text:cal.weekdays[index];color:cal.dim;font.pixelSize:12}
                    }
                }
                Grid {
                    id:grid
                    Layout.fillWidth:true;Layout.fillHeight:true
                    columns:7;spacing:6
                    readonly property real cellW:Math.max(0,(width-6*spacing)/7)
                    readonly property real cellH:Math.max(0,(height-(cal.weeks-1)*spacing)/cal.weeks)
                    Repeater {
                        model:cal.weeks*7
                        Rectangle {
                            id:cell
                            required property int index
                            readonly property int dayNo:index-cal.lead+1
                            readonly property bool inMonth:dayNo>=1&&dayNo<=cal.length
                            readonly property var info:inMonth?(cal.days[String(dayNo)]||({})):({})
                            readonly property var events:(info.updates||[]).map(u=>({text:u.short,seen:false}))
                                .concat((info.watched||[]).map(w=>({text:w.short,seen:!!w.done,partial:!w.done})))
                            readonly property bool hasDone:(info.watched||[]).some(w=>w.done)
                            readonly property bool hasPartial:(info.watched||[]).some(w=>!w.done)
                            readonly property int room:Math.max(0,Math.floor((height-32)/21))
                            readonly property bool chosen:inMonth&&dayNo===cal.picked
                            objectName:inMonth?"calendarDay"+dayNo:""
                            width:grid.cellW;height:grid.cellH;radius:9
                            opacity:inMonth?1:.35
                            color:pick.containsMouse&&inMonth?(cal.day?"#f1f4f7":"#1b1f27"):"transparent"
                            border.color:chosen?cal.accent:cal.line;border.width:chosen?2:1
                            Accessible.role:Accessible.Button
                            Accessible.name:inMonth?cal.month+" 月 "+dayNo+" 日":""
                            Rectangle {
                                x:6;y:5;width:22;height:22;radius:11
                                color:cell.inMonth&&cell.dayNo===cal.today?cal.accent:"transparent"
                                Label {anchors.centerIn:parent;font.pixelSize:12;font.weight:Font.DemiBold
                                    text:cell.inMonth?cell.dayNo:""
                                    color:cell.inMonth&&cell.dayNo===cal.today?B.Theme.onBrand:cal.ink}
                            }
                            Row {
                                // Too small for chips: a dot per kind beside the date.
                                visible:cell.room<1;x:32;y:13;spacing:2
                                Rectangle {visible:!!(cell.info.updates||[]).length;width:6;height:6;radius:3;color:cal.accent}
                                Rectangle {visible:cell.hasPartial;width:6;height:6;radius:3;color:cal.warnInk}
                                Rectangle {visible:cell.hasDone;width:6;height:6;radius:3;color:cal.seenInk}
                            }
                            Column {
                                visible:cell.room>0
                                x:5;y:30;width:Math.max(0,parent.width-10);spacing:3;clip:true
                                height:Math.max(0,parent.height-34)
                                Repeater {
                                    model:cell.events.length>cell.room?cell.events.slice(0,Math.max(0,cell.room-1)):cell.events
                                    Chip {
                                        required property var modelData
                                        text:modelData.text;seen:modelData.seen;partial:!!modelData.partial;width:parent.width
                                        Accessible.name:text+" · "+(seen?"已看完":partial?"未看完":"更新")
                                    }
                                }
                                Label {visible:cell.events.length>cell.room&&cell.room>0;text:"+"+(cell.events.length-Math.max(0,cell.room-1));color:cal.dim;font.pixelSize:11}
                            }
                            Hit {id:pick;enabled:cell.inMonth;onClicked:cal.picked=cell.dayNo}
                        }
                    }
                }
            }
        }
        Rectangle {
            objectName:"calendarDetail"
            Layout.fillHeight:!cal.stacked
            Layout.fillWidth:cal.stacked
            Layout.preferredWidth:cal.stacked?-1:Math.min(360,Math.max(260,cal.width*.30))
            Layout.preferredHeight:cal.stacked?Math.min(320,side.implicitHeight+32):-1
            radius:14;color:cal.panel;border.color:cal.line
            Flickable {
                id:detailScroll
                anchors.fill:parent;anchors.margins:16
                contentHeight:side.implicitHeight;clip:true
                boundsBehavior:Flickable.StopAtBounds
                ColumnLayout {
                    id:side
                    RowLayout {
                        visible:cal.readingLog;Layout.fillWidth:true
                        Label {text:"观看记录";color:cal.accent;font.bold:true;Layout.fillWidth:true}
                        Btn {label:"显示更新";onGo:cal.readingLog=false}
                    }
                    Label {visible:cal.readingLog&&!cal.watched.length;Layout.fillWidth:true;color:cal.dim;wrapMode:Text.Wrap
                        text:"这天没有观看记录。选择以前的日期可以补记。"}
                    Btn {objectName:"backdateWatch";label:"补记观看";visible:!!cal.service&&new Date(cal.year,cal.month-1,cal.picked)<new Date(cal.now.getFullYear(),cal.now.getMonth(),cal.now.getDate());onGo:history.show()}
                    width:parent.width;spacing:14
                    ColumnLayout {
                        spacing:2
                        Label {objectName:"calendarDayTitle";font.pixelSize:17;font.bold:true
                            text:cal.month+" 月 "+cal.picked+" 日 · 周"+cal.weekdays[(new Date(cal.year,cal.month-1,cal.picked).getDay()+6)%7]+(cal.picked===cal.today?" · 今天":"")}
                        Label {color:cal.dim;font.pixelSize:12;visible:text.length>0
                            text:[cal.updates.length?cal.updates.length+" 个更新":"",cal.watched.length?cal.watched.length+" 条观看记录":""].filter(Boolean).join(" · ")}
                    }
                    ColumnLayout {
                        visible:!cal.readingLog&&cal.updates.length>0;spacing:8;Layout.fillWidth:true
                        Label {text:"更新";color:cal.dim;font.pixelSize:12}
                        Repeater {
                            model:cal.updates
                            Entry {required property var modelData;Layout.fillWidth:true
                                webItem:modelData;title:modelData.title;note:modelData.state;mark:cal.accent
                                action:modelData.act==="play"?"播放":modelData.act==="web"?"查看分集":modelData.act==="downloads"?"查看下载":""
                                onGo:cal.run(modelData)}
                        }
                    }
                    ColumnLayout {
                        visible:cal.watched.length>0;spacing:8;Layout.fillWidth:true
                        Label {visible:!cal.readingLog;text:"观看记录";color:cal.dim;font.pixelSize:12}
                        Repeater {
                            model:cal.watched
                            DiaryRow {objectName:"watchRow"}
                        }
                    }
                    Label {visible:!cal.readingLog&&!cal.updates.length&&!cal.watched.length;text:"这天没有更新，也没有观看记录";color:cal.dim}
                    Rectangle {Layout.fillWidth:true;implicitHeight:1;color:cal.line}
                    ColumnLayout {
                        objectName:"calendarFollows"
                        spacing:8;Layout.fillWidth:true
                        Label {text:"追番中";color:cal.dim;font.pixelSize:12}
                        Repeater {
                            model:cal.view.follows||[]
                            DiaryRow {following:true;objectName:"followRow"}
                        }
                        Label {visible:!(cal.view.follows||[]).length;text:"还没有追番";color:cal.dim}
                    }
                    Btn {objectName:"calendarTracking";visible:cal.canTrack;Layout.fillWidth:true;label:"管理追番";onGo:cal.manageTracking()}
                }
            }
        }
    }
}
