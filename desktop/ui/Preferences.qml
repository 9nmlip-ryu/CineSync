import QtQuick
import CineSync.Frames 1.0
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Settings content. Shown as a page of the main window, or inside
// PreferencesWindow when the main window is in a compact mode.
Item {
    id: prefs
    objectName:windowed?"optionsPane":"optionsPage"
    required property var shell
    property bool windowed:false
    signal done()
    // A page keeps what is changed often. The rest stands one level deeper, behind a row with
    // its present state (Door). There is no third level.
    // The page of the look has a preview beside it.
    readonly property int lookPage:14
    readonly property bool fine:page===lookPage
    // The library keeps its second level itself.
    readonly property var guest:page===12?workspacePrefs.item:null
    readonly property var deep:currentEntry.deeper?.find(d=>d.page===page)||(guest?.deeper?{name:guest.deeper}:null)
    function rise(){if(guest?.deeper)guest.deeper="";else go(currentEntry.page)}
    function leaveColors(){Theme.draft=null;if(colours)colours.openSection=-1}
    readonly property var colours:look.item?.colours||null
    function close(){if(find.text){find.clear();return}if(deep&&page!==straight)rise();else done()}
    // Someone sent to a second-level page from elsewhere goes back there in one step.
    property int straight:-1
    // Snapshot the receiver and arguments before an update can recycle the row.
    property bool moduleDialogPending:false
    function moduleDialog(target, method, args) {
        if(!target||moduleDialogPending)return
        moduleDialogPending=true
        Qt.callLater(function(){
            try {
                if(target&&typeof target[method]==="function")target[method](...args)
            } finally { prefs.moduleDialogPending=false }
        })
    }
    property int requestedPage:0
    // Page numbers are also used by the main window, the theatre and --show-settings.
    // Keep them independent of the visible order and of pending module changes.
    readonly property bool hasSessions:shell.hasVoice||shell.hasSync
    readonly property var navigation:[
        {group:"通用",name:"常规与外观",icon:"settings",page:0,deeper:[{name:"更多外观",page:lookPage},{name:"首页与布局",page:15}]},
        {group:"通用",name:"快捷键",icon:"keyboard",page:1,hidden:!hasSessions},
        {group:"通用",name:"通知与聊天",icon:"bell",page:2,hidden:!hasSessions,
            deeper:[{name:"提示音",page:16},{name:"弹幕与互动",page:17,hidden:!shell.hasSync},{name:"聊天记录",page:18}]},
        {group:"语音与观影",name:"语音设置",icon:"mic",page:3,hidden:!shell.hasVoice,
            deeper:[{name:"音质与降噪",page:19},{name:"自动音量",page:5,hidden:Qt.platform.os==="osx"}]},
        {group:"语音与观影",name:"播放与同步",icon:"play",page:6,hidden:!shell.hasSync,deeper:[{name:"高级",page:20}]},
        {group:"语音与观影",name:"影厅设置",icon:"film",page:7,hidden:!shell.hasSync,
            deeper:[{name:"座椅与银幕",page:21},{name:"影厅音效",page:4,hidden:!shell.hasVoice}]},
        {group:"功能与扩展",name:desk.workspace?.label||"影视库",icon:"library",page:12,hidden:!shell.hasLibrary},
        {group:"功能与扩展",name:"浏览器扩展",icon:"browser",page:13,hidden:!shell.hasSync&&!shell.hasLibrary},
        {group:"功能与扩展",name:"模组管理",icon:"layout",page:11,deeper:[{name:"安装与更新",page:22,hidden:!shell.signedAddons}]},
        {group:"系统",name:"网络与自检",icon:"network",page:8,
            deeper:[{name:"同步服务器",page:23,hidden:!shell.hasSync},{name:"诊断工具",page:9}]},
        {group:"系统",name:"关于与更新",icon:"info",page:10}
    ].filter(item=>!item.hidden).map(item=>item.deeper?Object.assign(item,{deeper:item.deeper.filter(d=>!d.hidden)}):item)
    function indexOfPage(n){
        return navigation.findIndex(item=>item.page===n||item.deeper?.some(d=>d.page===n))
    }
    readonly property int page:indexOfPage(requestedPage)>=0?requestedPage:0
    readonly property var currentEntry:navigation[indexOfPage(page)]||navigation[0]
    property var samples:[]
    property int serial:0
    Rectangle {anchors.fill:parent;z:-1;visible:prefs.windowed;color:Theme.bg}
    property string feedback:""
    property int captureIndex:-1
    property bool testingVolume:false
    Timer {id:feedbackReset;interval:2400;onTriggered:prefs.feedback=""}
    Timer {id:duckReset;interval:3000;onTriggered:prefs.testingVolume=false}
    function say(s){feedback=s;feedbackReset.restart()}
    function showHomeCards(){const row=homeLayout.need().cardRow;chooseSetting({n:15,title:row.label,node:row})}
    function chooseSetting(match){
        // The delegate dies when the query is cleared. Leave both the lookup
        // and the reveal on the persistent page, after its layout has settled.
        reveal.pageId=match.n;reveal.title=match.title;reveal.module=!!match.group
        reveal.row=match.node;reveal.remaining=10
        go(match.n)
        if(match.node&&match.node===homeLayout.item?.cardRow)match.node.expanded=true
        find.clear();reveal.restart()
    }
    Timer {
        id:reveal;interval:32;repeat:true
        property int pageId:-1
        property int remaining:0
        property string title
        property bool module
        property var row
        onTriggered:{
            if(--remaining<=0||!prefs.visible||prefs.page!==pageId||find.text){stop();return}
            const item=module?workspacePrefs.item?.revealSetting(title):row
            if(!item?.visible||!item.height)return
            const y=item.mapToItem(body,0,0).y
            if(y+item.height>flick.contentHeight+1||remaining>8)return
            flick.contentY=Math.max(0,Math.min(y-12,flick.contentHeight-flick.height))
            marker.y=y;marker.height=item.height;flash.restart()
            stop()
        }
    }
    function go(n){
        if(indexOfPage(n)<0)n=0
        if(n===page)return
        const next=indexOfPage(n),previous=indexOfPage(page)
        const forward=next===previous?n!==currentEntry.page:next>previous
        dissolve.stop();still.visible=false
        if(visible&&still.capture(flick)){
            still.visible=true;drift.to=forward?-14:14;dissolve.restart()
        }
        slide.from=forward?14:-14
        requestedPage=n
    }
    FrozenFrame {
        id:still;objectName:"settingsStill";visible:false;z:5;x:flick.x;y:flick.y;width:flick.width;height:flick.height
        transform:Translate {id:stillShift}
        ParallelAnimation {
            id:dissolve
            NumberAnimation {id:drift;target:stillShift;property:"x";from:0;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
            NumberAnimation {target:still;property:"opacity";from:1;to:0;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
            onStopped:{still.visible=false;still.clear()}
        }
    }
    function stopTests(){
        if(voice.info.trial)voice.testInput(false)
        if(testingVolume){voice.previewDuck(false);testingVolume=false;duckReset.stop()}
    }
    onVisibleChanged:{
        captureIndex=-1
        if(visible){serial++;flick.contentY=0;opening.restart();forceActiveFocus()}
        else {
            leaveColors()
            dissolve.stop();still.clear();stopTests()
            // What only a search needed goes again. Pages
            // that were opened stay, with everything that was left open on them.
            reveal.stop();reveal.row=null
            letGo.restart()
        }
    }
    // A page of settings is built when it is first shown, or for a search.
    property bool gathered:false
    function sections(){return Array.from(body.children).filter(c=>c.number!==undefined)}
    // Early: the pages come one after another between frames, while the field
    // has the focus but no text yet. A search itself waits for all of them.
    function gather(early){
        for(const s of sections())if(s.status!==Loader.Ready&&(!early||!s.active))s.asynchronous=early
        gathered=true
    }
    Timer {
        // A page that is just being built is finished first.
        id:letGo;interval:120;repeat:true
        onTriggered:{
            if(!prefs.visible&&!find.text.trim()){
                if(prefs.sections().some(s=>s.status===Loader.Loading))return
                prefs.gathered=false
            }
            stop()
        }
    }
    // Nothing is left half built when the program ends.
    Connections {target:Qt.application;function onAboutToQuit(){prefs.gathered=false}}
    NumberAnimation {id:opening;target:prefs;property:"opacity";from:.35;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    onPageChanged:{
        straight=-1
        leaveColors()
        if(!flick)return
        captureIndex=-1;feedback="";stopTests();flick.contentY=0
        if(visible){slide.restart();fade.restart()}
    }
    property int historySerial:0
    Connections {
        target:desk;ignoreUnknownSignals:true
        function onUpdated(){prefs.serial++}
        function onUpdateOptionsChanged(){prefs.serial++}
        function onHistoryOptionsChanged(){prefs.serial++;prefs.historySerial++}
    }
    Shortcut {sequence:"Escape";enabled:prefs.visible;onActivated:if(prefs.captureIndex>=0)prefs.captureIndex=-1;else prefs.close()}
    function saved(key,fallback){
        let revision=serial
        return desk.preferenceText(key)===""?fallback:desk.setting(key)
    }
    function number(key,fallback){
        let revision=serial,v=desk.preferenceText(key)
        return v===""?fallback:Number(v)
    }
    function audio(key,fallback){
        let value=voice.audio[key]
        if(value===undefined||value===null)return fallback
        if(typeof fallback==="boolean")return value===true||value==="true"||value===1
        if(typeof fallback==="number")return Number(value)
        return String(value)
    }
    function action(op){desk.shellOptions(op);serial++}
    MouseArea {anchors.fill:parent;enabled:prefs.windowed;onPositionChanged:if(pressed)prefs.Window.window.startSystemMove()}
    // In its own window the group list sits on a side panel; as a page it
    // shares the main window's background, like the other pages.
    Rectangle {
        visible:prefs.windowed
        width:184;height:parent.height;color:Theme.side
        Rectangle {anchors.right:parent.right;width:1;height:parent.height;color:Theme.line}
    }
    Field {
        id:find;objectName:"settingsSearch";x:12;y:10;width:160;placeholderText:"搜索设置"
        enabled:prefs.captureIndex<0
        onActiveFocusChanged:if(activeFocus)prefs.gather(true)
        onTextChanged:{
            if(text.trim())prefs.gather(false)
            matches.query=text;matches.currentIndex=0
        }
        Keys.onEscapePressed:event=>{event.accepted=!!text;if(text)clear()}
        Keys.onDownPressed:matches.incrementCurrentIndex()
        Keys.onUpPressed:matches.decrementCurrentIndex()
        onAccepted:if(!inputMethodComposing&&matches.currentItem)matches.currentItem.choose()
    }
    ListView {
        id:matches;objectName:"settingsMatches";x:12;y:51;width:160;height:parent.height-y-50;clip:true;visible:!!find.text.trim()
        // Follows the field once every page that can hold a result is there.
        property string query:""
        // Only static setting text is indexed. Never inspect user inputs or credentials.
        readonly property var initials:{
            let groups={y:"一与义于以优允压右员已应延异影扬抑有样游源演用益移约言语运银阅音页预颜",s:"缩少上使十双受声始式弱手搜收数时是束水深生示私索署色视设试说身适释随饰首鼠",x:"下信修先卸向响小悬戏效新显析校消现相系线续行许销闲需",b:"背不保别包备布并播本标步版绑补部闭",d:"底丢低到动单地多定导带度弹当待戴打抖掉断淡渡滴独电的短端等订读道错",g:"个关功告官广改更根格概管观规轨高",z:"中主住值制占噪在址增字展左帧座志找择指智暂最止正状知组置自装诊质资足载重钟阻驻",l:"临列录朗来栏率理留立聊览路连量铃",w:"为位务唯围外完往我文无未纹网",r:"软柔人任入日认",j:"景仅件加均境局己建径据捷接机检激界简纠结角解记近进键间降静",t:"图透他停厅台同听天套态所托提条添筒统退通题",f:"份分发否复房放方服法浮范返风",n:"你内拟能",p:"佩偏匹平排泡片盘配频",c:"侧偿冲出处存差常成持撤查次测称窗触迟长除",k:"克卡口可客宽库开快扩看空",q:"全其切前取启器强气浅清琴签请起轻迁驱",m:"名冒幕木模目码秒络迷面麦默",h:"画化合后含和回好恢或户换活混环缓衡话过",a:"安按",e:"耳"},out={}
            for(let k in groups)for(let ch of groups[k])out[ch]=k
            return out
        }
        function score(q,s){
            let i=0
            if(q===s)return 0
            if(s.startsWith(q))return 1
            if(s.includes(q))return 2
            for(let c of s)if(q[i]===c)i++
            return i===q.length?3:99
        }
        model:{
            const term=matches.query.toLowerCase().replace(/\s/g,"")
            if(!term)return []
            const aliases={"首页偏好":"卡片 syph kp","麦克风与耳机":"话筒 mic mkf ej","麦克风处理":"降噪 jz rnnoise 回声 aec hs","个人偏好":"界面颜色 深色 浅色 zts jmys","界面底色":"界面颜色 自定义 背景颜色 jmys zdy","主题色":"强调色 按钮颜色 qts","标志颜色":"logo 图标颜色","外观":"主题 预览 颜色 背景 zt yl ys","窗口背景":"毛玻璃 透明 亚克力 mbl tm","打开软件时播放":"开屏动画 开启动画 启动动画 kpdh qddh","窗口与布局":"布局 bj","播放与同步":"potplayer b f t b bftb","自动音量":"zdyl","影厅音效":"空间音效 kjyx","影厅设置":"自动关灯 关灯 周围亮度 zdgd zwld","影片背景":"横幅 banner 模糊 海报背景 hf mh yphf","用影片横幅作背景":"banner 横幅背景 hfbj","模组管理":"mzgl","语音设置":"yysz","影视库":"ysk","浏览器扩展":"llqkz"}
            aliases["弹幕与互动"]="弹幕 互动 表情 把手 快捷键 观影互动"
            aliases["通话音质"]="opus"
            aliases["耳机立体定位"]="kemar hrtf 双耳"
            aliases["网络不稳时补全声音"]="opus 丢帧补偿 plc"
            aliases["让每个人一样响"]="均衡 响度"
            aliases["按周围噪声自动调整阈值"]="环境噪声 自适应 语音概率"
            aliases["给别人的声音降噪"]="接收端降噪"
            aliases["听系统声音来认影片"]="回环"
            aliases["检查更新"]="qt qml"
            aliases["聊天记录"]="聊天记录 历史 私信 欢迎消息 保留期限 清空 导出 保存 ltjl lsjl sx qk dc"
            aliases["上次成功检查"]="自动检查 更新 检查更新 自动更新 ztjcgx jc gx zdgx"
            aliases["首页样式"]="卡片样式 动态 简约 syys dt jy"
            aliases["首页卡片"]="管理卡片 添加卡片 移除卡片 删除卡片 隐藏卡片 恢复默认卡片 sykp glkp"
            let out=[]
            function add(n,title,node,group="",keywords=""){
                if(!title||prefs.indexOfPage(n)<0)return
                let name=title.toLowerCase().replace(/\s/g,"")
                let initials=Array.from(name,ch=>matches.initials[ch]||ch).join("")
                let extra=((aliases[title]||"")+" "+(node?.caption||"")+" "+keywords).toLowerCase().replace(/\s/g,"")
                let r=Math.min(score(term,name),score(term,initials),score(term,extra))
                if(r<99&&!out.some(e=>e.n===n&&e.title===title))out.push({n:n,title:title,node:node,rank:r,group:group})
            }
            for(const section of prefs.sections())for(const g of section.item?.children||[]){
                if(!g.indexed)continue
                const n=section.number
                add(n,g.title,g)
                for(let row of g.contentRows){
                    if(typeof row.label==="string")add(n,row.label,row)
                }
            }
            for(const item of workspacePrefs.item?.searchEntries||[])
                add(12,item.title,null,item.group,item.keywords)
            for(let e of prefs.navigation){add(e.page,e.name,null);for(const d of (e.deeper||[]))add(d.page,d.name,null)}
            return out.sort((a,b)=>a.rank-b.rank)
        }
        delegate:Item {
            required property var modelData
            width:matches.width;height:52
            function choose(){prefs.chooseSetting(modelData)}
            Btn {width:parent.width;height:34;alignLeft:true;checked:parent.ListView.isCurrentItem;text:modelData.title;onClicked:parent.choose()}
            Txt {x:8;y:33;color:Theme.bareDim;font.pixelSize:11;width:parent.width-12;elide:Text.ElideRight
                text:{if(modelData.group)return "影视库 / "+modelData.group;const e=prefs.navigation[prefs.indexOfPage(modelData.n)];return e?(e.group+" / "+(e.deeper?.find(d=>d.page===modelData.n)?.name||e.name)):""}}
        }
        Txt {visible:matches.count===0;y:10;x:10;color:Theme.bareDim;text:"未找到相关设置\n换个关键词或按 Esc 清空";font.pixelSize:12}
    }
    Flickable {
      x:12;y:48;width:164;height:parent.height-y-(prefs.windowed?52:6);clip:true;contentHeight:sidebar.height;visible:!matches.visible
      ScrollBar.vertical:Scroll {}
      Column {
        id:sidebar;width:160;spacing:2
        readonly property bool compact:prefs.height<636
        Repeater {
            model:prefs.navigation
            delegate:Column {
                required property int index
                required property var modelData
                width:sidebar.width
                Txt {
                    visible:index===0||prefs.navigation[index-1].group!==modelData.group
                    leftPadding:10;bottomPadding:5
                    height:(sidebar.compact?25:29)+(index===0?0:sidebar.compact?6:10)
                    verticalAlignment:Text.AlignBottom
                    text:modelData.group;color:Theme.bareDim;font.pixelSize:Theme.textCaption;font.weight:Font.DemiBold
                }
                Btn {
                    width:parent.width;height:sidebar.compact?33:36;alignLeft:true;symbol:modelData.icon;text:modelData.name;pixels:Theme.textBody;size:17
                    checked:prefs.currentEntry.page===modelData.page;ink:checked?Theme.accent:Theme.ink
                    iconColor:checked?Theme.accent:Theme.bareDim
                    objectName:"preference"+modelData.page
                    Rectangle {
                        anchors.right:parent.right;anchors.rightMargin:10;anchors.verticalCenter:parent.verticalCenter
                        visible:modelData.page===11&&!!prefs.shell.signedAddons?.updateIds?.length
                        width:7;height:7;radius:4;color:"#479fff"
                    }
                    onClicked:if(!checked)prefs.go(modelData.page);else if(prefs.deep)prefs.rise()
                }
            }
        }
    }
    }
    Btn {x:12;y:parent.height-47;width:sidebar.width;height:34;visible:prefs.windowed;kind:"primary";text:"完成";objectName:"finishOptions";onClicked:prefs.close()}
    Btn {visible:!!prefs.deep;objectName:"settingsBack";x:194;y:13;symbol:"left";size:19;tip:prefs.currentEntry.name;onClicked:prefs.rise()}
    Txt {x:prefs.deep?234:201;y:15;height:30;font.pixelSize:Theme.textHeading;font.weight:Font.DemiBold;text:(prefs.deep||prefs.currentEntry).name}
    Btn {visible:prefs.fine;objectName:"resetColors";x:flick.x+prefs.span-width-16;y:13;symbol:"undo";size:16;pixels:13;text:"恢复默认颜色";ink:Theme.accent;onClicked:{prefs.leaveColors();Theme.restore()}}
    Later {
        id:handleSheet;owner:prefs
        HandleSheet {shell:prefs.shell}
    }
    component Group:Card {
        property bool indexed:true
        readonly property var contentRows:fields.children
        property string title
        default property alias fields:fields.data
        Layout.fillWidth:true;implicitHeight:fields.implicitHeight+30
        ColumnLayout {
            id:fields;x:17;y:14;width:parent.width-34;spacing:10
            Txt {visible:!!text;text:parent.parent.title;font.pixelSize:Theme.textSubtitle;Layout.bottomMargin:2}
        }
    }
    component Section:Loader {
        id:section
        required property int number
        default property alias content:section.sourceComponent
        readonly property bool shown:prefs.visible&&prefs.page===number
        property bool opened:false
        function need(){asynchronous=false;opened=true;return item}
        onShownChanged:if(shown)need()
        Layout.fillWidth:true
        visible:prefs.page===number
        active:opened||prefs.gathered&&prefs.indexOfPage(number)>=0
    }
    // The way to a page of the second level: its name and what is set there now.
    component Door:AbstractButton {
        id:door
        required property int page
        property string title
        property string state
        objectName:"settingsDoor"+page
        Layout.fillWidth:true;implicitHeight:36;hoverEnabled:true
        Accessible.role:Accessible.Button;Accessible.name:title+(state?"，"+state:"")
        onClicked:prefs.go(page)
        HoverHandler {cursorShape:Qt.PointingHandCursor}
        background:Rectangle {
            x:-9;width:parent.width+18;radius:Theme.cornerControl;color:door.hovered||door.down?Theme.hover:"transparent"
            border.color:door.visualFocus?Theme.accent:"transparent"
        }
        contentItem:RowLayout {
            spacing:8
            Txt {text:door.title}
            Txt {Layout.fillWidth:true;text:door.state;color:Theme.dim;font.pixelSize:Theme.textSmall;horizontalAlignment:Text.AlignRight}
            Icon {name:"right";size:15;tint:Theme.dim}
        }
    }
    component Line:RowLayout {
        property string label
        Layout.fillWidth:true;spacing:10;Layout.minimumHeight:32
        Txt {text:parent.label;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone}
    }
    component Flag:Line {
        id:flag
        property bool audioKey:false
        property bool fallback:false
        property bool inverted:false
        property string key
        SwitchBar {
            checked:flag.inverted!==(flag.audioKey?prefs.audio(flag.key,flag.fallback):prefs.saved(flag.key,flag.fallback))
            Accessible.name:flag.label
            onClicked:{
                let state=flag.inverted!==checked
                if(flag.audioKey)voice.option(flag.key,state)
                else desk.preference(flag.key,state)
                if(flag.key==="miniFloat")prefs.shell.floating=state
            }
        }
    }

    component RunPolicy:RowLayout {
        id:policy
        required property string moduleId
        required property var service
        property bool panel:false
        property bool lazy:false
        readonly property bool extended:typeof service?.setRunMode==="function"
        Layout.fillWidth:true
        Txt {text:"运行模式";color:Theme.dim;font.pixelSize:Theme.textSmall}
        Combo {
            objectName:"policy-"+policy.moduleId
            implicitWidth:126
            model:policy.extended?["后台常驻","按需加载","任务驱动"]:["后台常驻","按需加载"]
            // What each mode does lives in the tooltip, not as text under the row.
            ToolTip.visible:hovered&&!popup.visible
            ToolTip.delay:650
            ToolTip.text:policy.lazy?(policy.service?"下次启动生效，不中断当前任务":"首次打开时启动"):
                policy.service?.runMode==="tasks"?"保留后台任务，闲置时释放界面":
                policy.service?.runMode==="demand"?"首次打开时恢复任务":"随客户端启动"
            currentIndex:policy.lazy||policy.service?.runMode==="demand"?1:policy.service?.runMode==="tasks"?2:0
            onActivated:index=>{
                if(policy.panel)prefs.shell.signedAddons.startup(policy.moduleId,index===1)
                if(policy.extended)policy.service.setRunMode(["resident","demand","tasks"][index])
            }
        }
        Item {Layout.fillWidth:true}
    }
    component ModuleRow:ColumnLayout {
        id:row
        required property var dataRow
        readonly property var plugin:dataRow.plugin||null
        readonly property var manager:prefs.shell.signedAddons
        readonly property bool bundled:!!dataRow.key
        readonly property bool dormant:!!dataRow.dormant
        readonly property bool present:bundled?dataRow.installed:dormant||!!plugin?.installed
        readonly property bool running:bundled?dataRow.enabled:dormant?!dataRow.disabled:!!plugin?.panel
        readonly property string key:dataRow.key||dataRow.id
        readonly property bool removed:!!manager?.removed.includes(key)
        readonly property bool subscribed:!!manager?.subscriptions.includes(key)
        readonly property bool waiting:!!manager?.pending.includes(key)
        readonly property bool busy:!!plugin?.deploying||(!bundled&&!!manager?.busy)
        readonly property string suffix:dataRow.page===5?"":"-"+key
        // Only link to a live panel. Older panels expose their own named tabs.
        readonly property var activePanel:!bundled&&present&&running&&!removed?plugin?.panel:null
        readonly property int settingsIndex:typeof activePanel?.navigate==="function"&&
            typeof activePanel.names?.indexOf==="function"?activePanel.names.indexOf("设置"):-1
        property bool expanded:false
        Layout.fillWidth:true;spacing:5
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Theme.line}
        RowLayout {
            Layout.fillWidth:true;spacing:8;Layout.topMargin:4
            ColumnLayout {
                spacing:2;Layout.fillWidth:true;Layout.minimumWidth:60
                Txt {Layout.fillWidth:true;text:row.plugin?.label||row.dataRow.label||"";font.pixelSize:Theme.textSubtitle}
                Txt {
                    Layout.fillWidth:true;font.pixelSize:Theme.textCaption
                    color:row.plugin?.failed?Theme.red:row.running&&row.present&&!row.dataRow.pending&&!row.dataRow.blocked?Theme.accent:Theme.dim
                    text:row.bundled?row.dataRow.status:row.removed?"重启后移除":row.waiting?"重启后更新":
                        (row.plugin?.failed?"加载异常":!row.present?"未安装":row.running?(row.dormant?"等待打开":"已启用"):"已停用")
                        +(row.subscribed?"  ·  已订阅":"")+(row.present&&row.plugin?.version?"  ·  "+row.plugin.version.split(" ")[0]:"")
                }
            }
            Btn {
                objectName:"addonSettings"+row.suffix
                visible:typeof row.activePanel?.openSettings==="function"||row.settingsIndex>=0
                enabled:!row.busy
                kind:"normal";text:"设置"
                onClicked:{
                    if(!row.activePanel)return
                    prefs.close()
                    prefs.shell.openPage(row.dataRow.page)
                    if(typeof row.activePanel.openSettings==="function")row.activePanel.openSettings()
                    else if(row.settingsIndex>=0)row.activePanel.navigate(row.settingsIndex)
                }
            }
            Btn {
                visible:!row.bundled&&!row.removed&&(!row.dormant||row.subscribed)
                kind:"normal";text:row.expanded?"收起":"组件"
                onClicked:row.expanded=!row.expanded
            }
            Btn {
                objectName:"toggleLocalAddon"+row.suffix
                visible:row.present&&(!row.bundled||row.dataRow.wanted)
                enabled:!row.busy&&!row.removed&&!row.dataRow.blocked
                kind:"normal";text:row.running?"停用":"启用"
                onClicked:if(row.bundled)desk.setModuleEnabled(row.key,!row.running)
                    else if(row.manager)row.manager.panelAction(row.key,false,!row.running)
                    else if(row.plugin)row.plugin.setEnabled(!row.running)
            }
            Btn {
                objectName:"installLocalAddon"+row.suffix
                visible:!row.bundled||!!row.dataRow.removable
                enabled:!row.busy&&!row.removed&&(!row.bundled||row.dataRow.available)
                kind:"normal"
                text:row.bundled&&row.dataRow.wanted!==row.present?(row.present?"撤销卸载":"撤销安装"):(row.present?"卸载":"安装")
                onClicked:{
                    if(row.bundled)desk.toggleModule(row.key)
                    else if(row.manager&&(row.plugin||row.dormant))prefs.moduleDialog(row.manager,"panelAction",[row.key,true,!row.present])
                    else if(row.plugin)prefs.moduleDialog(row.plugin,"setInstalled",[!row.present])
                    else row.manager.refresh(row.key)
                }
            }
        }
        RunPolicy {
            visible:!row.bundled&&row.present&&row.running&&!!row.manager&&!row.removed
            moduleId:row.key;service:row.plugin;lazy:!!row.dataRow.lazy;panel:true
        }
        Txt {
            visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;font.pixelSize:Theme.textCaption
            color:row.plugin?.failed?Theme.red:Theme.dim
            text:row.plugin?(row.plugin.failed?row.plugin.status:(row.plugin.notice||"")):""
        }
        Line {
            visible:row.present&&!!row.plugin&&(row.expanded||!row.plugin.runtimePresent)
            label:row.plugin?.runtimeStatus||""
            Btn {kind:"normal";text:"部署运行时";visible:!row.plugin?.runtimePresent;enabled:!row.busy;onClicked:row.plugin.deployRuntime()}
        }
        Flow {
            visible:row.expanded&&!row.removed;enabled:!row.busy
            Layout.fillWidth:true;spacing:5
            Btn {text:row.plugin?.updateReady?"安装更新":"检查更新";kind:row.plugin?.updateReady?"primary":"normal"
                visible:row.present&&!!row.plugin;onClicked:prefs.moduleDialog(row.plugin,row.plugin.updateReady?"applyRelease":"checkOnline",[])}
            Btn {
                menu:true;kind:"normal";text:"更多";onClicked:componentMenu.popup()
                visible:!!row.plugin||row.subscribed
                ActionMenu {
                    id:componentMenu
                    MoreItem {text:"更新源";visible:row.present&&!!row.plugin;onTriggered:prefs.moduleDialog(row.plugin,"configureUpdates",[])}
                    MoreItem {text:"本地组件更新";visible:row.present&&!!row.plugin;onTriggered:prefs.moduleDialog(row.plugin,"openRelease",[])}
                    MoreItem {text:"回退到上一版";visible:row.present&&!!row.plugin?.canRollback;onTriggered:prefs.moduleDialog(row.plugin,"rollback",[])}
                    MenuSeparator {visible:row.present&&row.subscribed;height:visible?implicitHeight:0}
                    MoreItem {text:"取消订阅";destructive:true;visible:row.subscribed;onTriggered:prefs.moduleDialog(row.manager,"unsubscribe",[row.key])}
                    MoreItem {text:"移除记录";destructive:true;visible:!!row.plugin&&!row.present&&!!row.manager;onTriggered:prefs.moduleDialog(row.manager,"forget",[row.key])}
                }
            }
        }
    }
    component MoreItem:MenuItem {
        property bool destructive:false
        height:visible?implicitHeight:0
        palette.text:destructive?Theme.dangerInk:Theme.ink
        palette.highlightedText:destructive?Theme.dangerInk:Theme.ink
    }
    component SoundFlag:Flag {audioKey:true}
    component Level:Line {
        id:level
        property string key
        property int fallback:100
        property int maximum:200
        property int minimum:0
        property string suffix:"%"
        property bool sound:true
        Layout.minimumHeight:19
        RangeBar {
            id:range;Layout.preferredWidth:Math.min(248,prefs.width*.34);from:level.minimum;to:level.maximum;stepSize:1
            value:level.sound?prefs.audio(level.key,level.fallback):prefs.number(level.key,level.fallback)
            onMoved:if(level.sound)voice.option(level.key,value);else desk.uiValue(level.key,value)
        }
        Txt {Layout.preferredWidth:55;text:Math.round(range.value)+level.suffix;color:Theme.dim;horizontalAlignment:Text.AlignRight}
    }
    component SoundChoice:Line {
        id:choice
        property string key
        property var choices
        property int fallback:0
        Combo {implicitWidth:235;model:choice.choices;currentIndex:prefs.audio(choice.key,choice.fallback);onActivated:voice.option(choice.key,currentIndex)}
    }
    component Link:Line {
        id:link
        property string caption
        signal run()
        Btn {kind:"normal";text:link.caption;onClicked:link.run()}
    }
    component Device:Line {
        id:device
        property bool input
        readonly property string key:input?"input":"output"
        Combo {
            Layout.preferredWidth:Math.max(0,Math.min(prefs.width-490,300))
            model:prefs.visible&&prefs.page===3?voice.devices(device.input):["系统默认"]
            currentIndex:Math.max(0,model.indexOf(prefs.audio(device.key,"")))
            onActivated:voice.option(device.key,currentIndex?currentText:"")
        }
    }
    Later {
        id:layoutConfirm;owner:prefs
        Decision {
            parent:Overlay.overlay;title:"恢复全部布局？";confirmText:"恢复布局"
        message:"首页卡片宽度、导航和模组顺序、侧边栏、影厅与影视库布局及窗口模式将恢复默认。配色和个人资料会保留。"
            onAccepted:{prefs.shell.resetLayout();layoutUndo.restart()}
        }
    }
    Timer {id:layoutUndo;interval:10000;onTriggered:prefs.shell.layoutBackup=null}
    Btn {
        z:7;visible:layoutUndo.running&&!!prefs.shell.layoutBackup
        anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom;anchors.bottomMargin:18
        kind:"normal";text:"已恢复布局 · 撤销";onClicked:{layoutUndo.stop();prefs.shell.undoLayout()}
    }
    Rectangle {
        visible:!!prefs.feedback;z:6
        width:feedbackLabel.implicitWidth+30;height:36;radius:Theme.cornerControl
        x:flick.x+(flick.width-width)/2;y:parent.height-height-20
        color:Theme.btn;border.color:Theme.edge
        Txt {id:feedbackLabel;anchors.centerIn:parent;text:prefs.feedback;color:Theme.accent}
    }
    // The preview of the look stays in sight: beside the settings, or above them when it is narrow.
    readonly property real span:Math.min(fine?1100:876,width-196-9)
    readonly property bool broad:span>=780
    Loader {
        id:preview;objectName:"lookPreview";active:prefs.fine&&prefs.visible;visible:active
        x:prefs.broad?196+prefs.span-width-16:196;y:58
        width:prefs.broad?Math.min(400,prefs.span*.38):prefs.span-16
        height:prefs.broad?width*.68:Math.max(112,Math.min(190,prefs.height*.27))
        sourceComponent:LookPreview {}
        opacity:0
        onLoaded:show.restart()
        NumberAnimation {id:show;target:preview;property:"opacity";from:Theme.still?1:0;to:1;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
    }
    Flickable {
        id:flick;objectName:"settingsContent";x:196;y:58+(prefs.fine&&!prefs.broad?preview.height+12:0)
        width:prefs.fine&&prefs.broad?prefs.span-preview.width-16:prefs.span;height:parent.height-y-13
        clip:true;boundsBehavior:Flickable.StopAtBounds
        contentWidth:width;contentHeight:body.implicitHeight+4
        transform:Translate {id:pageShift}
        NumberAnimation {id:slide;target:pageShift;property:"x";to:0;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
        NumberAnimation {id:fade;target:flick;property:"opacity";from:.66;to:1;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
        ScrollBar.vertical:Scroll {interactive:true}
        Rectangle {
            id:marker;objectName:"settingsHighlight";z:9;width:flick.width-16;radius:10;color:Theme.accent;opacity:0
            NumberAnimation {id:flash;target:marker;property:"opacity";from:Theme.still?0:.2;to:0;duration:950}
        }
        ColumnLayout {
            id:body;width:flick.width-16;spacing:12
            Section {
                number:0
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"个人偏好"
                        Line {
                            label:"深浅色"
                            Segmented {
                                id:mode;objectName:"colorMode"
                                model:Theme.personal?["深色","浅色","自定义"]:["深色","浅色"]
                                onPicked:index=>Theme.mode(index)
                                Binding {target:mode;property:"currentIndex";value:Theme.scheme}
                            }
                        }
                        Line {label:"名称";Field {implicitWidth:240;maximumLength:20;text:prefs.shell.nickname;placeholderText:"还没有设置"
                            onEditingFinished:{prefs.shell.nickname=text.trim();desk.saveName(prefs.shell.nickname)}}}
                        Line {
                            label:"关闭窗口时"
                            Combo {
                                objectName:"closingWay";implicitWidth:235;model:["每次询问","最小化到托盘","退出"]
                                currentIndex:{prefs.serial;return Math.max(0,["ask","tray","quit"].indexOf(desk.closingWay()))}
                                onActivated:{desk.setClosing(["ask","tray","quit"][currentIndex]);prefs.serial++}
                            }
                        }
                        Flag {label:"迷你悬浮窗";key:"miniFloat"}
                    }
                    Group {
                        Door {page:14;title:"更多外观";state:(Theme.wantsGlass?"背景真实透出":"背景柔光")}
                        Door {page:15;title:"首页与布局";state:"首页 "+(prefs.shell.homeChoices||[]).filter(c=>c.visible).length+" 张卡片"}
                    }
                }
            }
            Section {
                number:prefs.lookPage;id:look
                ColumnLayout {
                    spacing:12
                    readonly property alias colours:picker
                    ThemePicker {id:picker;Layout.fillWidth:true}
                    Group {
                        title:"窗口背景"
                        Line {
                            label:"样式"
                            Segmented {
                                objectName:"groundStyle";model:["真实透出","柔光"];implicitWidth:166
                                currentIndex:prefs.number("ui/ground",0)===1?1:0
                                onPicked:index=>desk.uiValue("ui/ground",index)
                            }
                        }
                        Line {
                            label:"柔和度";visible:Theme.wantsGlass
                            Segmented {
                                objectName:"groundSoft";model:["一般","更柔","最柔"];implicitWidth:196
                                currentIndex:Theme.glassSoft
                                onPicked:index=>desk.uiValue("ui/groundSoft",index)
                            }
                        }
                        Line {
                            label:"透出多少";visible:Theme.wantsGlass
                            RangeBar {
                                id:groundShow;objectName:"groundShow";Layout.preferredWidth:210
                                from:10;to:50;stepSize:1;value:Theme.glassShow
                                Accessible.name:"窗口后面透出多少"
                                onMoved:desk.uiValue("ui/groundShow",Math.round(value))
                            }
                            Txt {text:Math.round(groundShow.value)+"%";color:Theme.dim;font.pixelSize:Theme.textSmall;Layout.preferredWidth:36;horizontalAlignment:Text.AlignRight}
                        }
                        Txt {
                            objectName:"groundReason";visible:Theme.wantsGlass&&!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone
                            text:desk.backdrop.reason;color:Theme.dim;font.pixelSize:Theme.textSmall
                        }
                    }
                    Group {
                        title:"界面"
                        RowLayout {
                            id:styleRow;objectName:"homeStyle";property string label:desk.leanOffered?"首页样式":""
                            visible:desk.leanOffered
                            readonly property int currentIndex:prefs.saved("simpleHome",false)?0:1
                            Layout.fillWidth:true;spacing:10
                            Repeater {
                                model:["简约","动态"]
                                AbstractButton {
                                    id:option;required property int index;required property string modelData
                                    text:modelData;checked:styleRow.currentIndex===index;hoverEnabled:true
                                    Layout.fillWidth:true;Layout.preferredWidth:1;Layout.preferredHeight:66
                                    background:Rectangle {radius:11;color:option.checked?Theme.selected:option.hovered?Theme.hover:Theme.card
                                        border.color:option.checked||option.visualFocus?Theme.accent:Theme.line}
                                    contentItem:RowLayout {
                                        spacing:10
                                        Icon {Layout.leftMargin:12;name:option.index?"play":"home";size:20;tint:Theme.accent}
                                        ColumnLayout {
                                            Layout.fillWidth:true;spacing:3
                                            Txt {text:option.text;font.bold:true;font.pixelSize:14}
                                            Txt {visible:option.width>201;text:option.index?"展示动画背景与实时变化":"突出状态与常用操作";font.pixelSize:12;color:Theme.dim}
                                        }
                                        Icon {Layout.rightMargin:12;opacity:option.checked?1:0;name:"check";size:16;tint:Theme.accent}
                                    }
                                    onClicked:desk.preference("simpleHome",index===0)
                                }
                            }
                        }
                        Line {
                            label:"左栏图标名称"
                            Segmented {
                                objectName:"railNames";model:["悬停时显示","一直显示"];implicitWidth:196
                                currentIndex:Theme.railNames?1:0
                                onPicked:index=>desk.uiValue("ui/railNames",index)
                            }
                        }
                        Line {
                            label:"界面缩放（重启后生效）"
                            Segmented {
                                objectName:"uiScale"
                                readonly property var steps:[100,110,125]
                                model:steps.map(n=>n+"%")
                                currentIndex:Math.max(0,steps.indexOf(prefs.number("ui/scale",100)))
                                onPicked:index=>desk.uiValue("ui/scale",steps[index])
                            }
                        }
                    }
                    Group {
                        title:"启动动画"
                        Line {
                            label:"打开软件时播放"
                            Btn {
                                objectName:"playOpening";text:"看一遍";kind:"normal";symbol:"play";size:14
                                visible:!Theme.still;enabled:!preview.item?.playing;onClicked:preview.item?.play()
                            }
                            SwitchBar {
                                objectName:"useOpening";Accessible.name:"打开软件时播放启动动画"
                                checked:prefs.number("ui/opening",1)!==0
                                onClicked:desk.uiValue("ui/opening",checked?1:0)
                            }
                        }
                    }
                }
            }
            Section {
                number:15;id:homeLayout
                ColumnLayout {
                    spacing:12
                    readonly property alias cardRow:homeCards
                    Group {
                        title:"首页偏好"
                        Line {
                            id:homeCards;label:"首页卡片"
                            property bool expanded:false
                            readonly property var choices:prefs.shell.homeChoices||[]
                            readonly property int added:choices.filter(c=>c.visible).length
                            onVisibleChanged:if(!visible)expanded=false
                            Txt {text:"已添加 "+homeCards.added+" / "+homeCards.choices.length;color:Theme.dim;font.pixelSize:Theme.textSmall}
                            Btn {
                                objectName:"manageHomeCards";kind:"normal"
                                text:homeCards.expanded?"收起":"管理卡片";symbol:homeCards.expanded?"up":"down";size:16
                                Accessible.name:homeCards.expanded?"收起首页卡片列表":"管理首页卡片"
                                onClicked:if(homeCards.expanded)homeCards.expanded=false;else prefs.showHomeCards()
                            }
                        }
                        ColumnLayout {
                            objectName:"homeCardsList";visible:homeCards.expanded;Layout.fillWidth:true;spacing:6
                            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Theme.line}
                            RowLayout {
                                Layout.fillWidth:true;spacing:10
                                Txt {
                                    Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:Theme.textSmall
                                    text:!homeCards.choices.length?"暂无可用卡片":!homeCards.added?"首页暂无卡片，可从下方添加。":"移除只影响首页，左侧导航和模组运行不受影响。"
                                }
                                Btn {
                                    objectName:"resetHomeCards";text:"恢复默认";symbol:"undo";size:16;pixels:Theme.textSmall
                                    enabled:!!prefs.shell.homeHidden?.length;ink:Theme.accent
                                    Accessible.name:"恢复默认首页卡片"
                                    onClicked:prefs.shell.resetHomeCards()
                                }
                            }
                            Repeater {
                                // Keep keyboard focus and scroll position as the selection changes.
                                model:homeCards.expanded?homeCards.choices.length:0
                                RowLayout {
                                    id:cardRow;required property int index
                                    readonly property var choice:homeCards.choices[index]
                                    readonly property bool added:!!choice?.visible
                                    Layout.fillWidth:true;spacing:10
                                    Txt {
                                        Layout.fillWidth:true;Layout.minimumWidth:0;wrapMode:Text.Wrap;maximumLineCount:2
                                        text:cardRow.choice?.label||""
                                    }
                                    Txt {text:cardRow.added?"已添加":"未添加";color:cardRow.added?Theme.accent:Theme.dim;font.pixelSize:Theme.textSmall}
                                    Btn {
                                        objectName:"homeCardToggle-"+(cardRow.choice?.key||"")
                                        kind:"normal";symbol:cardRow.added?"minimize":"plus"
                                        text:cardRow.added?"移除":"添加";size:15;pixels:Theme.textSmall
                                        Accessible.name:(cardRow.added?"从首页移除":"添加到首页")+(cardRow.choice?.label||"")
                                        onClicked:if(cardRow.choice)prefs.shell.setHomeCard(cardRow.choice.key,!cardRow.added)
                                        onVisualFocusChanged:if(visualFocus){
                                            const y=cardRow.mapToItem(body,0,0).y
                                            if(y<flick.contentY)flick.contentY=y
                                            else if(y+cardRow.height>flick.contentY+flick.height)flick.contentY=y+cardRow.height-flick.height
                                        }
                                    }
                                }
                            }
                        }
                        Link {label:"快速开始";caption:"重新显示快速开始";onRun:{
                            if(prefs.shell.homeHidden?.includes("quick"))prefs.shell.setHomeCard("quick",true)
                            desk.preference("homeSetupHidden",false)
                            prefs.say("已恢复引导，未完成设置时在首页显示")
                        }}
                    }
                    Group {
                        title:"布局"
                        Link {label:"卡片宽度、顺序和侧边栏";caption:"恢复全部布局";onRun:layoutConfirm.need().open()}
                    }
                }
            }
            Section {
                number:1
                ColumnLayout {
                    spacing:12
                    Group {
                        title:Qt.platform.os==="osx"?"应用内快捷键":"全局快捷键"
                        Repeater {
                            model:["播放与暂停","快退十秒","快进十秒","重新同步","切换麦克风","切换耳机静音","停止定向并闭麦","耳机音量降低","耳机音量提高"]
                            Line {
                                required property int index
                                required property string modelData
                                visible:desk.shortcutAvailable(index)
                                label:modelData
                                Btn {
                                    id:recorder
                                    objectName:"shortcut"+parent.index
                                    property bool listening:prefs.captureIndex===parent.index
                                    kind:listening?"outline":"normal";implicitWidth:180
                                    text:{let rev=prefs.serial;return listening?"请按下快捷键":desk.preferenceText("keys/"+parent.index)||"未设置"}
                                    onClicked:{forceActiveFocus();prefs.captureIndex=listening?-1:parent.index}
                                    onActiveFocusChanged:if(!activeFocus&&listening)prefs.captureIndex=-1
                                    Keys.onPressed:e=>{
                                        if(!listening)return
                                        e.accepted=true
                                        if(e.isAutoRepeat||[Qt.Key_Control,Qt.Key_Shift,Qt.Key_Alt,Qt.Key_Meta].includes(e.key))return
                                        if(e.key!==Qt.Key_Escape){
                                            if(!desk.setKey(parent.index,[Qt.Key_Backspace,Qt.Key_Delete].includes(e.key)?0:e.key,e.modifiers)){
                                                prefs.say("按键不可用或已占用");return
                                            }
                                            prefs.serial++
                                        }
                                        prefs.captureIndex=-1
                                    }
                                }
                            }
                        }
                        Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;text:"功能键可单独使用，其他键需配合修饰键。退格清除，Esc 取消。";color:Theme.dim;font.pixelSize:Theme.textSmall}
                        Link {visible:prefs.shell.hasVoice;label:"按键说话";caption:"设置说话按键";onRun:prefs.go(3)}
                        Line {label:"切换标签页";Txt{text:"Ctrl + Tab  /  Ctrl + Shift + Tab";color:Theme.dim}}
                    }
                }
            }
            Section {
                number:2
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"进出通知"
                        Flag {visible:prefs.shell.hasVoice;label:"语音频道";key:"notify/voice";fallback:true}
                        Flag {visible:prefs.shell.hasSync;label:"影厅";key:"notify/movie";fallback:true}
                        Flag {label:"右下角弹窗";key:"notify/popup";fallback:true}
                        Level {label:"提示音量";sound:false;key:"notify/volume";maximum:100;fallback:30}
                    }
                    Group {
                        visible:prefs.shell.hasVoice
                        title:"语音"
                        SoundFlag {label:"发言人悬浮窗";key:"speakersPanel"}
                    }
                    Group {
                        visible:prefs.shell.hasSync
                        title:"影厅"
                        Line {visible:Qt.platform.os==="windows";label:"弹幕";SwitchBar {checked:desk.interaction.danmaku;Accessible.name:"弹幕";onClicked:desk.configureInteraction("danmaku",checked)}}
                        Line {visible:Qt.platform.os==="windows";label:"互动表情";SwitchBar {checked:desk.interaction.emoji;Accessible.name:"互动表情";onClicked:desk.configureInteraction("emoji",checked)}}
                        Flag {label:"聊天气泡";key:"noBubbles";inverted:true}
                    }
                    Group {
                        Door {page:16;title:"提示音";state:["in","out"].map(k=>["关闭","轻铃","木琴","水滴"][prefs.number("notify/"+k,1)]).join(" / ")}
                        Door {page:17;title:"弹幕与互动";state:desk.interactionConflict?"快捷键被占用":"";visible:prefs.shell.hasSync}
                        Door {page:18;title:"聊天记录";state:prefs.saved("chat/save",true)?"保存到本机":"不保存"}
                    }
                }
            }
            Section {
                number:16
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"提示音"
                        Repeater {
                            model:["in","out"]
                            Line {
                                required property string modelData
                                label:modelData==="in"?"加入提示音":"退出提示音"
                                Combo {model:["关闭","轻铃","木琴","水滴"];currentIndex:prefs.number("notify/"+parent.modelData,1);onActivated:desk.uiValue("notify/"+parent.modelData,currentIndex)}
                                Btn {text:"试听";kind:"normal";onClicked:prefs.action("listen-"+parent.modelData)}
                            }
                        }
                    }
                    Group {
                        visible:prefs.shell.hasVoice
                        title:"朗读"
                        SoundFlag {label:"闭麦时朗读频道里的文字";key:"speakText"}
                        Txt {Layout.fillWidth:true;Layout.topMargin:-6;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:Theme.textSmall;text:"不朗读私信。"}
                    }
                }
            }
            Section {
                number:17
                ColumnLayout {
                    spacing:12
                    Group {
                        visible:Qt.platform.os==="windows";enabled:desk.interaction.danmaku;opacity:enabled?1:.45
                        title:"弹幕样式"
                        Rectangle {Layout.fillWidth:true;implicitHeight:46;radius:8;color:Theme.field
                            Txt {anchors.centerIn:parent;font.bold:true;font.pixelSize:desk.interaction.size*.8;opacity:desk.interaction.opacity/100;text:"这是一条示例弹幕"}}
                        StylePanel {Layout.fillWidth:true}
                    }
                    Group {
                        visible:Qt.platform.os==="windows";enabled:desk.interaction.emoji;opacity:enabled?1:.45
                        title:"快捷表情"
                        QuickMarks {Layout.fillWidth:true}
                    }
                    Group {
                        visible:Qt.platform.os==="windows"&&(desk.interaction.danmaku||desk.interaction.emoji)
                        title:"影片上的把手"
                        Line {
                            label:"把手位置"
                            HandlePosition {id:positionLabel;w:520;h:292}
                            Txt {text:positionLabel.caption;color:Theme.dim}
                            Btn {text:"调整";objectName:"adjustHandle";onClicked:handleSheet.need().present()}
                        }
                        Line {
                            label:"呼出快捷键"
                            Txt {text:desk.interactionConflict?"被别的软件占用":desk.interaction.key||"未设置";color:Theme.dim}
                            Btn {
                                id:captureKey;property bool listening:false
                                text:listening?"按一个键":"更换"
                                onClicked:{forceActiveFocus();listening=true}
                                onActiveFocusChanged:if(!activeFocus)listening=false
                                Keys.onPressed:e=>{
                                    if(!listening)return
                                    e.accepted=true
                                    if(e.key===Qt.Key_Escape){listening=false;return}
                                    if(e.key===Qt.Key_Backspace)desk.configureInteraction("key","")
                                    else if(e.text.length===1&&e.modifiers===Qt.NoModifier&&!/[0-9\s]/.test(e.text))desk.configureInteraction("key",e.text)
                                    else return
                                    listening=false
                                }
                            }
                        }
                    }
                    Group {
                        enabled:!prefs.saved("noBubbles",false);opacity:enabled?1:.45
                        title:"聊天气泡"
                        Level {label:"最短停留";key:"bubbleMin";maximum:prefs.number("bubbleMax",12);minimum:1;sound:false;fallback:4;suffix:" 秒"}
                        Level {label:"最长停留";key:"bubbleMax";maximum:60;minimum:prefs.number("bubbleMin",4);sound:false;fallback:12;suffix:" 秒"}
                    }
                }
            }
            Section {
                number:18
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"聊天记录"
                        Line {
                            label:"保存聊天记录到本机"
                            SwitchBar {objectName:"saveHistory";checked:prefs.saved("chat/save",true);onClicked:desk.chatPolicy("save",checked?1:0)}
                        }
                        Line {
                            label:"保留期限"
                            Combo {
                                objectName:"historyRetention";model:["永久保留","30 天","90 天"]
                                currentIndex:Math.max(0,[0,30,90].indexOf(prefs.number("chat/retention",0)))
                                onActivated:i=>{
                                    desk.chatPolicy("retention",[0,30,90][i])
                                    currentIndex=Qt.binding(()=>Math.max(0,[0,30,90].indexOf(prefs.number("chat/retention",0))))
                                }
                            }
                        }
                        Line {label:"保存在本机的记录";Txt {color:Theme.dim;text:{let rev=prefs.historySerial;return prefs.page===18?desk.chatUsage():""}}}
                        Line {
                            label:"记录目录"
                            Btn {text:"语音与私信";kind:"normal";onClicked:desk.chatPolicy("folder",0)}
                            Btn {text:"观影";kind:"normal";onClicked:desk.chatPolicy("folder",1)}
                        }
                        Line {
                            label:"导出已保存的记录"
                            Btn {text:"当前语音会话";kind:"normal";onClicked:desk.chatPolicy("export",0)}
                            Btn {text:"当前影厅";kind:"normal";onClicked:desk.chatPolicy("export",1)}
                        }
                        Line {
                            label:"清空本机记录"
                            Btn {text:"当前语音会话";kind:"normal";onClicked:desk.chatPolicy("voice",0)}
                            Btn {text:"当前影厅";kind:"normal";onClicked:desk.chatPolicy("room",0)}
                            Btn {text:"全部";kind:"normal";ink:Theme.dangerInk;onClicked:desk.chatPolicy("clear",0)}
                        }
                        Line {visible:prefs.shell.hasVoice;label:"隐藏服务器欢迎消息";SwitchBar {checked:voice.hideWelcome;onClicked:voice.hideWelcome=checked}}
                    }
                }
            }
            Section {
                number:3
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"麦克风与耳机"
                        Device {input:true;label:"麦克风"}
                        Device {label:"耳机 / 扬声器"}
                        Level {label:"麦克风音量";key:"gain"}
                        Level {label:"耳机音量";key:"volume"}
                    }
                    Group {
                        title:"说话与试麦"
                        SoundChoice {label:"连接语音时";key:"startup";fallback:2;choices:["闭麦","开麦","记住上次状态"]}
                        Line {
                            label:"说话方式"
                            Combo {implicitWidth:235;model:["常开麦克风","语音激活","按键说话"]
                                currentIndex:prefs.audio("ptt",false)?2:prefs.audio("gate",true)?1:0
                                onActivated:{voice.option("ptt",currentIndex===2);voice.option("gate",currentIndex===1)}}
                        }
                        Line {
                            visible:prefs.audio("ptt",false)||prefs.audio("holdMute",false);label:"说话 / 临时闭麦键"
                            Combo {model:["F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12","鼠标侧键 1","鼠标侧键 2","右 Ctrl"]
                                property var codes:[112,113,114,115,116,117,118,119,120,121,122,123,5,6,163]
                                currentIndex:codes.indexOf(prefs.audio("pttKey",119));onActivated:voice.option("pttKey",codes[currentIndex])}
                        }
                        ColumnLayout {
                            Layout.fillWidth:true;spacing:0
                            Line {
                                label:"收到的声音"
                                MicMeter {
                                    id:micMeter;objectName:"micMeter";Layout.preferredWidth:Math.min(248,prefs.width*.34)
                                    running:!!voice.info.trial||!!voice.info.online&&!!voice.info.mic
                                }
                                Txt {Layout.preferredWidth:55;text:micMeter.running&&micMeter.loudness>0?Math.max(-80,Math.round(micMeter.level))+" dB":"";color:Theme.dim;horizontalAlignment:Text.AlignRight}
                            }
                            Txt {
                                readonly property bool raised:micMeter.trigger>0&&micMeter.needed>prefs.audio("gateDb",-45)+1.5
                                objectName:"micWord";Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:Theme.textSmall
                                color:micMeter.running?micMeter.tone:Theme.dim
                                text:!micMeter.running?voice.info.online?"麦克风已关闭":"开始试麦后，这里会显示别人能不能听到你":
                                    micMeter.word+(!micMeter.sent&&raised?"。周围较吵，现在要高于 "+Math.round(micMeter.needed)+" dB":"")
                            }
                        }
                        Level {enabled:!prefs.audio("ptt",false)&&prefs.audio("gate",true);label:"说话阈值";key:"gateDb";fallback:-45;minimum:-80;maximum:-10;suffix:" dB"}
                        Link {
                            visible:!voice.info.online&&!voice.info.busy
                            label:"试麦";caption:voice.info.trial?"停止试麦":"开始试麦"
                            onRun:if(voice.info.trial)voice.testInput(false);else if(!voice.testInput(true))prefs.say("麦克风无法打开")
                        }
                    }
                    Group {
                        Door {page:19;title:"音质与降噪";state:["智能均衡","高清人声","低延迟","观影优化","弱网优化","自定义"][prefs.audio("quality",0)]}
                        Door {page:5;title:"自动音量";state:prefs.audio("duck",false)?"已开启":"已关闭";visible:!(Qt.platform.os==="osx")}
                    }
                    Group {
                        visible:prefs.shell.hasVoice&&Qt.platform.os==="windows";title:"数据迁移"
                        Link {label:"Mumble 配置与身份";caption:"预览导入";onRun:voice.importMumble()}
                    }
                }
            }
            Section {
                number:19
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"音质"
                        SoundChoice {label:"通话音质";key:"quality";choices:["智能均衡","高清人声","低延迟","观影优化","弱网优化","自定义"]}
                        Level {visible:prefs.audio("quality",0)===5;label:"目标码率";key:"kbps";minimum:12;maximum:96;fallback:40;suffix:" kb/s"}
                        Level {visible:prefs.audio("quality",0)===5;label:"开始播放前缓冲";key:"bufferMs";minimum:10;maximum:100;fallback:30;suffix:" ms"}
                        SoundFlag {visible:prefs.audio("quality",0)===5;label:"更短的数据包（10 ms）";key:"shortFrames"}
                        SoundFlag {visible:prefs.audio("quality",0)===5;label:"丢包时自动纠错";key:"fec";fallback:true}
                        SoundFlag {label:"网络不稳时补全声音";key:"deepPLC";fallback:true}
                        SoundFlag {label:"让每个人一样响";key:"balance";fallback:prefs.audio("quality",0)!==1}
                    }
                    Group {
                        title:"降噪"
                        SoundFlag {label:"回声消除";key:"echo";fallback:true}
                        SoundFlag {label:"降噪";key:"noise";fallback:true;enabled:voice.canDenoise()}
                        SoundFlag {label:"自动增益";key:"agc"}
                        SoundChoice {label:"给别人的声音降噪";key:"receiveFilter";enabled:voice.canDenoise();choices:["关闭","适中","强"]}
                    }
                    Group {
                        title:"说话判断"
                        SoundFlag {visible:!prefs.audio("ptt",false);label:"按住快捷键暂时闭麦";key:"holdMute"}
                        SoundFlag {label:"按周围噪声自动调整阈值";key:"adaptive";fallback:true}
                        Level {label:"说完后再保持";key:"release";minimum:100;maximum:1000;fallback:400;suffix:" ms"}
                    }
                    Group {
                        title:"试麦与试听"
                        SoundFlag {visible:!voice.info.connected;enabled:!voice.info.trial;label:"试麦时听到自己（请戴耳机）";key:"monitor"}
                        Level {visible:!voice.info.connected&&prefs.audio("monitor",false);enabled:!voice.info.trial;label:"模拟延迟";key:"testDelay";maximum:500;fallback:0;suffix:" ms"}
                        Level {visible:!voice.info.connected&&prefs.audio("monitor",false);enabled:!voice.info.trial;label:"模拟丢包";key:"testLoss";maximum:40;fallback:0}
                        Link {label:"左右声道";caption:"试听";onRun:prefs.action("stereo")}
                    }
                }
            }
            Section {
                number:5
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"触发条件"
                        SoundFlag {label:"自动压低其他应用";key:"duck"}
                        SoundFlag {label:"别人说话时触发";key:"others";fallback:true}
                        SoundFlag {label:"自己说话时触发";key:"self"}
                    }
                    Group {
                        title:"音量与过渡"
                        Level {label:"音量保留";key:"level";fallback:45;maximum:100}
                        Level {label:"淡出";key:"down";fallback:150;maximum:5000;suffix:" ms"}
                        Level {label:"保持";key:"wait";fallback:600;maximum:5000;suffix:" ms"}
                        Level {label:"恢复";key:"up";fallback:800;maximum:5000;suffix:" ms"}
                    }
                    Group {
                        title:"应用与预设"
                        SoundChoice {label:"应用范围";key:"target";fallback:1;choices:["所有其他应用","仅下列应用","排除下列应用"]}
                        Field {Layout.fillWidth:true;maximumLength:512;text:prefs.audio("apps","PotPlayerMini64.exe PotPlayerMini.exe");onEditingFinished:voice.option("apps",text)}
                SoundFlag {label:prefs.shell.hasSync?"按是否进入影厅自动套用预设":"自动套用游戏预设";key:"autoDuck"}
                        Flow {
                            Layout.fillWidth:true;spacing:6
                            Btn {kind:"normal";text:"保存为游戏预设";onClicked:{voice.saveDuck(false);prefs.say("已保存游戏预设")}}
                            Btn {visible:prefs.shell.hasSync;kind:"normal";text:"保存为观影预设";onClicked:{voice.saveDuck(true);prefs.say("已保存观影预设")}}
                            Btn {kind:"normal";text:prefs.testingVolume?"停止试听":"试听 3 秒"
                                onClicked:{prefs.testingVolume=!prefs.testingVolume;voice.previewDuck(prefs.testingVolume);duckReset.restart()}}
                        }
                    }
                }
            }
            Section {
                number:6
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"播放"
                        Line {
                            label:"来源"
                            Combo {model:[(Qt.platform.os==="osx"?"本地播放":"PotPlayer"),"浏览器"];currentIndex:webPlayer.selected?1:0
                                onActivated:index=>{webPlayer.selectBrowser(index===1);currentIndex=Qt.binding(()=>webPlayer.selected?1:0)}}
                        }
                        Flag {label:"记住播放进度和偏移";key:"skipHistory";inverted:true}
                    }
                    Group {
                        title:"同步"
                        Flag {label:"自动校正播放进度";key:"sync/correct";fallback:true}
                        Flag {label:"等待成员缓冲和广告结束";key:"sync/wait";fallback:true}
                        Flag {visible:Qt.platform.os!=="osx";label:"进影厅后自动发现 PotPlayer";key:"sync/discover";fallback:true}
                        Line {visible:prefs.shell.hasLibrary&&!prefs.shell.libraryRests;label:"自动打开本机的同一部影片";SwitchBar {checked:desk.workspace?.autoMatch()||false;onClicked:desk.workspace.preference("autoMatch",checked)}}
                    }
                    Group {
                        Door {page:20;title:"高级";state:"校正阈值 "+Math.round(1000*prefs.number("sync/threshold",.30))+" ms"}
                    }
                }
            }
            Section {
                number:20
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"播放器与记录"
                        Link {visible:Qt.platform.os!=="osx";label:"本地播放器";caption:"指定 PotPlayer 路径";onRun:desk.action("player",0)}
                        Link {label:"本机续播记录";caption:"清空记录";onRun:desk.roomMenu("clearHistory")}
                        Link {label:"单机定时播放";caption:"设置时间";onRun:desk.roomMenu("solo")}
                    }
                    Group {
                        title:"识别影片"
                        Flag {label:"自动分析当前文件的音轨";key:"sync/autoFile";fallback:true}
                        Flag {visible:Qt.platform.os!=="osx";label:"听系统声音来认影片";key:"sync/loopback";fallback:false}
                        Txt {visible:!(Qt.platform.os==="osx");Layout.fillWidth:true;Layout.topMargin:-6;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:Theme.textSmall;text:"会包含其他应用的声音，只在内存中处理，不保存。"}
                    }
                    Group {
                        title:"同步校正"
                        Line {
                            label:"自动校正阈值"
                            RangeBar {id:threshold;Layout.preferredWidth:188;from:50;to:3000;stepSize:10
                                value:1000*prefs.number("sync/threshold",.30);onMoved:desk.threshold(value/1000)}
                            Txt {text:Math.round(threshold.value)+" ms";color:Theme.dim;Layout.preferredWidth:65}
                        }
                    }
                    Group {
                        title:"播放器诊断"
                        Link {label:(Qt.platform.os==="osx"?"本地播放":"PotPlayer");caption:"诊断进度读数";onRun:desk.roomMenu("diagnose")}
                        Txt {text:desk.diagnosis;visible:!!text;color:Theme.dim;Layout.fillWidth:true;elide:Text.ElideNone;wrapMode:Text.Wrap}
                    }
                }
            }
            Section {
                number:7
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"观影"
                        Flag {label:"自动关灯";key:"hallDusk"}
                        Txt {
                            text:"嵌入的影片播放时，周围和背景一起变暗。";color:Theme.dim;font.pixelSize:Theme.textSmall
                            Layout.fillWidth:true;Layout.topMargin:-6;wrapMode:Text.Wrap
                        }
                        Line {
                            label:"周围亮度";enabled:Theme.dusk;opacity:enabled?1:.45
                            RangeBar {
                                id:duskLight;objectName:"duskLight";Layout.preferredWidth:210
                                from:10;to:90;stepSize:5;value:Math.round(Theme.duskLight*100)
                                Accessible.name:"关灯时周围的亮度"
                                onMoved:desk.uiValue("hall/dusk",Math.round(value))
                            }
                            Txt {text:Math.round(duskLight.value)+"%";color:Theme.dim;font.pixelSize:Theme.textSmall;Layout.preferredWidth:36;horizontalAlignment:Text.AlignRight}
                        }
                    }
                    Group {
                        title:"影片背景"
                        Line {
                            label:"用影片横幅作背景"
                            SwitchBar {
                                objectName:"hallBanner";checked:Theme.banner;Accessible.name:"用影片横幅作背景"
                                onClicked:desk.uiValue("hall/banner",checked?1:0)
                            }
                        }
                        Txt {
                            text:"选定影片后，窗口背景换成它的横幅图。影视库里没有横幅的影片，背景不变。";color:Theme.dim;font.pixelSize:Theme.textSmall
                            Layout.fillWidth:true;Layout.topMargin:-6;wrapMode:Text.Wrap
                        }
                        Line {
                            label:"模糊程度";enabled:Theme.banner;opacity:enabled?1:.45
                            Segmented {
                                objectName:"hallBannerSoft";model:["一般","更柔","最柔"];implicitWidth:196
                                currentIndex:Theme.bannerSoft
                                onPicked:index=>desk.uiValue("hall/bannerSoft",index)
                            }
                        }
                    }
                    Group {
                        title:"影厅画面"
                        Flag {label:"显示银幕";key:"hallNoScreen";inverted:true}
                        Flag {label:"显示座位昵称";key:"hallNoNames";inverted:true}
                    }
                    Group {
                        Door {page:21;title:"座椅与银幕";state:["简约","写实","弧形"][Theme.hallStyle]||""}
                        Door {page:4;title:"影厅音效";state:prefs.audio("spatial",false)?"空间音效已开启":"空间音效已关闭";visible:prefs.shell.hasVoice}
                    }
                    Group {
                        Link {label:"影厅卡片与侧栏";caption:"恢复影厅布局";onRun:{prefs.shell.resetHallLayout();prefs.say("已恢复影厅布局")}}
                    }
                }
            }
            Section {
                number:21
                ColumnLayout {
                    spacing:12
                    HallStyle {Layout.fillWidth:true}
                }
            }
            Section {
                number:4
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"影厅音效"
                        SoundFlag {label:"根据座位启用空间音效";key:"spatial"}
                        SoundFlag {label:"耳机立体定位";key:"hrtf";fallback:true;enabled:voice.canLocate()}
                        SoundFlag {label:"影厅混响";key:"reverb"}
                        Level {label:"混响强度";key:"wet";fallback:25;maximum:100}
                        Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim;text:"按昵称匹配观影座位。右键语音成员可以手动指定座位。"}
                        Link {label:"左右声道";caption:"试听";onRun:prefs.action("stereo")}
                    }
                }
            }
            Section {
                number:13
                ColumnLayout {
                    spacing:12
                    ExtensionManager {
                        visible:prefs.visible&&prefs.page===13
                        syncAvailable:prefs.shell.hasSync
                        automatic:prefs.saved("extensionAuto",true)
                    }
                    Group {
                        visible:prefs.shell.hasSync;title:"网页播放"
                        Flag {label:"启动时自动连接扩展，允许扩展建房和入房";key:"webBridge";fallback:true}
                        Link {label:"网页播放器";caption:webPlayer.selected?"解除绑定":"绑定网页";onRun:webPlayer.selectBrowser(!webPlayer.selected)}
                    }
                }
            }
            Section {
                number:8
                ColumnLayout {
                    spacing:12
                    Group {
                        visible:prefs.hasSessions;title:"连接质量"
                        Txt {
                            Layout.fillWidth:true;wrapMode:Text.Wrap
                            text:[prefs.shell.hasSync?(screening.info.online?"观影往返  "+screening.info.rtt+" ms":"观影未连接"):"",
                                  prefs.shell.hasVoice?(voice.info.online?"语音  "+(voice.info.udp?"UDP":"TLS")+"    "+Math.max(0,voice.info.rtt)+" ms":"语音未连接"):""].filter(Boolean).join("      ")
                        }
                        Txt {text:"最近 60 秒往返延迟  ·  ms";font.pixelSize:Theme.textSmall;color:Theme.dim}
                        Canvas {
                            id:chart;Layout.fillWidth:true;implicitHeight:112
                            onPaint:{
                                const c=getContext("2d");c.reset()
                                let top=Math.max(100,...prefs.samples)
                                c.fillStyle=Theme.dim;c.font="13px sans-serif"
                                for(let i=0;i<3;i++){c.fillText(Math.round(top*(2-i)/2),7,16+44*i);c.strokeStyle=Theme.stroke;c.beginPath();c.moveTo(45,12+44*i);c.lineTo(width,12+44*i);c.stroke()}
                                c.strokeStyle=Theme.accent;c.lineWidth=2;c.beginPath()
                                prefs.samples.forEach((p,j)=>{const x=width-2-(prefs.samples.length-j-1)*(width-47)/60,y=100-p/top*88;if(!j)c.moveTo(x-2,y);c.lineTo(x,y)})
                                c.stroke()
                            }
                            Timer {interval:1000;repeat:true;running:prefs.visible&&chart.visible;triggeredOnStart:true
                                onTriggered:{if(screening.info.online||voice.info.online)prefs.samples=prefs.samples.slice(-59).concat([Math.max(0,screening.info.online?screening.info.rtt:voice.info.rtt)]);chart.requestPaint()}}
                        }
                        Txt {
                            visible:prefs.shell.hasSync&&screening.info.online;Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim
                            text:screening.info.route+(screening.info.dual?" · 双地址择优":"")+"    抖动 "+screening.info.jitter+" ms    重连 "+screening.info.reconnects+" 次    "+
                                 (screening.info.clockSynced?"时钟偏差 "+Math.round(1000*screening.info.clockOffset)+" ms":"等待校时")
                        }
                    }
                    Group {
                        visible:prefs.shell.hasVoice
                        title:"语音"
                        SoundFlag {label:"语音掉线自动重连";key:"reconnect";fallback:true}
                    }
                    Group {
                        Door {page:23;title:"同步服务器";state:(desk.preferenceText("sync/default")||String(desk.syncServers()[0]||"")).replace(/^wss?:\/\//,"");visible:prefs.shell.hasSync}
                        Door {page:9;title:"诊断工具";state:""}
                    }
                }
            }
            Section {
                number:23
                ColumnLayout {
                    spacing:12
                    Group {
                        visible:prefs.shell.hasSync;title:"同步服务器"
                        Combo {id:servers;Layout.fillWidth:true;model:{let rev=prefs.serial;return desk.syncServers()}
                            currentIndex:Math.max(0,model.indexOf(desk.preferenceText("sync/default")))}
                        RowLayout {
                            Layout.fillWidth:true
                            Btn {kind:"normal";text:"添加";onClicked:desk.roomMenu("addSync")}
                            Btn {kind:"normal";text:"设为默认 / 建房码";onClicked:desk.manageServer(servers.currentText,false)}
                            Btn {kind:"danger";text:servers.currentIndex===0?"清除建房码":"移除";onClicked:desk.manageServer(servers.currentText,true)}
                        }
                    }
                }
            }
            Section {
                number:9
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"校时与日志"
                        RowLayout {
                            visible:!!desk.clockReport;spacing:8;Layout.fillWidth:true
                            LoadingMark {objectName:"clockWaiting";side:20;running:desk.clockReport==="正在校时…"}
                            Txt {text:desk.clockReport;color:Theme.dim;Layout.fillWidth:true}
                        }
                        Line {
                            label:"连接记录"
                            Btn {kind:"normal";text:"网络校时";enabled:desk.clockReport!=="正在校时…";onClicked:desk.networkClock()}
                    Btn {visible:prefs.shell.hasSync&&screening.info.online;kind:"normal";text:"影厅校时";onClicked:screening.syncClock()}
                            Btn {kind:"normal";text:"查看日志";onClicked:prefs.shell.logs()}
                        }
                    }
                    Group {
                        visible:prefs.shell.hasVoice
                        title:"语音连接"
                        Link {label:"延迟、抖动和丢包";caption:"网络诊断";onRun:voice.options("stats")}
                        SoundFlag {label:"优先用 UDP（重连后生效）";key:"udp";fallback:true}
                    }
                    Group {
                        title:desk.betaBuild?"单人测试与自检":"系统自检"
                        Link {label:"检查本机运行环境与组件";caption:"开始自检";onRun:prefs.action("check")}
                        Line {
                            visible:desk.betaBuild&&prefs.hasSessions;label:"独立演示窗口"
                            Combo {id:guests;model:["1 位成员","2 位成员","3 位成员","4 位成员","5 位成员","6 位成员","7 位成员"]}
                            Btn {text:"启动演示";kind:"normal";onClicked:desk.launchDemo(guests.currentIndex+1)}
                        }
                    }
                }
            }
            Section {
                number:10
                ColumnLayout {
                    spacing:12
                    Group {
                        AboutLogo {Layout.fillWidth:true;caption:"v"+desk.clientVersion+"  ·  "+(desk.betaBuild?"测试版":"正式版")}
                        Flag {label:"每天自动检查，只提示";key:"updates/auto"}
                        Line {label:"上次成功检查";Txt {color:Theme.dim;text:{let rev=prefs.serial;return prefs.page===10?desk.lastUpdateCheck():""}}}
                        Link {label:"检查更新";caption:Qt.platform.os==="osx"?"查看发行页":"现在检查";onRun:prefs.action("update")}
                    }
                }
            }
            Section {
                number:11
                ColumnLayout {
                    spacing:12
                    Group {
                        id:moduleGroup;indexed:false
                        readonly property var manager:prefs.shell.signedAddons
                        title:"我的模组"
                        RowLayout {
                            enabled:!moduleGroup.manager?.busy;Layout.fillWidth:true;spacing:6
                            Txt {text:"模组更新";Layout.fillWidth:true}
                            Btn {
                                objectName:"checkLocalAddon";text:"检查更新";kind:"normal"
                                tip:"检查所有已订阅的模组"
                                onClicked:{
                                    if(moduleGroup.manager)moduleGroup.manager.refresh("")
                                    else prefs.action("update")
                                }
                            }
                        }
                        RowLayout {
                            spacing:8;Layout.fillWidth:true
                            LoadingMark {objectName:"moduleWaiting";side:20;running:!!moduleGroup.manager?.busy}
                            Txt {
                                Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Theme.dim;font.pixelSize:Theme.textSmall
                                text:moduleGroup.manager?.status||"语音聊天和同步观影可独立停用。影视库包含资源搜索与下载。更改在重启后生效。"
                            }
                        }
                        Repeater {
                            model:desk.modules
                            ModuleRow {required property var modelData;dataRow:modelData}
                        }
                        Repeater {
                            model:moduleGroup.manager?.managed||[]
                            ColumnLayout {
                                required property var modelData
                                property var pkg:modelData
                                Layout.fillWidth:true;spacing:8
                                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Theme.line}
                                RowLayout {
                                    Layout.fillWidth:true;spacing:8
                                    ColumnLayout {
                                        Layout.fillWidth:true;spacing:2
                                        RowLayout {
                                            Layout.fillWidth:true;spacing:4
                                            Txt {text:pkg.label;font.pixelSize:Theme.textSubtitle;Layout.maximumWidth:175}
                                            Txt {visible:pkg.present&&pkg.subscribed;text:"已订阅";color:Theme.dim;font.pixelSize:Theme.textCaption}
                                            Txt {text:"模组更新";Layout.fillWidth:true}
                                        }
                                        Txt {Layout.fillWidth:true;text:pkg.status+"  ·  v"+pkg.version+(pkg.latest?"  →  v"+pkg.latest:"");color:pkg.enabled&&pkg.present?Theme.accent:Theme.dim;font.pixelSize:Theme.textCaption}
                                    }
                                    Btn {objectName:"checkUpdate-"+pkg.id;kind:pkg.latest&&!pkg.ready?"primary":"normal";visible:pkg.present&&pkg.subscribed;enabled:!moduleGroup.manager.busy&&!pkg.ready;text:pkg.ready?"待重启":pkg.latest?"安装更新":"检查更新";onClicked:moduleGroup.manager.refresh(pkg.id)}
                                    Btn {
                                        objectName:"more-"+pkg.id;kind:"normal";menu:true;text:"更多";enabled:!moduleGroup.manager.busy
                                        onClicked:workspaceMenu.popup()
                                        ActionMenu {
                                            id:workspaceMenu
                                            MoreItem {objectName:"toggleLocalAddon-"+pkg.id;visible:pkg.present;text:pkg.enabled?"停用":"启用";onTriggered:moduleGroup.manager.manage(pkg.id,"toggle")}
                                            MoreItem {visible:pkg.rollback;text:"回退到上一版";onTriggered:moduleGroup.manager.manage(pkg.id,"rollback")}
                                            MoreItem {objectName:"restore-"+pkg.id;visible:pkg.present&&!pkg.subscribed&&pkg.defaultFeed;text:"恢复订阅";onTriggered:moduleGroup.manager.restoreSubscription(pkg.id)}
                                            MenuSeparator {visible:pkg.present;height:visible?implicitHeight:0}
                                            MoreItem {objectName:"subscription-"+pkg.id;visible:pkg.present&&pkg.subscribed;text:"取消订阅";destructive:true;onTriggered:prefs.moduleDialog(moduleGroup.manager,"unsubscribe",[pkg.id])}
                                            MoreItem {objectName:"installLocalAddon-"+pkg.id;text:pkg.present?"卸载":"安装";destructive:pkg.present;onTriggered:prefs.moduleDialog(moduleGroup.manager,"manage",[pkg.id,pkg.present?"remove":"install"])}
                                        }
                                    }
                                }
                                Txt {
                                    Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;font.pixelSize:Theme.textCaption
                                    textFormat:Text.PlainText;color:Theme.dim
                                    text:[pkg.warning,pkg.notes].filter(Boolean).join("\n");visible:pkg.present&&!!text
                                }
                                RowLayout {
                                    visible:pkg.present&&pkg.enabled;spacing:10
                                    ColumnLayout {
                                        Layout.fillWidth:true;spacing:2
                                        Txt {text:"跟随启动加载";font.pixelSize:Theme.textBody}
                                        Txt {
                                            Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:Theme.textSmall
                                            text:pkg.follows?"打开 M&C 时一起加载，自动查新集、整理和网页收藏随时可用。":
                                                "打开影视库、从首页播放、进入影厅或收到链接时才加载。加载之前不会自动查新集、整理，也收不到网页收藏。没下完的任务仍会让它在启动时加载。"
                                        }
                                    }
                                    SwitchBar {objectName:"followStart-"+pkg.id;checked:pkg.follows;Accessible.name:"影视库跟随启动加载";onClicked:moduleGroup.manager.followStart(pkg.id,checked)}
                                }
                                Txt {
                                    visible:pkg.present&&pkg.enabled&&pkg.follows===pkg.resting;Layout.fillWidth:true
                                    color:Theme.dim;font.pixelSize:Theme.textCaption;text:"下次启动生效"
                                }
                                RunPolicy {
                                    visible:pkg.present&&pkg.enabled&&extended
                                    moduleId:pkg.id;service:desk.workspace
                                }
                            }
                        }
                        ColumnLayout {
                            id:loadedRows;Layout.fillWidth:true;spacing:10;visible:children.length>0
                            Component {id:rowFactory;ModuleRow {}}
                            Component.onCompleted:prefs.shell.appendProviders(loadedRows,rowFactory)
                            Connections {
                                target:prefs.shell
                                function onProvidersChanged(){prefs.shell.appendProviders(loadedRows,rowFactory)}
                            }
                        }
                        Repeater {
                            model:moduleGroup.manager?.available||[]
                            ModuleRow {required property var modelData;dataRow:modelData}
                        }
                    }
                    Group {
                        visible:!!prefs.shell.signedAddons
                        Door {page:22;title:"安装与更新";state:prefs.shell.signedAddons?.autoDownload?"后台下载更新":"手动更新";visible:!!prefs.shell.signedAddons}
                    }
                }
            }
            Section {
                number:22
                ColumnLayout {
                    spacing:12
                    Group {
                        title:"更新"
                        Line {
                            label:"后台下载官方模组的更新"
                            SwitchBar {
                                objectName:"autoDownloadAddons";checked:installGroup.manager?.autoDownload??true
                                onClicked:installGroup.manager.autoDownload=checked
                            }
                        }
                    }
                    Group {
                        id:installGroup;readonly property var manager:prefs.shell.signedAddons
                        title:"安装"
                        Line {label:"本地模组文件";Btn {objectName:"updateLocalAddon";text:"选择文件";kind:"normal";enabled:!installGroup.manager?.busy;onClicked:installGroup.manager.openFile()}}
                        Line {label:"订阅别人的模组";Btn {objectName:"subscribeAddon";text:"填写地址";kind:"normal";enabled:!installGroup.manager?.busy;onClicked:installGroup.manager.subscribe()}}
                    }
                    Group {
                        title:"投放文件夹"
                        Link {label:"放入 .csaddon，下次启动时识别";caption:"打开投放文件夹";onRun:installGroup.manager.openInbox()}
                        Line {
                            label:"自动安装签名有效的模组"
                            SwitchBar {checked:installGroup.manager?.inboxAuto??false;onClicked:installGroup.manager.inboxAuto=checked}
                        }
                        Line {
                            label:"装好后删除安装包"
                            SwitchBar {checked:installGroup.manager?.cleanInbox??false;onClicked:installGroup.manager.cleanInbox=checked}
                        }
                    }
                }
            }
            Loader {
                id:workspacePrefs;objectName:"workspaceSettings"
                // It shows its second level itself, with the title and the way back up here.
                Binding {target:workspacePrefs.item;property:"headed";value:true;when:!!workspacePrefs.item&&workspacePrefs.item.headed!==undefined}
                Layout.fillWidth:true;visible:prefs.page===12&&prefs.shell.hasLibrary
                active:prefs.shell.hasLibrary&&(prefs.page===12||!!find.text.trim())
                source:desk.workspace?.settingsPage||""
            }
            Loader {
                // The settings of the library belong to the library: loaded when they are opened.
                Layout.fillWidth:true;visible:active
                active:prefs.visible&&prefs.page===12&&!!prefs.shell.libraryRests
                sourceComponent:Item {
                    implicitHeight:260
                    Column {
                        anchors.centerIn:parent;spacing:12
                        SteadySign {width:64;height:64;ink:Theme.day?"#14181f":"#f4f6fa";still:Theme.still;anchors.horizontalCenter:parent.horizontalCenter}
                        Txt {text:"正在打开影视库";color:Theme.bareDim;anchors.horizontalCenter:parent.horizontalCenter}
                    }
                    Timer {interval:Theme.still?60:280;running:true;onTriggered:desk.workspace.wake()}
                }
            }
        }
    }
}
