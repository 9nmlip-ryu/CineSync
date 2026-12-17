import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B

ApplicationWindow {
    id: win
    width: 1180; height: 810
    minimumWidth: compact?260:theaterOnly?560:790
    minimumHeight: 520
    visible: false
    title: "CineSync v1.1.1  ·  "+(desk.betaBuild?"测试版":"正式版")
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinMaxButtonsHint | Qt.WindowSystemMenuHint
    color: B.Theme.bg
    font.pixelSize:14
    palette.window:B.Theme.card
    palette.windowText:B.Theme.ink
    palette.text:B.Theme.ink
    palette.button:B.Theme.btn
    palette.buttonText:B.Theme.ink
    palette.highlight:B.Theme.selected
    palette.highlightedText:B.Theme.accent
    palette.base:B.Theme.field
    readonly property var room: screening.info
    property real wallTime: Date.now()/1000
    readonly property real roomTime: wallTime+(room.clockOffset||0)
    readonly property bool showSchedule: room.online&&room.utc>0&&room.utc>=roomTime-2
    readonly property bool shortHeader: width<(theaterOnly?820:985+Math.max(0,addonPages.length-1)*125)
    Timer {interval:250;repeat:true;running:win.room.online&&win.room.utc>0;triggeredOnStart:true;onTriggered:win.wallTime=Date.now()/1000}
    readonly property var talk: voice.info
    readonly property bool hasVoice:desk.installed("voice")
    readonly property bool hasSync:desk.installed("sync")
    readonly property bool hasLibrary:desk.installed("library")
    readonly property var signedAddons:typeof addonManager==="undefined"?null:addonManager
    readonly property var legacyPlugin:typeof localAddon==="undefined"?null:localAddon
    readonly property var providers:signedAddons?signedAddons.providers:
        legacyPlugin?[{id:"legacy",page:5,plugin:legacyPlugin}]:[]
    property var addonPages:[]
    // Providers stay mounted for this session. Append only the newly loaded
    // controls so existing focus, expanded details and sidebar items survive.
    function appendProviders(parentItem,factory){
        for(const p of providers){
            if(!parentItem.children.some(c=>c.dataRow?.id===p.id))
                factory.createObject(parentItem,{dataRow:p})
        }
    }
    function createAddonSlot(page,plugin){
        return slotFactory.createObject(addonHost,{page:page,plugin:plugin})
    }
    Component {
        id:slotFactory
        Item {
            id:slot
            required property int page
            required property var plugin
            readonly property bool running:!!plugin?.panel
            objectName:"addonContainer"
            anchors.fill:parent
            visible:win.mode===page
            enabled:visible
            readonly property var themeTokens:addonHost.themeTokens
            onThemeTokensChanged:if(running)plugin.palette(themeTokens)
            onRunningChanged:if(!running)win.closeAddon(page)
            Connections {
                target:slot.plugin
                function onOpenRequested(){if(slot.running)win.openPage(slot.page)}
            }
        }
    }
    function closeAddon(page){
        addonPages=addonPages.filter(n=>n!==page)
        if(mode===page)mode=addonPages.length?addonPages[addonPages.length-1]:libraryOpen?0:roomOpen?2:voiceOpen?3:4
    }
    readonly property bool theaterOnly:mode===2&&theater&&!compact&&room.online
    readonly property int leftSize:compact?width:theaterOnly?0:Math.min(rail,Math.max(200,width-554))
    readonly property string scene:"view-"+(voiceSession?1:0)+(movieSession?1:0)
    property bool closingConfirmed:false
    property bool theater:false
    property bool previewChat:false
    property bool floating:desk.setting("miniFloat")
    property bool roomOpen:false
    property bool voiceOpen:false
    property bool libraryOpen:false
    onModeChanged:if(mode===0&&hasLibrary)libraryOpen=true
    property bool compact:false
    property int fullWidth:1180
    property int sideWidth:315
    property int mode:4
    property int rail:Math.min(520,Math.max(205,Number(desk.preferenceText("layout/rail"))||306))
    property real split:(Number(desk.preferenceText("layout/split"))||66.67)/100
    property bool voiceFold:desk.setting("voiceFold")
    property bool roomFold:desk.setting("roomFold")
    property bool initialized:false
    property string nickname:desk.preferenceText("nickname")||"我"
    readonly property bool maxed:visibility===Window.Maximized
    property bool voiceSession:false
    property bool movieSession:false
    onTalkChanged:{if(talk.online)voiceSession=true;else if(!talk.busy)voiceSession=false}
    onRoomChanged:{if(room.online)movieSession=true;else if(!room.connecting)movieSession=false}
    onClosing:close=>{
        if(closingConfirmed)return
        if(desk.hideInTray()){close.accepted=false;return}
        if((room.host&&room.members.length>1&&!room.demo)||(talk.online&&!talk.demo)){
            close.accepted=false;quitConfirm.open()
        }
    }
    B.Decision {
        id:quitConfirm
        title:"退出 CineSync";confirmText:"退出"
        message:win.room.host&&win.room.members.length>1?"你是直连房主，退出会结束所有成员的同步。确定退出？":"断开语音并退出 CineSync？"
        onAccepted:{win.closingConfirmed=true;win.close()}
    }
    Component.onCompleted:initialized=true
    onSceneChanged:{
        if(!initialized)return
        const preference=desk.preferenceText("layout/"+scene)
        if(room.online&&!roomOpen){roomOpen=true;mode=2}
        if(talk.online&&!voiceOpen){voiceOpen=true;if(!room.online)mode=3}
        if(!voiceSession){voiceOpen=false;if(mode===3)mode=room.online?2:4}
        if(!movieSession){roomOpen=false;theater=false;if(mode===2)mode=talk.online?3:4}
        if((mode===0||mode>=5)&&!compact)return
        let narrow=preference===""?scene==="view-00":preference==="1"
        if(narrow!==compact)resizeKeepingPosition(false)
        theater=preference==="2"&&room.online
    }
    function resizePanel(){resizeKeepingPosition(true)}
    function resizeKeepingPosition(save){
        if(maxed)showNormal()
        let gx=x,gy=y,sw=screen.virtualX+screen.width
        const fixed=Math.abs(gx+width-sw)<12
        if(compact)sideWidth=Math.min(width,580);else fullWidth=width
        compact=!compact
        if(save)desk.layoutValue(scene,compact?1:theaterOnly?2:0)
        width=Math.min(screen.width,compact?sideWidth:Math.max(minimumWidth,fullWidth))
        x=Math.max(screen.virtualX,Math.min(sw-width,fixed?sw-width:gx));y=gy
    }
    NumberAnimation {id:resizeFade;target:win.contentItem;property:"opacity";from:.8;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
    onTheaterOnlyChanged:if(initialized&&visible)resizeFade.restart()
    onCompactChanged:if(initialized&&visible)resizeFade.restart()
    function maximize(){if(maxed)showNormal();else showMaximized()}
    function openPage(n){
        if(n>=5&&!providers.some(p=>p.page===n&&!!p.plugin?.panel))return
        if(n!==mode&&!compact&&!theaterOnly&&visible&&initialized)pageTransition.restart()
        if(n!==2)theater=false
        if(compact)resizePanel()
        if(n===1){if(lib.item)lib.item.switchPage(2);n=0}
        if(n===2)roomOpen=true
        if(n===3)voiceOpen=true
        if(n>=5&&!addonPages.includes(n))addonPages=addonPages.concat(n)
        mode=n
    }
    function connection(){if(hasSync)connectionWindow.openRoom()}
    function schedule(){if(room.online)scheduleWindow.setup()}
    function preferences(n){
        options.page=Number(n)||0
        if(!options.visible){
            options.x=Math.max(screen.virtualX,Math.min(screen.virtualX+screen.width-options.width,x+(width-options.width)/2))
            options.y=Math.max(screen.virtualY,Math.min(screen.virtualY+screen.height-options.height,y+(height-options.height)/2))
        }
        options.show();options.raise();options.requestActivate()
    }
    function resetLayout(){
        rail=306;split=2/3;voiceFold=false;roomFold=false
        desk.preference("voiceFold",false);desk.preference("roomFold",false)
        if(lib.item)lib.item.resetListWidth()
        desk.layoutValue("rail",306);desk.layoutValue("split",67)
        for(const key of ["00","01","10","11"])desk.layoutValue("view-"+key,key==="00"?1:0)
        theater=false
        if(screeningView.item)screeningView.item.resetLayout()
    }
    function cycle(step){
        const options=[voiceOpen?3:-1,roomOpen?2:-1,hasLibrary?0:-1].filter(n=>n>=0).concat(providers.filter(p=>!!p.plugin?.panel).map(p=>p.page))
        if(options.length)openPage(options[(options.indexOf(mode)+step+options.length)%options.length])
    }
    Shortcut {sequence:"Ctrl+Tab";onActivated:win.cycle(1)}
    Shortcut {sequence:"Ctrl+Shift+Tab";onActivated:win.cycle(-1)}
    Shortcut {sequence:"Ctrl+,";onActivated:win.preferences(0)}
    Connections {
        target:desk
        function onToast(text,joined){if(win.room.demo||win.talk.demo)return;popupText.text=text;popupText.color=joined?B.Theme.green:B.Theme.accent;toast.open();expire.restart()}
        function onMemberAlert(joined,name,scope){
            const what=(joined?"加入":"离开")+scope+(scope==="语音频道"&&win.talk.room?"  ·  "+win.talk.room:"")
            history.add(name+" "+what)
            if(!win.room.demo&&!win.talk.demo)win.notifyMember(joined,name,what)
        }
        function onShowRoom(){win.openPage(2)}
        function onOpenDownloads(){win.openPage(1)}
        function onResultsReady(rows,message,waiting){if(lib.item){lib.item.results=rows;lib.item.response=message;lib.item.waiting=waiting}}
    }
    B.LogBook {id:history}
    function logs(){
        history.transientParent=options.visible?options:win
        if(!history.visible){
            history.x=Math.max(screen.virtualX,x+(width-history.width)/2)
            history.y=Math.max(screen.virtualY,y+(height-history.height)/2)
        }
        history.showNormal();history.raise();history.requestActivate()
    }
    property var notices:[]
    Component {id:noticeTemplate;B.Notice{}}
    function notifyMember(joined,name,detail){
        const n=noticeTemplate.createObject(win,{person:name,joined:joined,detail:detail})
        if(!n)return
        notices.unshift(n)
        if(notices.length>3){let old=notices.pop();old.hide();old.destroy()}
        notices.forEach((x,i)=>x.slot=i)
        n.retired.connect(()=>{
            win.notices=win.notices.filter(x=>x!==n)
            win.notices.forEach((x,i)=>x.slot=i)
            n.hide();n.destroy()
        })
    }
    Popup {
        id:toast;parent:Overlay.overlay;x:parent.width-width-16;y:parent.height-height-100
        width:Math.min(win.width-32,330);padding:14
        enter:Transition {NumberAnimation{property:"opacity";from:0;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}}
        exit:Transition {NumberAnimation{property:"opacity";to:0;duration:B.Theme.fast;easing.type:Easing.InCubic}}
        background:B.Card{}
        contentItem:B.Txt{id:popupText;wrapMode:Text.Wrap;MouseArea {anchors.fill:parent;onClicked:toast.close()}}
        Timer {id:expire;interval:4400;onTriggered:toast.close()}
    }
    Connections {
        target:voice
        function onChanged(){if((voice.info.pending||voice.info.passwordNeeded)&&win.mode!==3)win.openPage(3)}
    }
    component Tab: B.Btn {
        id:tab
        property int page
        checked:win.mode===page
        fill:checked?B.Theme.bubble:"transparent"
        ink:checked?B.Theme.ink:B.Theme.dim
        pixels:15
        implicitHeight:50;rounding:10;Layout.topMargin:10;Layout.bottomMargin:-1;implicitWidth:win.shortHeader?86:112
        onClicked:win.openPage(page)
        Rectangle {visible:tab.checked;width:30;height:3;radius:1.5;color:B.Theme.brand;anchors.horizontalCenter:parent.horizontalCenter}
        Rectangle {visible:tab.checked;y:parent.height-9;width:parent.width;height:9;color:tab.background.color}
        iconColor:checked?B.Theme.accent:ink
    }
    Rectangle {
        id:header
        readonly property int tabCount:(win.libraryOpen?1:0)+(win.theaterOnly?0:Number(win.voiceOpen||win.mode===3)+Number(win.roomOpen||win.mode===2)+win.addonPages.length)
        // Budget for the window buttons and schedule first. On narrower
        // windows the member and player shortcuts can be reached in the page.
        readonly property int freeSpace:win.width-(win.theaterOnly?310:win.leftSize+30)
            -tabCount*(win.shortHeader?92:124)-(win.shortHeader?240:260)-(win.showSchedule?150:0)
        height:61;width:parent.width;color:B.Theme.side
        MouseArea {
            anchors.fill:parent
            onDoubleClicked:win.maximize()
            onPositionChanged:if(pressed)win.startSystemMove()
        }
        Rectangle {height:1;width:parent.width;y:60;color:B.Theme.line}
        RowLayout {
            anchors.fill:parent;anchors.bottomMargin:1;anchors.leftMargin:win.compact?Math.max(8,(win.width-252)/2):16
            anchors.rightMargin:win.compact?Math.max(8,(win.width-252)/2):6;spacing:5
            Image {source:"qrc:/icon64.png";Layout.preferredWidth:32;Layout.preferredHeight:32}
            B.Txt {text:"CineSync";font.pixelSize:20;visible:!win.compact&&!win.shortHeader;Layout.leftMargin:3}
            Item {visible:!win.compact&&!win.theaterOnly&&!win.shortHeader;Layout.preferredWidth:Math.max(0,Math.min(win.leftSize-191,win.width-985));Layout.minimumWidth:0}
            B.Btn {objectName:"panelButton";visible:!win.theaterOnly;symbol:"sidebar";tip:win.compact?"展开完整窗口":"仅显示侧栏";onClicked:win.resizePanel()}
            RowLayout {
                visible:!win.compact;spacing:win.shortHeader?5:12;Layout.fillHeight:true;Layout.fillWidth:true;Layout.leftMargin:win.shortHeader?0:win.theaterOnly?29:14
                B.Txt {visible:win.theaterOnly&&!win.shortHeader;text:"同步观影";font.pixelSize:17}
                Tab {page:3;objectName:"voiceTab";symbol:win.shortHeader?"":"chat";text:"语音聊天";visible:!win.theaterOnly&&(win.voiceOpen||win.mode===3);Layout.alignment:Qt.AlignBottom}
                Tab {page:2;objectName:"movieTab";symbol:win.shortHeader?"":"film";text:"同步观影";visible:!win.theaterOnly&&(win.roomOpen||win.mode===2);Layout.alignment:Qt.AlignBottom}
                Tab {page:0;objectName:"libraryTab";symbol:win.shortHeader?"":"library";text:"影视库";visible:win.libraryOpen;Layout.alignment:Qt.AlignBottom}
                Repeater {
                    model:win.providers
                    Tab {
                        required property var modelData
                        page:modelData.page;objectName:"addonTab-"+modelData.id
                        text:modelData.plugin?.label||"";tip:text
                        visible:win.addonPages.includes(page)&&!win.theaterOnly
                        Layout.alignment:Qt.AlignBottom
                    }
                }
                B.Btn {
                    visible:win.room.online&&header.freeSpace>=115&&win.mode!==0
                    text:"●  "+win.room.members.length+" / 8 人";ink:B.Theme.green;fill:B.Theme.day?"#e1f2e9":"#192d26"
                    rounding:19;implicitHeight:38;implicitWidth:101;tip:"房间与连接";onClicked:win.connection()
                }
                B.Btn {visible:win.room.online&&header.freeSpace>=215&&win.mode!==0;text:webPlayer.selected?"浏览器":(Qt.platform.os==="osx"?"本地播放":"PotPlayer");kind:"normal";rounding:19;implicitHeight:38;pixels:13;ink:B.Theme.dim;onClicked:desk.roomMenu("tools")}
                B.Btn {
                    objectName:"scheduleBadge";visible:win.showSchedule
                    symbol:"clock";size:17;rounding:19;implicitHeight:38
                    text:"定时  "+win.room.schedule
                    tip:"本地时间  "+Qt.formatDateTime(new Date(win.room.utc*1000),"MM-dd  hh:mm:ss")
                    ink:B.Theme.accent;fill:B.Theme.selected
                    enabled:win.room.canControl;onClicked:win.schedule()
                }
                Item {Layout.fillWidth:true}
                B.Btn {symbol:"layout";objectName:"layoutButton";visible:win.room.online;size:19;tip:"布局与显示";onClicked:{win.openPage(2);screeningView.item.layoutMenu()}}
                B.Btn {symbol:"settings";objectName:"headerSettings";size:19;tip:"设置";onClicked:win.preferences(0)}
                Rectangle {color:B.Theme.edge;implicitWidth:1;implicitHeight:20;Layout.leftMargin:4}
            }
            Item {Layout.fillWidth:win.compact;visible:win.compact}
            Repeater {
                model:["minimize",win.maxed?"restore":"maximize","close"]
                delegate:B.Btn {
                    required property string modelData
                    required property int index
                    objectName:"windowButton"+index
                    symbol:modelData;tip:["最小化",win.maxed?"还原":"最大化","关闭"][index]
                    implicitWidth:win.compact?Math.min(52,(win.width-117)/3):39;implicitHeight:37
                    ink:index===2?B.Theme.red:B.Theme.dim
                    onClicked:{if(index===0)win.showMinimized();else if(index===1)win.maximize();else win.close()}
                }
            }
        }
    }
    B.Sidebar {
        id:side
        shell:win;x:0;y:61;height:parent.height-61;width:win.leftSize;visible:!win.theaterOnly
    }
    B.Split {
        id:railHandle;objectName:"railHandle";horizontal:true;z:10
        visible:!win.compact&&!win.theaterOnly
        x:side.width-2;y:61;height:side.height;width:12
        onMoved:delta=>win.rail=Math.max(205,Math.min(520,win.width-554,win.leftSize+delta))
        onFinished:desk.layoutValue("rail",win.rail)
        onReset:{win.rail=306;desk.layoutValue("rail",306)}
    }
    component Page:Loader {
        id:view
        required property int page
        anchors.fill:parent
        readonly property bool selected:page===win.mode
        visible:selected
        enabled:selected
    }
    Item {
        id:pages
        NumberAnimation {id:pageTransition;target:pages;property:"opacity";from:.81;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
        clip:true;visible:!win.compact;x:win.theaterOnly?0:side.width+9;y:61
        width:Math.max(0,parent.width-x);height:parent.height-y
        Page {
            id:lib;page:0;source:desk.modulePage("library")
            onStatusChanged:if(status===Loader.Error&&desk.libraryUpdate)desk.libraryUpdate.failed()
            onLoaded:{
                item.closable=false
                item.savedListWidth=Number(desk.preferenceText("layout/libraryList"))||0
                item.downloadView=downloadComponent
                item.day=Qt.binding(()=>desk.light)
                item.downloadEnabled=desk.enabled
                item.syncEnabled=desk.installed("sync")
                item.searchEnabled=desk.installed("search")
                item.canOrganize=desk.installed("organize")
                item.aliases=desk.aliases
                if("provider" in item)item.provider=desk
                item.artwork=Qt.binding(()=>desk.artwork)
                item.rows=Qt.binding(()=>desk.movies)
                item.summary=Qt.binding(()=>item.rows.length+" 项资源")
                item.posters=Qt.binding(()=>desk.posters)
                item.filterName=Qt.binding(()=>desk.filter)
                item.status=Qt.binding(()=>desk.status)
                if(desk.libraryUpdate)desk.libraryUpdate.loaded()
            }
            Connections {
                target:lib.item;ignoreUnknownSignals:true
                function onListResized(value){desk.layoutValue("libraryList",value)}
                function onAction(key,ident){if(key==="downloads")win.openPage(1);else desk.action(key,ident)}
                function onRequest(op,value,index){desk.request(op,value,index)}
            }
        }
        Component {
            id:downloadComponent
            Loader {
            id:tasks;anchors.fill:parent;source:desk.modulePage("download")
            onLoaded:{
                item.downloads=true;item.closable=false;item.day=Qt.binding(()=>desk.light);item.rows=Qt.binding(()=>desk.jobs)
                item.summary=Qt.binding(()=>item.rows.length+" 项")
                item.setGroup(item.activeCount===0&&item.completedCount>0)
                item.status="点击任务查看选项。仅下载有权获取和分享的内容。"
            }
            Connections {
                target:desk
                function onOpenDownloads(){if(tasks.item)tasks.item.setGroup(!tasks.item.activeCount&&tasks.item.completedCount>0)}
            }
            Connections {
                target:tasks.item;ignoreUnknownSignals:true
                function onSearch(query){desk.search(query,true)}
                function onAction(key,ident){
                    if(key==="close"){lib.item.switchPage(0)}
                    else if(key==="manage")desk.action("limits")
                    else desk.action("bt-"+key,ident)
                }
            }
            }
        }
        Page {
            id:screeningView;page:2;source:desk.modulePage("sync")
            onLoaded:item.shell=win
            Connections {
                target:screeningView.item;ignoreUnknownSignals:true
                function onBrowse(){if(lib.item){lib.item.switchPage(1);win.openPage(0)}else desk.action("manual",0)}
                function onDismiss(){win.openPage(lib.item?0:4);win.roomOpen=false}
            }
        }
        Page {page:3;source:desk.modulePage("voice")}
        Item {
            id:addonHost;anchors.fill:parent;visible:win.mode>=5;enabled:visible
            Component.onCompleted:if(win.legacyPlugin)win.createAddonSlot(5,win.legacyPlugin)
            readonly property var themeTokens:({theme:B.Theme.day?"light":"dark",accent:B.Theme.accent,
                surface:B.Theme.card,text:B.Theme.ink,muted:B.Theme.dim,border:B.Theme.stroke})
        }
        Item {
            anchors.fill:parent;visible:win.mode===4
            Image {
                source:"qrc:/icon64.png";width:Math.min(164,Math.min(parent.width,parent.height)*.24);height:width
                anchors.centerIn:parent;opacity:desk.light?.085:.14
            }
        }
    }
    B.RoomConnect {id:connectionWindow;shell:win}
    B.Schedule {id:scheduleWindow;shell:win}
    B.ResizeFrame {}
    B.Preferences {id:options;shell:win}
    Window {
        id:mini;transientParent:null;visible:win.floating&&!win.closingConfirmed&&(win.talk.online||win.room.online)
        flags:Qt.FramelessWindowHint|Qt.Tool|Qt.WindowStaysOnTopHint
        width:miniControls.width+18;height:44;color:B.Theme.side;title:"CineSync"
        MouseArea {anchors.fill:parent;onPositionChanged:if(pressed)mini.startSystemMove();onDoubleClicked:{win.showNormal();win.raise();win.requestActivate()}}
        Row {
            id:miniControls;anchors.centerIn:parent;spacing:4
            B.Txt {width:78;height:32;text:win.room.online&&screeningView.item?screeningView.item.stamp(screening.timeline.position):win.talk.room;color:B.Theme.green}
            B.Btn {visible:win.room.online;symbol:screening.timeline.playing?"pause":"play";onClicked:screening.toggle()}
            B.Btn {visible:win.talk.online;symbol:win.talk.mic?"mic":"mute";onClicked:voice.setMic(!win.talk.mic)}
            B.Btn {visible:win.talk.online;symbol:win.talk.deaf?"deaf":"head";onClicked:voice.setDeaf(!win.talk.deaf)}
            B.Btn {symbol:"restore";tip:"返回主窗口";onClicked:{win.showNormal();win.raise();win.requestActivate()}}
            B.Btn {symbol:"close";onClicked:{win.floating=false;desk.preference("miniFloat",false)}}
        }
    }
}
