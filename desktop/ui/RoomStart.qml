import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ColumnLayout {
    id:dialog
    required property var shell
    property bool inlineView:false
    property real viewportHeight:0
    // Beside a heading (the page's main card) or alone (its side panel). There
    // titleWidth is the free width of the heading row, for the sources.
    property real titleWidth:0
    // The arrangement belongs to the width the card is about to have, so it
    // changes once instead of on the way.
    property real goalWidth:width
    property bool moving:false
    readonly property real cardSpace:viewportHeight-(banner.visible?banner.height+spacing:0)
    readonly property bool wantPair:inlineView&&(goalWidth>=540||titleWidth>0&&goalWidth>=370&&cardSpace>=138&&cardSpace<326)
    property bool horizontalCards:wantPair
    // Low places: first the hints go, then the fields stand side by side.
    readonly property bool low:inlineView&&viewportHeight>0
    readonly property bool snug:low&&cardSpace<(horizontalCards?254:426)
    readonly property bool flat:low&&!advanced&&cardSpace<(horizontalCards?222:326)
    readonly property bool joinBeside:flat||snug&&!horizontalCards
    readonly property int tidy:flat&&!horizontalCards&&cardSpace<242?8:snug?12:14
    readonly property int rowGap:8
    readonly property int fieldH:34
    readonly property real fittedWidth:titleWidth>0?(horizontalCards?800:460):100000
    // What the heading has no room for in a side panel.
    readonly property bool sourcesBelow:titleWidth<=0
    // One form, so the arrangement steps out and comes back in sideways.
    property real shift:0
    property real shown:1
    onWantPairChanged:{
        if(!moving){regroup.stop();shift=0;shown=1;horizontalCards=wantPair}
        else regroup.restart()
    }
    SequentialAnimation {
        id:regroup
        ParallelAnimation {
            NumberAnimation {target:dialog;property:"shown";to:0;duration:75;easing.type:Easing.InOutSine}
            NumberAnimation {target:dialog;property:"shift";to:dialog.wantPair?-12:12;duration:75}
        }
        ScriptAction {script:{dialog.horizontalCards=dialog.wantPair;dialog.shift=dialog.wantPair?18:-18}}
        ParallelAnimation {
            NumberAnimation {target:dialog;property:"shown";to:1;duration:155;easing.type:Easing.OutCubic}
            NumberAnimation {target:dialog;property:"shift";to:0;duration:155;easing.type:Easing.OutCubic}
        }
    }
    signal finished()
    signal back()
    spacing:10
    readonly property var nearby:state.channelRoom||({})
    readonly property bool busy:state.connecting||waiting
    property bool installedPlayer:false
    property bool join:false
    property bool switching:false
    readonly property bool viaMumble:!join&&way==="mumble"
    readonly property var methods:["tailscale","lan","interface","web","mumble"]
    readonly property string way:methods[method.currentIndex]||"lan"
    readonly property bool viaServer:way==="mumble"&&(inlineView||!join)
    // An invitation in the field: joining comes next. There is one filled key at a time.
    readonly property bool leadJoin:inlineView&&!!invitation.text.trim()
    property string selectedProfile:""
    property string syncAddress:""
    property int syncPort:0
    property string syncName:""
    property var syncChoice:({})
    property bool continueSync:false
    // The last attempt did not succeed: its reason is shown and the button offers another one.
    property bool failed:false
    onNoticeChanged:if(!notice)failed=false
    property bool openedSync:false
    function beginSync(id,address,port,name,choice){
        join=false
        notice=""
        selectedProfile=id
        syncAddress=address
        syncPort=port
        syncName=name
        syncChoice=choice
        openedSync=true
        continueSync=true
        deadline.remaining=30000;deadline.restart()
    }
    function connectSync(id,address,port,name,password,remember,choice){
        if(busy||voice.info.connected||voice.info.busy||!viaServer)return
        if(!name.trim()||!address.trim()||port<1||port>65535){
            notice="请填写服务器地址、端口和昵称";return
        }
        beginSync(id,address.trim(),port,name.trim(),choice)
        voice.enterSync(syncAddress,port,syncName,password,id,remember,choice)
        // Manual mumble:// links are resolved by the same parser as voice.
        if(voice.info.busy){
            syncAddress=voice.info.host
            syncPort=voice.info.port
            syncName=voice.info.nick
        }
    }
    Connections {
        target:voice
        function onSyncServerRequested(profile,address,port,nick,channel,owner){
            if(dialog.visible&&dialog.viaServer&&!voice.info.connected&&owner===dialog&&!dialog.busy)
                dialog.beginSync(profile,address,port,nick,channel)
        }
    }
    Timer {
        id:deadline;interval:200;repeat:true;property int remaining:30000
        onTriggered:{if(voice.info.pending)return; remaining-=interval; if(remaining<=0){dialog.cancelSync();dialog.notice="连接超时，请重试";dialog.failed=true}}
    }
    Timer {
        id:resumeSync;interval:100;repeat:true;running:dialog.continueSync
        onTriggered:{
            if(!dialog.viaMumble||!dialog.openedSync){dialog.cancelSync();return}
            if(!voice.info.connected){
                if(!voice.info.busy){dialog.continueSync=false;deadline.stop();dialog.notice=voice.info.notice;dialog.failed=true}
                return
            }
            if(!voice.info.syncOnly||voice.info.host.toLowerCase()!==dialog.syncAddress.toLowerCase()||
               voice.info.port!==dialog.syncPort||voice.info.nick!==dialog.syncName){dialog.cancelSync();return}
            if(voice.info.moving||voice.info.channel<0)return
            if(voice.info.guard){
                dialog.continueSync=false;deadline.stop()
                dialog.notice=voice.info.notice||"请确认当前频道"
                return
            }
            dialog.continueSync=false;deadline.stop()
            if(dialog.syncChoice.id!==-2)dialog.start()
        }
    }
    function cancelSync(){
        continueSync=false;deadline.stop()
        if(openedSync&&voice.info.syncOnly&&!screening.info.mumble)voice.leave()
        openedSync=false
        selectedProfile=""
        notice=""
    }
    onViaMumbleChanged:if(!viaMumble&&openedSync)cancelSync()
    onVisibleChanged:if(!visible&&openedSync&&!waiting&&!screening.info.mumble)cancelSync()
    property bool advanced:false
    property bool waiting:false
    property string notice:""
    property var addresses:[]
    property var state:screening.info
    property var pendingVoice:null
    readonly property var attached:join?voice.offer(invitation.text.trim()):({})
    readonly property var choices:attached.invited?[attached].concat(voice.profiles):voice.profiles
    readonly property var profile:choices[server.currentIndex]||({})
    readonly property var channels:[{id:-1,name:"服务器默认频道"}].concat(profile.channels||[])
    property var saved:({})
    function restoreChannel(){
        if(!profile||!channels||!saved)return 0
        if(profile.invited)return 1
        if(profile.id!==saved.server||saved.channel<0)return 0
        const n=channels.findIndex(c=>c.id===saved.channel&&c.name===saved.title)
        return n<0?0:n
    }
    function restoreServer(){
        if(!choices||!saved||!attached)return -1
        if(attached.invited)return 0
        const n=choices.findIndex(p=>p.id===saved.server)
        return n>=0?n:choices.length?0:-1
    }
    function arrived(){
        let plan=pendingVoice
        pendingVoice=null
        openedSync=false;waitReset();finished()
        if(!plan&&!state.mumble&&desk.installed("voice"))voice.clearJoint()
        if(plan&&desk.installed("voice"))voice.joinChoice(plan.profile,plan.channel,plan.nick,plan.password)
    }
    onProfileChanged:if(secret){secret.clear();channel.currentIndex=restoreChannel()}
    // viaChannel: preselect "Mumble 频道" to sync inside the current voice channel.
    function shareDraft(){
        if(state.online||busy||switching||typeof shell.updateDraft!=="function")return
        shell.updateDraft({method:way,invite:invitation.text,
            nickname:nickname.text,address:way==="interface"?net.currentText:"",port:Number(port.text)})
    }
    function openRoom(viaChannel,homeMethod){
        if(waiting)return
        installedPlayer=desk.playerInstalled()
        join=false
        const draft=!viaChannel&&!homeMethod&&!state.online&&typeof shell.roomDraft==="function"?shell.roomDraft():({})
        method.currentIndex=methods.indexOf(viaChannel===true?"mumble":methods.find(m=>m===(homeMethod||draft.method))||desk.usualMethod())
        advanced=way==="interface"
        notice="";waitReset();saved=voice.jointPreference()
        server.currentIndex=Qt.binding(()=>restoreServer())
        channel.currentIndex=restoreChannel()
        together.checked=desk.installed("voice")&&!voice.info.online&&!!saved.server&&profile.id===saved.server&&(saved.channel<0||channel.currentIndex>0)
        nickname.text=draft.nickname||shell.nickname;addresses=screening.addresses
        if(draft.port)port.text=String(draft.port)
        if(draft.invite){invitation.text=draft.invite;join=true;together.checked=false}
        if(way==="interface"){
            const remembered=draft.address||desk.preferenceText("layout/roomAddress")
            if(remembered)net.currentIndex=addresses.indexOf(remembered)
            if(net.currentIndex<0)notice="上次的网卡不可用，请重新选择"
        }
        if(!inlineView&&!state.online&&!viaMumble)nickname.forceActiveFocus()
    }
    // The home ticket reuses this form's normal validation. A quick action
    // never opts into a remembered joint voice connection implicitly.
    function fromTicket(value,chosen,settingsOnly,options){
        if(busy||openedSync||state.online)return false
        openRoom(false,chosen)
        if(settingsOnly){advanced=true;return false}
        if(options){
            if(options.nickname)nickname.text=options.nickname
            if(options.port)port.text=String(options.port)
            if(way==="interface"&&options.address)net.currentIndex=addresses.indexOf(options.address)
        }
        together.checked=false
        if(value){join=true;acceptInvite(value);return true}
        if(viaMumble&&(!voice.info.connected||voice.info.moving||voice.info.guard))return false
        if(way==="interface"&&net.currentIndex<0)return false
        start(false)
        return true
    }
    function waitReset(){waiting=false;pendingVoice=null;secret.clear();invitation.clear()}
    function reset(){waitReset();cancelSync()}
    function acceptInvite(value){invitation.text=value;start(true)}
    function switchToJoin(){join=true;invitation.forceActiveFocus()}
    function start(joining=false){
        if(busy)return
        // An optional voice selection applies only to the card that displayed it.
        const withVoice=together.checked&&joining===join
        join=joining
        notice=""
        if(viaMumble&&!voice.info.connected)return
        if(viaMumble&&voice.info.moving){notice="请等待服务器确认频道";return}
        if(viaMumble&&voice.info.syncOnly&&voice.info.guard){
            // Only the explicit current-channel button may confirm a fallback.
            if(continueSync)return
            voice.action("confirm",-1,voice.info.channelTarget)
        }
        const name=viaMumble?voice.info.nick:nickname.text.trim()
        if(!name){
            if(shell.nickname||typeof shell.named!=="function")notice="请填写昵称"
            else shell.named(n=>{nickname.text=n;dialog.start(joining)})
            return
        }
        const invite=join?invitation.text.trim():""
        if(join&&!invite){notice="请粘贴邀请链接";return}
        const addr=way==="interface"?net.currentText:way==="web"?"网页影厅":viaMumble?"Mumble 频道":screening.hostingAddress(way==="tailscale"?1:2)
        if(!join&&!addr){notice="没有找到可用的网络接口，请选择其他连接方式";return}
        if(!join&&way!=="web"&&way!=="mumble"&&!port.acceptableInput){notice="请输入有效端口";return}
        if(withVoice&&!viaMumble&&!profile.address){notice="请选择语音服务器";return}
        const plan=withVoice&&!viaMumble?{profile:profile,channel:channels[channel.currentIndex],nick:name,password:secret.text}:null
        if(!desk.switchRoom(name,invite,addr||"",Number(port.text),false,join?"auto":way)){
            if(!screening.info.online)notice=screening.info.status
            return
        }
        pendingVoice=plan;secret.clear()
        if(!viaMumble){shell.nickname=name;desk.saveName(name)}
        waiting=true
        if(screening.info.online){arrived();return}
        if(!screening.info.connecting&&!screening.info.online){notice=screening.info.status;waiting=false;pendingVoice=null}
    }
    Connections {
        target:screening
        function onChanged(){
            if(dialog.waiting&&screening.info.online)dialog.arrived()
            else if(dialog.waiting&&!screening.info.connecting){dialog.notice=screening.info.status;dialog.failed=true;dialog.waiting=false;dialog.pendingVoice=null}
        }
    }
    onImplicitHeightChanged:revealing.restart()
    Timer {id:revealing;interval:30;onTriggered:dialog.reveal()}
    // Brings the main key back into sight when the card grows below the fold.
    function reveal(){
        if(!visible)return
        let view=dialog.parent
        while(view&&!(view instanceof Flickable))view=view.parent
        if(!view)return
        if(!pick.extra){view.contentY=Math.max(0,Math.min(view.contentY,view.contentHeight-view.height));return}
        // Fields to fill in from their first line, a question with its answer below.
        const top=(pick.temporary?pick:createCard).mapToItem(view.contentItem,0,0).y,end=createCard.mapToItem(view.contentItem,0,createCard.height).y
        view.contentY=Math.max(0,Math.min(view.contentHeight-view.height,pick.temporary?top-6:end-view.height+2,Math.max(view.contentY,end-view.height+2)))
    }
    component Label:Txt {Layout.preferredWidth:60;visible:!dialog.flat;color:Theme.dim}
    // On short, narrow cards use the spare space in the heading for the method.
    // Keep the existing control (and its selection) as the sheet changes size.
    readonly property bool methodInHeader:flat&&viaServer&&createBox.width<276
    RowLayout {
        parent:dialog.methodInHeader?headingSlot:dialog.flat&&dialog.viaServer?pick.first:methodSlot
        Layout.fillWidth:true;Layout.minimumWidth:0;spacing:8
        Label {text:"连接方式"}
        Combo {
            id:method;objectName:"roomMethod";implicitHeight:dialog.fieldH
            // The word that matters fits the narrowest card.
            displayText:dialog.way==="mumble"&&width<128?"Mumble":currentText;tight:width<100
            Layout.fillWidth:true;Layout.minimumWidth:0
            model:["Tailscale","局域网","指定网卡","网页影厅","Mumble 频道"]
            enabled:!dialog.busy
            onActivated:dialog.shareDraft()
            onCurrentIndexChanged:{
                if(dialog.inlineView){
                    dialog.join=false
                    if(dialog.methods[currentIndex]==="interface")dialog.advanced=true
                }
            }
        }
    }
    Card {
        id:banner
        Layout.fillWidth:true;implicitHeight:Math.max(86,bannerRow.implicitHeight+30)
        visible:dialog.inlineView&&voice.info.connected&&!!dialog.nearby.count&&dialog.way==="mumble"
        objectName:"channelRoomBanner"
        border.color:Qt.rgba(Theme.green.r,Theme.green.g,Theme.green.b,.42)
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:Theme.greenSoft}
            GradientStop {position:1;color:Theme.card}
        }
        RowLayout {
            id:bannerRow;anchors.fill:parent;anchors.margins:18;spacing:12
            Rectangle {implicitWidth:10;implicitHeight:10;radius:5;color:Theme.green}
            ColumnLayout {
                Layout.fillWidth:true
                Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;font.bold:true;font.pixelSize:17
                    text:dialog.nearby.count?"加入本频道同步 · "+dialog.nearby.count+" 人":"在当前频道同步"}
                Txt {Layout.fillWidth:true;elide:Text.ElideRight;color:Theme.dim;visible:!!dialog.nearby.count
                    text:(dialog.nearby.host||"")+" 正在主控"+(dialog.nearby.film?"《"+dialog.nearby.film+"》":"")}
            }
            Btn {objectName:"joinChannelRoom";text:dialog.nearby.count?"加入":"同步";fill:Theme.green;ink:Theme.day?"white":"#091923"
                implicitWidth:76;implicitHeight:40;enabled:!dialog.busy
                onClicked:if(dialog.nearby.count)dialog.start()}
        }
    }
    RowLayout {
        visible:!dialog.inlineView;Layout.fillWidth:true;enabled:!dialog.busy
        Repeater {
            model:["创建影厅","加入影厅"]
            Btn {
                required property int index;required property string modelData
                Layout.fillWidth:true;text:modelData;checked:dialog.join===(index===1)
                fill:checked?Theme.checked:Theme.segment;ink:checked?Theme.ink:Theme.dim
                onClicked:{dialog.join=index===1;dialog.notice="";if(dialog.join)invitation.forceActiveFocus()}
            }
        }
    }
    Btn {visible:dialog.switching;text:"返回当前影厅";onClicked:{dialog.reset();dialog.back()}}
    component Notice:Txt {
        required property bool joining
        visible:dialog.join===joining&&!!text;Layout.fillWidth:true;color:Theme.red;wrapMode:Text.Wrap;text:dialog.notice
    }
    component Header:RowLayout {
        id:header
        required property bool hosting
        property string hint
        visible:dialog.inlineView;Layout.fillWidth:true;spacing:11
        Layout.preferredHeight:dialog.snug?28:38;Layout.bottomMargin:dialog.snug?0:2
        Rectangle {
            visible:!header.hosting||!dialog.methodInHeader||createBox.width>=208
            implicitWidth:dialog.snug?26:30;implicitHeight:implicitWidth;radius:9;color:Theme.selected
            Icon {anchors.centerIn:parent;name:header.hosting?"film":"route";size:16;tint:Theme.accent}
        }
        ColumnLayout {
            Layout.fillWidth:true;Layout.minimumWidth:0;spacing:1
            Txt {
                objectName:header.hosting?"createRoomHeading":""
                text:header.hosting?"创建影厅":"加入影厅";Layout.fillWidth:true
                font.pixelSize:header.hosting&&dialog.methodInHeader&&createBox.width<168?15:16
                font.bold:true
            }
            Txt {visible:!dialog.snug;text:header.hint;Layout.fillWidth:true;font.pixelSize:13;color:Theme.dim}
        }
        Btn {
            visible:header.hosting&&!dialog.viaServer;objectName:header.hosting?"roomAdvanced":""
            tip:"高级设置";symbol:"settings";ink:Theme.dim;checked:dialog.advanced
            enabled:!dialog.busy;implicitHeight:28
            onClicked:{dialog.join=false;dialog.advanced=!dialog.advanced}
        }
    }
    GridLayout {
        id:cards
        columns:dialog.horizontalCards?2:1
        uniformCellWidths:dialog.horizontalCards
        opacity:dialog.shown;transform:Translate {x:dialog.shift}
        columnSpacing:12;rowSpacing:10;Layout.fillWidth:true
        Card {
            // Side by side both cards are equally high and their buttons line up.
            Layout.alignment:Qt.AlignTop;Layout.minimumWidth:0;Layout.fillHeight:dialog.horizontalCards
            Layout.fillWidth:true;visible:dialog.inlineView||dialog.join
            implicitHeight:joinBox.implicitHeight+(dialog.inlineView?2*dialog.tidy:0)
            border.width:dialog.inlineView?1:0
            color:dialog.inlineView?Theme.card:"transparent"
            GridLayout {
                id:joinBox;anchors.fill:parent;anchors.margins:dialog.inlineView?dialog.tidy:0;columns:2
                columnSpacing:8;rowSpacing:dialog.inlineView?8:12
                Header {hosting:false;hint:"朋友发来了邀请";Layout.row:0;Layout.columnSpan:2}
                // The way through a server has no field for the name used in a room.
                Field {Layout.row:1;Layout.columnSpan:2;objectName:visible?"joinNickname":""
                    visible:!dialog.inlineView||dialog.leadJoin&&dialog.viaServer;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"
                    text:nickname.text;onTextEdited:{nickname.text=text;dialog.shareDraft()}}
                Field {id:invitation;Layout.row:3;Layout.columnSpan:dialog.joinBeside?1:2
                    objectName:"roomInvitation";onTextEdited:dialog.shareDraft();Layout.fillWidth:true;placeholderText:width<150?"粘贴邀请":"粘贴影厅邀请链接"
                    maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                    enabled:!dialog.busy;onAccepted:dialog.start(true);onTextChanged:if(dialog.inlineView)dialog.join=!!text}
                Item {
                    id:joinVoiceSlot;Layout.row:4;Layout.columnSpan:2;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:dialog.join&&!!dialog.shell?.hasVoice
                }
                Notice {joining:true;Layout.row:5;Layout.columnSpan:2}
                Item {visible:dialog.horizontalCards;Layout.row:6;Layout.columnSpan:2;Layout.fillHeight:true}
                RowLayout {
                    id:joinAction
                    readonly property bool cancelable:dialog.join&&dialog.busy
                    Layout.row:dialog.joinBeside?3:7;Layout.column:dialog.joinBeside?1:0;Layout.columnSpan:dialog.joinBeside?1:2
                    Layout.fillWidth:!dialog.joinBeside;Layout.preferredWidth:dialog.joinBeside&&!cancelable?72:-1
                    LoadingMark {id:joining;objectName:"joinWaiting";running:joinAction.cancelable}
                    Txt {visible:joinAction.cancelable&&!dialog.joinBeside;Layout.fillWidth:true;color:Theme.dim;wrapMode:Text.Wrap;text:"正在联系影厅"+(joining.slow?"\n"+joining.patience:"")}
                    Btn {
                        objectName:"joinRoomNow";Layout.fillWidth:true;implicitHeight:dialog.joinBeside?dialog.fieldH:40;visible:!joinAction.cancelable
                        text:dialog.failed&&dialog.join?"重试":dialog.inlineView&&!dialog.joinBeside?"加入影厅":"加入"
                        kind:!dialog.inlineView||dialog.leadJoin?"primary":"outline"
                        enabled:!dialog.busy;onClicked:dialog.start(true)
                    }
                    Btn {visible:joinAction.cancelable;text:"取消";kind:"normal";onClicked:screening.leave()}
                }
            }
        }
        Card {
            id:createCard
            Layout.fillWidth:true;Layout.fillHeight:dialog.horizontalCards
            Layout.alignment:Qt.AlignTop;Layout.minimumWidth:0
            visible:dialog.inlineView||!dialog.join
            implicitHeight:Math.max(dialog.inlineView&&!dialog.snug?254:0,createBox.implicitHeight+(dialog.inlineView?2*dialog.tidy:0))
            border.width:dialog.inlineView?1:0
            color:dialog.inlineView?Theme.card:"transparent"
            GridLayout {
                id:createBox;anchors.fill:parent;anchors.margins:dialog.inlineView?dialog.tidy:0;columns:2
                columnSpacing:8;rowSpacing:dialog.rowGap
                // Flat: 昵称 takes 42 % beside the method.
                readonly property real part:Math.floor((width-8)*.42)
                RowLayout {
                    visible:dialog.inlineView;Layout.row:0;Layout.columnSpan:2;Layout.fillWidth:true
                    spacing:createBox.width<168?4:8
                    Header {hosting:true;hint:dialog.viaServer?"频道里有人在看时，直接加入":"自己开一间，再邀请朋友";Layout.minimumWidth:0}
                    ColumnLayout {
                        id:headingSlot;visible:dialog.methodInHeader
                        Layout.preferredWidth:90;Layout.maximumWidth:90;Layout.minimumWidth:90
                    }
                }
                // The way to connect stays in the first line whatever is chosen.
                ColumnLayout {
                    id:methodSlot;visible:!(dialog.flat&&dialog.viaServer);Layout.fillWidth:true;Layout.minimumWidth:0
                    Layout.row:1;Layout.column:0;Layout.columnSpan:dialog.flat?1:2
                    Layout.preferredWidth:dialog.flat?createBox.width-8-createBox.part:-1
                }
                RowLayout {
                    Layout.row:dialog.flat?1:2;Layout.column:dialog.flat?1:0;Layout.columnSpan:dialog.flat?1:2;Layout.minimumWidth:0
                    Layout.preferredWidth:dialog.flat?createBox.part:-1
                    Layout.fillWidth:true;visible:!dialog.viaServer;spacing:8
                    Label {text:"昵称"}
                    Field {id:nickname;objectName:"roomNickname";onTextEdited:dialog.shareDraft();implicitHeight:dialog.fieldH
                        Layout.fillWidth:true;Layout.minimumWidth:0;maximumLength:20;placeholderText:"你的昵称";enabled:!dialog.busy}
                }
                SyncServer {
                    id:pick;objectName:"syncServers";form:dialog;flat:dialog.flat
                    visible:dialog.viaServer;Layout.row:3;Layout.columnSpan:2;Layout.fillWidth:true;Layout.minimumWidth:0
                }
                ColumnLayout {
                    Layout.row:4;Layout.columnSpan:2
                    visible:!dialog.viaServer&&dialog.way!=="web"&&dialog.way!=="mumble"&&(!dialog.inlineView||dialog.advanced)
                    Layout.fillWidth:true;enabled:!dialog.busy;spacing:8
                    RowLayout {
                        visible:dialog.way==="interface";spacing:8;Layout.fillWidth:true
                        Label {text:"网卡"}
                        Combo {id:net;objectName:"roomInterface";onActivated:dialog.shareDraft();model:dialog.addresses;Layout.fillWidth:true;Layout.minimumWidth:0}
                    }
                    RowLayout {
                        Layout.fillWidth:true;spacing:8
                        Label {text:"端口"}
                        Field {id:port;objectName:"roomPort";onTextEdited:dialog.shareDraft();text:"52520";Layout.preferredWidth:100;validator:IntValidator{bottom:1;top:65535}}
                    }
                }
                Item {
                    id:createVoice;Layout.row:5;Layout.columnSpan:2;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:!dialog.join&&!!dialog.shell?.hasVoice&&!dialog.viaServer&&(!dialog.inlineView||dialog.advanced||together.checked)
                }
                Notice {joining:false;visible:!dialog.join&&!!text&&!pick.trying;Layout.row:6;Layout.columnSpan:2}
                Item {visible:dialog.inlineView&&!dialog.snug;Layout.row:7;Layout.columnSpan:2;Layout.fillHeight:true}
                RowLayout {
                    id:createAction;Layout.row:8;Layout.columnSpan:2;Layout.fillWidth:true
                    readonly property bool working:!dialog.join&&dialog.busy||dialog.viaServer&&pick.working
                    LoadingMark {id:creating;objectName:"createWaiting";running:createAction.working}
                    Btn {
                        objectName:"createRoomNow"
                        Layout.fillWidth:true;implicitHeight:dialog.snug?36:40;visible:!createAction.working
                        text:dialog.failed&&!dialog.join&&!pick.trying?"重试":dialog.viaServer?pick.actionLabel:dialog.inlineView?"创建影厅":"创建"
                        symbol:dialog.inlineView&&!dialog.viaServer?"plus":""
                        kind:dialog.leadJoin&&!pick.trying?"outline":"primary"
                        enabled:!dialog.busy&&(!dialog.viaServer||pick.allowed)
                        onClicked:if(dialog.viaServer&&!voice.info.connected)pick.submit();else dialog.start(false)
                    }
                    Txt {visible:createAction.working;Layout.fillWidth:true;color:Theme.dim;wrapMode:Text.Wrap;text:(pick.working?voice.info.notice||"正在连接…":"正在进入…")+(creating.slow?"\n"+creating.patience:"")}
                    Btn {
                        objectName:visible?"cancelCreate":"";visible:createAction.working||dialog.viaServer&&(pick.pending||pick.verify)
                        text:"取消";kind:"normal";implicitHeight:dialog.snug?36:40
                        onClicked:if(dialog.busy)screening.leave();else dialog.cancelSync()
                    }
                }
            }
        }
    }
    Card {
        parent:dialog.join?joinVoiceSlot:createVoice
        anchors.fill:parent;enabled:!dialog.busy
        ColumnLayout {
            id:joint;x:9;y:9;width:parent.width-18;spacing:9
            RowLayout {
                Layout.fillWidth:true
                Txt {text:voice.info.online?"更换当前语音":"同时加入语音";Layout.fillWidth:true}
                SwitchBar {id:together;objectName:"joinVoice"}
            }
            Txt {visible:!!dialog.attached.invited;Layout.fillWidth:true;color:Theme.dim;font.pixelSize:13
                wrapMode:Text.WrapAnywhere;text:dialog.attached.invited?dialog.attached.title+" / "+dialog.attached.channels[0].name:""}
            RowLayout {
                visible:together.checked;Layout.fillWidth:true
                Combo {id:server;Layout.fillWidth:true;model:dialog.choices;textRole:"title"
                    currentIndex:dialog.restoreServer();onActivated:{secret.clear();channel.currentIndex=dialog.restoreChannel()}}
                Btn {text:"添加";kind:"normal";onClicked:desk.shellOptions("addServer")}
            }
            Combo {id:channel;visible:together.checked&&!!dialog.profile.address;Layout.fillWidth:true;model:dialog.channels;textRole:"name"
                currentIndex:dialog.restoreChannel()}
            Field {id:secret;visible:channel.visible;Layout.fillWidth:true;echoMode:TextInput.Password;placeholderText:"密码（可选，仅本次连接使用）"}
        }
    }
    SourceChips {
        visible:dialog.inlineView&&dialog.sourcesBelow;Layout.fillWidth:true
        opacity:dialog.shown;transform:Translate {x:dialog.shift}
        leading:true;shell:dialog.shell;playerFound:dialog.installedPlayer
        onCheckPlayer:dialog.installedPlayer=desk.playerInstalled()
    }
}
