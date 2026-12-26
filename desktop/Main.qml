import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B
import CineSync.Frames

ApplicationWindow {
    id: win
    width: 1240; height: 810
    minimumWidth: compact||viewTransition.resizing?260:theaterOnly?560:790
    minimumHeight: 520
    visible: false
    title: "M&C v"+desk.clientVersion+"  ·  "+(desk.betaBuild?"测试版":"正式版")
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinMaxButtonsHint | Qt.WindowSystemMenuHint
    color: desk.backdrop.layered?"transparent":B.Theme.bg
    font.pixelSize:B.Theme.textBody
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
    readonly property int headSize:37      // the line below it included
    readonly property bool shortHeader: width<(theaterOnly?820:985)
    Timer {interval:250;repeat:true;running:win.room.online&&win.room.utc>0;triggeredOnStart:true;onTriggered:win.wallTime=Date.now()/1000}
    readonly property var talk: voice.info
    readonly property bool hasVoice:desk.installed("voice")
    readonly property bool hasSync:desk.installed("sync")
    readonly property bool hasLibrary:!!desk.workspace
    // Installed, but only loaded once something needs it (resting.h).
    readonly property bool libraryRests:!!desk.workspace?.resting
    // What to do with the page of the library as soon as it is there.
    property var whenLibrary:null
    function withLibrary(run){
        if(!libraryRests&&lib.item)run(lib.item)
        else whenLibrary=run
    }
    readonly property var signedAddons:typeof addonManager==="undefined"?null:addonManager
    readonly property var legacyPlugin:typeof localAddon==="undefined"?null:localAddon
    readonly property var providers:signedAddons?signedAddons.providers:
        legacyPlugin?[{id:"legacy",page:5,plugin:legacyPlugin}]:[]
    property var addonPages:[]
    // Providers stay mounted for this session. Append only the newly loaded
    // controls so existing focus, expanded details and sidebar items survive.
    function appendProviders(parentItem,factory){
        for(const p of providers){
            const existing=parentItem.children.find(c=>c.dataRow?.id===p.id)
            if(existing)existing.dataRow=p
            else factory.createObject(parentItem,{dataRow:p})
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
            visible:pages.shows(page)
            enabled:win.mode===page
            opacity:pages.shareOf(page)
            transform:Translate {y:pages.shiftOf(page)}
            readonly property var themeTokens:win.paletteTokens
            function applyPalette(){
                if(running&&themeTokens&&typeof plugin.palette==="function")plugin.palette(themeTokens)
            }
            onThemeTokensChanged:Qt.callLater(applyPalette)

            readonly property bool inFront:visible&&win.foreground
            function syncActivity(){
                if(running&&typeof plugin?.setForeground==="function")plugin.setForeground(inFront)
            }
            onInFrontChanged:Qt.callLater(syncActivity)
            onRunningChanged: {
                if(!running)win.closeTab(page)
                else {Qt.callLater(syncActivity);Qt.callLater(applyPalette)}
            }
            Connections {
                target:slot.plugin
                function onOpenRequested(){if(slot.running)win.openPage(slot.page)}
            }
        }
    }
    readonly property bool foreground:visible&&!compact&&visibility!==Window.Minimized&&visibility!==Window.Hidden
    readonly property bool viewingWorkspace:mode===0&&foreground
    property var tabOrder:storedList("tabs")
    property var entryOrder:storedList("entries")
    property var recents:[]
    function storedList(key){return desk.preferenceText("layout/"+key).split(",").filter(k=>!!k)}
    function pageKey(n){
        if(n<5)return "@"+n
        return providers.find(p=>p.page===n)?.id||""
    }
    function pageName(n){
        if(n===3)return "语音聊天"
        if(n===2)return "同步观影"
        if(n===0)return desk.workspace?.label||"影视库"
        const p=providers.find(p=>p.page===n)
        return p?.plugin?.label||p?.label||""
    }
    function railName(n){return n===3?"语音":pageName(n)}
    readonly property var railCore:(hasVoice?[3]:[]).concat(hasSync?[2]:[])
    function ordered(numbers,order){
        function rank(n){
            const i=order.indexOf(pageKey(n))
            return i<0?order.length+numbers.indexOf(n):i
        }
        return numbers.slice().sort((a,b)=>rank(a)-rank(b))
    }
    // Open pages drive history. The rail independently lists all enabled providers.
    readonly property var openTabs:ordered(railCore.concat(hasLibrary?[0]:[],addonPages),tabOrder)
    readonly property var entryPages:ordered((hasLibrary?[0]:[]).concat(providers.filter(p=>
        !!p.plugin?.panel||(p.dormant&&!p.disabled)).map(p=>p.page)),entryOrder)
    // Persist opt-outs by identity. Page numbers are session-local, and an
    // absent or disabled package may return in a different slot on next launch.
    property var homeHidden:storedList("homeHidden")
    function homeShows(key){return !homeHidden.includes(key)}
    readonly property var homeEntries:entryPages.map(n=>{
        const item=n===0?null:providers.find(p=>p.page===n)
        const provider=n===0?desk.workspace:item?.plugin
        const id=n===0?"library":item?.id
        const url=String(provider?.homeCard||"")
        // Only the legacy proxy uses this compatibility view. A package's
        // own card always takes priority, irrespective of icon or language.
        const legacy=!url&&(id==="netch"|| (!!legacyPlugin&&provider===legacyPlugin))
        return {key:"addon:"+id,label:pageName(n)||id,page:n,provider:provider,source:item,
                url:url,legacy:legacy,card:!!url||legacy||n===0}
    })
    readonly property var homeChoices:{
        const list=[]
        function add(key,label){list.push({key:key,label:label,visible:homeShows(key)})}
        if(hasVoice)add("voice","语音频道")
        if(hasSync)add("sync","同步观影")
        for(const e of homeEntries)if(e.card)add(e.key,e.label)
        add("quick","快速开始 / 快速访问")
        if(hasLibrary)add("recent","继续观看")
        for(const e of homeEntries)if(!e.card)add(e.key,e.label+" · 模组入口")
        return list
    }
    function setHomeCard(key,show){
        if(!homeChoices.some(c=>c.key===key)||show===homeShows(key))return
        homeHidden=show?homeHidden.filter(k=>k!==key):homeHidden.concat(key)
        desk.navigation("homeHidden",homeHidden.join(","))
    }
    function resetHomeCards(){
        homeHidden=[]
        desk.navigation("homeHidden","")
    }
    function manageHomeCards(){
        preferences(0)
        optionsPage.showHomeCards()
        optionsPage.straight=optionsPage.page
    }
    function reorder(list,from,to,rail){
        if(from===to||from<0||to<0||from>=list.length||to>=list.length)return
        const next=list.map(pageKey)
        next.splice(to,0,next.splice(from,1)[0])
        const old=rail?entryOrder:tabOrder
        const result=next.concat(old.filter(k=>!next.includes(k)))
        if(rail)entryOrder=result
        else tabOrder=result
        desk.navigation(rail?"entries":"tabs",result.join(","))
    }
    // Leaves a page; the rail no longer offers closing, but stopped modules
    // and a dismissed room still leave through here.
    function closeTab(n){
        if(n===0)libraryOpen=false
        if(n===2)roomOpen=false
        if(n===3)voiceOpen=false
        if(n>=5)addonPages=addonPages.filter(k=>k!==n)
        recents=recents.filter(k=>k!==n)
        if(mode===n){
            const candidates=openTabs.filter(k=>k!==n&&(k<5||providers.some(p=>p.page===k&&p.plugin?.panel)))
            const prev=recents.find(k=>candidates.includes(k))
            if(!settingsShown)pages.turn()
            mode=prev!==undefined?prev:candidates.length?candidates[0]:4
        }
    }
    readonly property bool theaterOnly:mode===2&&theater&&!compact
    readonly property int navSize:compact||theaterOnly?0:78
    // The channel column can be folded from the rail; remembered across runs.
    // The channel column folds by itself in windows narrower than 1200 px.
    // A toggle while narrow only lasts until the width crosses the line again;
    // the saved choice applies to wide windows.
    property bool foldedByUser:desk.preferenceText("layout/channels")==="1"
    property bool autoFoldChannels:true
    readonly property bool narrowWindow:autoFoldChannels&&width<1200
    property int narrowChoice:-1
    onNarrowWindowChanged:narrowChoice=-1
    readonly property bool channelsFolded:narrowWindow?narrowChoice!==0:foldedByUser
    // In a narrow window the side bar lies over the page and does not push it. Beside the
    // film it still pushes, because nothing can lie over the picture of the player.
    readonly property bool sideFloats:narrowWindow&&!homeActive&&!compact&&!theaterOnly&&(mode!==2||settingsShown)
    readonly property bool sideOver:sideFloats&&channelsShown
    function shutOver(){if(sideOver)toggleChannels()}
    // The page of the library has its list in the side bar. What was there before comes back.
    readonly property bool besideLibrary:hasLibrary&&mode===0&&!settingsShown&&!compact&&!!desk.workspace?.sideList
    property var sideBefore:null
    onBesideLibraryChanged:{
        if(besideLibrary){
            sideBefore={leaf:shownMode===4?0:side.leaf,directory:side.directory,folded:foldedByUser}
            side.directory=false;foldedByUser=false
            side.turnTo(1,shownMode===4)
        }else if(sideBefore){
            if(sideBefore.folded)foldedByUser=true
            side.directory=sideBefore.directory
            if(!homeActive)side.turnTo(sideBefore.leaf)
            sideBefore=null
        }
    }
    // A work picked in the list, or "" for the wall.
    function openWork(id){
        openPage(0)
        withLibrary(page=>{if(typeof page.openWork==="function")page.openWork(id)})
        shutOver()
    }
    // The downloads can be seen already: in the side bar or on the page.
    readonly property bool loadsSeen:!homeActive&&side.listSeen||besideLibrary&&!!lib.item?.showsLoads
    // The sign of the library, pressed while its page is open.
    function libraryAgain(){
        if(lib.item?.work){lib.item.leaveWork();return}
        if(narrowWindow||channelsFolded)toggleChannels()
        side.directory=false;side.turnTo(1)
    }
    readonly property bool homeActive:mode===4&&!compact&&!settingsShown
    // Without motion nothing flies, so the end of the flight cannot turn the side bar back.
    onHomeActiveChanged:Qt.callLater(()=>{if(win.homeActive&&!homeView.flying)side.turnTo(0,true)})
    readonly property bool channelsShown:compact||(!homeActive&&!theaterOnly&&!channelsFolded)
    readonly property bool sessionCardsVisible:homeActive||side.cardsVisible
    // One microphone key is enough: 1 while the rail has its own, 0 while a card
    // that can be seen has them.
    property real ownSound:sessionCardsVisible&&homeView.holdsSound?0:1
    Behavior on ownSound {enabled:win.initialized&&!B.Theme.still;NumberAnimation {duration:205;easing.type:Easing.OutCubic}}
    readonly property Item channelDock:side.cardSlot
    // The side panel shows the same cards as the channel column.
    readonly property bool cardsInMini:side.useCards
    // Both cards folded: the list of channels takes the space below them.
    readonly property real foldShare:homeActive?0:homeView.foldShare
    readonly property bool cardsFolded:foldShare>0
    readonly property real cardsEnd:homeView.cardsEnd
    // The list of channels stands where the cards would be.
    readonly property bool cardsUnseen:!compact&&side.directory
    // Folding the column by hand carries the cards into the rail.
    function cardsToTuck(){
        return channelCommand&&initialized&&visible&&!homeActive&&!compact&&!theaterOnly&&!viewChanging&&side.useCards&&!side.directory?homeView.tuckCards():null
    }
    // What the voice page shows right now. The card beside it shows the rest.
    readonly property bool voiceShowsMembers:voiceView.item?.cards??true
    // The same for the watch page and the people of the room.
    readonly property bool filmShowsMembers:screeningView.item?.current==="hall"
    function syncDetails(){
        const view=screeningView.item
        if(!view)return
        if(view.current!=="hall")view.pick("hall")
        view.details=true
    }
    // One draft for each conversation, wherever its field is shown.
    readonly property alias roomTalk:roomLine
    readonly property var voiceDrafts:({})
    B.RoomTalk {
        id:roomLine
        showing:!!screeningView.item?.readingChat&&!screeningView.item.voiceSide&&!screeningView.item.whispers||overKey==="room"||win.active&&homeView.showsRoomChat||floatChat.active&&floatChat.key==="room"
    }
    // Something new in a conversation that nobody is looking at.
    readonly property alias news:newsDesk
    B.NewsDesk {
        id:newsDesk;line:roomLine;talk:win.talk
        // On the home page and in the column the cards say it. With the column folded
        // it comes from the rail, but never over the picture of the watch page.
        onArrived:key=>{
            if(win.theaterOnly||win.homeActive||!win.cardsAway||win.mode===2&&!win.settingsShown&&!win.compact)return
            railNote.spoken=key!=="room";railNote.start()
        }
    }
    // The cards of the column are folded away, behind the list of channels or on the
    // page of the side bar that is turned away.
    readonly property bool cardsAway:!channelsShown||side.directory||side.leaf>0
    function memberMenu(id){return peopleMenu.show(id)}
    B.MemberMenu {id:peopleMenu;objectName:"voiceMemberMenu";shell:win}
    // Opens a conversation where a field is in sight already: on the page, then in the
    // cards. Without one the watch page opens its chat, or, with the film in this window,
    // the panel over the picture, which keeps its size. The voice page turns to its chat.
    // Everywhere else a small chat floats over the page.
    function openTalk(key,peer){talkSoon.stop();turnTalk(key,peer,false)}
    function turnTalk(key,peer,last){
        if(key==="private"&&(!talk.online||peer===talk.session||!talk.all.some(u=>u.id===peer)))return
        if(key==="voice"&&!talk.online||key==="room"&&!room.online)return
        const id=key==="private"?peer:-1,watch=screeningView.item
        if(watch?.filmFull&&watch.talkOver(key,id)){floatChat.close(true);return}
        if(compact){
            side.directory=false;side.turnTo(0,true)
            homeView.replyHere(key,peer)
            return
        }
        if(pageTakes(key,id,true)||!cardsAway&&homeView.showTalk(key,id,true)){floatChat.close(true);return}
        if(!settingsShown&&!last){
            if(mode===2&&room.online&&!watch?.chatOpen){
                if(watch?.embedded||theaterOnly){if(watch?.talkOver(key,id)){floatChat.close(true);return}}
                else if(watch){watch.setChat(true);talkSoon.wait(key,peer);return}
            }else if(mode===3&&talk.online){
                if(key==="room"){openPage(2);talkSoon.wait(key,peer);return}
                voiceView.item?.showChat()
                if(pageTakes(key,id,true)){floatChat.close(true);return}
            }
        }
        floatChat.show(key,id)
    }
    // The page is still on its way, or its picture.
    Timer {
        id:talkSoon;interval:90;repeat:true
        property string key:""
        property int peer:-1
        property int tries:0
        function wait(which,id){key=which;peer=id;tries=0;restart()}
        onTriggered:{
            const watch=screeningView.item
            if(win.mode!==2||win.settingsShown||win.compact||!win.room.online){stop();return}
            if(watch?.chatOpen||++tries>16){stop();win.turnTalk(key,peer,true)}
            else if(watch?.embedded&&!win.viewChanging&&!pages.moving&&watch.talkOver(key,key==="private"?peer:-1)){stop();floatChat.close(true)}
        }
    }
    // The chat that stands on the page turns to the conversation.
    function pageTakes(key,id,typing){
        if(compact||settingsShown)return false
        if(mode===2)return !!screeningView.item?.showTalk(key,id,typing)
        if(mode!==3||!talk.online||voiceShowsMembers||key==="room"||!voiceView.item)return false
        voice.openBeside(-1);voice.privateChat(id)
        if(typing)voiceView.item.typeHere()
        return true
    }
    readonly property bool roomOnline:room.online
    // On a page with a chat of its own the small one hands its conversation over. Beside
    // the film it goes; what is written in it stays.
    function handOver(){
        if(!floatChat.open)return
        const typing=floatChat.typing
        if(pageTakes(floatChat.key,floatChat.peer,typing))floatChat.close(true)
        else if(mode===2&&!settingsShown&&room.online&&!!screeningView.item?.embedded)floatChat.close()
    }
    readonly property string talkPlace:mode+(settingsShown?"s":"")+pageChat
    onTalkPlaceChanged:Qt.callLater(handOver)
    readonly property string overKey:screeningView.item?.overKey??""
    // The private conversation outside cards and voice page: who reads it, if anybody.
    readonly property string readsBeside:floatChat.active&&floatChat.secret||overKey==="private"||!!screeningView.item?.readingPrivate?String(talk.beside):""
    // Later, not at once: it changes what this is bound to.
    onReadsBesideChanged:Qt.callLater(()=>voice.readingBeside(win.readsBeside!==""))
    readonly property bool readsChannel:!!screeningView.item?.readingVoice||win.active&&homeView.showsChannelChat||overKey==="voice"||floatChat.active&&floatChat.key==="voice"
    // Later, not at once: it changes what the cards are bound to.
    onReadsChannelChanged:Qt.callLater(()=>voice.readingChannel(win.readsChannel))
    readonly property bool readsVoice:win.active&&homeView.showsVoiceChat||!!voiceView.item?.readingNow
    onReadsVoiceChanged:Qt.callLater(()=>voice.reading(win.readsVoice))
    // Which conversation the page itself shows. The cards leave that one out.
    readonly property string pageChat:compact||settingsShown?"":
        mode===2&&screeningView.item?.chatOpen?"room":
        mode===3&&talk.online&&!voiceShowsMembers?"voice":""
    // What the page offers already, a card beside it does not offer again.
    readonly property bool pageOffersRoom:mode===2&&!compact&&!settingsShown&&!!screeningView.item?.showsForm
    readonly property bool pageOffersVoice:mode===3&&!compact&&!settingsShown&&!talk.online
    readonly property Item flightLayer:cardFlight
    readonly property real homeScroll:homeView.contentY
    readonly property var roomStart:screeningView.item?.roomStart || null
    // Only explicit toggles should animate the column over a native
    // picture. Crossing the auto-fold threshold on maximize/restore must
    // lay out the whole page at the destination in the same frame.
    property bool channelCommand:false
    function toggleChannels(){
        if(homeActive)return
        if(besideLibrary&&channelsFolded)side.turnTo(1,true)
        channelCommand=true
        Qt.callLater(()=>channelCommand=false)
        if(narrowWindow){narrowChoice=channelsFolded?0:1;return}
        foldedByUser=!foldedByUser
        desk.layoutValue("channels",foldedByUser?1:0)
    }
    // 0 = folded, 1 = open. The column slides in under the rail.
    // On the way from and to the home page it stands at once: the cards bring it along.
    property real channelsOpen:0
    property bool columnHome:true
    NumberAnimation {id:channelMotion;target:win;property:"channelsOpen";duration:B.Theme.layoutMotion;easing.type:Easing.OutCubic}
    onChannelsShownChanged:{
        const goal=channelsShown?1:0,sameSide=columnHome===homeActive
        columnHome=homeActive
        channelMotion.stop()
        if(!sameSide||!initialized||compact||viewChanging||B.Theme.still||!channelCommand&&pages.pinnedPicture){channelsOpen=goal;return}
        channelMotion.to=goal;channelMotion.start()
    }
    readonly property bool channelSliding:channelMotion.running
    readonly property bool channelDragging:railHandle.pressed
    readonly property int channelWidth:Math.round(leftSize*Math.max(0,Math.min(1,channelsOpen)))
    readonly property int leftSize:compact?width:theaterOnly?0:Math.min(rail,Math.max(200,width-554-navSize))
    readonly property string scene:"view-"+(voiceSession?1:0)+(movieSession?1:0)
    property bool closingConfirmed:false
    property bool theater:false
    property bool previewChat:false
    property bool floating:desk.setting("miniFloat")
    property bool roomOpen:false
    property bool voiceOpen:false
    property bool libraryOpen:false
    // Back history: pages left behind, newest last. Going back does not add to it.
    // Forward undoes the last step back, like a browser; any other step empties it.
    // -1 stands for the settings, which cover a page without leaving it.
    property var backStack:[]
    property var forwardStack:[]
    property int shownMode:-1
    property bool goingBack:false
    property bool goingForward:false
    readonly property bool canGoBack:settingsShown||backStack.some(n=>(n===4||openTabs.includes(n))&&n!==mode)||pageCanGoBack
    readonly property bool pageCanGoBack:mode===0&&!!lib.item&&typeof lib.item.canGoBack==="boolean"&&lib.item.canGoBack
    function canShow(n){return n===-1||n===4||openTabs.includes(n)}
    readonly property bool canGoForward:forwardStack.some(n=>canShow(n)&&(n!==mode||settingsShown))
    function goForward(){
        const stack=forwardStack.slice()
        while(stack.length){
            const target=stack.pop()
            if(!canShow(target)||target===mode&&!settingsShown)continue
            goingForward=true
            if(target===-1)preferences(optionsPage.page);else openPage(target)
            goingForward=false;forwardStack=stack
            return
        }
        forwardStack=[]
    }
    function goBack(){
        if(settingsShown&&optionsPage.fine){optionsPage.go(0);return}
        if(settingsShown){const next=forwardStack.concat([-1]);closePreferences();forwardStack=next;return}
        if(pageCanGoBack&&lib.item.goBack())return
        let stack=backStack.filter(n=>(n===4||openTabs.includes(n))&&n!==mode)
        if(!stack.length)return
        const target=stack.pop()
        const next=forwardStack.concat([mode]).slice(-20)
        backStack=stack;goingBack=true;openPage(target);goingBack=false
        forwardStack=next
    }
    onModeChanged:{
        if(mode!==4){homeVoiceStarted=false;homeRoomStarted=false}
        if(shownMode>=0&&shownMode!==mode&&!goingBack&&!goingForward)forwardStack=[]
        if(shownMode>=0&&shownMode!==mode&&!goingBack)backStack=backStack.filter(n=>n!==shownMode).concat([shownMode]).slice(-20)
        shownMode=mode
        if(initialized&&pageKey(mode))desk.navigation("lastPage",pageKey(mode))
        if(mode===0&&hasLibrary)libraryOpen=true
        if(mode!==0)whenLibrary=null
        if(mode!==4)recents=[mode].concat(recents.filter(n=>n!==mode))
    }
    function syncWorkspace(){
        if(typeof desk.workspace?.setForeground==="function")desk.workspace.setForeground(viewingWorkspace)
    }
    onViewingWorkspaceChanged:syncWorkspace()
    property bool compact:false
    property int fullWidth:1240
    property int sideWidth:315
    property int mode:4
    // A page is on its way: pressed in beside the home page, or sliding.
    readonly property bool pageMoving:pages.moving
    // Home by pulling the side bar wide: the cards leave from the width they have, and
    // the bar gets the one from before the pull back once they have arrived.
    readonly property real homeShare:homeView.flying?homeView.docking:1
    readonly property bool homeCalled:railHandle.goal==="home"
    property real railAfter:0
    function homeFromRail(size){railAfter=size;openPage(4);if(!pageMoving)railBack()}
    function railBack(){if(railAfter){rail=railAfter;railAfter=0}}
    onPageMovingChanged:if(!pageMoving)railBack()
    readonly property bool homeSliding:pages.sliding&&pages.gone===4&&!homeActive
    property int rail:Math.min(520,Math.max(205,Number(desk.preferenceText("layout/rail"))||341))
    property real split:(Number(desk.preferenceText("layout/split"))||66.67)/100
    property bool voiceFold:desk.setting("voiceFold")
    property bool roomFold:desk.setting("roomFold")
    property bool initialized:false
    property string nickname:desk.preferenceText("nickname")
    // Whoever has no name yet is asked for it when they first go somewhere, and then goes on.
    function named(then){
        const have=nickname.trim()
        if(have)then(have);else nameAsk.need().ask(then)
    }
    B.Later {
        id:nameAsk;owner:win
        B.Decision {
            id:nameBox;objectName:"nameAsk"
            property var next:null
            function ask(then){next=then;nameField.clear();open();Qt.callLater(()=>nameField.forceActiveFocus())}
            title:"你想叫什么名字？";confirmText:"继续"
            message:"频道和影厅里的人会看到它，以后可以在设置里改。"
            acceptable:!!nameField.text.trim()
            fields:B.Field {
                id:nameField;objectName:"nameField";Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"
                onAccepted:if(nameBox.acceptable){nameBox.close();nameBox.accepted()}
            }
            onAccepted:{
                const name=nameField.text.trim(),then=next
                next=null;win.nickname=name;desk.saveName(name)
                if(then)then(name)
            }
            onClosed:Qt.callLater(()=>{if(!nameBox.visible)nameBox.next=null})
        }
    }
    readonly property bool maxed:visibility===Window.Maximized
    property bool voiceSession:false
    property bool movieSession:false
    onTalkChanged:{if(talk.online)voiceSession=true;else if(!talk.busy)voiceSession=false}
    onRoomChanged:{if(room.online)movieSession=true;else if(!room.connecting)movieSession=false}
    onClosing:close=>{
        viewTransition.finish()
        if(closingConfirmed)return
        const way=desk.closingWay()
        if(way==="tray"&&desk.toTray()){close.accepted=false;return}
        const speaking=talk.online&&!talk.demo
        // Who decided to leave for good is only stopped where others would lose their room.
        if(way==="ask"||hosting||speaking&&desk.preferenceText("layout/closing")!=="quit"){
            close.accepted=false;quitConfirm.need().ask(way==="ask")
        }
    }
    readonly property bool hosting:!!room.host&&room.members.length>1&&!room.demo
    B.Later {
        id:quitConfirm;owner:win
        B.Decision {
            id:quitBox;objectName:"quitAsk"
            property bool choice:false
            function ask(both){choice=both;keep.checked=false;open()}
            title:choice?"关闭 M&C":"退出 M&C"
            confirmText:"退出";otherText:choice?"最小化到托盘":""
            message:win.hosting?"影厅开在你的电脑上，退出后所有人的同步都会结束。":win.talk.online&&!win.talk.demo?"退出会断开语音。":choice?"":"确定退出？"
            fields:CheckBox {id:keep;objectName:"quitKeep";visible:quitBox.choice;text:"记住我的选择";palette.windowText:B.Theme.ink;leftPadding:0}
            onAccepted:{if(choice&&keep.checked)desk.setClosing("quit");win.closingConfirmed=true;win.close()}
            onOther:{if(keep.checked)desk.setClosing("tray");desk.toTray()}
        }
    }
    // The film that stands in the page is not the one the room shows.
    readonly property bool filmAsked:!!desk.filmQuestion?.own
    onFilmAskedChanged:if(filmAsked)filmAsk.need().open();else filmAsk.item?.close()
    B.Later {
        id:filmAsk;owner:win
        B.Decision {
            objectName:"filmAsk"
            // The player lies over this window, so the question gets one of its own.
            popupType:desk.embedding.active?Popup.Window:Popup.Item
            modal:false;cancels:false
            title:"你的影片和影厅放的不一样"
            message:"影厅在放「"+(desk.filmQuestion?.room||"")+"」，你嵌入的是「"+(desk.filmQuestion?.own||"")+"」。"
            confirmText:"弹出 PotPlayer";otherText:"关闭 PotPlayer"
            closePolicy:Popup.CloseOnEscape
            onOther:desk.answerFilm(true)
            // Without motion it is closed before the key's own answer arrives.
            onClosed:Qt.callLater(()=>{if(win.filmAsked&&!visible){screeningView.item?.popOut();desk.answerFilm(false)}})
        }
    }
    Component.onCompleted:{
        const id=desk.preferenceText("layout/lastPage")
        const n=[0,2,3,4].find(i=>pageKey(i)===id)
        shownMode=mode      // also when it starts on the home page, which changes nothing
        initialized=true
        if(!id||room.online||talk.online)return
        if(n===undefined){
            const slot=providers.find(p=>p.id===id)
            if(slot&&(slot.plugin?.panel||(slot.dormant&&!slot.disabled)))openPage(slot.page)
        } else if((n===0&&hasLibrary&&!libraryRests)||(n===2&&hasSync)||(n===3&&hasVoice))openPage(n)
    }
    property bool hadVoiceSession:false
    property bool hadMovieSession:false
    // Read layout preferences only after the bound scene key has changed.
    onSceneChanged:{
        const left=(hadVoiceSession&&!voiceSession)||(hadMovieSession&&!movieSession)
        hadVoiceSession=voiceSession
        hadMovieSession=movieSession
        if(!initialized)return
        // Disconnecting only changes the contents of the current page.
        // In particular, don't restore the idle mini layout over the lobby.
        if(left){
            if(!voiceSession){voiceOpen=mode===3;homeVoiceStarted=false}
            if(!movieSession){roomOpen=mode===2;homeRoomStarted=false}
            return
        }
        const preference=desk.preferenceText("layout/"+scene)
        if(room.online&&!roomOpen){roomOpen=true;if(mode!==2&&!settingsShown)pages.turn();mode=2}
        if(talk.online&&!voiceOpen){voiceOpen=true;if(!room.online&&!homeVoiceStarted){if(mode!==3&&!settingsShown)pages.turn();mode=3}}
        if(sessionCardsVisible&&!compact&&(homeVoiceStarted||homeRoomStarted)){
            if(!voiceSession)voiceOpen=false
            if(!movieSession)roomOpen=false
            return
        }
        if(!voiceSession)voiceOpen=mode===3
        if(!movieSession)roomOpen=mode===2
        if((mode===0||mode>=5)&&!compact)return
        let narrow=preference==="1"
        if(narrow!==compact)resizeKeepingPosition(false)
        setTheater(preference==="2"&&room.online&&mode===2)
    }
    function resizePanel(){resizeKeepingPosition(true)}
    // 0 full window, 1 side panel only, 2 theatre only (needs an online room).
    function setView(n){
        if(n===2&&!room.online)return
        if(n!==2&&theater){setTheater(false);if(!compact)desk.layoutValue(scene,0)}
        if((n===1)!==compact)resizePanel()
        if(n===2){openPage(2);setTheater(true);desk.layoutValue(scene,2)}
    }
    // Keep a single live scene. Only geometry is interpolated; no snapshots,
    // layers or delayed copies of chat, credentials or native video.
    readonly property bool viewChanging:viewTransition.active
    readonly property bool motionReduced:B.Theme.still
    QtObject {
        id:viewTransition
        property bool active:false
        property bool resizing:false
        property real progress:0
        property var from:({})
        property var to:({})
        readonly property bool nativeVideo:!!desk.embedding?.active||
            (!!screeningView.item?.embedded&&!!desk.embedding?.available)
        readonly property int railEdge:active?blend("nav"):win.navSize
        readonly property int column:active?blend("column"):win.channelWidth
        readonly property int sideSize:active?blend("side"):win.leftSize
        readonly property real pageAlpha:active?from.alpha+(to.alpha-from.alpha)*progress:1
        readonly property int pageEdge:railEdge+(win.sideFloats?0:column)
        property int pageWidth:0
        function blend(key){return Math.round(from[key]+(to[key]-from[key])*progress)}
        function begin(resize){
            const origin={x:win.x,w:win.width,nav:railEdge,column:column,side:sideSize,
                          alpha:active?pageAlpha:win.compact?0:1}
            slide.stop()
            active=false
            resizing=resize
            from=origin;to=origin;progress=0
            active=true
        }
        function run(w,x){
            const nav=win.navSize
            const folded=win.autoFoldChannels&&w<1200
                ?(win.narrowWindow?win.narrowChoice!==0:true):win.foldedByUser
            const sidebar=win.compact?w:win.theaterOnly?0:Math.min(win.rail,Math.max(200,w-554-nav))
            const columnSize=win.compact||(!win.homeActive&&!folded)?sidebar:0
            // Slide the whole navigation rail away. Keep the channel contents
            // at their normal size even when only a sliver is exposed.
            if(!from.side)from.side=sidebar
            to={x:x,w:w,nav:nav,column:columnSize,side:sidebar||from.side,alpha:win.compact?0:1}
            if(!win.compact)pageWidth=Math.max(0,w-nav-(win.autoFoldChannels&&w<1200&&(win.mode!==2||win.settingsShown)?0:columnSize))
            if(win.motionReduced||!win.initialized||!win.visible||nativeVideo||
               win.visibility===Window.Hidden||win.visibility===Window.Minimized){
                finish()
            }else slide.start()
        }
        function place(){
            if(!active||!resizing)return
            const nextW=blend("w"),nextX=blend("x")
            // Keep a docked edge fixed in a single window manager transaction.
            if(win.width!==nextW||win.x!==nextX)win.setGeometry(nextX,win.y,nextW,win.height)
        }
        function finish(){
            if(!active)return
            slide.stop()
            progress=1;place()
            resizing=false;active=false
        }
        onProgressChanged:place()
        onNativeVideoChanged:if(nativeVideo)finish()
    }
    NumberAnimation {
        id:slide;target:viewTransition;property:"progress";from:0;to:1
        duration:B.Theme.layoutMotion;easing.type:Easing.InOutCubic
        onFinished:viewTransition.finish()
    }
    function setTheater(next){
        if(next===theater)return
        if(compact||mode!==2||!room.online){theater=next;return}
        const w=viewChanging?viewTransition.to.w:width
        const targetX=viewChanging?viewTransition.to.x:x
        viewTransition.begin(viewTransition.resizing)
        theater=next
        viewTransition.run(w,targetX)
    }
    function resizeKeepingPosition(save){
        if(maxed)showNormal()
        const gx=x,sw=screen.virtualX+screen.width
        const fixed=Math.abs(gx+width-sw)<12
        if(!viewTransition.resizing){
            if(compact)sideWidth=Math.min(width,580)
            else {fullWidth=width;viewTransition.pageWidth=pages.width}
        }
        viewTransition.begin(true)
        compact=!compact
        if(save)desk.layoutValue(scene,compact?1:theaterOnly?2:0)
        const w=Math.min(screen.width,compact?sideWidth:Math.max(theaterOnly?560:790,fullWidth))
        viewTransition.run(w,Math.max(screen.virtualX,Math.min(sw-w,fixed?sw-w:gx)))
    }
    NumberAnimation {id:headerFade;target:headerRow;property:"opacity";from:.6;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
    function showViewHeader(){
        if(initialized&&visible&&!motionReduced)headerFade.restart()
    }
    onTheaterOnlyChanged:{if(theaterOnly)settingsShown=false;showViewHeader()}
    onCompactChanged:{if(compact)settingsShown=false;showViewHeader()}
    function maximize(){viewTransition.finish();if(maxed)showNormal();else showMaximized()}
    function openPage(n){
        if(n>=5){
            const p=providers.find(p=>p.page===n)
            if(p?.dormant&&!signedAddons.wake(p.id)){preferences(11);return}
            if(!providers.some(p=>p.page===n&&!!p.plugin?.panel))return
        }
        if((n===0||n===1)&&!hasLibrary)return
        if(settingsShown||(n===1?0:n)!==mode)pages.turn()
        if(narrowWindow&&n!==mode)narrowChoice=-1
        settingsShown=false
        if(n!==2)theater=false
        if(compact)resizePanel()
        const downloads=n===1
        if(downloads)n=0
        if(n===2)roomOpen=true
        if(n===3)voiceOpen=true
        if(n>=5&&!addonPages.includes(n))addonPages=addonPages.concat(n)
        mode=n
        if(downloads)withLibrary(page=>page.switchPage(2))
    }
    function homeLibrary(section){
        openPage(0)
        Qt.callLater(()=>win.withLibrary(page=>{if(typeof page.openFromHome==="function")page.openFromHome(section)}))
    }
    property bool homeVoiceStarted:false
    property bool homeRoomStarted:false
    function homeTicket(value,method,configure,options){
        if(!hasSync||room.online||!roomStart||roomStart.busy)return "请等待当前连接结束"
        if(configure){
            openPage(2)
            screeningView.item?.showConnection()
            if(!roomStart.openedSync)roomStart.fromTicket("",method,true)
            return ""
        }
        if(roomStart.openedSync)return "同步页有未完成的连接，请先处理或取消"
        homeRoomStarted=true;roomOpen=true
        const started=roomStart.fromTicket(value,method,false,options)
        if(!room.online&&!room.connecting){
            roomOpen=false;homeRoomStarted=false
            return roomStart.notice||(started?"未连接，请检查邀请或连接设置":"请核对频道或网卡")
        }
        return ""
    }
    function roomDraft(){return homeView?.roomDraft()||({})}
    function updateDraft(d){homeView.updateDraft(d)}
    function connection(viaChannel){
        if(!hasSync)return
        if(room.online||compact||theaterOnly)connectionWindow.need().openRoom(viaChannel===true)
        else{
            openPage(2)
            screeningView.item?.showConnection()
            if(viaChannel===true)roomStart?.openRoom(true)
        }
    }
    // Playback belongs on the watch page once its picture is embedded there.
    function pictureEmbeds(){return Qt.platform.os==="windows"&&!webPlayer.selected&&(screeningView.item?.embeds??desk.setting(room.online?"embedPlayer":"embedIdle"))}
    function schedule(){if(room.online)scheduleWindow.need().setup()}
    // Settings: a page in the full window, its own window in the compact modes.
    property bool settingsShown:false
    function preferences(n){
        if(compact||theaterOnly||!visible){preferencesWindow(n);return}
        if(options.visible)options.close()
        optionsPage.go(Number(n)||0)
        if(!settingsShown)pages.turn()
        if(!settingsShown&&!goingForward)forwardStack=[]
        settingsShown=true
    }
    function closePreferences(){
        if(settingsShown)pages.turn()
        settingsShown=false
    }
    function preferencesWindow(n){
        options.go(Number(n)||0)
        if(!options.visible){
            options.x=Math.max(screen.virtualX,Math.min(screen.virtualX+screen.width-options.width,x+(width-options.width)/2))
            options.y=Math.max(screen.virtualY,Math.min(screen.virtualY+screen.height-options.height,y+(height-options.height)/2))
        }
        options.show();options.raise();options.requestActivate()
    }
    function resetHallLayout(){
        if(screeningView.item){screeningView.item.resetLayout();return}
        for(let key of hallKeys)
            desk.preference("hall"+key,false)
        desk.layoutValue("hall-v4-width",360)
    }
    property var layoutBackup:null
    readonly property var hallKeys:["NoPlayer","NoMembers","NoTimer","NoAlign","TimerFold","PlayerFold","MembersFold","IdleOpen","MessagesFold","Align","Flip"]
    function undoLayout(){
        const b=layoutBackup
        if(!b)return
        layoutBackup=null
        rail=b.rail;split=b.split;entryOrder=b.entries;tabOrder=b.tabs;theater=b.theater
        homeView.undoWidths(b.widths)
        homeView.restoreHabits(b.habits)
        homeHidden=b.homeHidden
        desk.navigation("homeHidden",homeHidden.join(","))
        for(const key of ["entries","tabs","pins","hallTab","embedPanel"])desk.navigation(key,b.strings[key])
        for(const key in b.layout)desk.layoutValue(key,b.layout[key])
        for(const key in b.flags)desk.preference(key,b.flags[key])
        voiceFold=b.flags.voiceFold;roomFold=b.flags.roomFold
        if(screeningView.item)screeningView.item.restorePanel(b.tab,b.layout["hall-v4-width"],b.strings.embedPanel)
        if(lib.item?.savedListWidth!==undefined&&b.list!==undefined){lib.item.savedListWidth=b.list;lib.item.listResized(b.list)}
    }
    function resetLayout(){
        const flags={voiceFold,roomFold},strings={},layout={rail:Math.round(rail),split:Math.round(split*100),
            "hall-v4-width":Number(desk.preferenceText("layout/hall-v4-width"))||360}
        for(const key of hallKeys)flags["hall"+key]=desk.setting("hall"+key)
        for(const key of ["entries","tabs","pins","hallTab","embedPanel"])strings[key]=desk.preferenceText("layout/"+key)
        for(const key of ["00","01","10","11"]){
            const pref=desk.preferenceText("layout/view-"+key)
            layout["view-"+key]=Number(pref||0)
        }
        layoutBackup={rail,split,entries:entryOrder,tabs:tabOrder,theater,widths:homeView.widths(),habits:homeView.cardHabits(),homeHidden:homeHidden,
            strings,layout,flags,tab:screeningView.item?.plainTab||"hall",list:lib.item?.savedListWidth}
        rail=341;split=2/3;voiceFold=false;roomFold=false
        homeView.restoreCardWidths()
        homeView.restoreHabits({})
        resetHomeCards()
        entryOrder=[];tabOrder=[]
        for(const key of ["entries","tabs","pins","hallTab","embedPanel"])desk.navigation(key,"")
        desk.preference("voiceFold",false);desk.preference("roomFold",false)
        // Libraries before 1.4 had a card beside their list.
        if(typeof lib.item?.resetListWidth==="function")lib.item.resetListWidth()
        desk.layoutValue("rail",341);desk.layoutValue("split",67)
        for(const key of ["00","01","10","11"])desk.layoutValue("view-"+key,0)
        theater=false
        resetHallLayout()
    }
    function cycle(step){
        const options=openTabs
        if(options.length)openPage(options[(options.indexOf(mode)+step+options.length)%options.length])
    }
    function actionKeysAvailable(item) {
        for(let p=item;p;p=p.parent){
            if(p===win.contentItem)return true
            if(p===win.Overlay.overlay||p instanceof TextInput||p instanceof TextEdit||p instanceof Slider||p instanceof ComboBox||p instanceof SpinBox)return false
            // A button with keyboard focus keeps Space and arrows for itself.
            if(p===item&&p instanceof AbstractButton&&p.visualFocus)return false
        }
        return !item
    }
    readonly property bool movieKeys:!settingsShown&&!compact&&mode===2&&(room.online||!!screeningView.item?.allow)&&!!screeningView.item&&actionKeysAvailable(activeFocusItem)
    function volumeStep(delta){
        const v=screeningView.item.time.volume
        if(v>=0)screeningView.item.setVolume(Math.max(0,Math.min(100,v+delta)))
    }
    function focusSearch(){
        if((mode===3||compact)&&talk.online&&hasVoice){
            if(!channelsShown)toggleChannels()
            if(voiceFold){voiceFold=false;desk.preference("voiceFold",false)}
            side.focusSearch()
        }else if(hasLibrary){
            openPage(0)
            Qt.callLater(()=>win.withLibrary(page=>{if(typeof page.focusSearch==="function")page.focusSearch()}))
        }
    }
    // Only one shortcut per window. A visible composer owns chat search.
    property var chatSearchOwners:[]
    readonly property bool chatSearching:chatSearchOwners.some(v=>v&&v.visible&&v.feed?.searching)
    function registerSearch(owner,on){
        const rest=chatSearchOwners.filter(v=>v&&v!==owner)
        chatSearchOwners=on?rest.concat([owner]):rest
    }
    Shortcut {sequence:"Ctrl+F";enabled:!win.settingsShown;onActivated:{
        const owners=win.chatSearchOwners.filter(v=>v&&v.visible&&v.enabled)
        const owner=owners.find(v=>v.activeFocus)||owners[owners.length-1]
        if(owner)owner.showHistory()
        else win.focusSearch()
    }}
    Shortcut {sequence:"Ctrl+1";onActivated:win.openPage(4)}
    Shortcut {sequence:"Ctrl+2";enabled:win.hasVoice;onActivated:win.openPage(3)}
    Shortcut {sequence:"Ctrl+3";enabled:win.hasSync;onActivated:win.openPage(2)}
    Shortcut {sequence:"Ctrl+4";enabled:win.hasLibrary;onActivated:win.openPage(0)}
    Shortcut {sequence:"Space";enabled:win.movieKeys&&screeningView.item.allow;onActivated:screeningView.item.playPause()}
    Shortcut {sequence:"Left";enabled:win.movieKeys&&screeningView.item.allow;onActivated:screeningView.item.seek(Math.max(0,screeningView.item.time.position-10))}
    Shortcut {sequence:"Right";enabled:win.movieKeys&&screeningView.item.allow;onActivated:screeningView.item.seek(screeningView.item.time.position+10)}
    Shortcut {sequence:"Up";enabled:win.movieKeys;onActivated:win.volumeStep(5)}
    Shortcut {sequence:"Down";enabled:win.movieKeys;onActivated:win.volumeStep(-5)}
    Shortcut {sequence:"F";enabled:win.movieKeys;onActivated:{
        if(screeningView.item.embedded&&screeningView.item.embedState.available)desk.playerFullscreen()
        else win.setView(win.theaterOnly?0:2)
    }}
    // Module panels follow the theme: the full palette plus theme, text and background,
    // sent when a module appears and whenever dark/light or the accent changes.
    readonly property var paletteTokens:Object.assign({},desk.themeColors,{
        theme:desk.light?"light":"dark",text:B.Theme.ink,muted:B.Theme.dim,background:B.Theme.bg,
        surface:B.Theme.card,field:B.Theme.field,line:B.Theme.stroke,border:B.Theme.stroke,onBrand:desk.themeColors.ink,
        button:B.Theme.btn,buttonHover:B.Theme.hover,side:B.Theme.side,edge:B.Theme.edge,greenSoft:B.Theme.greenSoft,
        green:B.Theme.green,red:B.Theme.red,radius:B.Theme.cornerControl,cardRadius:B.Theme.cornerCard})
    Shortcut {sequences:[StandardKey.Back];enabled:win.canGoBack&&!win.compact;onActivated:win.goBack()}
    Shortcut {sequences:[StandardKey.Forward];enabled:win.canGoForward&&!win.compact;onActivated:win.goForward()}
    Shortcut {sequence:"Ctrl+Tab";onActivated:win.cycle(1)}
    Shortcut {sequence:"Ctrl+Shift+Tab";onActivated:win.cycle(-1)}
    Shortcut {sequence:"Ctrl+,";onActivated:win.preferences(0)}
    readonly property bool canCancelJoin:sessionCardsVisible&&!settingsShown&&!compact&&!theaterOnly&&homeView.cancelable
    Shortcut {sequence:"Escape";enabled:!win.chatSearching&&!floatChat.typing&&win.canCancelJoin;onActivated:homeView.cancelJoin()}
    Shortcut {sequence:"Escape";enabled:!win.chatSearching&&!floatChat.typing&&!win.settingsShown&&!win.homeActive&&!win.canCancelJoin&&win.narrowWindow&&!win.compact&&!win.theaterOnly&&!win.channelsFolded;onActivated:win.toggleChannels()}
    Shortcut {sequence:"Escape";enabled:!win.chatSearching&&!floatChat.typing&&!win.settingsShown&&win.theaterOnly;onActivated:win.setView(0)}
    Shortcut {sequence:"Ctrl+B";enabled:!win.homeActive&&!win.compact&&!win.theaterOnly;onActivated:win.toggleChannels()}
    // Mouse back button anywhere in the window.
    TapHandler {acceptedButtons:Qt.ForwardButton;gesturePolicy:TapHandler.WithinBounds;onTapped:if(win.canGoForward&&!win.compact)win.goForward()}
    TapHandler {acceptedButtons:Qt.BackButton;gesturePolicy:TapHandler.WithinBounds;onTapped:if(win.canGoBack&&!win.compact)win.goBack()}
    Connections {
        target:desk
        function onToast(text,joined){if(win.room.demo||win.talk.demo)return;popupText.text=text;popupText.color=joined?B.Theme.green:B.Theme.accent;toast.open();expire.restart()}
        function onMemberAlert(joined,name,scope){
            const what=(joined?"加入":"离开")+scope+(scope==="语音频道"&&win.talk.room?"  ·  "+win.talk.room:"")
            history.add(name+" "+what)
            if(!win.room.demo&&!win.talk.demo)win.notifyMember(joined,name,what)
        }
        function onShowPreferences(section){win.preferences(section)}
        function onShowPlayback(){
            if((win.mode===0||win.mode===4||side.cardsVisible&&win.homeRoomStarted)&&!win.compact&&!win.settingsShown&&
               !pictureEmbeds())return
            win.openPage(2)
        }
        function onShowRoom(){
            if((win.mode===4||side.cardsVisible&&win.homeRoomStarted)&&!win.compact&&!win.settingsShown&&win.room.online&&
               !pictureEmbeds())return
            win.openPage(2)
        }
        function onOpenDownloads(){win.openPage(1)}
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
        background:B.Card{raised:true}
        contentItem:B.Txt{id:popupText;wrapMode:Text.Wrap;MouseArea {anchors.fill:parent;onClicked:toast.close()}}
        Timer {id:expire;interval:4400;onTriggered:toast.close()}
    }
    Connections {
        target:voice
        function onViewChanged(){
            if(!voice.info.syncOnly&&(voice.info.pending||voice.info.passwordNeeded)&&win.mode!==3){
                if(win.homeVoiceStarted&&win.sessionCardsVisible)homeView.verifyHomeVoice()
                else win.openPage(3)
            }
        }
    }
    // ---- the ground: what stands behind the window shines through, or soft light. With
    // 自动关灯 the soft light covers it while a film plays in this window, and everything
    // around the film gets darker (Dusk.qml).
    readonly property bool filmHere:mode===2&&!settingsShown&&foreground&&!!desk.embedding?.active
    readonly property bool filmPlays:filmHere&&B.Theme.dusk&&!!screeningView.item?.time?.playing
    property real calm:0
    NumberAnimation {id:calmMove;target:win;property:"calm";easing.type:Easing.InOutQuad}
    Timer {id:calmWait;interval:900;onTriggered:win.calmTo(0,600)}
    function calmTo(goal,time){
        calmMove.stop()
        if(motionReduced||!time){calm=goal;return}
        calmMove.to=goal;calmMove.duration=time;calmMove.start()
    }
    onFilmPlaysChanged:{
        calmWait.stop()
        if(filmPlays)calmTo(1,1400);else if(filmHere)calmWait.restart()
    }
    onFilmHereChanged:if(!filmHere){
        // The lights come back at once with the other page; only the ground fades.
        const rest=Math.max(hide,calm)
        calmWait.stop();calmTo(0,0)
        if(rest>hide){hide=rest;hideGround(500)}
    }
    Binding {target:B.Theme;property:"calm";value:win.calm}
    // The other reasons for soft light: the choice, a computer that cannot do it, another
    // program's full screen, and the start.
    property bool waits:false
    readonly property bool hides:waits||!B.Theme.glass||!pictured&&(desk.backdrop.eclipsed||!!desk.embedding?.fullscreen)
    // A film that is on lends its banner, if the hall settings say so: it stands there instead
    // of what is behind the window or of the soft light. Read once and kept, nothing moves.
    readonly property string filmArt:B.Theme.banner?homeView.groundArt:""
    property string groundArt:""
    property real picture:0
    readonly property bool pictured:groundArt!==""&&groundArt===filmArt&&filmGround.ready
    NumberAnimation {id:pictureMove;target:win;property:"picture";easing.type:Easing.InOutQuad;onFinished:win.nextArt()}
    function nextArt(){if(picture===0&&groundArt!==filmArt)groundArt=filmArt}
    onFilmArtChanged:turnArt()
    onPicturedChanged:turnArt()
    function turnArt(){
        const goal=pictured?1:0
        pictureMove.stop()
        if(motionReduced||picture===goal||calm===1){picture=goal;Qt.callLater(nextArt);return} // not while `pictured` is being worked out
        pictureMove.to=goal;pictureMove.duration=goal?700:400;pictureMove.start()
    }
    property real hide:1
    readonly property real cover:Math.max(calm,hide)
    // The soft light fades over the banner when the lights go out, and away from it when it
    // was the ground before. The lower of two layers stays whole, or the window would show through.
    readonly property real softShare:Math.max(calm,hide*(1-picture))
    readonly property real pictureShare:picture>0&&hide===1?1:picture
    NumberAnimation {id:hideMove;target:win;property:"hide";easing.type:Easing.InOutQuad}
    function hideGround(time){
        hideMove.stop()
        if(motionReduced){hide=hides?1:0;return}
        hideMove.to=hides?1:0;hideMove.duration=time;hideMove.start()
    }
    onHidesChanged:hideGround(opening.active?700:500)
    Binding {target:B.Theme;property:"cover";value:win.cover}
    Binding {target:B.Theme;property:"groundExtreme";value:B.Theme.glass||win.picture>0?B.Theme.mix(win.picture>0?B.Theme.mix(glassGround.extreme,filmGround.extreme,win.pictureShare):glassGround.extreme,softGround.extreme,win.softShare):softGround.extreme}
    // Covered completely, nothing of it runs any more.
    Binding {target:desk.backdrop;property:"chosen";value:B.Theme.wantsGlass}
    Binding {target:desk.backdrop;property:"wanted";value:win.cover<1&&win.picture<1}
    Binding {target:desk.backdrop;property:"softness";value:B.Theme.glassSoft}
    component Ground:WindowGround {anchors.fill:parent;base:B.Theme.bg;day:B.Theme.day}
    // Not part of the content: it stands from the first moment on, before the interface opens.
    background:Item {
        Ground {
            id:glassGround;objectName:"glassGround"
            glass:true;show:B.Theme.glassShow/100;visible:win.cover<1&&win.picture<1
        }
        Ground {
            id:filmGround;objectName:"filmGround"
            art:win.groundArt;softness:B.Theme.bannerSoft;show:B.Theme.glassShow/100;ink:B.Theme.dim
            visible:win.picture>0&&win.softShare<1;opacity:win.pictureShare
        }
        Ground {
            id:softGround;objectName:"softGround"
            visible:win.softShare>0;opacity:win.softShare
        }
    }
    // ---- the start: opening.cpp shows the sign while everything loads. This window takes
    // over from the same picture and opens the interface.
    property real unfold:1
    readonly property bool starting:opening.active
    // Rail, side bar and page come one after another.
    function arrives(n){return 1-Math.max(0,Math.min(1,(unfold-n*.12)/.76))}
    Loader {
        id:opening;parent:win.contentItem.parent;anchors.fill:parent;z:2;active:false
        property var look:({})
        sourceComponent:B.Opening {
            shell:win;stage:win.contentItem;goal:nav.avatar
            first:!!opening.look.first;still:!!opening.look.still;paint:opening.look
            onDone:Qt.callLater(()=>opening.active=false)
        }
    }
    function greet(look){opening.look=look;opening.active=true;unfold=look.still?1:0;waits=true}
    function welcome(){if(!opening.item)return;opening.item.play();waits=false}
    Rectangle {
        id:header
        // The full toolbar only fits after the panel has opened far enough.
        readonly property bool miniTools:viewTransition.resizing?win.width<640:win.compact
        readonly property color dimInk:B.Theme.bareDim
        height:win.headSize;width:parent.width;color:B.Theme.veil
        MouseArea {
            anchors.fill:parent
            onDoubleClicked:win.maximize()
            onPositionChanged:if(pressed)win.startSystemMove()
        }
        Rectangle {height:1;width:parent.width;y:parent.height-1;color:B.Theme.line}
        B.Dusk {}
        component HeadKey:B.Btn {
            size:18;implicitWidth:28;implicitHeight:28;rounding:8
            ink:checked?B.Theme.accent:hovered&&enabled?B.Theme.ink:header.dimInk
            fill:"transparent"
        }
        RowLayout {
            id:headerRow
            anchors.fill:parent;anchors.bottomMargin:1;anchors.leftMargin:12;spacing:4
            HeadKey {
                objectName:"toggleCardDock";visible:!header.miniTools&&!win.theaterOnly
                enabled:!win.homeActive
                symbol:"sidebar";tip:win.channelsShown?"收起侧边栏  Ctrl+B":"展开侧边栏  Ctrl+B"
                onClicked:win.toggleChannels()
            }
            HeadKey {
                objectName:"backButton";visible:!header.miniTools&&!win.theaterOnly;enabled:win.canGoBack
                symbol:"goBack";tip:"后退  Alt+←"
                onClicked:win.goBack()
            }
            HeadKey {
                objectName:"forwardButton";visible:!header.miniTools&&!win.theaterOnly;enabled:win.canGoForward
                symbol:"goForward";tip:"前进  Alt+→"
                onClicked:win.goForward()
            }
            HeadKey {
                objectName:"channelDirectory";visible:!header.miniTools&&win.channelsShown&&!win.compact&&!win.theaterOnly
                symbol:"users";checked:side.directory;tip:side.directory?"返回卡片":"频道列表与成员管理"
                onClicked:side.directory=!side.directory
            }
            Item {Layout.fillWidth:true}
            HeadKey {
                objectName:"scheduleBadge";visible:win.showSchedule&&!header.miniTools
                symbol:"clock";size:16;pixels:B.Theme.textSmall;implicitWidth:scheduleText.implicitWidth+44
                text:"定时  "+win.room.schedule
                tip:"本地时间  "+Qt.formatDateTime(new Date(win.room.utc*1000),"MM-dd  hh:mm:ss")
                ink:B.Theme.accent
                enabled:win.room.canControl;onClicked:win.schedule()
                TextMetrics {id:scheduleText;font.pixelSize:B.Theme.textSmall;text:"定时  "+(win.room.schedule||"")
                    readonly property real implicitWidth:advanceWidth}
            }
            // The room page's theatre switch: it changes the whole window, not the film.
            HeadKey {
                objectName:"theaterToggle"
                visible:!header.miniTools&&win.mode===2&&!win.settingsShown&&(win.room.online||win.theaterOnly)
                symbol:"theater";size:16;pixels:B.Theme.textSmall
                text:win.shortHeader?"":win.theaterOnly?"退出影院模式":"影院模式"
                implicitWidth:win.shortHeader?28:win.theaterOnly?130:102
                tip:win.theaterOnly?"退出影院模式  Esc":"影院模式"
                checked:win.theaterOnly
                onClicked:win.setView(win.theaterOnly?0:2)
            }
            Rectangle {
                visible:!header.miniTools&&!win.theaterOnly&&win.mode===2&&!win.settingsShown&&win.room.online
                color:B.Theme.edge;implicitWidth:1;implicitHeight:18;Layout.leftMargin:4;Layout.rightMargin:4
            }
            // The side panel is a window size, so it sits with the window buttons.
            HeadKey {
                objectName:"panelButton";visible:!win.theaterOnly
                symbol:win.compact?"widen":"shrink"
                tip:win.compact?"展开完整窗口":"迷你";onClicked:win.resizePanel()
            }
            Row {
                Layout.leftMargin:4;Layout.fillHeight:true
                Repeater {
                    model:["minimize",win.maxed?"restore":"maximize","close"]
                    // Flat blocks up to the edge of the window, as Windows does it.
                    delegate:B.Btn {
                        required property string modelData
                        required property int index
                        objectName:"windowButton"+index
                        symbol:modelData;size:index===2?17:15;tip:["最小化",win.maxed?"还原":"最大化","关闭"][index]
                        width:46;height:win.headSize-1;rounding:0;alarm:index===2
                        ink:hovered?B.Theme.ink:header.dimInk
                        scale:1
                        onClicked:{if(index===0)win.showMinimized();else if(index===1)win.maximize();else win.close()}
                    }
                }
            }
        }
    }
    B.NavRail {
        id:nav;objectName:"navRail";z:5
        shell:win;x:viewTransition.railEdge-width;y:win.headSize;height:parent.height-y
        width:win.viewChanging?78:win.navSize;visible:viewTransition.railEdge>0
        B.Dusk {}
        transform:Translate {x:-18*win.arrives(0)}
        states:State {
            when:navEdge.allowed
            ParentChange {target:nav;parent:navEdge.slot}
            PropertyChanges {nav.x:0;nav.y:0;nav.width:78;nav.visible:true}
        }
        Rectangle {z:-1;anchors.fill:parent;visible:navEdge.allowed;color:B.Theme.side}
    }
    // Cinema mode leaves the window to the film. At its very edge the rail comes back.
    B.EdgeRail {
        id:navEdge;z:15;x:0;y:win.headSize;height:parent.height-y
        allowed:win.theaterOnly&&!win.viewChanging&&!desk.embedding?.fullscreen
        held:nav.engaged
    }
    readonly property real railOver:navEdge.share*66
    B.MessageNote {
        id:railNote;objectName:"railNote";z:12;news:win.news;keys:["voice","room","private"];motion:!win.motionReduced
        property bool spoken:true
        allowed:win.cardsAway&&!win.homeActive&&!win.theaterOnly&&(win.compact||win.mode!==2||win.settingsShown)
        x:win.compact?8:nav.x+nav.width+8;y:win.compact?win.headSize+8:nav.y+nav.placeOf(spoken?3:2);width:win.compact?win.width-16:280
        onOpened:(key,peer)=>{stop();win.openTalk(key,peer)}
    }
    B.FloatChat {id:floatChat;objectName:"floatLayer";shell:win;z:14}
    // Clip a full-width column behind the rail. The workspace shares this
    // moving edge at every frame, including when a gesture reverses.
    Item {
        x:viewTransition.railEdge;y:win.headSize;width:pages.pressing?win.leftSize:viewTransition.column;height:parent.height-y
        z:win.sideFloats?9:0
        clip:true;visible:width>0||win.channelsShown
        Rectangle {anchors.fill:parent;visible:win.sideFloats;color:B.Theme.side}
        B.Sidebar {
            id:side;objectName:"channelSidebar";shell:win
            width:viewTransition.sideSize;height:parent.height;x:parent.width-width
            transform:Translate {x:-26*win.arrives(1)}
            ground:pages.pressing?homeView.docking:1
            B.Dusk {news:homeView.saying}
        }
    }
    // Beside the floating side bar: its shadow, and a press on the page puts it away.
    Item {
        z:8;visible:win.sideFloats&&win.channelWidth>0
        x:win.navSize+win.channelWidth;y:win.headSize;width:parent.width-x;height:parent.height-y
        Rectangle {
            width:44;height:parent.height;opacity:.6*win.channelsOpen
            gradient:Gradient {orientation:Gradient.Horizontal;GradientStop {position:0;color:"#80000000"}GradientStop {position:.4;color:"#30000000"}GradientStop {position:1;color:"#00000000"}}
        }
        MouseArea {objectName:"sideOutside";anchors.fill:parent;enabled:win.sideOver;acceptedButtons:Qt.LeftButton|Qt.RightButton;onPressed:e=>{win.shutOver();e.accepted=false}}
    }
    // Nothing on its way crosses the title bar.
    Item {
        y:win.headSize;width:parent.width;height:parent.height-y;z:11;clip:pages.pressing
        Item {id:cardFlight;y:-win.headSize;width:win.width;height:win.height}
    }
    // One handle on the channel column's edge: drag to resize, drag past the minimum
    // to fold, drag out from the rail's edge to unfold, click to toggle, double-click to reset.
    B.Split {
        id:railHandle;objectName:"railHandle";horizontal:true;z:10
        visible:!win.homeActive&&!win.compact&&!win.theaterOnly&&!win.viewChanging&&!pages.pressing&&!win.sideOver
        x:win.navSize+win.channelWidth-6;y:win.headSize;height:win.height-y;width:12
        property real pull:0
        // What letting go does: fold the bar, or return to the home page once it is pulled
        // well past its widest. "more" only says that the second one is near.
        property string goal:""
        property real was:0
        readonly property int widest:Math.max(205,Math.min(520,win.width-554-win.navSize))
        onPressedChanged:if(pressed){pull=win.channelsFolded?0:win.leftSize;was=win.rail;goal=""}
        onMoved:delta=>{
            if(win.channelsFolded){pull+=delta;if(pull>48){win.toggleChannels();pull=win.leftSize}return}
            pull+=delta
            const wanted=pull
            goal=wanted<150?"fold":wanted>widest+140?"home":wanted>widest+30?"more":""
            if(goal!=="fold")win.rail=Math.max(205,Math.min(widest,wanted))
        }
        onFinished:{
            const end=goal
            goal=""
            if(end==="fold"){win.toggleChannels();win.rail=was;return}
            if(end==="home"){win.homeFromRail(was);return}
            desk.layoutValue("rail",win.rail)
        }
        onTapped:win.toggleChannels()
        onReset:{if(win.channelsFolded)win.toggleChannels();win.rail=341;desk.layoutValue("rail",341)}
        onCanceled:if(goal){goal="";win.rail=was}
        opacity:goal==="fold"?.4:1
        ToolTip.visible:containsMouse&&!pressed
        ToolTip.delay:700
        ToolTip.text:win.channelsFolded?"点击或向右拖动展开  Ctrl+B":"拖动调整宽度，点击收起  Ctrl+B"
    }
    // Says what letting go will do. It stays inside the side bar: over the film the
    // window of the player would cover it.
    Rectangle {
        id:railHint;objectName:"railHint";z:13
        property string goal:""
        readonly property bool on:railHandle.goal!==""
        Connections {target:railHandle;function onGoalChanged(){if(railHandle.goal)railHint.goal=railHandle.goal}}
        visible:opacity>0;opacity:on?1:0
        Behavior on opacity {enabled:!win.motionReduced;NumberAnimation {duration:120}}
        width:Math.min(hintText.implicitWidth+28,win.channelWidth-24);height:34;radius:17
        x:win.navSize+win.channelWidth-width-16
        y:Math.max(railHandle.y+10,Math.min(win.height-height-10,railHandle.y+railHandle.mouseY-height/2))
        color:goal==="more"?B.Theme.hover:B.Theme.brand;border.color:goal==="more"?B.Theme.edge:"transparent"
        B.Txt {
            id:hintText;anchors.centerIn:parent;font.pixelSize:B.Theme.textSmall
            color:railHint.goal==="more"?B.Theme.ink:B.Theme.brandText
            text:({more:"继续拉宽，回到首页",home:"松开，回到首页",fold:"松开，收起侧边栏"})[railHint.goal]||""
        }
    }
    component Page:Loader {
        id:view
        required property int page
        anchors.fill:parent
        readonly property bool selected:page===win.mode
        visible:pages.shows(page)
        enabled:selected&&!win.settingsShown
        opacity:pages.shareOf(page)
        transform:Translate {y:pages.shiftOf(page)}
    }
    Item {
        id:pages;objectName:"pageContent"
        // A native video window cannot follow a QML fade. On return to a
        // docked player, expose the page at its final origin in one frame.
        readonly property bool pinnedPicture:win.mode===2&&!win.settingsShown&&!!desk.embedding?.active
        opacity:pinnedPicture?1:viewTransition.pageAlpha
        // 4 is the home page and -1 the settings, which lie over a page.
        readonly property int current:win.settingsShown?-1:win.mode
        property int gone:4
        // From the home page and back it is one movement with the cards. Between the
        // other pages the new one slides in from where it stands in the rail.
        readonly property bool pressing:homeView.flying&&(gone===4||current===4)
        readonly property bool sliding:slideIn.running&&!pressing&&gone!==current
        readonly property bool moving:pressing||sliding
        property real glide:1
        readonly property int heading:Math.sign(rank(current)-rank(gone))
        function rank(n){return n===4?0:n===3?1:n===2?2:n===-1?99:3+Math.max(0,win.entryPages.indexOf(n))}
        function shows(n){return n===current||n===gone&&moving}
        function shareOf(n){
            if(!sliding)return 1
            return n===current?Math.max(0,Math.min(1,(glide-.15)/.6)):1-Math.min(1,glide/.4)
        }
        function shiftOf(n){
            const y=!sliding?0:n===current?heading*30*(1-glide):-heading*14*glide
            return Math.round(y*Screen.devicePixelRatio)/Screen.devicePixelRatio
        }
        // Called before the page changes. A way that is under way ends first.
        function turn(){
            slideIn.stop();homeView.land();gone=current;glide=1
            if(!win.initialized||!win.visible||win.compact||win.theaterOnly||win.viewChanging||B.Theme.still)return
            slideIn.start()
        }
        NumberAnimation {id:slideIn;target:pages;property:"glide";from:0;to:1;duration:250;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,0,.1,1,1,1]}
        clip:!pressing;visible:!win.compact||win.viewChanging;enabled:!win.compact
        x:viewTransition.pageEdge;y:win.headSize
        transform:Translate {y:18*win.arrives(2)}
        width:viewTransition.resizing?viewTransition.pageWidth:Math.max(0,parent.width-x)
        height:parent.height-y-(syncBar.shown?syncBar.height+14:0)
        // Everything but the home page, which has a way of its own to come and go.
        Item {
            id:stage;height:parent.height
            readonly property real wide:win.width-win.navSize
            // On the way it keeps the size it has beside the side bar.
            x:pages.pressing?win.navSize+win.leftSize+(wide-win.leftSize)*(1-homeView.docking)-pages.x:0
            width:pages.pressing?wide-win.leftSize:parent.width
            Page {
                id:lib;objectName:"workspaceView";page:0;source:desk.workspace?.page||""
                readonly property bool keep:desk.workspace?.runMode==="resident"
                property bool cached:false
                property var snapshot:null
                readonly property bool evictable:!!item&&typeof item.saveView==="function"&&typeof item.restoreView==="function"
                active:win.hasLibrary&&(selected||keep||cached)
                onLoaded:{
                    cached=true
                    if(snapshot&&typeof item.restoreView==="function")item.restoreView(snapshot)
                    snapshot=null
                    const run=win.whenLibrary
                    win.whenLibrary=null
                    if(run)run(item)
                }
                function releaseView(){
                    if(keep||selected||!item||!evictable||item.canReleaseView===false)return
                    snapshot=item.saveView()
                    cached=false
                }
                Timer {
                    interval:60000
                    running:lib.cached&&!lib.keep&&!lib.selected&&lib.evictable&&lib.item?.canReleaseView!==false
                    onTriggered:lib.releaseView()
                }
            }
            // The library is being loaded. The sign is drawn on the render thread and goes on
            // moving meanwhile; the first picture of the page comes before the work.
            Loader {
                id:waking;objectName:"libraryWaking";anchors.fill:parent
                active:win.libraryRests&&win.mode===0&&!win.settingsShown
                sourceComponent:Item {
                    Column {
                        anchors.centerIn:parent;spacing:12
                        SteadySign {width:64;height:64;ink:B.Theme.day?"#14181f":"#f4f6fa";still:B.Theme.still;anchors.horizontalCenter:parent.horizontalCenter}
                        B.Txt {text:"正在打开影视库";color:B.Theme.bareDim;anchors.horizontalCenter:parent.horizontalCenter}
                    }
                    Timer {interval:Math.max(60,B.Theme.still?0:280);running:true;onTriggered:desk.workspace.wake()}
                }
            }
            Page {
                id:screeningView;page:2;source:desk.modulePage("sync")
                onLoaded:item.shell=win
                Connections {
                    target:screeningView.item;ignoreUnknownSignals:true
                    function onBrowse(){if(win.hasLibrary){win.openPage(0);win.withLibrary(page=>page.switchPage(1))}else desk.action("manual",0)}
                    function onDismiss(){win.openPage(win.libraryOpen&&win.hasLibrary?0:4);win.roomOpen=false}
                }
            }
            Page {id:voiceView;page:3;source:desk.modulePage("voice");onLoaded:if(item.hasOwnProperty("shell"))item.shell=win}
            Item {
                id:addonHost;anchors.fill:parent;visible:win.mode>=5||pages.gone>=5&&pages.moving;enabled:win.mode>=5&&!win.settingsShown
                Component.onCompleted:if(win.legacyPlugin)win.createAddonSlot(5,win.legacyPlugin)
                readonly property var themeTokens:win.paletteTokens
            }
            // Covers the current page while open; any rail entry returns to a page.
            B.Preferences {
                id:optionsPage;shell:win;z:2
                anchors.fill:parent;visible:pages.shows(-1);enabled:win.settingsShown
                opacity:pages.shareOf(-1);transform:Translate {y:pages.shiftOf(-1)}
                onDone:win.closePreferences()
            }
        }
        B.Home {
            id:homeView;objectName:"homeView";shell:win;fullViewport:pages.parent.height-pages.y
            x:pages.pressing?win.navSize-pages.x:0
            width:pages.pressing?win.width-win.navSize:parent.width;height:parent.height
            visible:pages.shows(4)&&(!win.compact||win.viewChanging)||!win.compact&&cardsHere;enabled:win.homeActive||cardsHere&&!pages.moving
            opacity:pages.shareOf(4);transform:Translate {y:pages.shiftOf(4)}
            onFlyingChanged:if(!flying&&win.homeActive)side.turnTo(0,true)
        }
    }
    // While the room plays but its page is not shown, a bar under the page
    // keeps the film in reach: the same information as the mini floating window.
    Rectangle {
        id:syncBar;objectName:"syncBar"
        readonly property bool shown:!win.compact&&!win.theaterOnly&&win.room.online&&!side.cardsVisible&&(win.settingsShown||win.mode!==2&&(win.mode!==4||!homeView.controlsVisible))
        readonly property var time:screening.timeline
        readonly property var hall:screeningView.item
        function stamp(v){return hall&&typeof hall.stamp==="function"?hall.stamp(v):""}
        visible:shown
        x:pages.x+16;y:pages.y+pages.height+4
        width:Math.min(620,pages.width-32);height:56;radius:14
        color:B.Theme.sheet;border.color:B.Theme.line
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:8;anchors.rightMargin:8;spacing:10
            B.Btn {
                objectName:"syncBarPlay";symbol:syncBar.time.playing?"pause":"play";size:17
                implicitWidth:40;implicitHeight:40;rounding:20;kind:"primary"
                enabled:!!syncBar.time.ready&&win.room.canControl
                tip:syncBar.time.playing?"暂停":"播放";onClicked:screening.toggle()
            }
            B.Icon {
                Layout.preferredWidth:18;Layout.preferredHeight:18;size:18
                name:webPlayer.selected?"browser":"film";tint:B.Theme.dim
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.minimumWidth:0;spacing:1
                B.Txt {
                    Layout.fillWidth:true;font.pixelSize:B.Theme.textBody;font.weight:Font.DemiBold;elide:Text.ElideRight
                    text:webPlayer.selected?webPlayer.status:win.room.local||(win.room.film?win.room.film+"  "+(win.room.ep||""):"选择本机片源")
                }
                B.Txt {
                    Layout.fillWidth:true;font.pixelSize:B.Theme.textCaption;color:B.Theme.dim;elide:Text.ElideRight
                    text:(syncBar.time.ready?syncBar.stamp(syncBar.time.position)+" / "+syncBar.stamp(syncBar.time.duration)+"  ·  ":"")
                        +(webPlayer.selected?"浏览器":Qt.platform.os==="osx"?"本地播放":desk.embedding?.shown?"PotPlayer 已嵌入":"PotPlayer")
                        +"  ·  "+(!syncBar.time.ready?"等待片源":win.room.waiting?"等待缓冲":syncBar.time.playing?"正在播放":"已暂停")
                }
            }
            B.Btn {objectName:"syncBarOpen";text:"回到同步观影";kind:"normal";onClicked:win.openPage(2)}
        }
    }
    // Problems float over the top of the page, most serious first, each with
    // the one action that helps. Nothing shows while all is well.
    Rectangle {
        id:alertBar;objectName:"alertBar"
        // Polled facts the bindings cannot observe: microphones and PotPlayer windows.
        property bool micOk:true
        property int players:-1
        property bool sawPlayer:false
        property string lastSource:""
        // An issue the user closed stays hidden until it changes or clears.
        property string dismissed:""
        readonly property string issueKey:issue?issue.text:""
        onIssueKeyChanged:if(issueKey!==dismissed)dismissed=""
        // Set when the lead passes to me because the previous one left.
        property string handover:""
        property string lastLeader:""
        Timer {
            interval:3000;repeat:true;triggeredOnStart:true
            running:win.visible&&(win.talk.online||win.room.online)
            onTriggered:{
                if(win.talk.online)alertBar.micOk=voice.hasInput()
                if(win.room.online&&Qt.platform.os==="windows"&&!webPlayer.selected){
                    // A new source starts over: only a player seen for this source can be "closed".
                    const source=[win.room.film,win.room.ep,win.room.local].join("|")
                    if(source!==alertBar.lastSource){alertBar.lastSource=source;alertBar.sawPlayer=false}
                    alertBar.players=desk.playerWindows()
                    if(alertBar.players>0)alertBar.sawPlayer=true
                }else{alertBar.players=-1;alertBar.sawPlayer=false}
            }
        }
        Connections {
            target:screening
            function onChanged(){
                const r=win.room,now=r.leader||""
                if(!r.online){
                    alertBar.lastLeader="";alertBar.handover="";alertBar.leaderNames={}
                    alertBar.sawPlayer=false;alertBar.players=-1;handoverReset.stop()
                    return
                }
                if(now===alertBar.lastLeader)return
                const before=alertBar.lastLeader;alertBar.lastLeader=now
                const gone=before&&!(r.members||[]).some(m=>m.uid===before)
                if(gone&&now===r.me){
                    alertBar.handover=(alertBar.leaderNames[before]||"主控")+" 离开了影厅，主控交给了你";handoverReset.restart()
                }
            }
        }
        // Names of members seen this session, so a departed leader can still be named.
        property var leaderNames:({})
        Connections {
            target:screening
            function onChanged(){
                let names=alertBar.leaderNames
                for(const m of win.room.members||[])if(m.uid&&m.name)names[m.uid]=m.name
                alertBar.leaderNames=names
            }
        }
        Timer {id:handoverReset;interval:8000;onTriggered:alertBar.handover=""}
        readonly property var issue:
            win.talk.exhausted&&!win.talk.online?{tone:"bad",icon:"voice",text:win.compact?"语音已断开":win.talk.notice,action:"重新连接",run:()=>voice.retryNow()}:
            win.talk.retrying&&!win.talk.online?{tone:"bad",icon:"voice",text:"语音连接断开，正在重连",action:"立即重连",run:()=>voice.retryNow()}:
            win.room.retrying&&!win.room.online?{tone:win.movieSession?"bad":"",icon:"network",text:win.movieSession?"和影厅的连接断开，正在重连":"正在联系影厅 · 第 "+(win.room.attempt||1)+" 次尝试，共 "+(win.room.attemptLimit||4)+" 次",action:"",run:null}:
            win.room.online&&(webPlayer.selected||webPlayer.interrupted)&&!webPlayer.linked?{tone:"bad",icon:"browser",text:"浏览器扩展未连接",action:"扩展设置",run:()=>win.preferences(13)}:
            win.room.online&&!webPlayer.selected&&sawPlayer&&players===0?{tone:"bad",icon:"play",text:"PotPlayer 已关闭",action:win.hasLibrary?"打开影视库":"选择片源",run:()=>win.hasLibrary?win.openPage(0):desk.action("manual")}:
            win.room.online&&win.room.correctionDelayed?{tone:"warn",icon:"clock",text:"进度暂未对齐，将自动重试",action:"重新同步",run:()=>screening.resync(false)}:
            win.talk.online&&!micOk?{tone:"warn",icon:"mic",text:"找不到麦克风，别人听不到你",action:"选择麦克风",run:()=>win.preferences(3)}:
            handover?{tone:"info",icon:"info",text:handover,action:"",run:null}:null
        readonly property color ink:!issue?B.Theme.ink:issue.tone==="bad"?(B.Theme.day?"#b5323e":"#ff9386"):issue.tone==="warn"?(B.Theme.day?"#9a5410":"#f2b56b"):(B.Theme.day?"#1f6fd1":"#7db9ff")
        visible:!!issue&&(!win.compact||issue.tone==="bad")&&issueKey!==dismissed
        readonly property real span:win.compact?win.width:pages.width
        z:12;x:(win.compact?0:pages.x)+(span-width)/2;y:pages.y+8
        width:Math.max(0,Math.min(span-(win.compact?12:24),alertRow.implicitWidth+22));height:40;radius:12
        color:!issue?"transparent":issue.tone==="bad"?(B.Theme.day?"#fbe5e3":"#3a1f22"):issue.tone==="warn"?(B.Theme.day?"#fdf0e1":"#3a2c1c"):(B.Theme.day?"#e3eefc":"#1c2a40")
        border.color:Qt.rgba(ink.r,ink.g,ink.b,.35)
        RowLayout {
            id:alertRow;anchors.verticalCenter:parent.verticalCenter;x:win.compact?8:14;spacing:win.compact?5:10
            B.Icon {visible:!win.compact;name:alertBar.issue?.icon||"info";size:16;tint:alertBar.ink}
            B.Txt {text:alertBar.issue?.text||"";color:alertBar.ink;font.pixelSize:B.Theme.textSmall;elide:Text.ElideRight
                Layout.maximumWidth:Math.max(0,alertBar.span-(win.compact?162:236))}
            B.Btn {visible:!!alertBar.issue?.action;text:alertBar.issue?.action||"";kind:"normal";implicitHeight:28;pixels:B.Theme.textSmall
                onClicked:alertBar.issue.run()}
            B.Btn {objectName:"alertClose";symbol:"close";size:14;implicitWidth:28;implicitHeight:28;ink:alertBar.ink;tip:"关闭"
                onClicked:{if(alertBar.issue?.tone==="info")alertBar.handover="";else alertBar.dismissed=alertBar.issueKey}}
        }
    }
    B.Later {id:connectionWindow;owner:win;B.RoomConnect {shell:win}}
    B.Later {id:scheduleWindow;owner:win;B.Schedule {shell:win}}
    B.ResizeFrame {}
    B.PreferencesWindow {id:options;shell:win}
    Window {
        id:mini;transientParent:null;visible:win.floating&&!win.closingConfirmed&&(win.talk.online||win.room.online)
        flags:Qt.FramelessWindowHint|Qt.Tool|Qt.WindowStaysOnTopHint
        width:miniControls.width+18;height:44;color:B.Theme.side;title:"M&C"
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
