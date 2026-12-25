import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id:root
    required property var shell
    required property bool firstUse
    property string salutation:""
    property bool hiddenByUser:desk.setting("homeSetupHidden")
    property bool simple:desk.setting("simpleHome")
    Connections {target:desk;function onUpdated(){root.simple=desk.setting("simpleHome");root.hiddenByUser=desk.setting("homeSetupHidden")}}
    // Only the two session cards move. Module slots, their providers and
    // homepage preferences remain owned by the home scroll view.
    readonly property Item slot:shell.channelDock || null
    // The home page as a whole slides away: the cards stay on it until it is gone.
    readonly property bool leaving:!!shell.homeSliding
    function tuckCards(){
        if(!docked||deck.t!==1||fusing)return null
        return {merged:merged,inset:deck.sideX,voice:showVoice&&!merged?v:null,room:showRoom?m:null,
            line:online&&showVoice&&!simple&&voiceTrace.shows>0&&(merged?fj:fv)<.5?voiceTrace:null}
    }
    readonly property bool inColumn:!!slot&&!shell.homeActive&&!leaving&&(!shell.compact||!!shell.cardsInMini)
    readonly property bool cardMotion:!simple&&!Theme.still&&deck.visible&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    readonly property bool travels:!!root.slot&&root.shell.initialized&&!root.simple&&!Theme.still&&
                !root.shell.compact&&!root.shell.viewChanging&&!root.shell.theaterOnly&&!root.shell.channelsFolded
    // From the home page (0) to a page (1): the home page is pressed together into the
    // side bar. These three change together, so that nothing sees half a change.
    property bool docked:false
    property bool flying:false
    property real docking:0
    property bool begun:false
    NumberAnimation {
        id:dockMove;target:root;property:"docking";duration:500
        easing.type:Easing.BezierSpline;easing.bezierCurve:[.45,0,.12,1,1,1]
        onFinished:root.flying=false
    }
    function dock(){
        const goal=inColumn?1:0
        dockMove.stop()
        if(!begun||!travels){flying=false;docked=inColumn;docking=goal;return}
        docking=1-goal
        flying=true
        docked=inColumn
        dockMove.to=goal;dockMove.start()
    }
    onInColumnChanged:dock()
    // Another way begins: the one under way arrives at once.
    function land(){if(flying){dockMove.stop();docking=docked?1:0;flying=false}}
    onTravelsChanged:if(!travels)land()
    readonly property bool cardsHere:deck.home
    component Carry:QtObject {
        id:carry
        required property real value      // the animated number
        required property real goal       // where it is heading
        required property int span        // its duration
        property real from:goal
        property real to:goal
        property real speed:0             // per millisecond, at the turn
        property real shift:0             // what an earlier turn still owed
        property real u:1
        property real pace:NaN            // for a movement that is not eased
        function rest(at){fade.stop();shift=0;speed=0;from=at;to=at;goal=at;fade.stop();shift=0;speed=0;u=1}
        readonly property real extra:(shift*(1+2*u)+speed*120*u)*(1-u)*(1-u)
        property NumberAnimation fade:NumberAnimation {target:carry;property:"u";from:0;to:1;duration:120}
        onGoalChanged:{
            const way=to-from,p=way?Math.max(0,Math.min(1,(value-from)/way)):1
            const s=p<.5?Math.cbrt(p/4):1-Math.cbrt((1-p)/4)
            const base=!isNaN(pace)?pace:p>0&&p<1?way/span*12*(s<.5?s*s:(1-s)*(1-s)):0
            const left=extra,more=-shift*6*u*(1-u)/120+speed*(1-u)*(1-3*u)
            fade.stop()
            shift=left;speed=base+more;u=shift||speed?0:1
            from=value;to=goal
            if(u===0)fade.start()
        }
    }
    readonly property bool motion:!simple&&!Theme.still&&visible&&!shell.settingsShown&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    property real viewportTop:0
    property real viewportBottom:height
    readonly property bool waveActive:voiceTrace.live
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    property var time:screening.timeline
    readonly property var recent:voice.profiles.find(p=>p.recent)||voice.profiles[0]||({})
    readonly property bool online:talk.online
    readonly property bool showVoice:shell.hasVoice&&(docked||shell.homeShows("voice"))
    readonly property bool showRoom:shell.hasSync&&(docked||shell.homeShows("sync"))
    // Voice and room belong to the same channel: the two cards can be one. They
    // are when the user chose so. Leaving the channel parts them, coming back
    // brings the choice back.
    readonly property bool mergeable:!!(showVoice&&showRoom&&online&&room.online&&room.mumble&&talk.channel>=0&&talk.channel===room.mumbleChannel&&!talk.guard)
    readonly property bool merged:mergeable&&joinCards
    property var library:shell.hasLibrary?desk.workspace:null
    readonly property var catalog:library?.homeRows??library?.movies??[]
    // Room statistics change frequently without changing the playing title.
    readonly property string mediaKey:room.online?(room.mediaPath||""):""
    readonly property var now:mediaKey?catalog.find(r=>r.path===mediaKey||r.url===mediaKey||r.parts?.some(p=>p.url===mediaKey)):null
    // The banner of the film that is on, for the ground of the window. Only a picture that
    // lies on this computer.
    readonly property string groundArt:{
        const key=desk.chosenFilm||""
        if(!key||!catalog.length)return ""
        const row=key===mediaKey?now:catalog.find(r=>r.path===key||r.parts?.some(p=>p.url===key))
        const a=row?library.artwork[row.groupId]||row:null,url=String(a?.banner||a?.thumb||"")
        return url.startsWith("file:")?url:""
    }
    readonly property var art:now?(library.artwork[now.groupId]||now):({})
    readonly property var modules:shell.homeEntries.filter(e=>e.card&&shell.homeShows(e.key))
    readonly property var cells:modules.concat(shell.homeShows("quick")?[{key:"quick",page:-1}]:[])
    readonly property int count:cells.length
    readonly property bool stacked:width<620
    readonly property int columns:Math.max(1,Math.min(3,count,Math.floor(width/267)))
    readonly property int lowerRows:Math.ceil(count/columns)
    readonly property int gap:14
    readonly property int rowH:simple?210:stacked?274:306
    readonly property int lowerH:simple?202:232
    readonly property real total:Math.max(1,width-gap*(columns-1))
    readonly property real splitWidth:width-gap
    property var saved:desk.preferenceText("layout/homeWidths").split(",").map(Number)
    // As wide as each other, until somebody drags. The share that was the first one before
    // was stored along with the widths of the lower row, nobody had chosen it.
    readonly property real evenly:.5
    property real topSize:saved[0]&&Math.abs(saved[0]-.436)>1e-6?saved[0]:evenly
    property real first:saved[1]||(columns===2?.55:.34)
    property real last:saved[2]||.32
    property real minVoice:Math.min(335,splitWidth*.427)
    property real minRoom:Math.min(406,splitWidth*.55)
    property real leftSize:Math.max(minVoice,Math.min(splitWidth-minRoom,splitWidth*topSize))
    property real lo:Math.max(250,Math.min(total-500,total*first))
    property real hi:Math.max(250,Math.min(total-lo-250,total*last))
    // ---- from two cards to one and back. `seam` runs evenly, everything on the
    // way is drawn from it and can turn round at any moment.
    property real blendBase:0
    readonly property real seam:Math.max(0,Math.min(1,blendBase+blendCarry.extra))
    readonly property bool fusing:seam>0&&seam<1
    // What travels: the poster, the title, the name of the channel, the wave.
    readonly property real blend:easeBoth(Math.max(0,Math.min(1,(seam-.1)/.84)))
    // The rest fades. The arrangements change over at one half, out of sight.
    readonly property real shade:seam<.5?1-ramp(.04,.42,seam):ramp(.56,1,seam)
    // Between the two pages the cards keep their own frames.
    readonly property bool melting:fusing&&!deck.flying&&!simple
    Carry {id:blendCarry;goal:0;value:root.blendBase;span:640}
    // A busy scene can deliver frames late. Keep the original path on elapsed time.
    FrameAnimation {
        id:fuseMove
        property real from:0
        property real to:0
        property int duration:640
        onTriggered:{
            const t=fuseMove.elapsedTime*1000/fuseMove.duration
            root.blendBase=t>=1?fuseMove.to:fuseMove.from+(fuseMove.to-fuseMove.from)*t
            if(t>=1)stop()
        }
    }
    function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
    function fuse(){
        if(!awake)return
        const goal=merged?1:0,way=Math.abs(goal-blendBase)
        const pace=fuseMove.running?(fuseMove.to-fuseMove.from)/fuseMove.duration:0
        fuseMove.stop()
        if(!cardMotion||switching||!showVoice||!showRoom||deck.side&&foldJoint||!way){
            blendBase=goal;blendCarry.rest(goal);return
        }
        fuseMove.from=blendBase;fuseMove.to=goal
        fuseMove.duration=Math.round(Math.max(.35,way)*(goal?640:540))
        blendCarry.pace=pace?pace-(goal-blendBase)/fuseMove.duration:0
        blendCarry.goal=goal
        fuseMove.reset()
        fuseMove.start()
    }
    onMergedChanged:fuse()
    onCardMotionChanged:if(!cardMotion&&(fusing||fuseMove.running))fuse()
    readonly property real topH:!showVoice&&!showRoom?0:rowH+(stacked&&showVoice&&showRoom?(rowH+gap)*(1-blend):0)
    readonly property real secondY:topH+(topH>0&&count?gap:0)
    implicitHeight:secondY+lowerRows*lowerH+Math.max(0,lowerRows-1)*gap
    // ---- folded cards of the column, 64 high
    readonly property bool foldable:docked
    property bool foldVoice:false
    property bool foldRoom:false
    property bool foldJoint:false
    property bool joinCards:false     // the user's choice: one card
    property bool talkOffVoice:false  // the chat put away by the user
    property bool talkOffRoom:false
    property bool talkOffJoint:false
    property bool jointVoice:false    // the merged card writes to the voice channel
    // The full window and the mini mode remember their cards apart. All names
    // point away from the default, a key never saved reads as false.
    readonly property var habitKeys:["FoldVoice","FoldRoom","FoldJoint","Joined","TalkOffVoice","TalkOffRoom","TalkOffJoint","JointVoice"]
    readonly property string habit:shell.compact?"miniCard":"card"
    property bool switching:false
    property bool awake:false
    function readHabits(){
        foldVoice=desk.setting(habit+"FoldVoice");foldRoom=desk.setting(habit+"FoldRoom")
        foldJoint=desk.setting(habit+"FoldJoint");joinCards=desk.setting(habit+"Joined")
        talkOffVoice=desk.setting(habit+"TalkOffVoice");talkOffRoom=desk.setting(habit+"TalkOffRoom")
        talkOffJoint=desk.setting(habit+"TalkOffJoint");jointVoice=desk.setting(habit+"JointVoice")
        part=savedPart(habit)
    }
    // How the two cards of the column share its height: the part of the voice card.
    property real part:.5
    Behavior on part {enabled:root.cardMotion&&!root.switching&&!seamGrip.pressed;NumberAnimation {duration:205;easing.type:Easing.OutCubic}}
    function savedPart(set){return (Number(desk.preferenceText("cards/"+set+"Part"))||500)/1000}
    function setPart(share,keep){part=share;if(keep)desk.uiValue("cards/"+habit+"Part",Math.round(share*1000))}
    function loadHabits(){
        if(shell.compact&&!desk.setting("miniCardsReady")){
            for(const key of habitKeys)desk.preference("miniCard"+key,desk.setting("card"+key))
            desk.uiValue("cards/miniCardPart",Math.round(savedPart("card")*1000))
            desk.preference("miniCardsReady",true)
        }
        // The window has its own transition. The cards are simply there.
        switching=true
        readHabits()
        if(fusing||fuseMove.running)fuse()
        switching=false
    }
    onHabitChanged:if(awake)loadHabits()
    Component.onCompleted:{begun=true;loadHabits();awake=true;switching=true;measureV();measureR();measureJ();fuse();switching=false}
    // For the layout reset and its undo: both sets, as saved.
    function habits(){
        const all={miniCardsReady:desk.setting("miniCardsReady")}
        for(const key of habitKeys)for(const set of ["card","miniCard"])all[set+key]=desk.setting(set+key)
        for(const set of ["card","miniCard"])all[set+"Part"]=savedPart(set)
        return all
    }
    function restoreHabits(all){
        for(const key of habitKeys)for(const set of ["card","miniCard"])desk.preference(set+key,!!all[set+key])
        for(const set of ["card","miniCard"])desk.uiValue("cards/"+set+"Part",Math.round((all[set+"Part"]||.5)*1000))
        desk.preference("miniCardsReady",!!all.miniCardsReady)
        readHabits()
    }
    function foldCard(which,shut){
        if(which==="Voice")foldVoice=shut
        else if(which==="Room")foldRoom=shut
        else foldJoint=shut
        desk.preference(habit+"Fold"+which,shut)
    }
    // A double click on the first line of an open card folds it. The clicks of one
    // hurried gesture do not undo each other.
    property double openedAt:0
    property double tuckedAt:0
    function occupied(item,x,y){
        for(const child of item.children){
            if(!child.visible||child.opacity<.05)continue
            const at=item.mapToItem(child,x,y),inside=child.contains(at)
            if(child.clip&&!inside)continue
            if(inside&&(child instanceof Portrait||child instanceof CardChat||child instanceof MessageNote&&child.on||child instanceof AbstractButton||
                child instanceof TextInput||child instanceof TextEdit||child.objectName==="crewName"))return true
            if(occupied(child,at.x,at.y))return true
        }
        return false
    }
    component FoldTap:TapHandler {
        required property string which
        property bool ready:true
        enabled:deck.side&&root.foldable&&ready&&!deck.flying&&!root.fusing
        acceptedButtons:Qt.LeftButton
        onDoubleTapped:point=>{
            const x=point.position.x,y=point.position.y
            if(y>46||Date.now()-root.openedAt<600||root.occupied(parent,x,y))return
            root.tuckedAt=Date.now()
            root.foldCard(which,true)
        }
    }
    // A folded card that shows a message opens with that conversation.
    function unfold(which){
        if(Date.now()-tuckedAt<400)return
        openedAt=Date.now()
        const said=barWords[which.toLowerCase()]
        if(shell.compact&&said&&news?.of(said.key).count)shell.openTalk(said.key,said.peer??-1)
        else foldCard(which,false)
    }
    function joinOrPart(){
        if(!mergeable)return
        joinCards=!joinCards
        desk.preference(habit+"Joined",joinCards)
    }
    property real fv:foldVoice?1:0
    property real fr:foldRoom?1:0
    property real fj:foldJoint?1:0
    Behavior on fv {enabled:root.cardMotion&&!root.switching;NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Behavior on fr {enabled:root.cardMotion&&!root.switching;NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Behavior on fj {enabled:root.cardMotion&&!root.switching;NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    readonly property real deckEnd:deck.height
    readonly property real partShare:Math.min(showVoice?fv:1,showRoom?fr:1)
    readonly property real foldShare:partShare+(fj-partShare)*blend
    readonly property bool allFolded:merged?foldJoint:(!showVoice||foldVoice)&&(!showRoom||foldRoom)
    // ---- three heights. A card is measured unfolded, and the step back lies lower
    // than the step up, so that it does not flicker between two forms.
    // The chat stays as long as an input method is at work in it: what is not
    // committed yet would be lost with the field.
    function tier(h,was,held,composing){return h>=(was===2?composing?330:held?470:550:590)?2:h>=(was>0?425:440)?1:0}
    property int levelV:0
    property int levelR:0
    property int levelJ:0
    readonly property real tallV:deck.voiceRest
    readonly property real tallR:deck.roomRest
    readonly property real tallJ:deck.full
    function measureV(){levelV=tier(tallV,levelV,voiceTalk.typing,voiceTalk.composing)}
    function measureR(){levelR=tier(tallR,levelR,hallTalk.typing,hallTalk.composing)}
    function measureJ(){levelJ=tier(tallJ,levelJ,hallTalk.typing,hallTalk.composing)}
    onTallVChanged:measureV()
    onTallRChanged:measureR()
    onTallJChanged:measureJ()
    // ---- the chat of the cards. There is one in the window: what the page shows
    // is left out, and of two cards that could show one the last opened has it.
    readonly property bool column:docked&&!simple
    readonly property string pageChat:shell.pageChat||""
    property string lastTalk:"Voice"
    // Beside the member cards of the voice page the voice card is the chat anyway.
    readonly property bool sheetTalk:shell.mode===3&&!shell.compact&&online&&showVoice&&!foldVoice&&shell.voiceShowsMembers!==false
    readonly property bool freeTalk:column&&pageChat===""&&!sheetTalk
    readonly property bool canTalkV:freeTalk&&online&&!talk.guard&&levelV===2&&!foldVoice
    // The chat waits until the stub is torn off.
    readonly property bool canTalkR:freeTalk&&!!room.online&&foyer.stage>=1&&levelR===2&&!foldRoom
    readonly property bool canTalkJ:column&&merged&&levelJ>0&&!foldJoint&&pageChat!=="room"
    readonly property bool chatV:canTalkV&&!talkOffVoice&&!(canTalkR&&lastTalk==="Room")
    readonly property bool chatR:canTalkR&&!talkOffRoom&&!(canTalkV&&lastTalk==="Voice")
    readonly property bool chatJ:canTalkJ&&!talkOffJoint
    readonly property bool aimVoice:jointVoice&&pageChat!=="voice"
    function turnTalk(which){
        const open=which==="Voice"?!chatV:which==="Room"?!chatR:!chatJ
        if(which==="Voice")talkOffVoice=!open
        else if(which==="Room")talkOffRoom=!open
        else talkOffJoint=!open
        if(open&&which!=="Joint")lastTalk=which
        desk.preference(habit+"TalkOff"+which,!open)
    }
    function turnAim(){jointVoice=!jointVoice;desk.preference(habit+"JointVoice",jointVoice)}
    // The key opens the chat of the card. While it carries a number it leads to what is
    // new, and that opens like the popups do.
    function talkKey(which,open){
        if(!open&&!shell.compact&&news){
            const last=news.newest(which==="Voice"?["voice","private"]:which==="Room"?["room"]:["room","voice","private"])
            if(last){shell.openTalk(last.key,last.peer??-1);return}
        }
        turnTalk(which)
    }
    // A private chat in the one card. It ends with the cross or when they leave.
    property bool jointPrivate:false
    readonly property bool jointWhispers:jointPrivate&&online&&(talk.peer??-1)>=0
    readonly property string whisperName:online&&(talk.peer??-1)>=0?talk.all?.find(p=>p.id===talk.peer)?.name||"":""
    function leaveWhisper(){jointPrivate=false;voice.privateChat(-1)}
    // The small window answers where the message stands: the other card folds, this
    // one opens with its chat, and the cursor is in the field.
    function replyHere(key,peer){
        const spoken=key!=="room"
        if(key==="private")voice.privateChat(peer)
        else if(spoken)voice.privateChat(-1)
        const which=merged?"Joint":spoken?"Voice":"Room"
        if(merged){
            jointPrivate=key==="private"
            if(jointVoice!==spoken)turnAim()
            talkOffJoint=false
        }else {
            if(foldable&&showVoice&&showRoom)foldCard(spoken?"Room":"Voice",true)
            lastTalk=which
            if(spoken)talkOffVoice=false;else talkOffRoom=false
        }
        desk.preference(habit+"TalkOff"+which,false)
        foldCard(which,false)
        barWords={}
        typeSoon.tries=0;typeSoon.restart()
    }
    // A field of the cards is in sight: it turns to the conversation. Of two cards the
    // one the conversation belongs to takes the chat over, if it is tall enough.
    function showTalk(key,peer,typing){
        if(!column||!deck.visible)return false
        const spoken=key!=="room"
        if(merged){
            if(!chatJ||spoken&&pageChat==="voice")return false
            if(aimVoice!==spoken)turnAim()
            jointPrivate=key==="private"
        }else if(sheetTalk?!spoken:spoken?!chatV&&!(chatR&&canTalkV):!chatR&&!(chatV&&canTalkR))return false
        else if(!sheetTalk){
            const which=spoken?"Voice":"Room"
            lastTalk=which
            if(spoken)talkOffVoice=false;else talkOffRoom=false
            desk.preference(habit+"TalkOff"+which,false)
        }
        voice.openBeside(-1)
        if(spoken)voice.privateChat(peer)
        if(typing){typeSoon.tries=0;typeSoon.restart()}
        return true
    }
    // The field is there once the card is open.
    Timer {
        id:typeSoon;interval:60;repeat:true
        property int tries:0
        onTriggered:{
            const sheet=!root.merged&&root.sheetTalk
            const box=sheet?sheetBox.item:root.merged?root.aimVoice?channelBox.item:hallBox.item:root.lastTalk==="Voice"?voiceTalkBox.item:hallBox.item
            if(box&&(sheet||(root.merged?root.chatJ:root.lastTalk==="Voice"?root.chatV:root.chatR))){box.type();stop()}
            else if(++tries>25)stop()
        }
    }
    // ---- a message in a conversation that is not in sight. The home page keeps it on
    // the card. In the column it slides over the head of its card, a folded card says
    // it in its second line.
    readonly property var news:shell.news??null
    readonly property bool notes:!!news&&!simple
    // A chat beside the film says itself what is new in private.
    readonly property bool hallSays:pageChat==="room"
    property var barWords:({})
    function barNote(key){
        const one=barWords[key]
        return one&&news?.of(one.key).count?one.who+"："+one.text:""
    }
    Timer {id:barStay;interval:6000;onTriggered:root.barWords=({})}
    Connections {
        target:root.news
        function onArrived(key){
            if(!root.notes||!root.docked||!deck.visible)return
            const spoken=key!=="room"
            if(key==="private"&&root.hallSays)return
            if(root.merged?root.foldJoint:spoken?root.foldVoice:root.foldRoom){
                const next=Object.assign({},root.barWords)
                next[root.merged?"joint":spoken?"voice":"room"]=root.news.of(key).last
                root.barWords=next;barStay.restart()
            }else if(root.merged||!spoken)filmNote.start()
            else voiceNote.start()
        }
    }
    readonly property bool talkSeen:deck.visible&&!settingsCover
    readonly property bool settingsCover:!!shell.settingsShown&&!shell.compact&&!docked
    readonly property bool showsRoomChat:talkSeen&&(merged?chatJ&&!aimVoice:chatR)
    readonly property bool showsChannelChat:talkSeen&&merged&&chatJ&&aimVoice&&!jointWhispers
    readonly property bool showsVoiceChat:talkSeen&&(merged?chatJ&&aimVoice&&jointWhispers:chatV)
    component Unroll:NumberAnimation {property bool opening;duration:opening?280:180;easing.type:Easing.InOutCubic}
    readonly property bool unrolls:cardMotion&&!switching&&deck.t===1
    property real tv:chatV?1:0
    property real tr:chatR?1:0
    property real tj:chatJ?1:0
    // The room card in the middle form: poster or ticket in the middle, names below.
    property real lr:column&&levelR>0&&!chatR?1:0
    property real lj:column&&levelJ===2&&!chatJ&&!listed?1:0
    Behavior on tv {id:tvMove;enabled:root.unrolls;Unroll {opening:tvMove.targetValue===1}}
    Behavior on tr {id:trMove;enabled:root.unrolls;Unroll {opening:trMove.targetValue===1}}
    Behavior on tj {id:tjMove;enabled:root.unrolls;Unroll {opening:tjMove.targetValue===1}}
    Behavior on lr {id:lrMove;enabled:root.unrolls;Unroll {opening:lrMove.targetValue===0}}
    Behavior on lj {id:ljMove;enabled:root.unrolls;Unroll {opening:ljMove.targetValue===0}}
    // ---- the page beside the cards has the form or the list of servers in sight. The
    // cards leave out those keys. Who joined from there keeps the ticket without a stub.
    readonly property bool formSeen:docked&&!!shell.pageOffersRoom
    readonly property bool listSeen:docked&&!!shell.pageOffersVoice
    property bool formHere:false
    function seeForm(){if(!room.online)formHere=formSeen}
    onFormSeenChanged:seeForm()
    readonly property bool inside:!!room.online
    onInsideChanged:seeForm()
    property real roomKeysOwn:formHere?0:1
    property real voiceKeysOwn:listSeen||docked&&online&&shell.mode===3?0:1
    Behavior on roomKeysOwn {enabled:root.cardMotion&&deck.t===1;NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Behavior on voiceKeysOwn {enabled:root.cardMotion&&deck.t===1;NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    readonly property color amber:Theme.day?"#8a5200":"#ffc066"
    // How somebody is doing, for the lists of names.
    function standing(p){
        const uid=p.roomUid??p.uid
        if(uid===room.leader)return {text:"主控",ink:Theme.dim}
        if(!time.ready)return null
        const late=lagging.find(q=>q.key===String(uid))
        if(late)return {text:late.text,ink:root.amber}
        if(room.waiting||room.calibrating)return {text:"校准中",ink:Theme.dim}
        return {text:"已对齐",ink:Theme.green}
    }
    // ---- beside its own page a card shows what the page does not show. It
    // takes that form once every flight, fusion and connection has ended.
    readonly property bool resting:docked&&!shell.compact&&!shell.settingsShown&&!simple&&deck.t===1
    readonly property bool settled:resting&&!fusing
    readonly property bool besideVoice:settled&&shell.mode===3&&shell.voiceShowsMembers!==false&&online&&!talk.guard&&voiceTrace.elapsed>=1.21
    readonly property bool besideRoom:resting&&(!fusing||mateR===1)&&shell.mode===2&&room.online&&m.showing&&foyer.settled
    // The poster in the middle and the name below it: every open watch card of the column.
    // Only beside its own page it goes without the play key, the time and the bar.
    readonly property bool sheeted:resting&&(!fusing||mateS===1)&&room.online&&m.showing&&foyer.settled&&!chatR
    property real mateS:sheeted?1:0
    // The watch page lists the members and has its own key to invite: one is enough.
    readonly property bool listed:docked&&shell.mode===2&&!shell.compact&&!shell.settingsShown&&!!room.online&&shell.filmShowsMembers===true
    property real mateV:besideVoice?1:0
    property real mateR:besideRoom?1:0
    component Pairing:NumberAnimation {
        property bool opening
        duration:opening?280:root.docked?180:64
    }
    Behavior on mateS {id:mateSMove;enabled:root.cardMotion;Pairing {opening:mateSMove.targetValue===1}}
    Behavior on mateV {id:mateVMove;enabled:root.cardMotion;Pairing {opening:mateVMove.targetValue===1}}
    Behavior on mateR {id:mateRMove;enabled:root.cardMotion;Pairing {opening:mateRMove.targetValue===1}}
    // A card with the microphone and the headphones on it can be seen: the rail and
    // the foot of the mini mode need not have them too.
    readonly property bool holdsSound:online&&!talk.guard&&(docked||viewportTop<deck.pageH-70)&&
        (merged?docked&&foldJoint||roomExit.audio:showVoice)
    function easeBoth(u){return u<.5?4*u*u*u:1-Math.pow(2-2*u,3)/2}
    // Who is not in step with the host, the worst first. A value that only
    // brushes the limit changes nothing: it has to stay for a moment.
    readonly property var laggingNow:{
        if(!room.online||!time.ready||room.waiting||room.calibrating)return []
        const limit=room.health?.thresholdMs||300
        return (room.members||[]).filter(p=>p.uid!==room.leader&&(p.ready===false||p.ready===undefined&&!Number.isFinite(p.skewMs)||Math.abs(p.skewMs||0)>limit))
            .sort((a,b)=>Math.abs(b.skewMs||0)-Math.abs(a.skewMs||0))
            .map(p=>({key:String(p.uid),name:p.name,text:Number.isFinite(p.skewMs)?(p.skewMs>0?"领先 ":"落后 ")+Math.abs(p.skewMs)+" ms":"没准备好"}))
    }
    property var lagging:[]
    readonly property string laggingWho:laggingNow.map(p=>p.key).join()
    onLaggingNowChanged:if(laggingWho===lagging.map(p=>p.key).join())lagging=laggingNow
    onLaggingWhoChanged:lagDelay.restart()
    Timer {id:lagDelay;interval:700;onTriggered:root.lagging=root.laggingNow}
    readonly property string lastWords:{
        if(!besideVoice)return ""
        const words=voice.messages,last=words[words.length-1]
        return last?(last.name||"")+"："+(last.text||last.body||(last.image?"[图片]":"")):""
    }
    // ---- measures the cards share
    FontMetrics {id:f12;font.pixelSize:12}
    FontMetrics {id:f13;font.pixelSize:13}
    FontMetrics {id:f14;font.pixelSize:14}
    FontMetrics {id:b18;font.pixelSize:18;font.bold:true}
    FontMetrics {id:b20;font.pixelSize:20;font.bold:true}
    FontMetrics {id:b22;font.pixelSize:22;font.bold:true}
    FontMetrics {id:b24;font.pixelSize:24;font.bold:true}
    function titleFace(size){return size===18?b18:size===20?b20:size===22?b22:b24}
    function span(face,text){return Math.ceil(face.advanceWidth(text))}
    function padding(w){return w<245?10:w<360?16:20}
    // Portraits, as many as fit, followed by the head count.
    // Portraits stand apart on a plain card: they carry the badges there.
    readonly property int faceStep:simple?33:23
    function facesWidth(n,label){return (n>0?28+faceStep*(n-1)+8:0)+span(f13,label)}
    function facesThatFit(have,space,label){
        let n=Math.min(8,have)
        while(n>1&&facesWidth(n,label)>space)n--
        return n
    }
    // What a row of buttons looks like in this much room, the best form that
    // fits. Words give way first, then the size, then the space before the exit.
    function pick(space,list){return list.find(q=>q.need<=space)||list[list.length-1]}
    function voiceKeys(space,bare){
        const bye=106
        const row=(text,side,gap,parting,named)=>{
            const button=span(f14,text)+24
            return {text,side,gap,parting,named,button,need:button+8+2*side+gap+parting+(named?bye:38)}
        }
        return pick(space,(bare?[]:[row("切换频道",38,8,25,true),row("切换",38,8,25,true)]).concat([
            row("切换频道",38,8,25),row("切换",38,8,25),row("切换",32,5,15),row("切换",32,5,3)]))
    }
    function roomKeys(space,line,playable,combined,exitText,verb,beside,bare){
        const playW=span(f14,verb)+45,sourceW=span(f14,"换片源")+43
        const named=combined?78:106,plain=38
        const row=o=>{
            const q=Object.assign({play:true,source:false,side:38,gap:8,parting:25,next:8,named:false,audio:combined},o)
            q.playW=playW;q.sourceW=sourceW
            q.need=(playable?(beside?0:(q.play?playW:38)+q.next)+(q.source?sourceW:q.side):0)+8+
                (q.audio?2*q.side+q.gap+q.parting:4)+(q.named?named:plain)
            return q
        }
        const list=(line>=420&&playable&&!beside?[{source:true,named:true}]:[]).concat([{named:true},{named:true,play:false},{},{play:false}],
            combined?[{play:false,side:32,gap:5,parting:15,next:6},{play:false,side:32,gap:5,parting:3,next:3},
                      {audio:false,named:true},{audio:false,play:false}]:[])
        return pick(space,list.filter(o=>!bare||!o.named).map(row))
    }
    // The two ways out look alike: both with words or, where one is too narrow, both without.
    readonly property bool exitWords:{
        if(merged||!online||talk.guard||!room.online||!showVoice||!showRoom)return true
        const play=!!time.ready&&!!room.canControl,line=m.lineWidth
        const choose=play?0:span(f14,line<250?"选片":room.leading?"选片放映":"选择本机片源")+(line>230?47:24)
        return !!root.voiceKeys(v.inner).named&&!!root.roomKeys(line-choose-m.askLow,line,play,false,m.leaveLabel,time.playing?"暂停":"播放",mateR>.5).named
    }
    function restoreWidths(){
        topSize=evenly;first=columns===2?.55:.34;last=.32
        desk.navigation("homeWidths","")
    }
    function persist(){desk.navigation("homeWidths",[topSize,first,last].join(","))}
    function verifyVoice(){picker.need().resumeVerification()}
    function markVoice(){if(typeof shell.homeVoiceStarted!=="undefined")shell.homeVoiceStarted=true}
    function join(){
        if(talk.guard){picker.need().open();return}
        markVoice()
        if(online||!voice.profiles.length&&!talk.syncOnly){picker.need().open();return}
        picker.need().join()
    }
    function chooseVoice(){markVoice();picker.need().open()}
    function leaveAudio(){if(room.mumble)voice.setAudioEnabled(false);else voice.leave()}
    function leaveHall(){desk.roomMenu("leave")}
    readonly property bool saying:voiceNote.on||filmNote.on
    readonly property real controlsBottom:m.y+m.height
    readonly property bool cancelable:m.waitingForResult&&m.pending
    function cancelJoin(){if(cancelable)m.submit()}
    function roomDraft(){return {method:m.chosen,invite:invite.text,nickname:connection.aliasName,
        port:connection.portNumber,address:connection.network}}
    function updateDraft(d){
        if(root.room.online||m.pending)return
        m.chosen=d.method;invite.text=d.invite;connection.aliasName=d.nickname
        if(d.port>0&&d.port<=65535)connection.portNumber=d.port
        connection.network=d.address;m.requestError=""
    }
    function stamp(n){n=Math.max(0,Math.floor(n||0));return [Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(x=>String(x).padStart(2,"0")).join(":")}
    function rowCount(i){return Math.min(columns,count-i+i%columns)}
    function lowerWidth(i){
        const n=rowCount(i), col=i%columns
        if(n<=1)return width
        if(n===2){const w=width-gap,a=Math.max(250,Math.min(w-250,w*first));return col?w-a:a}
        return col===0?lo:col===1?total-lo-hi:hi
    }
    function lowerX(i){return i%columns===0?0:i%columns===1?lowerWidth(i-1)+gap:width-hi}
    component CardContext:TapHandler {
        required property string cardKey
        enabled:!root.docked
        acceptedButtons:Qt.RightButton
        onTapped:point=>{
            const menu=cardActions.need()
            menu.cardKey=cardKey
            menu.combined=cardKey==="sync"&&root.merged
            const pos=parent.mapToItem(root,point.position.x,point.position.y)
            menu.popup(root,pos.x,pos.y)
        }
    }
    Later {
        id:cardActions;owner:root
        ActionMenu {
            id:cardMenu
            property string cardKey:""
            property bool combined:false
            MenuItem {
                text:cardMenu.combined?"从首页移除同步观影":"从首页移除"
                onTriggered:root.shell.setHomeCard(cardMenu.cardKey,false)
            }
            MenuItem {
                text:"从首页移除语音频道";visible:cardMenu.combined;height:visible?implicitHeight:0
                onTriggered:root.shell.setHomeCard("voice",false)
            }
            MenuItem {text:"管理首页卡片";onTriggered:root.shell.manageHomeCards()}
        }
    }
    component Panel:Rectangle {color:Theme.sheet;radius:18;border.color:Theme.line;clip:true}
    component Grip:MouseArea {
        required property int pair
        property bool start:false
        width:24;height:26;z:10;anchors.bottom:parent.bottom;x:start?0:parent.width-width
        property int rowSize:root.columns
        visible:pair<0?!root.docked&&!root.stacked&&root.seam===0&&root.showVoice&&root.showRoom:rowSize>1
        cursorShape:Qt.SizeHorCursor;hoverEnabled:true;preventStealing:true
        ToolTip.visible:containsMouse&&!pressed&&!dragged;ToolTip.delay:650;ToolTip.text:"拖动调整相邻卡片宽度"
        property bool dragged:false
        onExited:dragged=false
        property real origin
        property real initial
        onPressed:m=>{origin=mapToItem(root,m.x,m.y).x;initial=pair<0?root.topSize:pair?root.last:root.first}
        onPositionChanged:m=>{
            if(!pressed)return
            let dx=mapToItem(root,m.x,m.y).x-origin,w=rowSize===2?root.width-root.gap:root.total
            if(pair<0)root.topSize=Math.min(1-root.minRoom/root.splitWidth,Math.max(root.minVoice/root.splitWidth,initial+dx/root.splitWidth))
            else if(pair===0)root.first=Math.max(250/w,Math.min(1-(250+(rowSize===3?root.hi:0))/w,initial+dx/w))
            else root.last=Math.max(250/w,Math.min(1-(root.lo+250)/w,initial-dx/w))
        }
        onReleased:{dragged=true;root.persist()}
        onCanceled:{if(pair<0)root.topSize=initial;else if(pair===0)root.first=initial;else root.last=initial}
        Item {anchors.centerIn:parent;width:12;height:12;scale:parent.start?-1:1;opacity:parent.containsMouse||parent.pressed?1:0
            Behavior on opacity {enabled:!Theme.still;NumberAnimation {duration:120}}
            Repeater{model:2;Rectangle{required property int index;x:index*4;y:5+index*2;width:11-index*4;height:1.5;rotation:-45;color:Theme.dim;opacity:.6}}
        }
    }
    component Faces:Row {
        id:faceRow
        required property var entries
        property bool cinema:false
        property int maximum:4
        // The card the row stands on. A departing portrait stays where it was
        // even though the row itself collapses in the same frame.
        required property Item stage
        // Portraits enter when somebody joins or the row itself appears. A card
        // that only travels between the page and the column keeps them.
        property bool shown:true
        // Also on a plain card: who is here, who speaks, who hears nothing.
        property bool plain:false
        visible:shown
        spacing:root.faceStep-28
        Component {
            id:exitFace
            Rectangle {
                id:ghost;required property string letter
                width:28;height:28;radius:14
                Txt {anchors.centerIn:parent;color:"#fff";text:parent.letter}
                ParallelAnimation {
                    running:true
                    NumberAnimation {target:ghost;property:"opacity";from:1;to:0;duration:230}
                    NumberAnimation {target:ghost;property:"scale";from:1;to:.5;duration:240;easing.type:Easing.InBack}
                    onFinished:ghost.destroy()
                }
            }
        }
        Repeater {
            onItemRemoved:(idx,item)=>{
                if(!root.cardMotion||!item||deck.flying||faceRow.cinema&&root.mateS>.5||!faceRow.visible||!item.visible||item.opacity<=.5)return
                const at=item.mapToItem(faceRow.stage,0,0)
                exitFace.createObject(faceRow.stage,{x:at.x,y:at.y,z:3,color:item.color,letter:item.letter})
            }
            model:StableRows {id:faces;entries:!root.simple||faceRow.plain?faceRow.entries.slice(0,8).map(p=>Object.assign({},p,{faceKey:String(p.uid??p.id)})):[];keyField:"faceKey"}
            Portrait {
                id:portrait
                required property string rowKey
                required property int index
                property var person:faces.byKey[rowKey]||({})
                member:faceRow.cinema?Theme.roomIdentity(person,root.room,root.talk):person
                talk:root.talk;order:index;motion:root.cardMotion&&!root.simple;shown:faceRow.shown;marks:root.simple
                // Hidden, not removed, where the row is too narrow for everybody.
                visible:index<faceRow.maximum
            }
        }
    }
    Later {
        id:picker;owner:root
        HomeVoice {
            shell:root.shell;popupType:desk.embedding.active?Popup.Window:Popup.Item
            onSyncSelected:(profile,channel)=>connection.picked(profile,channel)
        }
    }
    Later {
        id:source;owner:root
        HomeSource {
            popupType:desk.embedding.active?Popup.Window:Popup.Item;provider:root.library;rows:root.catalog;room:root.room
            onOpenLibrary:root.shell.openPage(0)
        }
    }
    HomeConnect {
        id:connection;shell:root.shell;popupType:desk.embedding.active?Popup.Window:Popup.Item;names:m.methodNames;method:m.method;previous:m.previous
        onApplied:chosen=>{m.chosen=chosen;m.requestError=""}
        onChooseServer:picker.need().pickSync()
        onReady:m.admit()
        onFailed:message=>m.requestError=message
    }
    // ---- keys that wait until somebody comes: with the pointer over the card,
    // with the keyboard in it, or on a touch screen
    property bool touched:false
    function keyed(card){
        const at=root.Window.activeFocusItem
        if(!at?.visualFocus)return false
        for(let p=at;p;p=p.parent)if(p===card)return true
        return false
    }
    component Presence:HoverHandler {
        acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad|PointerDevice.Stylus
        // A finger is followed by a made up pointer at the same place.
        onHoveredChanged:if(!finger.active&&!afterTouch.running)root.touched=false
    }
    component HeadKey:Btn {
        property bool waits:true
        required property bool awake
        property real shade:1
        readonly property bool calm:waits&&!awake
        property real veil:calm?0:1
        Behavior on veil {enabled:root.cardMotion;NumberAnimation {duration:165}}
        opacity:veil*shade;y:13;width:26;height:26;size:15;ink:Theme.dim
        // Unseen it takes no press. The keyboard still reaches it and it appears.
        MouseArea {anchors.fill:parent;enabled:parent.calm}
    }
    // Shows or puts away the chat of a card. Put away it always shows, to be found.
    component TalkKey:HeadKey {
        property bool open
        property int count
        waits:open;symbol:"chat";tip:open?"收起聊天":"打开聊天"
        Rectangle {
            visible:!parent.open&&parent.count>0;x:14;y:-3;height:14;width:Math.max(14,sum.implicitWidth+7);radius:7;color:Theme.brand
            Txt {id:sum;anchors.centerIn:parent;color:Theme.brandText;font.pixelSize:9;font.bold:true;text:parent.parent.count>9?"9+":parent.parent.count}
        }
    }
    component PageLink:Btn {
        enabled:!root.shell.compact;quiet:!!root.shell.compact
        implicitHeight:24;pixels:14;implicitWidth:text.length*pixels+5
        ink:hovered||visualFocus?Theme.accent:Theme.dim
    }
    // The top row changes visual parent, not data model. During a transfer
    // it lives above both viewports to avoid clipping by either scroll view.
    Item {
        id:deck;objectName:"sessionDeck"
        readonly property bool touched:root.touched
        // Above everything: what lies below may take the press for itself.
        Item {
            anchors.fill:parent;z:50
            PointHandler {id:finger;acceptedDevices:PointerDevice.TouchScreen;onActiveChanged:if(active)root.touched=true;else afterTouch.restart()}
        }
        Timer {id:afterTouch;interval:700}
        readonly property real t:root.docking
        readonly property bool flying:root.flying
        // The arrangement for the column and the one for the page. They change
        // over half way, behind a fading picture of the outgoing one.
        // The cards stay side by side until two narrow ones fit no longer, then one
        // slides below the other.
        readonly property real across:root.shell.width-root.shell.navSize
        readonly property real column:sideX+slim+edge
        readonly property real early:flying&&pair&&across>=652?Math.max(.2,Math.min(.9,(across-2*slim-46)/Math.max(1,across-column))):1
        readonly property real u:Math.max(0,Math.min(1,t/early))
        readonly property real up:root.easeBoth(u)
        readonly property bool wantsSide:up>=.5
        property bool side:wantsSide
        property real turned:1
        NumberAnimation {id:turning;target:deck;property:"turned";from:0;to:1;duration:110;easing.type:Easing.BezierSpline;easing.bezierCurve:[1/3,0,2/3,1,1,1];onFinished:veil.active=false}
        Component.onCompleted:side=wantsSide
        onWantsSideChanged:{
            if(!flying||!root.cardMotion||!Window.visible||GraphicsInfo.api===GraphicsInfo.Software){settle();return}
            if(side===wantsSide){veil.active=false;return}
            turning.stop();turned=1
            veil.active=false;veil.active=true
        }
        onFlyingChanged:if(!flying&&side!==wantsSide)settle()
        function settle(){turning.stop();turned=1;side=wantsSide;veil.active=false}
        function turnOver(){
            if(side===wantsSide||!veil.active)return
            side=wantsSide;turning.restart()
        }
        // Pictures of what the cards said just before. The top part keeps to the
        // upper edge, the row of buttons to the lower one.
        component Veil:Item {
            id:film
            required property Item card
            required property Item body
            property real tall:1
            property real wide:1
            x:card.x;y:card.y;width:card.width;height:card.height;z:5;clip:true
            visible:card.visible;opacity:(1-deck.turned)*card.opacity
            Component.onCompleted:{tall=card.height;wide=card.width;ends.scheduleUpdate()}
            ShaderEffectSource {live:false;sourceItem:film.body;sourceRect:Qt.rect(0,0,film.wide,film.tall-62);width:film.wide;height:film.tall-62}
            ShaderEffectSource {
                id:ends;live:false;sourceItem:film.body;sourceRect:Qt.rect(0,film.tall-62,film.wide,62);width:film.wide;height:62;y:film.height-62
                onScheduledUpdateCompleted:deck.turnOver()
            }
        }
        Loader {
            id:veil;active:false;z:5
            sourceComponent:Item {
                Veil {card:v;body:voiceBody}
                Veil {card:m;body:roomBody}
                // Should no picture arrive, the cards change over all the same.
                Timer {interval:50;running:true;onTriggered:deck.turnOver()}
            }
        }
        readonly property bool gliding:flying||root.fusing
        readonly property bool home:parent===root
        readonly property real inset:(root.slot?.width??300)<246?7:11
        parent:flying?root.shell.flightLayer:root.docked?root.slot:root
        readonly property real sideX:root.slot?.edgeX??inset
        readonly property real sideY:root.slot?.edgeY??inset
        readonly property real edge:inset
        // Turned to the modules the column has its first page above the window.
        readonly property real turned_:(root.slot?.turn??0)*(root.slot?.leafHeight??0)
        readonly property real lift:turned_*root.easeBoth(t)
        x:flying?root.shell.navSize+mix(16,sideX):0
        y:flying?root.shell.headSize+16-root.shell.homeScroll+(sideY-root.slot.scroll-16+root.shell.homeScroll)*up-lift:0
        readonly property real wide:flying?root.shell.width-root.shell.navSize-32:root.width
        readonly property real slim:Math.max(164,root.slot?.width||300)
        function mix(a,b){return a+(b-a)*t}
        function press(a,b){return a+(b-a)*(pair?u:t)}
        function rise(a,b){return a+(b-a)*up}
        readonly property bool pair:root.showVoice&&root.showRoom
        readonly property real gap:root.gap
        readonly property real pageH:root.simple?210:wide<620?274:306
        readonly property real least:root.simple?210:200
        readonly property real dockH:Math.max(least,root.slot?.height||0)
        // Both cards have at least their smallest height, the rest is shared as the user set it.
        readonly property real shared:Math.max(2*least,dockH-gap)
        readonly property real voiceHalf:Math.max(least,Math.min(shared-least,shared*root.part))
        readonly property real roomHalf:shared-voiceHalf
        readonly property real full:Math.max(root.simple?240:420,dockH)
        // A folded card leaves its height to the other one.
        readonly property real folded:64
        readonly property real freed:Math.max(least,dockH-gap-folded)
        function lerp(a,b,k){return a+(b-a)*k}
        readonly property real voiceRest:pair?lerp(voiceHalf,freed,root.fr):dockH
        readonly property real roomRest:pair?lerp(roomHalf,freed,root.fv):dockH
        readonly property real voiceDock:lerp(voiceRest,folded,root.fv)
        readonly property real roomDock:lerp(roomRest,folded,root.fr)
        readonly property real jointDock:lerp(full,folded,root.fj)
        readonly property real homeLeft:flying?Math.max(Math.min(335,(wide-gap)*.427),
            Math.min(wide-gap-Math.min(406,(wide-gap)*.55),(wide-gap)*root.topSize)):root.leftSize
        width:mix(wide,slim)
        height:root.showRoom?m.y+m.height:root.showVoice?v.height:0
        readonly property var speaker:root.online?(root.talk.members||[]).find(p=>p.talking&&!p.mute&&!p.deaf&&!p.muted):null
        readonly property bool speaking:!!speaker&&!root.simple
        readonly property color tone:speaker?Theme.speakerInk(speaker.id,root.talk.session):Theme.dim
        // The messages on the two cards of the home page: both at the right, on one
        // line and of one size, the smaller of the two. Too narrow, both are a pill.
        readonly property real noteFit:Math.min(root.showVoice?v.inner-172:270,root.showRoom&&root.room.online?m.copyWidth-172:270)
        readonly property bool notePill:noteFit<150
        readonly property real noteW:notePill?Math.max(74,Math.min(110,noteFit)):Math.min(270,noteFit)
        readonly property real noteY:notePill?(root.simple?48+b20.height:54+b24.height)+4:50
    // Voice and room above one another, or beside one another on the page.
    readonly property bool upright:side||wide<620
    CardMelt {
        objectName:"cardOutline"
        visible:root.melting;width:visible?deck.width:0;height:visible?deck.height:0
        seam:visible?root.seam:0;lie:!deck.upright;gap:deck.gap
        cut:deck.upright?v.height*deck.height/(v.height+deck.gap+(deck.side?deck.roomDock:deck.pageH)):deck.homeLeft
        neck:rings.neck*rings.presence;bend:rings.bend
    }
    Panel {
        id:v;objectName:"homeVoiceCard";height:deck.rise(deck.pageH,deck.voiceDock)
        width:deck.press(!deck.pair||deck.wide<620?deck.wide:deck.homeLeft,deck.slim)
        visible:root.showVoice&&root.seam<.5;enabled:!root.merged&&root.seam<.12
        CardContext {cardKey:"voice"}
        FoldTap {which:"Voice";ready:!root.merged&&!v.covered&&!root.foldVoice}
        opacity:root.shade
        color:"transparent";border.color:root.melting?"transparent":Theme.line
        readonly property bool guard:root.online&&!!root.talk.guard
        readonly property bool waiting:!root.online&&!!root.talk.busy&&!root.talk.syncOnly
        readonly property int pad:root.padding(width)
        readonly property real inner:width-2*pad
        // The arrangement inside follows the place of the card, not its flight.
        readonly property bool brief:deck.side
        readonly property int titleSize:brief||root.simple?20:24
        readonly property int titleY:brief||root.simple?48:54
        readonly property real titleH:(titleSize===20?b20:b24).height
        readonly property var people:root.online?root.talk.members||[]:[]
        readonly property string crowd:people.length+" 人在线"
        // The names leave with their card: they stay for one short fade.
        property var parted:[]
        property bool here:root.online
        property real farewell:1
        onPeopleChanged:if(people.length)parted=people
        NumberAnimation {id:goodbye;target:v;property:"farewell";to:0;duration:150;easing.type:Easing.OutCubic;onFinished:{v.here=root.online;v.farewell=1}}
        Connections {target:root;function onOnlineChanged(){goodbye.stop();v.farewell=1;if(root.online||!root.cardMotion)v.here=root.online;else goodbye.start()}}
        // Beside a short name on a wide card, else on a row of its own.
        readonly property bool wide:!brief&&!root.simple&&root.online&&inner>=600&&
            root.span(b24,root.talk.room||"")+47+294+root.facesWidth(Math.min(8,people.length),crowd)<=inner
        readonly property bool named:brief&&here&&!!crew.fit
        // Room for a message at the right of the name and the portraits, or left of them.
        readonly property bool noted:voiceNote.on&&!brief
        readonly property real noteW:deck.noteW
        readonly property int faces:root.facesThatFit(people.length,wide?inner*.45:inner-(noted?noteW+14:0),crowd)
        readonly property real facesW:root.facesWidth(faces,crowd)
        readonly property var bar:root.online&&!guard?root.voiceKeys(inner,!root.exitWords):null
        readonly property bool quiet:root.merged||root.seam>=.12
        readonly property bool beside:root.mateV>.5
        // Folded, only the bar fades. Nothing shines through it.
        readonly property bool covered:root.fusing&&deck.side&&root.foldVoice
        // The state stays at the right edge, the keys appear at its left.
        readonly property bool awake:nearV.hovered||root.touched||root.keyed(v)
        readonly property real keysX:width-pad-(beside?sheetState.width:voiceState.width)-(root.foldable?30:4)
        // The bar of a folded card has no ground of its own: what lies below fades.
        readonly property real laid:deck.side?Math.max(0,1-2.2*root.fv):1
        Presence {id:nearV}
        Rectangle {
            anchors.fill:parent;radius:parent.radius;visible:!root.melting
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop{position:0;color:Theme.sheet}
                GradientStop{position:1;color:root.simple?Theme.sheet:Theme.mix(Theme.sheet,root.online?Theme.logoGreen:Theme.logoBlue,.085)
                    Behavior on color{enabled:root.cardMotion;ColorAnimation{duration:340}}}
            }
            border.color:Theme.line
        }
        Item {
            id:voiceBody;objectName:"voiceCardBody";anchors.fill:parent;opacity:deck.turned*v.laid;visible:!v.covered&&v.laid>0
            Item {
                id:voiceTop;anchors.fill:parent;enabled:!v.beside
                Sign {id:voiceSign;x:v.pad;y:15;live:root.online}
                PageLink {
                    id:voiceLink;objectName:"homeVoicePage";x:v.pad+28;y:14;quiet:v.quiet||!!root.shell.compact
                    text:(v.inner<300?"语音":"语音频道");pixels:v.brief?13:14;tip:"打开语音频道";onClicked:root.shell.openPage(3)
                }
                Row {
                    id:voiceState;x:v.width-v.pad-width;y:14;height:24;spacing:5
                    LoadingMark {id:dialing;objectName:"homeVoiceWaiting";anchors.verticalCenter:parent.verticalCenter;side:18;running:stateText.text==="连接中"}
                    Rectangle {visible:!dialing.active;anchors.verticalCenter:parent.verticalCenter;width:6;height:6;radius:3;color:stateText.color}
                    Txt {id:stateText;anchors.verticalCenter:parent.verticalCenter;color:v.guard?Theme.dangerInk:root.online?Theme.green:Theme.dim;font.pixelSize:13
                        text:v.guard?"待确认":root.online?(root.simple&&root.talk.members?.some(p=>p.talking)?"发言中":"已连接"):root.talk.retrying?"重新连接中":v.waiting?"连接中":"未连接"}
                }
                Marquee {
                    readonly property real space:(v.brief?v.keysX-(root.canTalkV?26:0):voiceState.x)-x-(v.brief?6:14)
                    x:voiceLink.x+voiceLink.width+6;y:14;height:24;visible:root.online&&space>48
                    width:Math.min(Math.ceil(implicitWidth),space);text:"· "+(root.talk.title||"");font.pixelSize:13;color:Theme.dim
                }
                Marquee {
                    x:v.pad;y:v.titleY;width:v.inner;height:v.titleH;visible:!root.online
                    text:"未加入语音频道";font.bold:true;font.pixelSize:v.titleSize
                }
                Marquee {id:lastVisit;x:v.pad;y:v.titleY+v.titleH+7;width:v.inner;visible:!root.online
                    text:root.listSeen?"在右侧选择服务器":root.recent.lastChannel?("上次加入 · "+[root.recent.title,root.recent.lastChannel].filter(Boolean).join(" / ")):(root.recent.title||"尚未选择服务器")
                    font.pixelSize:13;color:Theme.dim
                    SequentialAnimation {
                        id:lateText
                        PropertyAction {target:lastVisit;property:"opacity";value:0}
                        PauseAnimation {duration:130}
                        NumberAnimation {target:lastVisit;property:"opacity";to:1;duration:160;easing.type:Easing.BezierSpline;easing.bezierCurve:[1/3,0,2/3,1,1,1]}
                        onStopped:lastVisit.opacity=1
                    }
                    Connections {target:root;function onOnlineChanged(){if(!root.online&&root.cardMotion)lateText.restart();else lateText.stop()}}
                }
                ChannelPicker {
                    id:channelButton;visible:root.online&&!root.fusing;shell:root.shell;pixels:v.titleSize;x:v.pad;y:v.titleY
                    height:v.titleH;width:Math.min(implicitWidth,v.inner-(v.wide?v.facesW+24:v.named?root.span(f12,v.crowd)+14:0)-(v.noted&&!voiceNote.pill?v.noteW+(v.wide?24:14):0))
                }
                Faces {
                    id:speakers;stage:v;plain:true;shown:root.seam<1&&(root.online||linger.running);visible:shown&&!v.named&&!(v.brief&&!root.online)
                    maximum:v.faces;entries:v.people
                    x:v.wide?Math.round(v.width-v.pad-v.facesW):v.pad
                    y:v.wide?v.titleY+(v.titleH-28)/2:v.titleY+v.titleH+7
                    Timer {id:linger;interval:260}
                    Connections {target:root;function onOnlineChanged(){if(!root.online&&root.cardMotion)linger.restart();else linger.stop()}}
                }
                Txt {
                    id:onlineLabel;visible:root.online;color:Theme.dim;text:v.crowd;font.pixelSize:v.named?12:13
                    x:v.named?Math.round(v.width-v.pad-implicitWidth):speakers.x+(v.faces?28+root.faceStep*(v.faces-1)+8:0)
                    y:v.named?v.titleY:speakers.y;height:v.named?v.titleH:28
                    SequentialAnimation on opacity {
                        running:root.cardMotion&&root.online&&v.visible
                        PropertyAction{value:0}
                        PauseAnimation{duration:450}
                        NumberAnimation{to:1;duration:220}
                        onStopped:onlineLabel.opacity=1
                    }
                }
                // In the column everybody has a name. Measured for the settled card.
                CrewList {
                    id:crew;objectName:"voiceCardCrew";visible:v.named;x:v.pad;y:88;width:deck.slim-2*root.padding(deck.slim)
                    room:root.chatV?100:deck.voiceRest-180;talk:root.talk;people:root.online?v.people:v.here?v.parted:[];motion:root.cardMotion&&!root.simple;shown:v.here
                    opacity:v.farewell
                }
            }
            Item {
                id:voiceTalk;objectName:"voiceCardTalk"
                readonly property bool typing:!!voiceTalkBox.item?.typing
                readonly property real late:root.ramp(.42,1,root.tv)
                x:v.pad;y:voiceTrace.dockTop+62+10*(1-late);width:v.inner;height:v.height-64-(voiceTrace.dockTop+62)
                visible:root.tv>0&&deck.side;opacity:late
                onTypingChanged:root.measureV()
                readonly property bool composing:!!voiceTalkBox.item?.composing
                // A commit clears composing before the editor finishes saving the draft.
                // Without transitions, resizing here would unload the editor mid-event.
                onComposingChanged:Qt.callLater(root.measureV)
                Loader {
                    id:voiceTalkBox;anchors.fill:parent;active:voiceTalk.visible
                    sourceComponent:CardChat {
                        sheet:v;talk:root.talk;entries:voice.conversationFeed??voice.messages;drafts:root.shell.voiceDrafts??null
                        ground:Theme.mix(Theme.card,Theme.green,.04)
                        hint:root.whisperName?"写私信":"发到语音频道";whisper:root.whisperName;onWhisperEnded:root.leaveWhisper()
                    }
                }
            }
            Btn {
                objectName:"homeOpenVoice";x:v.pad;y:v.height-54;height:38;quiet:v.quiet
                opacity:(root.online?1:root.voiceKeysOwn)*(enabled||quiet?1:.46);visible:opacity>0
                kind:v.guard||!root.online&&!v.waiting?"primary":"normal"
                width:v.bar?v.bar.button:Math.min(Math.ceil(implicitWidth),Math.max(48,v.inner-(v.guard?46:0)))
                tip:!root.online&&!v.waiting&&!root.talk.syncOnly?"先连接服务器分配的频道，再从实时列表切换":""
                text:v.guard?"确认频道并保持闭麦":v.bar?v.bar.text:root.talk.pending||root.talk.passwordNeeded?"继续验证":v.waiting?"取消连接":root.talk.syncOnly&&root.talk.connected?"加入语音":!voice.profiles.length?"选择服务器":"加入语音"
                enabled:!v.guard||!root.talk.moving
                onClicked:if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else if(!root.online&&(root.talk.pending||root.talk.passwordNeeded))root.chooseVoice();else if(v.waiting)voice.leave();else root.join()
            }
            CardKeys {
                visible:root.online;x:v.width-v.pad-width;y:v.height-54;quiet:v.quiet
                talk:root.talk;shell:root.shell;sheet:v;audio:!v.guard;exitName:"homeLeaveVoice";exitTip:"退出语音"
                exitLabel:v.bar?.named?"退出语音":"";side:v.bar?.side??38;gap:v.bar?.gap??8;parting:v.bar?.parting??25
                words:!!v.bar&&v.bar.side===38&&v.bar.need+(root.talk.mic?0:47)+(root.talk.deaf?47:0)<=v.inner
                onLeave:root.leaveAudio()
            }
            Btn {objectName:"homeServers";visible:!root.online&&voice.profiles.length>0&&!v.waiting&&opacity>0;opacity:root.voiceKeysOwn;kind:"flat";fill:Theme.bubble
                x:v.width-v.pad-width;y:v.height-54;height:38;width:Math.ceil(implicitWidth);text:v.width<221?"服务器":"选择服务器";onClicked:root.chooseVoice()}
            Marquee {
                visible:v.guard||(!root.online&&!root.listSeen&&!!root.talk.notice&&root.talk.notice!=="已断开"&&!root.talk.busy)
                x:v.pad;y:v.height-83;width:v.inner;font.pixelSize:13
                text:v.guard?"频道已变更，已闭麦，请确认当前频道":root.talk.notice||"";color:v.guard?Theme.dangerInk:Theme.dim
            }
        }
        // ---- beside the voice page: members or messages, whichever the page leaves out
        Item {
            id:voiceSheet;objectName:"voiceCardSheet"
            x:1;y:1;width:v.width-2;height:v.height-63;clip:true;visible:root.mateV>0&&v.laid>0;opacity:v.laid
            Rectangle {
                width:parent.width;height:parent.height+20;radius:17;opacity:foyer.ramp(0,.32,root.mateV)
                gradient:Gradient {orientation:Gradient.Horizontal;GradientStop{position:0;color:Theme.card}GradientStop{position:1;color:Theme.mix(Theme.card,Theme.green,.085)}}
            }
            MouseArea {anchors.fill:parent;enabled:v.beside;acceptedButtons:Qt.LeftButton}
            Row {
                id:sheetState;x:v.width-v.pad-width-1;y:13;height:24;spacing:5;opacity:foyer.ramp(0,.32,root.mateV)
                Rectangle {anchors.verticalCenter:parent.verticalCenter;width:6;height:6;radius:3;color:Theme.green}
                Txt {anchors.verticalCenter:parent.verticalCenter;color:Theme.green;font.pixelSize:13;text:"已连接"}
            }
            Item {
                id:sheetSwap;x:v.pad-1;y:13;width:v.inner;height:parent.height-13-9
                readonly property real late:foyer.ramp(.42,1,root.mateV)
                component Side:Item {
                    property string glyph
                    property string title
                    property string extra
                    width:sheetSwap.width;height:sheetSwap.height;enabled:v.beside
                    Icon {y:4;name:parent.glyph;size:16;tint:Theme.dim;opacity:sheetSwap.late}
                    Txt {id:sideTitle;x:23;height:24;font.pixelSize:14;font.bold:true;text:parent.title;opacity:sheetSwap.late;width:Math.min(implicitWidth,v.keysX-v.pad-(root.canTalkV?26:0)-29)}
                    Txt {x:sideTitle.x+sideTitle.width+7;height:24;font.pixelSize:13;color:Theme.dim;text:parent.extra;opacity:sheetSwap.late}
                }
                Side {
                    glyph:"chat";title:(root.talk.peer??-1)<0?"聊天":root.talk.recipient||"聊天"
                    Loader {
                        id:sheetBox;active:root.besideVoice||root.mateV>0;y:34+10*(1-sheetSwap.late);width:parent.width;height:parent.height-34;opacity:sheetSwap.late
                        sourceComponent:CardChat {sheet:v;talk:root.talk;entries:voice.conversationFeed??voice.messages;drafts:root.shell.voiceDrafts??null;hint:root.whisperName?"写私信":"发到语音频道";whisper:root.whisperName;onWhisperEnded:root.leaveWhisper()}
                    }
                }
            }
        }
        HeadKey {
            objectName:"foldVoiceCard";visible:deck.side&&root.foldable&&!v.covered;x:v.keysX;quiet:v.quiet;awake:v.awake
            symbol:"down";rotation:180;tip:"折叠卡片，也可以双击卡片顶端";onClicked:root.foldCard("Voice",true)
        }
        TalkKey {objectName:"voiceTalkKey";visible:deck.side&&root.canTalkV&&!v.covered;x:v.keysX-26;quiet:v.quiet;awake:v.awake;open:root.chatV;count:root.talk.unread||0;onClicked:root.talkKey("Voice",open)}
        CardBar {
            objectName:"voiceCardBar";shell:root.shell;anchors.fill:parent;bare:root.melting;visible:deck.side&&folded>0;folded:root.fv
            talk:root.talk;room:root.room;time:root.time;speaker:deck.speaker;tone:deck.tone
            note:root.barNote("voice")||(root.besideVoice&&root.shell.voiceShowsMembers!==false?root.lastWords:"");noteInk:root.barNote("voice")?Theme.accent:Theme.dim
            onUnfold:root.unfold("Voice")
        }
        MessageNote {
            id:voiceNote;objectName:"voiceNote";z:5;news:root.news;keys:root.hallSays?["voice"]:["voice","private"];sticky:!deck.side;motion:root.cardMotion
            allowed:root.notes&&root.online&&!root.merged&&!v.guard&&!(root.docked&&root.foldVoice);opacity:deck.turned*root.shade
            pill:!deck.side&&deck.notePill
            x:deck.side?8:v.wide?v.width-v.pad-v.facesW-24-width:v.width-v.pad-width;y:deck.side?8:deck.noteY
            width:deck.side?v.width-16:v.noteW
            onOpened:(key,peer)=>{stop();root.shell.openTalk(key,peer)}
        }
        Grip {objectName:"homeDivider";pair:-1}
    }
    Panel {
        id:m;objectName:"homeRoomCard";visible:root.showRoom
        height:deck.rise(deck.pageH,deck.roomDock+(deck.jointDock-deck.roomDock)*root.blend)
        CardContext {cardKey:"sync"}
        FoldTap {which:root.merged?"Joint":"Room";ready:!m.covered&&!(root.merged?root.foldJoint:root.foldRoom)}
        readonly property real own:deck.press(deck.wide<620||!root.showVoice?deck.wide:deck.wide-deck.homeLeft-deck.gap,deck.slim)
        x:(deck.width-own)*(1-root.blend)
        y:root.showVoice?deck.rise(deck.wide<620?deck.pageH+deck.gap:0,deck.voiceDock+deck.gap)*(1-root.blend):0
        width:deck.width-x
        z:1
        color:root.melting?"transparent":Theme.sheet;border.color:root.melting?"transparent":Theme.line
        readonly property bool joined:root.seam>=.5
        readonly property bool combined:joined
        // A folded room card shows its bar until the merged card stands.
        readonly property bool covered:root.fusing&&deck.side&&root.foldRoom&&!joined
        readonly property real fresh:root.fusing&&deck.side&&root.foldRoom?root.ramp(.56,1,root.seam):1
        readonly property bool tall:deck.side&&joined
        readonly property int pad:root.padding(width)
        readonly property real inner:width-2*pad
        // What stands at the right end of the head: the keys of the one card, whose
        // rings are at the left. Apart the state has that place and the keys appear
        // at its left.
        readonly property int arrowRoom:!joined||!deck.side?0:(root.foldable?26:0)+(root.canTalkJ?26:0)
        readonly property bool awake:nearR.hovered||root.touched||root.keyed(m)||hostKey.opened
        readonly property real keysX:joined?width-pad-24:!root.room.online?width-31:width-pad-(besideNow?roomState.width:statusLine.width)-(root.foldable?30:4)
        readonly property real keysW:deck.side&&!joined?(root.foldable?30:4)+(root.canTalkR?26:0):0
        readonly property bool besideNow:!joined&&root.mateR>.5&&root.mateS>.5
        // The sheet takes the place of what the card shows, beside the watch page of the
        // first line too.
        readonly property real bared:joined||root.fusing?1:1-foyer.ramp(0,.32,root.mateS)
        readonly property real headed:joined||root.fusing?1:1-foyer.ramp(0,.32,Math.min(root.mateR,root.mateS))
        // The invitation has the left end of the last row.
        readonly property int askLow:besideNow&&!root.fusing&&roomSheet.below&&!root.listed?46:0
        // Who leads opens the rights behind the word 主控. The watch page has its own key.
        readonly property bool mine:!!root.room.online&&!!root.room.leading&&!root.besideRoom
        readonly property bool terse:mine&&width<(joined?236:304)
        readonly property real laid:deck.side?Math.max(0,1-2.2*(joined?root.fj:root.fr)):1
        Presence {id:nearR}
        PrintSway {
            id:printSway
            readonly property bool aside:roomSheet.visible&&!root.fusing
            on:m.showing&&foyer.settled&&!deck.flying&&!root.fusing&&!m.shifting&&(roomSheet.u===0||roomSheet.u===1)&&!(deck.side&&(m.joined?root.fj:root.fr)>0)&&!root.simple
            hovered:nearR.hovered;at:nearR.point.position
            box:aside?Qt.rect(roomSheet.at.x,roomSheet.at.y,roomSheet.posterW,roomSheet.posterH):
                Qt.rect(m.width-m.printEdge-m.printW,m.printMiddle-m.printH/2,m.printW,m.printH)
        }
        readonly property bool pending:!!root.room.connecting||connection.working
        readonly property var offered:hasInvite?voice.offer(invite.text.trim()):({})
        readonly property bool directLink:invite.text.trim().startsWith("cinesync://")
        readonly property bool webLink:invite.text.trim().startsWith("https://")
        readonly property string linkKind:directLink?"直连邀请":webLink?"网页邀请":"影厅邀请"
        readonly property bool throughVoice:!hasInvite&&method==="mumble"
        readonly property string heading:hasInvite?linkKind:throughVoice?"MUMBLE":methodNames[method]
        readonly property string subject:hasInvite?(directLink||webLink?"受邀影厅":"待验证"):throughVoice?connection.displayChannel:"我的影厅"
        readonly property string detail:hasInvite?(offered.invited?"附语音邀请":"入厅后核实"):throughVoice?connection.displayServer:
            method==="interface"?(connection.selectedAddress||"选择网卡"):method==="lan"?"同一局域网":connection.aliasName||root.shell.nickname||"昵称未设置"
        readonly property var methodNames:({"mumble":"Mumble 频道","tailscale":"Tailscale","lan":"局域网","interface":"指定网卡","web":"网页影厅"})
        property string previous:desk.preferenceText("layout/roomMethod")
        property string chosen:""
        readonly property string method:{root.talk.connected;return chosen||(methodNames[previous]?previous:desk.usualMethod())}
        readonly property bool hasInvite:!!invite.text.trim()
        readonly property bool invalid:hasInvite&&!desk.validInvitation(invite.text)
        readonly property bool allowed:!sending&&(pending?waitingForResult:!invalid)
        readonly property string actionLabel:pending?(waitingForResult?"取消加入":"连接中…"):hasInvite?"加入影厅":
            throughVoice?(!root.talk.connected&&!connection.selection&&!connection.recent?"选择频道":"进入频道同步"):"创建影厅"
        readonly property string leaveLabel:root.room.host&&root.room.members?.length>1?"结束影厅":"退出影厅"
        property string requestError:""
        property bool sending:false
        property bool waitingForResult:false
        Connections {
            target:screening
            function onChanged(){
                if(screening.info.online){
                    m.previous=desk.preferenceText("layout/roomMethod")
                    m.chosen="";m.waitingForResult=false;m.requestError="";invite.clear();connection.resetChoice()
                }else if(m.waitingForResult&&!screening.info.connecting&&!m.sending){
                    m.waitingForResult=false;m.requestError=screening.info.status||"请检查连接设置"
                }
            }
        }
        function submit(){
            if(root.room.online||!allowed)return
            if(pending){
                waitingForResult=false
                screening.leave()
                requestError="已取消加入"
                return
            }
            if(!throughVoice&&!connection.aliasName&&!root.shell.nickname&&typeof root.shell.named==="function"){root.shell.named(()=>submit());return}
            connection.lastAddress=desk.preferenceText("layout/roomAddress")
            requestError=""
            if(throughVoice){
                if(connection.stale){
                    connection.edit();connection.problem="频道已变化，请核对服务器与频道后更新票面";return
                }
                if(!root.talk.connected){
                    if(root.talk.busy){requestError="请先完成服务器连接";return}
                    connection.startLink();return
                }
                if(root.talk.guard||root.talk.moving||root.talk.channel<0){requestError="请先确认当前频道";return}
            }
            if(!hasInvite&&method==="interface"&&!screening.addresses.includes(connection.selectedAddress)){
                connection.edit();connection.problem="请选择可用的网卡";return
            }
            admit()
        }
        function admit(){
            if(root.room.online||root.room.connecting||sending)return
            sending=true
            try{
                requestError=root.shell.homeTicket(invite.text.trim(),method,false,{
                    nickname:connection.aliasName,address:connection.selectedAddress,port:connection.portNumber})||""
                waitingForResult=!!root.room.connecting
            }finally{sending=false}
        }
        // ---- one frame for both sides of the ticket. Only docking and merging
        // move between the four places where a card can rest.
        readonly property real homeWidth:deck.wide<620||!root.showVoice?deck.wide:deck.wide-deck.homeLeft-deck.gap
        // Joined or parted beside the watch page: what the page shows stays away.
        readonly property bool paged:root.fusing&&root.sheeted&&!root.foldRoom
        function rest(docked,merged){
            const w=docked?deck.slim:merged?deck.wide:homeWidth,edge=root.padding(w)
            if(!docked){
                const ph=Math.min(deck.pageH-78,Math.round(Math.max(84,Math.min(152,homeWidth*.3)))*1.5)
                return {w:Math.round(ph/1.5),h:ph,edge:edge,middle:deck.pageH-16-ph/2,ticket:deck.pageH-36}
            }
            if(!merged&&root.fusing&&root.foldRoom)return {w:32,h:48,edge:w-44,middle:32,ticket:28}
            if(!merged&&paged)return {w:roomSheet.posterW,h:roomSheet.posterH,edge:w-roomSheet.at.x-roomSheet.posterW,middle:roomSheet.at.y+roomSheet.posterH/2,ticket:deck.roomDock-36}
            const near=form(merged,true),far=form(merged,false),e=root.easeBoth(merged?1-root.tj:root.lr),mix=key=>near[key]+(far[key]-near[key])*e
            return {w:mix("w"),h:mix("h"),edge:mix("edge"),middle:mix("middle"),ticket:merged?mix("middle")+mix("h")/2+20:seat(far.h,e)}
        }
        // Where the ticket is torn: at the foot of the card, or below the ticket that
        // stands in the middle, with the name and the fields under it.
        function seat(paper,centred){
            const own=root.roomKeysOwn,h=deck.roomRest,low=deck.roomDock-36+40*(1-own)
            const floor=h-20-98*own,high=48+Math.max(0,(floor-120-paper-40*own)*.42)+paper+20
            return low+(high-low)*centred
        }
        // The two forms of a card in the column. The poster stands at the side,
        // above the chat or in a low card, or in the middle with the names below.
        function form(one,beside){
            const w=deck.slim,edge=root.padding(w),inner=w-2*edge,h=one?deck.full:deck.roomRest
            const least=(a,b,c)=>Math.max(a,Math.min(b,c))
            if(beside){
                const pw=Math.round(one?least(60,120,inner-138):Math.max(60,Math.min(120,(h-120)/1.5,inner-138))),ph=Math.round(pw*1.5)
                return {w:pw,h:ph,edge:edge,middle:54+ph/2}
            }
            const ph=Math.round(least(one?120:148,h*.34,inner*(one?1.08:1.05))),pw=Math.round(ph/1.5)
            return {w:pw,h:ph,edge:(w-pw)/2,middle:(one?136:68)+ph/2}
        }
        readonly property var rests:[rest(false,false),rest(true,false),rest(false,true),rest(true,true)]
        function placed(key){
            const t=deck.up,u=root.blend,q=rests
            return (1-t)*((1-u)*q[0][key]+u*q[2][key])+t*((1-u)*q[1][key]+u*q[3][key])
        }
        readonly property real printW:placed("w")
        readonly property real printH:placed("h")
        readonly property real printEdge:placed("edge")
        readonly property real printMiddle:placed("middle")
        // Free width beside the ticket, and the width of the rows at the bottom.
        readonly property real copyWidth:root.simple?inner:Math.max(70,width-pad-printW-printEdge-(width<420?14:24))
        readonly property real lineWidth:deck.side?inner:copyWidth
        // 1: the poster at the side, 0: in the middle.
        readonly property real beside:joined?root.tj:1-root.lr
        readonly property real besideMove:root.easeBoth(beside)
        readonly property bool shifting:deck.side&&!root.fusing&&!root.simple&&beside>0&&beside<1
        readonly property real unfold:joined?root.lj:root.lr
        readonly property real talking:root.easeBoth(joined?root.tj:root.tr)
        readonly property var localPeer:(root.room.members||[]).find(p=>p.uid===root.room.me)
        readonly property string accuracy:{
            if(!root.time.ready||!root.room.online)return ""
            if(root.room.leading)return "主控"
            if(root.room.waiting||root.room.calibrating)return "校准中"
            const d=localPeer?.skewMs
            if(!Number.isFinite(d))return ""
            return d===0?"已对齐":(d>0?"领先 ":"落后 ")+Math.abs(d)+" ms"
        }
        property string keptFilm:""
        onLiveFilmChanged:if(root.room.online)keptFilm=liveFilm
        readonly property string filmText:!root.room.online&&(root.mateR>0||root.mateS>0)&&keptFilm?keptFilm:liveFilm
        readonly property string liveFilm:root.now?.homeTitle||root.now?.displayTitle||root.room.local||
            root.room.film||(root.time.ready?"正在观影":"暂无排片")
        readonly property string episode:root.room.ep||""
        readonly property string statusText:root.time.ready?(root.time.playing?"正在放映":"已暂停"):
            root.room.film?"等待片源":"已入厅"
        readonly property string statusLong:statusText+(accuracy?" · "+accuracy:"")
        readonly property bool showing:root.room.online&&(!!root.room.film||!!root.room.local||root.time.ready)
        readonly property var members:root.room.members||[]
        // ---- how title, people and invitation share the space
        readonly property int titleSize:tall?22:deck.side||root.simple?18:copyWidth<260?20:24
        readonly property int titleY:deck.side||root.simple?48:54
        readonly property var plan:arrange(root.fusing||shifting?frame(joined,beside>.5):
            {joined,tall,width,pad,inner,copy:copyWidth,foot:printMiddle+printH/2,beside:beside>.5,chat:joined?root.chatJ:root.chatR,
            note:noted&&!homeNames?noteW:0,pill:notePill})
        // The measures of a card at rest, two or one. On the way everything is laid
        // out for one of them and never for something in between.
        function frame(one,near){
            const w=deck.side?deck.slim:one?deck.wide:homeWidth,q=deck.side?form(one,near):rest(false,one),pad=root.padding(w),inner=w-2*pad
            return {joined:one,tall:deck.side&&one,width:w,pad,inner,foot:q.middle+q.h/2,beside:near,chat:one?root.chatJ:root.chatR,
                copy:root.simple?inner:Math.max(70,w-pad-q.w-q.edge-(w<420?14:24))}
        }
        function standsBeside(one){return one?root.chatJ:!(root.column&&root.levelR>0&&!root.chatR)}
        // Both ends while the poster moves between them.
        readonly property var ends:shifting?[arrange(frame(joined,false)),arrange(frame(joined,true))]:null
        function placeOf(key){return ends?ends[0][key]+(ends[1][key]-ends[0][key])*besideMove:plan[key]}
        // Where the title of the film leaves from and where it goes.
        function titleAt(one){
            if(!one&&deck.side&&root.foldRoom){
                const space=Math.max(40,deck.slim-52-(root.time.ready&&root.room.canControl?76:36))
                return {x:52,y:11,size:15,step:0,space,last:space,lines:[filmText]}
            }
            if(!one&&paged)return roomSheet.title
            return arrange(frame(one,standsBeside(one))).title
        }
        function inviteW(s){return s?root.span(f12,s)+40:30}
        // The title in at most `most` lines, the episode behind the last one or,
        // with a line to spare, below it.
        function headline(x,y,size,space,most,step,all){
            const face=root.titleFace(size),tag=episode?root.span(f12,episode)+24:0,out={x:x,y:y,size:size,step:step,space:space,lines:[],last:space,tagX:-1,tagLine:0}
            function wrap(count,spare){
                const list=[];let rest=filmText
                while(rest&&list.length<count){
                    if(list.length===count-1||root.span(face,rest)<=space-(list.length===count-1?spare:0)){list.push(rest);break}
                    const c=Array.from(rest);let n=1
                    while(n<c.length&&root.span(face,c.slice(0,n+1).join(""))<=space)n++
                    list.push(c.slice(0,n).join("").trim());rest=c.slice(n).join("").trim()
                }
                return list
            }
            out.lines=wrap(most,0)
            const end=out.lines.length-1,w=root.span(face,out.lines[end])
            out.count=end+1
            if(!tag)return out
            if(w+tag<=space){out.tagX=x+w+10;out.tagLine=end}
            else if(end+1<all){out.tagX=x;out.tagLine=end+1;out.count++}
            else{
                out.lines=wrap(end+1,tag);out.last=Math.max(40,space-tag)
                out.tagLine=out.lines.length-1
                out.tagX=x+Math.min(root.span(face,out.lines[out.tagLine]),out.last)+10
            }
            return out
        }
        function arrange(k){
            // A plain card of a room leaves the people out, a merged one is the only place for them.
            const have=root.simple&&!k.joined?0:Math.min(8,members.length)
            // On the home page a message stands at the right.
            const aside=k.note||0,space=k.copy-(aside?aside+14:0),whole=k.copy
            const pad=k.pad,inner=k.inner
            const size=k.tall?22:deck.side||root.simple?18:k.copy<260?20:24
            const label=members.length+(deck.side||space<240?" 人":" 人在厅")
            const channel=!!root.room.mumble,full=channel?"频道邀请":root.room.inviteMark?"邀请码 ··"+root.room.inviteMark:"邀请"
            const count=root.facesWidth,wide=inviteW(full),row=root.titleFace(size).height
            const out={label:label}
            if(k.tall){
                const name=statusText,dots=11
                if(k.beside&&!root.simple){
                    const ask=wide<=k.copy?full:"邀请"
                    out.title=headline(pad,49,22,k.copy,1,0,1)
                    out.ask=ask;out.askX=pad;out.askY=144
                    out.facesX=pad;out.facesY=109;out.faces=root.facesThatFit(have,k.copy,label)
                    return out
                }
                const ask=root.span(f13,name)+dots+12+wide<=inner?full:"邀请"
                out.title=headline(pad,49,22,inner,1,0,1)
                out.ask=ask;out.askX=k.width-pad-inviteW(ask);out.askY=90
                out.facesX=pad;out.facesY=k.foot+16
                out.faces=root.facesThatFit(have,inner-110,label)
                return out
            }
            if(deck.side&&!k.beside&&!root.simple){
                const ask=inner-wide>=96?full:"邀请",y=k.foot+15
                out.title=headline(pad,y,18,inner-inviteW(ask)-10,1,0,1)
                out.ask=ask;out.askX=k.width-pad-inviteW(ask);out.askY=y-3
                out.facesX=pad;out.facesY=y+30;out.faces=root.facesThatFit(have,inner,label)
                return out
            }
            if(deck.side){
                const h=k.chat?344:deck.roomRest,foot=h-110,step=row-2,rows=below=>Math.floor((foot-titleY-below)/step)
                const roomy=count(Math.min(4,have),label)+14+wide<=space
                const fits=root.span(root.titleFace(18),filmText)+(episode?root.span(f12,episode)+24:0)<=space
                let n=Math.min(roomy?8:2,have)
                while(n>1&&count(n,label)+(roomy?14+wide:8+inviteW("邀请"))>space)n--
                const low=h<246,joint=low||roomy||(!fits&&rows(66)<2&&count(n,label)+8+inviteW("邀请")<=space)
                const lines=Math.max(1,rows(joint?41:73))
                out.title=headline(pad,titleY,18,space,Math.min(2,lines),step,lines)
                const y=titleY+out.title.count*step+(low?4:11)
                out.facesX=pad
                if(low){
                    const ask=[full,"邀请",""].find(s=>count(Math.min(2,have),label)+10+inviteW(s)<=space)??""
                    let m=have
                    while(m>1&&count(m,label)+10+inviteW(ask)>space)m--
                    out.faces=m;out.facesY=y-2;out.ask=ask;out.askX=pad+count(m,label)+10;out.askY=y-3
                }else if(joint){
                    out.faces=n;out.facesY=y;out.ask=roomy?full:"邀请"
                    out.askX=pad+count(n,label)+(roomy?14:8);out.askY=y-1
                }else{
                    out.faces=Math.min(4,root.facesThatFit(have,space,label));out.facesY=y
                    out.ask=wide<=space?full:"邀请";out.askX=pad;out.askY=y+32
                }
                return out
            }
            const group=n=>count(n,label)+14+wide,tag=episode?root.span(f12,episode)+24:0
            if(k.joined&&!root.simple){
                const names=named(whole),left=names?whole-crewWide(whole)-24:space,y=titleY+row+7
                out.title=headline(pad,titleY,size,left,1,0,1)
                if(names){out.label="";out.faces=0;out.facesX=pad;out.facesY=y;out.ask=full;out.askX=pad;out.askY=y-1;return out}
                const ask=aside?"":full,most=left-14-inviteW(ask)
                out.faces=root.facesThatFit(have,most,label);out.facesX=pad;out.facesY=y
                out.ask=ask;out.askX=pad+count(out.faces,label)+14;out.askY=y-1
                return out
            }
            const roomy=wideIn(whole)
            if(!roomy&&aside){
                // The title keeps its lines, the invitation only its sign.
                const twice=!k.pill&&!root.simple&&deck.pageH>=300&&root.span(root.titleFace(size),filmText)+tag>whole
                out.title=headline(pad,titleY,twice?20:size,k.pill?whole:space,twice?2:1,twice?27:0,twice?2:1)
                const y=twice?titleY+(out.title.count-1)*27+b20.height+6:titleY+row+7
                out.faces=root.facesThatFit(have,space-44,label);out.facesX=pad;out.facesY=y
                out.ask="";out.askX=pad+count(out.faces,label)+14;out.askY=y-1
                return out
            }
            let n=have
            while(n>2&&group(n)>(roomy?whole*.45:space))n--
            const free=whole-(roomy?group(n)+28+(aside?aside+24:0):0)
            const two=!k.joined&&!roomy&&!root.simple&&deck.pageH>=300&&root.span(root.titleFace(size),filmText)+tag>free
            out.title=headline(pad,titleY,two?20:size,free,two?2:1,two?27:0,two?2:1)
            if(roomy){
                out.faces=n;out.facesX=pad+whole-group(n);out.facesY=titleY+(row-28)/2
                out.ask=full;out.askX=out.facesX+count(n,label)+14;out.askY=out.facesY-1;out.spread=true
                return out
            }
            const y=two?titleY+(out.title.count-1)*27+b20.height+6:titleY+row+(root.simple?2:7),one=group(n)<=space
            out.faces=one?n:root.facesThatFit(have,space,label);out.facesX=pad;out.facesY=y
            out.ask=one||wide<=space?full:"邀请"
            out.askX=one?pad+count(n,label)+14:pad;out.askY=one?y-1:y+36
            return out
        }
        // The merged card of the home page: the names at the right, the wave beside them.
        function named(copy){return !deck.side&&!root.simple&&copy>=640}
        function crewWide(copy){return Math.max(250,Math.min(360,Math.round(copy*.34)))}
        // Laid out for the card at rest, while two become one.
        readonly property real homeCopy:root.fusing&&!deck.side?frame(true,true).copy:copyWidth
        readonly property bool homeNames:joined&&named(homeCopy)
        // A message on the home page.
        readonly property bool noted:filmNote.on&&!deck.side
        readonly property real noteW:!joined?deck.noteW:homeNames?crewWide(homeCopy):Math.max(110,Math.min(300,copyWidth-214))
        readonly property bool notePill:joined?noteW<150:deck.notePill
        readonly property real noteY:!joined?deck.noteY:46
        function wideIn(space){return !deck.side&&!root.simple&&space>=600&&
            root.span(b24,filmText)+(episode?root.span(f12,episode)+24:0)+28+294+root.facesWidth(Math.min(8,members.length),members.length+" 人在厅")+14+
            inviteW(root.room.mumble?"频道邀请":"邀请码 ··"+(root.room.inviteMark||""))<=space}
        // ---- names below the poster, then the wave and the bar; or bar, wave and chat
        readonly property var nearForm:form(joined,true)
        readonly property var farForm:form(joined,false)
        readonly property real crewY:farForm.middle+farForm.h/2+(joined?14:45)
        // Beside the watch page the merged card leaves the bar to the page.
        readonly property real barShare:1-root.mateR
        readonly property real keysTop:height-64
        readonly property real crewEnd:joined?keysTop-48*barShare-50:keysTop-48
        // Never above the end of the invitation, however small the poster gets.
        readonly property real barTop:joined&&root.levelJ<2?Math.max(nearForm.middle+nearForm.h/2+14,184):
            Math.max(nearForm.middle+nearForm.h/2+36,joined?202:0)
        readonly property real talkTop:barTop+(joined&&root.levelJ===2?72:14)
        // The wave of the merged card, with and without the chat.
        property real crewRows:roomCrew.rows
        Behavior on crewRows {enabled:root.cardMotion&&root.docked&&deck.t===1;NumberAnimation{duration:180;easing.type:Easing.OutCubic}}
        readonly property real lineTop:crewY+6+(root.lj>0&&crewRows?crewRows*36-8:30)
        readonly property real lineBottom:keysTop-48*barShare
        readonly property real lineY:(lineTop+lineBottom)/2+(barTop+38-(lineTop+lineBottom)/2)*talking
        readonly property real lineH:Math.max(30,Math.min(92,lineBottom-lineTop))+(58-Math.max(30,Math.min(92,lineBottom-lineTop)))*talking
        // Without a list of names the wave only fits between the portraits and the times.
        readonly property real waveShare:root.levelJ===2?1:(1-talking)*Math.max(0,Math.min(1,(lineBottom-lineTop-14)/16))
        Foyer {
            id:foyer;anchors.fill:parent;visible:!root.simple&&m.laid>0;opacity:m.laid*m.bared;wall:root.melting?(m.paged?0:1-root.ramp(0,.25,root.seam))+root.ramp(.72,1,root.seam):1-roomSheet.k;calm:!root.room.online?0:deck.side?1-m.besideMove:m.homeNames?(Theme.day?.62:.55):0;active:root.cardMotion&&root.showRoom
            webSource:!!root.now?.web||/^https?:/i.test(root.room.mediaPath||"");available:m.allowed;ticketAction:m.actionLabel
            ticketKind:m.heading;ticketName:m.subject;ticketDetail:m.detail
            inside:root.room.online;showing:m.showing;offer:root.roomKeysOwn
            art:root.art;filmTitle:m.filmText;sway:printSway;sourceName:root.room.mediaPath||"";pending:m.pending||m.sending;hasInvite:m.hasInvite
            posterWidth:m.printW;posterHeight:m.printH;rightInset:m.printEdge
            posterCenterY:m.printMiddle;ticketCenterY:m.placed("ticket")
            onJoinRequested:m.submit()
        }
        // The picture on the wall ends where the messages begin.
        Rectangle {
            x:1;width:parent.width-2;y:m.talkTop-26;height:parent.height-1-y;radius:17;visible:deck.side&&m.talking>0&&!root.simple
            opacity:m.talking*root.shade*m.laid
            gradient:Gradient {GradientStop {position:0;color:Qt.alpha(Theme.card,0)}GradientStop {position:.16;color:Qt.alpha(Theme.card,.93)}GradientStop {position:1;color:Theme.card}}
        }
        Item {
            id:roomBody;objectName:"roomCardBody";anchors.fill:parent;opacity:deck.turned*m.laid;visible:m.laid>0
            // ---- not in a room yet
            Item {
                id:lobby;anchors.fill:parent;visible:!root.room.online
                property real hush:1
                SequentialAnimation {id:hushed;PropertyAction {target:lobby;property:"hush";value:0}PauseAnimation {duration:170}NumberAnimation {target:lobby;property:"hush";to:1;duration:160}onStopped:lobby.hush=1}
                onVisibleChanged:if(visible&&root.cardMotion)hushed.restart();else hushed.stop()
                // The cards part when the room ends. The new ticket office opens after that.
                opacity:!root.fusing?1:m.joined?0:root.shade
                // A line may run over the ticket's column where it ends above the ticket.
                readonly property real above:m.height-62-m.printH
                // 1: the ticket stands in the middle and everything below it.
                readonly property real mid:deck.side&&!root.simple?root.easeBoth(root.lr):0
                readonly property real copy:mid>.5?m.inner:m.copyWidth
                readonly property real foot:m.placed("ticket")-20+40*root.roomKeysOwn+16
                function space(end){return root.simple||mid>.5||deck.side&&end<=above?m.inner:m.copyWidth}
                // The old pass falls through the place of the words below the ticket.
                readonly property real clear:foyer.replacing?1-mid*(1-foyer.ramp(.86,1.57,foyer.replacement)):1
                function centred(face,text){return m.pad+mid*Math.max(0,(m.inner-root.span(face,text))/2)}
                function lies(y,below){return y+(below-y)*mid}
                readonly property real titleH:(titleSize===20?b20:b24).height
                readonly property int titleSize:deck.side||root.simple?20:24
                Sign {film:true;x:m.pad;y:15;live:false}
                PageLink {objectName:"homeScreenPage";x:m.pad+28;y:14;pixels:deck.side?13:14;text:(lobby.copy<110?"观影":"同步观影");tip:"打开同步观影";onClicked:root.shell.openPage(2)}
                LoadingMark {id:joining;objectName:"homeRoomWaiting";x:lobby.centred(b20,roomTitle.text);y:roomTitle.y+(roomTitle.height-height)/2;side:lobby.titleSize+4;running:m.pending;opacity:lobby.clear}
                Marquee {
                    id:roomTitle
                    x:lobby.centred(b20,text)+joining.width+8*joining.strength;y:lobby.lies(m.titleY,lobby.foot);opacity:lobby.clear;height:lobby.titleH;width:Math.min(m.width-m.pad-x,lobby.space(y+height));font.bold:true;font.pixelSize:lobby.titleSize
                    text:m.pending?(m.hasInvite?"正在联系影厅":"正在创建影厅"):"尚未加入影厅"
                }
                Txt {
                    x:lobby.centred(f13,text);y:lobby.lies(m.titleY,lobby.foot)+lobby.titleH+7;width:Math.min(m.width-m.pad-x,lobby.space(y+f13.height))
                    horizontalAlignment:lobby.mid>.5&&root.span(f13,text)>m.inner?Text.AlignHCenter:Text.AlignLeft;opacity:lobby.clear*lobby.hush
                    color:!root.formHere&&(m.requestError||m.invalid)?Theme.dangerInk:Theme.dim;font.pixelSize:lobby.copy<160?12:13;elide:Text.ElideRight
                    wrapMode:Text.Wrap;maximumLineCount:Math.max(1,Math.min(2,Math.floor((m.height-20-88*root.roomKeysOwn-y)/16)))
                    text:m.pending&&m.waitingForResult?"正在尝试连接 · "+(root.room.attempt||1)+" / 4":root.formHere?"在右侧创建或加入":m.invalid?"请粘贴完整的影厅邀请链接":m.requestError||(m.hasInvite?(m.offered.invited?"仅加入影厅，不会自动加入语音":"使用邀请中的连接方式"):m.throughVoice?(root.talk.connected?"与当前频道同步 · ":"")+[connection.displayServer,connection.displayChannel].join(" / "):"留空创建，填入邀请后加入")
                }
                Item {
                    x:m.pad;y:m.height-104;height:88
                    readonly property real narrow:Math.min(m.copyWidth,root.simple?420:310)
                    width:narrow+(m.inner-narrow)*lobby.mid;visible:opacity>0
                    // The outgoing full-height poster falls through this area.
                    opacity:(foyer.replacing?foyer.ramp(.86,1.57,foyer.replacement):1)*root.roomKeysOwn
                    enabled:opacity>.5
                    Btn {
                        id:methodButton;objectName:"homeRoomMethod";width:parent.width
                        height:38;alignLeft:true;kind:"flat";fill:Qt.alpha(Theme.bubble,.80)
                        symbol:width<132?"":"settings";size:16;menu:width>100;pixels:width<160?12:13
                        enabled:!m.sending&&!m.pending&&!m.hasInvite
                        text:m.hasInvite?m.linkKind:m.methodNames[m.method]+(m.chosen||!m.previous||width<199?"":" · 上次使用")
                        onClicked:connection.edit()
                    }
                    RowLayout {y:48;width:parent.width;spacing:6
                        Field {
                            id:invite;objectName:"homeInviteInput";placeholderText:width<196?"邀请链接":"影厅邀请链接（可选）"
                            maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                            Layout.fillWidth:true;Layout.minimumWidth:50;Layout.preferredHeight:40;font.pixelSize:width<160?12:13
                            enabled:!m.pending;leftPadding:32
                            Txt {x:11;anchors.verticalCenter:parent.verticalCenter;font.pixelSize:19;color:Theme.dim;text:"#"}
                            onTextChanged:m.requestError=""
                            onAccepted:if(m.hasInvite)m.submit();else if(!root.simple)foyer.focusAction();else simpleJoin.forceActiveFocus()
                        }
                        Btn {id:simpleJoin;visible:root.simple;kind:"primary";text:m.actionLabel;enabled:m.allowed;onClicked:m.submit()}
                    }
                }
            }
            // ---- in a room
            Item {
                id:admitted;anchors.fill:parent;visible:root.room.online
                readonly property bool settling:deck.side&&!root.simple&&!root.fusing&&foyer.stage<1&&!foyer.returning
                readonly property real given:settling?foyer.ramp(.36,.76,foyer.stage):1
                readonly property real counted:settling?foyer.ramp(.12,.4,foyer.stage):1
                // The ticket stands lower than the poster will. It moves up first.
                opacity:deck.side&&!root.simple&&!root.fusing&&foyer.stage<1?1-root.lr*(1-foyer.ramp(.36,.76,foyer.stage)):1
                Item {
                    id:roomHead;anchors.fill:parent;enabled:root.mateR<.5||root.mateS<.5||m.joined;opacity:root.shade*m.headed
                    visible:opacity>0&&!m.covered&&!(m.paged&&!m.joined&&root.mateR>.5)
                    Sign {film:true;visible:!m.joined;x:m.pad;y:15}
                    PageLink {
                        id:screenLink;visible:!m.joined;objectName:"cardScreenPage";x:m.pad+28;y:14;pixels:deck.side?13:14
                        text:statusLine.x-m.keysW-x<root.span(pixels===13?f13:f14,"同步观影")+8?"观影":"同步观影";tip:"打开同步观影";onClicked:root.shell.openPage(2)
                    }
                    ChannelPicker {
                        id:fusedPicker;objectName:"mergedChannelPicker";visible:m.joined&&!root.fusing;shell:root.shell;pixels:14
                        x:m.pad+28;y:12;height:28
                        readonly property real space:(m.tall?m.width-m.pad-m.arrowRoom-4:statusLine.x-16-Math.min(140,serverLabel.implicitWidth))-x
                        width:Math.max(0,Math.min(implicitWidth,space))
                    }
                    Marquee {
                        id:serverLabel;visible:m.joined&&!m.tall&&width>40;text:root.talk.title||"";font.pixelSize:12;color:Theme.dim;height:24
                        x:fusedPicker.x+fusedPicker.width+6;y:14
                        width:m.tall?0:Math.max(0,Math.min(Math.ceil(implicitWidth),statusLine.x-x-16))
                    }
                    Row {
                        id:statusLine;spacing:5
                        x:m.tall?m.pad:m.width-m.pad-m.arrowRoom-width
                        y:m.tall?93-13*(root.simple?0:m.besideMove):14;height:24
                        Rectangle {anchors.verticalCenter:parent.verticalCenter;width:6;height:6;radius:3;color:Theme.green}
                        Txt {
                            id:statusTitle;objectName:"cardSyncStatus";anchors.verticalCenter:parent.verticalCenter;color:Theme.green;font.pixelSize:13
                            readonly property real space:(m.plan.askX>m.pad?m.plan.askX-m.pad:m.copyWidth)-(m.plan.askX>m.pad?23:11)
                            // Beside its own page the row of portraits is a list: the head count moves here.
                            readonly property string whole:m.tall&&root.span(f13,m.statusLong)>space?m.statusText:m.statusLong
                            readonly property string most:" · "+m.members.length+" 人"
                            readonly property bool counts:m.tall&&root.simple
                            visible:!!text
                            text:m.mine?m.terse?"":m.statusText+" ·":!m.tall?(m.inner-m.arrowRoom-m.keysW-28-root.span(f13,"观影")-19<root.span(f13,m.statusLong)?m.statusText:m.statusLong):
                                !counts||root.span(f13,whole+most)<=space?whole:
                                root.span(f13,m.statusText+most)<=space?m.statusText:m.members.length+" 人"
                        }
                        HostKey {
                            id:hostKey;visible:m.mine;sheet:m;room:root.room;talk:root.talk;motion:root.cardMotion
                            readonly property bool stays:!deck.flying&&!root.fusing&&m.mine
                            onStaysChanged:if(!stays)close()
                        }
                        Txt {
                            anchors.verticalCenter:parent.verticalCenter;color:Theme.dim;font.pixelSize:13
                            visible:statusTitle.counts&&!m.mine&&root.span(f13,m.statusText+statusTitle.most)<=statusTitle.space
                            text:"· "+m.members.length+" 人"
                        }
                    }
                }
                Item {
                    id:roomTop;anchors.fill:parent;enabled:root.mateS<.5||m.joined;opacity:root.shade*m.bared;visible:opacity>0&&!m.covered&&!(m.paged&&!m.joined)
                    Rectangle {
                        visible:m.plan.title.tagX>=0;x:m.plan.title.tagX;height:22;width:root.span(f12,m.episode)+14;radius:7
                        y:m.plan.title.y+m.plan.title.tagLine*m.plan.title.step+(root.titleFace(m.plan.title.size).height-22)/2
                        color:Qt.alpha(Theme.bubble,.94)
                        Txt {anchors.centerIn:parent;text:m.episode;font.pixelSize:12;color:Theme.dim}
                    }
                    Item {
                        id:filmRow;objectName:"cardTitleRow";x:m.placeOf("facesX");y:m.placeOf("facesY");height:28
                        width:filmFaces.used+visitorCount.implicitWidth
                        visible:!(root.simple&&m.tall)
                        Faces {
                            id:filmFaces;stage:m;objectName:"cardFilmFaces";cinema:true
                            plain:m.joined;shown:(!root.simple||m.joined)&&root.room.online&&!(deck.side&&m.unfold>0)
                            readonly property real used:maximum>0&&(!root.simple||m.joined)?28+root.faceStep*(maximum-1)+8:0
                            maximum:Math.min(m.plan.faces,m.members.length);entries:m.members
                        }
                        Txt {id:visitorCount;objectName:"cardVisitors";x:filmFaces.used;height:28;font.pixelSize:13;text:m.plan.label
                            opacity:(deck.side?1-foyer.ramp(0,.35,m.unfold):1)*admitted.counted}
                    }
                    // On a wide home page everybody has a name, below a message if there is one.
                    CrewList {
                        id:homeCrew;objectName:"homeCrew";visible:m.homeNames;limit:24
                        readonly property real from:46+(m.noted?82:0)
                        width:m.crewWide(m.homeCopy);x:m.pad+m.copyWidth-width
                        y:from+Math.max(0,(m.height-112-from-tall)/2);room:m.homeNames?m.height-112-from:0
                        Behavior on y {enabled:root.cardMotion&&m.homeNames&&!root.fusing;NumberAnimation {duration:300;easing.type:Easing.OutCubic}}
                        talk:root.talk;motion:root.cardMotion
                        people:root.merged&&!deck.side?m.members.map(p=>Theme.roomIdentity(p,root.room,root.talk)):[]
                    }
                    // The merged card in the column keeps everybody's name on a plain card too.
                    CrewList {
                        objectName:"plainCrew";visible:root.simple&&m.tall
                        x:m.pad;y:148;width:m.inner;room:visible?m.height-148-116:0
                        talk:root.talk;motion:false
                        people:visible?m.members.map(p=>Theme.roomIdentity(p,root.room,root.talk)):[]
                    }
                    CrewList {
                        id:roomCrew;objectName:"roomCardCrew";visible:deck.side&&!root.simple&&m.unfold>0
                        x:m.pad;y:m.crewY;width:deck.slim-2*root.padding(deck.slim)
                        room:(m.joined?deck.full-m.height:deck.roomRest-m.height)+m.crewEnd-m.crewY
                        talk:root.talk;motion:root.cardMotion&&!root.fusing;unfold:m.unfold;says:root.standing
                        people:deck.side?m.members.map(p=>Object.assign({},Theme.roomIdentity(p,root.room,root.talk),{roomUid:p.uid})):[]
                        origin:(key,i)=>{
                            const at=people.findIndex(p=>String(p.uid??p.id)===key)
                            return at>=0&&at<filmFaces.maximum?Qt.point(filmRow.x-x+23*at,filmRow.y-y):null
                        }
                    }
                    Row {
                        visible:m.tall&&deck.speaking&&opacity>0&&width-9>0&&m.inner-filmRow.width>70
                        opacity:(1-foyer.ramp(0,.35,root.lj))*(1-m.talking)
                        x:m.width-m.pad-width;y:filmRow.y;height:28;spacing:6
                        Rectangle {anchors.verticalCenter:parent.verticalCenter;width:7;height:7;radius:3.5;color:deck.tone}
                        Txt {
                            anchors.verticalCenter:parent.verticalCenter;font.pixelSize:12;font.bold:true;color:deck.tone
                            width:Math.min(Math.ceil(implicitWidth),Math.max(0,m.inner-filmRow.width-24));text:deck.speaker?deck.speaker.name+" 正在说话":""
                        }
                    }
                    Btn {
                        id:copyInvite;objectName:"homeInvite";opacity:calm||root.listed?0:ready?1:.46;visible:opacity>0
                        readonly property bool calm:!root.room.online
                        Behavior on opacity {enabled:root.cardMotion;NumberAnimation {duration:165}}
                        MouseArea {anchors.fill:parent;enabled:parent.calm}
                        kind:"flat";fill:Qt.alpha(Theme.bubble,.94)
                        x:Math.round(m.placeOf("askX"));y:m.placeOf("askY");height:30;width:m.inviteW(m.plan.ask)
                        pixels:12;ink:copied.running?Theme.green:Theme.accent;symbol:copied.running?"check":"copy";size:14
                        readonly property bool viaChannel:!!root.room.mumble
                        text:!m.plan.ask?"":copied.running?"已复制":m.plan.ask
                        enabled:ready
                        readonly property bool ready:!viaChannel||(!root.talk.guard&&!root.talk.moving&&!!root.talk.channels?.some(c=>c.id===root.room.mumbleChannel))
                        tip:viaChannel?"复制 Mumble 频道链接，朋友进入同一频道后选择 Mumble 同步":"复制完整影厅邀请链接，仅分享给受邀成员"
                        onClicked:{
                            if(viaChannel){
                                if(!voice.copyChannelInvite(root.room.mumbleChannel))return
                            }else screening.copyInvite()
                            copied.restart()
                        }
                        Timer {id:copied;interval:1550}
                        onVisibleChanged:if(!visible)copied.stop()
                    }
                }
                // ---- what the two cards and the one have in common
                Item {
                    id:roomStay;anchors.fill:parent;enabled:roomTop.enabled;opacity:m.bared;visible:opacity>0
                    Repeater {
                        model:m.plan.title.lines.length
                        Marquee {
                            visible:!root.fusing&&!m.shifting
                            required property int index
                            objectName:index?"":"cardFilmTitle"
                            readonly property var plan:m.plan.title
                            x:plan.x;y:plan.y+index*plan.step
                            width:index===plan.lines.length-1?plan.last:plan.space
                            text:plan.lines[index]||"";font.bold:true;font.pixelSize:plan.size
                        }
                    }
                    // On the way the title is there once. It moves and changes its size.
                    Item {
                        id:titleTravel;visible:root.fusing||m.shifting
                        readonly property var a:!visible?null:root.fusing?m.titleAt(false):m.ends?.[0].title??null
                        readonly property var b:!visible?null:root.fusing?m.titleAt(true):m.ends?.[1].title??null
                        readonly property real far:root.fusing?root.blend:m.besideMove
                        readonly property real gone:root.fusing?1-root.ramp(.04,.42,root.seam):1-root.ramp(0,.5,m.beside)
                        readonly property real come:root.fusing?root.ramp(.56,1,root.seam):root.ramp(.5,1,m.beside)
                        // From below the poster it would cross it: it fades out here and in there.
                        readonly property bool leaps:root.fusing&&m.paged
                        function lerp(p,q){return leaps?far<.5?p:q:p+(q-p)*far}
                        Repeater {
                            model:Math.max(titleTravel.a?.lines.length??0,titleTravel.b?.lines.length??0)
                            Item {
                                id:strip
                                required property int index
                                readonly property var a:titleTravel.a
                                readonly property var b:titleTravel.b
                                readonly property string one:a?.lines[index]??""
                                readonly property string two:b?.lines[index]??""
                                readonly property real size:!a||!b?18:!two?a.size:!one?b.size:titleTravel.lerp(a.size,b.size)
                                function room(p,text){return p?Math.min(root.span(root.titleFace(p.size===15?18:p.size),text)*(p.size===15?15/18:1)+2,index===p.lines.length-1?p.last:p.space):0}
                                visible:!!a&&!!b
                                x:visible?titleTravel.lerp(a.x,b.x):0
                                y:visible?titleTravel.lerp(a.y,b.y)+index*titleTravel.lerp(one?a.step:b.step,two?b.step:a.step):0
                                width:!one?room(b,two):!two?room(a,one):titleTravel.lerp(room(a,one),room(b,two))
                                height:letters.height*letters.scale;clip:true
                                opacity:titleTravel.leaps?titleTravel.far<.5?(one?1-root.ramp(0,.2,titleTravel.far):0):two?root.ramp(.7,1,titleTravel.far):0:one&&two?1:one?titleTravel.gone:titleTravel.come
                                Txt {
                                    id:letters;transformOrigin:Item.TopLeft
                                    text:titleTravel.leaps?titleTravel.far<.5?strip.one:strip.two:strip.two.length>strip.one.length?strip.two:strip.one;font.bold:true;renderType:Text.QtRendering;elide:Text.ElideNone
                                    font.pixelSize:strip.visible?Math.max(strip.a.size,strip.b.size):18;scale:strip.size/font.pixelSize
                                    width:strip.width/scale
                                }
                            }
                        }
                    }
                    Item {
                        id:progress;objectName:"cardProgress";visible:root.time.ready&&shows>0
                        readonly property bool under:deck.side&&!(!m.tall&&!root.simple&&!root.chatR&&root.lr<.5&&m.printMiddle+m.printW*.75>m.height-111)
                        readonly property bool tiny:deck.side&&!m.tall&&deck.roomRest<246&&width<110
                        readonly property bool stackTimes:width<110&&!tiny
                        width:!root.fusing||!deck.side?under?m.inner:m.copyWidth:apart+(m.inner-apart)*root.blend
                        readonly property real apart:{
                            if(!root.fusing||!deck.side||root.simple)return m.inner
                            const q=m.rests[1]
                            return !root.chatR&&root.lr===0&&q.middle+q.w*.75>deck.roomRest-111?m.frame(false,true).copy:m.inner
                        }
                        // Beside the watch page it shrinks to the line of the wave and goes.
                        readonly property real shows:foyer.ramp(.2,.55,m.barShare)
                        readonly property real reach:foyer.ramp(.1,.9,m.barShare)
                        readonly property real thick:1.6+2.4*reach
                        // The sheet has its bar a little lower.
                        readonly property real low:m.height-(stackTimes?110:104)+(m.paged?10*(1-root.blend):0)
                        readonly property bool bare:m.joined&&root.levelJ<2     // no room for the times above the chat
                        x:m.pad;height:f12.height*(stackTimes?2:1)+10
                        y:low+(m.barTop+2-height-low)*(deck.side?m.talking:0)
                        opacity:shows*m.fresh*admitted.given
                        Txt {
                            id:elapsedTime;text:root.stamp(root.time.position);font.pixelSize:12;height:f12.height
                            opacity:foyer.ramp(.55,1,m.barShare)*(progress.bare?1-m.talking:1)
                        }
                        Txt {
                            visible:!progress.tiny;opacity:elapsedTime.opacity;height:f12.height;color:Theme.dim;font.pixelSize:12
                            x:progress.stackTimes?0:elapsedTime.implicitWidth;y:progress.stackTimes?f12.height:0
                            text:(progress.stackTimes?"":" / ")+root.stamp(root.time.duration)
                        }
                        Rectangle {
                            x:-m.pad*(1-progress.reach);width:m.width+(parent.width-m.width)*progress.reach
                            y:parent.height-2-height/2;height:progress.thick;radius:height/2
                            color:Theme.mix(voiceTrace.steady,Theme.mix(Theme.card,Theme.ink,.17),progress.reach)
                            Rectangle {
                                radius:parent.radius;color:Theme.accent;height:parent.height
                                width:parent.width*progress.reach*Math.max(0,Math.min(1,root.time.position/Math.max(1,root.time.duration)))
                            }
                        }
                    }
                }
                Item {
                    id:roomKeys;opacity:admitted.given;x:m.pad;y:m.height-54;width:m.lineWidth;height:38
                    readonly property bool playable:!!root.time.ready&&!!root.room.canControl
                    function row(one,width){
                        const exitText=one?"退出":m.leaveLabel
                        const chooseText=width<250||one&&width<335?"选片":root.room.leading?"选片放映":"选择本机片源"
                        const choose=playable?0:root.span(f14,chooseText)+(width>230?47:24)
                        const bar=root.roomKeys(width-choose-(one?0:m.askLow),width,playable,one,exitText,root.time.playing?"暂停":"播放",root.mateR>.5,!one&&!root.exitWords)
                        return {exitText,chooseText,choose,bar,wide:width>230,main:playable?bar.play?bar.playW:38:choose,
                            next:(bar.play?bar.playW:38)+bar.next,second:bar.source?bar.sourceW:bar.side,tall:bar.source?38:bar.side,
                            words:bar.play?1:0,more:bar.source?1:0}
                    }
                    readonly property var now:row(m.combined,root.fusing?frameLine(m.joined):width)
                    function frameLine(one){const f=m.frame(one,m.standsBeside(one));return deck.side?f.inner:f.copy}
                    // Play and film stay on the card while it changes, only their size moves.
                    readonly property var ends:root.fusing?[row(false,frameLine(false)),row(true,frameLine(true))]:null
                    function glide(key){return ends?ends[0][key]+(ends[1][key]-ends[0][key])*root.blend:now[key]}
                    readonly property string exitText:now.exitText
                    readonly property string chooseText:now.chooseText
                    readonly property real choose:now.choose
                    readonly property var bar:now.bar
                    Btn {objectName:"homeChooseSource";visible:!roomKeys.playable;text:roomKeys.chooseText;opacity:m.fresh
                        symbol:roomKeys.now.wide?"play":"";size:16;width:roomKeys.glide("main");height:38
                        kind:"primary";x:beside(width)*root.easeBoth(1-roomKeys.plays)*(m.besideNow?1:0);onClicked:source.need().open()
                        function beside(w){return roomKeys.beside(w)}}
                    // Beside the watch page it stands at the left of the exit.
                    function beside(w){return Math.max(0,width-roomExit.width-8-w)}
                    // Beside the watch page the player bar has the play key.
                    readonly property real plays:1-root.mateR
                    Btn {id:playButton;objectName:"cardPlay";visible:roomKeys.playable&&roomKeys.plays>0;enabled:!root.besideRoom;quiet:true;kind:"primary";height:38;width:roomKeys.glide("main")
                        symbol:root.time.playing?"pause":"play";size:16;words:roomKeys.glide("words");opacity:m.fresh*foyer.ramp(.4,1,roomKeys.plays)
                        text:!words?"":root.time.playing?"暂停":"播放";tip:"同步给全厅";onClicked:screening.toggle()}
                    HeadKey {objectName:"cardSource";awake:m.awake;waits:root.besideRoom;shade:m.fresh;ink:Theme.ink;visible:roomKeys.playable;symbol:"film";kind:"normal";size:words>.5?16:18;words:roomKeys.glide("more");text:words?"换片源":"";tip:"更换片源";y:0
                        x:roomKeys.glide("next")*root.easeBoth(roomKeys.plays)+roomKeys.beside(width)*(1-root.easeBoth(roomKeys.plays));width:roomKeys.glide("second");height:roomKeys.glide("tall")
                        anchors.verticalCenter:parent.verticalCenter;onClicked:source.need().open()}
                    CardKeys {
                        id:roomExit;anchors.right:parent.right;opacity:root.shade;visible:!m.covered;talk:root.talk;shell:root.shell;sheet:m
                        audio:roomKeys.bar.audio;side:roomKeys.bar.side;gap:roomKeys.bar.gap;parting:roomKeys.bar.parting
                        words:side===38&&roomKeys.bar.need+roomKeys.choose+(root.talk.mic?0:47)+(root.talk.deaf?47:0)<=roomKeys.width
                        exitName:"homeLeaveHall";exitTip:m.combined?"退出选项":m.leaveLabel
                        exitLabel:roomKeys.bar.named?roomKeys.exitText:""
                        onLeave:if(m.combined)exitMenu.need().popup();else root.leaveHall()
                        Later {
                            id:exitMenu;owner:roomExit
                            ActionMenu{popupType:desk.embedding.active?Popup.Window:Popup.Item
                                MenuItem {text:"切换频道";onTriggered:root.chooseVoice()}
                                MenuItem {text:root.talk.mic?"关闭麦克风":"打开麦克风";visible:!roomExit.audio;height:visible?implicitHeight:0;onTriggered:if(!root.talk.guard)voice.setMic(!root.talk.mic)}
                                MenuItem {text:root.talk.deaf?"开启耳机":"关闭耳机";visible:!roomExit.audio;height:visible?implicitHeight:0;onTriggered:voice.setDeaf(!root.talk.deaf)}
                                MenuItem{text:"只退出语音";onTriggered:root.leaveAudio()}
                                MenuItem{text:root.room.host&&root.room.members?.length>1?"结束影厅，保留语音":"只退出影厅";onTriggered:root.leaveHall()}
                                MenuItem{text:"同时退出";onTriggered:desk.roomMenu("leaveBoth")}
                            }
                        }
                    }
                }
            }
        }
        Item {
            id:hallTalk;objectName:"roomCardTalk"
            readonly property bool typing:!!hallBox.item?.typing||!!channelBox.item?.typing
            readonly property real late:root.ramp(.42,1,m.joined?root.tj:root.tr)
            // The two conversations of the merged card, one field for each. A field
            // never changes its receiver, so no text can go the wrong way.
            property real way:m.joined&&root.aimVoice?1:0
            Behavior on way {enabled:root.cardMotion&&hallTalk.visible;NumberAnimation {duration:230;easing.type:Easing.OutCubic}}
            x:m.pad;y:m.talkTop+10*(1-late);width:m.inner;height:m.keysTop-m.talkTop
            visible:deck.side&&(m.joined?root.tj:root.tr)>0&&!m.covered&&m.laid>0;opacity:late*root.shade*m.laid
            onTypingChanged:{root.measureR();root.measureJ()}
            readonly property bool composing:!!hallBox.item?.composing||!!channelBox.item?.composing
            onComposingChanged:{Qt.callLater(root.measureR);Qt.callLater(root.measureJ)}
            readonly property bool aimed:m.joined&&root.aimVoice
            function turn(keep){
                root.turnAim()
                if(keep)Qt.callLater(()=>{const box=root.aimVoice?channelBox.item:hallBox.item;if(box)box.type()})
            }
            Loader {
                id:hallBox;width:parent.width;height:parent.height;x:-12*hallTalk.way;active:hallTalk.visible;visible:hallTalk.way<1||!hallTalk.aimed;opacity:1-hallTalk.way;enabled:!hallTalk.aimed
                sourceComponent:CardChat {
                    sheet:m;talk:root.talk;entries:screening.messages;line:root.shell.roomTalk??null;hint:"发到影厅"
                    twoWay:m.joined&&root.pageChat!=="voice";news:(root.talk.channelBadge||0)>0;onTurned:keep=>hallTalk.turn(keep)
                }
            }
            Loader {
                id:channelBox;width:parent.width;height:parent.height;x:12*(1-hallTalk.way);active:hallTalk.visible&&m.joined;visible:hallTalk.way>0||hallTalk.aimed;opacity:hallTalk.way;enabled:hallTalk.aimed
                sourceComponent:CardChat {
                    sheet:m;talk:root.talk;entries:root.jointWhispers?voice.messages:voice.channelMessages;channelOnly:!root.jointWhispers;drafts:root.shell.voiceDrafts??null
                    hint:root.jointWhispers?"写私信":"发到语音频道";whisper:root.jointWhispers?root.whisperName:"";onWhisperEnded:root.leaveWhisper()
                    twoWay:!root.jointWhispers;news:(root.shell.roomTalk?.unread||0)>0;onTurned:keep=>hallTalk.turn(keep)
                }
            }
        }
        // ---- beside the watch page: the film, the invitation and how well everybody is in step
        Item {
            id:roomSheet;objectName:"roomCardSheet"
            readonly property real u:m.joined?0:root.mateS
            readonly property real k:root.easeBoth(u)
            readonly property real late:foyer.ramp(.42,1,u)
            readonly property real first:foyer.ramp(0,.12,u)
            readonly property real end:(root.fusing?deck.roomRest:m.height)-62
            // 1: with the play key, the time and the bar, which take some height.
            readonly property real own:1-root.easeBoth(root.mateR)
            readonly property bool alone:!root.besideRoom
            // The poster is the card. It takes its height first, then the names of the
            // members, and what is left is shared out evenly. `low` puts a very low card's
            // poster at the right, `roomy` adds the list. Both limits have some play.
            readonly property real tall:Math.max(200,root.fusing?deck.roomRest:m.height)
            readonly property real big:Math.min(240,m.inner*.99)
            property bool low:false
            property bool roomy:false
            readonly property bool listed:!alone&&root.listed
            readonly property string measures:deck.roomRest+" "+m.inner+" "+alone+" "+listed
            function measure(){
                const h=deck.roomRest
                low=h<(low?270:258)+(alone?36:0)
                roomy=!low&&!listed&&h>=big+(roomy?228:242)+(alone?46:0)
            }
            onMeasuresChanged:measure()
            Component.onCompleted:measure()
            property real c:low?0:1
            property real b:roomy?1:0
            Behavior on c {enabled:root.cardMotion&&roomSheet.u===1;NumberAnimation {duration:280;easing.type:Easing.InOutCubic}}
            Behavior on b {enabled:root.cardMotion&&roomSheet.u===1;NumberAnimation {duration:280;easing.type:Easing.InOutCubic}}
            property real names:roomy?sheetCrew.tall:0
            Behavior on names {enabled:root.cardMotion&&roomSheet.u===1;NumberAnimation {duration:205;easing.type:Easing.OutCubic}}
            function mix(p,q,n){return p+(q-p)*n}
            function clamp(n,p,q){return Math.max(p,Math.min(q,n))}
            readonly property real rows:own*mix(mix(26+20*clamp((tall-236)/20,0,1),54,c),46,b)
            readonly property real side:clamp(tall-rows-96-14*(1-own),64,150)      // the poster at the right
            readonly property var at:{
                const top=42,free=tall-rows-54-top,p0=side
                const pa=clamp(free-30-mix(33,24,own),80,listed?Math.min(300,m.inner*1.11):big),pb=clamp(free-75-names,big,Math.max(big,Math.min(300,m.inner*1.11))),p1=mix(pa,pb,b),p=mix(p0,p1,c)
                const gap=mix((free-30-pa)/3,Math.max(8,(free-42-names-pb)/3),b),y1=top+gap,n1=y1+p1+gap
                return {h:p,w:p/1.5,x:mix(m.width-m.pad-p0/1.5,(m.width-p/1.5)/2,c),y:mix(top+(free-p0)/2,y1,c),name:mix(top+(free-30-36*own)/2,n1,c),
                    space:mix(m.inner-p0/1.5-14,mix(m.inner,m.inner-askW-10,b),c),mid:c*(1-b),list:n1+42}
            }
            readonly property int size:low?(m.inner<230?18:20):roomy||m.inner<230?20:22
            readonly property real posterW:at.w
            readonly property real posterH:at.h
            readonly property real barY:tall-70
            readonly property string clock:root.stamp(root.time.position)
            readonly property string length:" / "+root.stamp(root.time.duration)
            // The invitation. Beside the watch page it stands at the left end of the last
            // row, else above the bar; in a low card below the name, with the list beside it.
            readonly property bool below:!roomy
            readonly property real askSpace:!below?m.inner*.5:alone?(low?m.inner-side/1.5-14:m.inner-root.span(f12,"0:00:00"+length)-12):
                m.inner-(root.exitWords?106:38)-54-(roomKeys.playable?0:roomKeys.choose+8)
            readonly property string ask:{
                const full=copyInvite.viaChannel?"频道邀请":root.room.inviteMark?"邀请码 ··"+root.room.inviteMark:"邀请"
                return m.inviteW(full)<=askSpace?full:m.inviteW("邀请")<=askSpace?"邀请":""
            }
            readonly property real askW:ask?m.inviteW(ask):below&&!alone?38:30
            // A list in several columns has no room for the numbers: the name tells them.
            readonly property var told:roomy&&sheetCrew.fit?.columns===1?[]:root.lagging
            // For the fusion: the name leaves from here.
            readonly property var title:{
                const w=Math.min(at.space,root.span(root.titleFace(size),m.filmText))
                return {x:m.pad+(at.space-w)/2*at.mid,y:at.name+(30-root.titleFace(size).height)/2,size,step:0,space:at.space,last:at.space,lines:[m.filmText]}
            }
            x:1;y:1;width:m.width-2;height:end-1;visible:u>0&&m.laid>0;opacity:root.shade*m.laid
            // The first line stays free: it folds the card and has keys of its own.
            MouseArea {anchors.fill:parent;anchors.topMargin:46;enabled:roomSheet.u>.5}
            Item {
                x:-1;y:-1;width:m.width;height:roomSheet.end;enabled:roomSheet.u>.5
                Sign {film:true;x:m.pad;y:15;opacity:roomSheet.late*(1-roomSheet.own)}
                Txt {id:sheetHead;x:m.pad+28;y:14;height:24;text:"同步观影";font.pixelSize:13;color:Theme.dim;opacity:roomSheet.first*(1-roomSheet.own)}
                Row {
                    id:roomState
                    readonly property int away:root.lagging.length
                    readonly property string whole:away?away+" 人没跟上":root.time.ready?"全员同步":m.statusText
                    x:m.width-m.pad-width;y:14;height:24;spacing:5;opacity:roomSheet.late*(1-roomSheet.own);visible:opacity>0
                    Rectangle {anchors.verticalCenter:parent.verticalCenter;width:6;height:6;radius:3;color:syncWord.color}
                    Txt {id:syncWord;anchors.verticalCenter:parent.verticalCenter;font.pixelSize:13;color:parent.away?root.amber:Theme.green
                        text:m.width-m.pad-m.keysW-root.span(f13,parent.whole)-11>sheetHead.x+sheetHead.implicitWidth+6||!root.time.ready?parent.whole:parent.away?parent.away+" 人":"同步"}
                }
                Item {
                    readonly property real w:m.printW+(roomSheet.posterW-m.printW)*roomSheet.k
                    x:m.width-m.printEdge-m.printW+(roomSheet.at.x-m.width+m.printEdge+m.printW)*roomSheet.k
                    y:m.printMiddle-m.printH/2+(roomSheet.at.y-m.printMiddle+m.printH/2)*roomSheet.k
                    width:w;height:w*1.5;opacity:roomSheet.first;visible:!root.fusing
                    Item {
                        readonly property bool leans:printSway.tilted&&printSway.aside
                        anchors.fill:parent;anchors.margins:-2;layer.enabled:leans;layer.smooth:true;scale:leans?1+.025*printSway.k:1
                        transform:[
                            Rotation {origin.x:roomSheet.posterW/2+2;origin.y:roomSheet.posterH/2+2;axis {x:1;y:0;z:0}angle:-7*printSway.y_},
                            Rotation {origin.x:roomSheet.posterW/2+2;origin.y:roomSheet.posterH/2+2;axis {x:0;y:1;z:0}angle:7*printSway.x_}
                        ]
                        Item {
                            anchors.fill:parent;anchors.margins:2
                            Rectangle {anchors.fill:parent;radius:7;color:foyer.ivory;border.color:foyer.passLine}
                            Cover {
                                anchors.fill:parent;anchors.margins:2;visible:roomSheet.visible
                                poster:roomSheet.visible?foyer.printed.poster||"":"";still:roomSheet.visible?foyer.printed.banner||"":"";title:foyer.printed.title||""
                            }
                            PrintShine {sway:printSway}
                            Rectangle {anchors.fill:parent;radius:7;color:"transparent";border.width:2;border.color:foyer.ivory}
                        }
                    }
                }
                FilmSign {
                    objectName:"cardFilmSign";visible:!root.fusing;opacity:roomSheet.late
                    x:m.pad;y:roomSheet.at.name;width:roomSheet.at.space;size:roomSheet.size;mid:roomSheet.at.mid
                    film:m.filmText;episode:m.episode;late:roomSheet.told;talk:root.talk;room:root.room;amber:root.amber
                    motion:root.cardMotion&&root.mateS===1
                    onOpened:if(typeof root.shell.syncDetails==="function")root.shell.syncDetails()
                }
                Btn {
                    objectName:"sheetInvite";visible:opacity>.01
                    readonly property real low:roomSheet.mix(m.height-54,roomSheet.mix(roomSheet.at.name+36,roomSheet.barY-36,roomSheet.c),roomSheet.own)
                    readonly property real aside:Math.max(roomSheet.b,roomSheet.c*roomSheet.own)
                    x:Math.round(roomSheet.mix(m.plan.askX,roomSheet.mix(m.pad,m.width-m.pad-width,aside),roomSheet.k))
                    y:roomSheet.mix(m.plan.askY,roomSheet.mix(low,roomSheet.at.name,roomSheet.b),roomSheet.k)
                    width:roomSheet.askW;height:roomSheet.mix(30,roomSheet.mix(38,30,Math.max(roomSheet.b,roomSheet.own)),roomSheet.k);kind:"flat";fill:Theme.btn;pixels:12;size:14
                    symbol:copyInvite.symbol;ink:copyInvite.ink;text:!roomSheet.ask?"":copyInvite.symbol==="check"?"已复制":roomSheet.ask;tip:copyInvite.tip;enabled:copyInvite.ready
                    opacity:roomSheet.first*copyInvite.opacity*(1-Math.sin(Math.PI*roomSheet.k))*(1-Math.pow(Math.sin(Math.PI*roomSheet.b),2))*(1-Math.pow(Math.sin(Math.PI*roomSheet.own),2))*
                        (1-roomSheet.own*Math.pow(Math.sin(Math.PI*roomSheet.c),2));onClicked:copyInvite.clicked()
                    MouseArea {anchors.fill:parent;enabled:copyInvite.calm}
                }
                // What the page beside it does not show: how far the film is.
                Item {
                    objectName:"sheetProgress";x:m.pad;y:roomSheet.barY-24;width:m.inner;height:28
                    visible:root.time.ready&&!root.fusing&&opacity>0;opacity:roomSheet.late*foyer.ramp(.5,1,roomSheet.own)
                    Row {
                        visible:roomSheet.tall>236;height:f12.height
                        Txt {text:roomSheet.clock;font.pixelSize:12;height:f12.height}
                        Txt {text:roomSheet.length;font.pixelSize:12;height:f12.height;color:Theme.dim}
                    }
                    Rectangle {
                        y:22;width:parent.width;height:4;radius:2;color:Theme.mix(Theme.card,Theme.ink,.17)
                        Rectangle {height:4;radius:2;color:Theme.accent;width:parent.width*Math.max(0,Math.min(1,root.time.position/Math.max(1,root.time.duration)))}
                    }
                }
                MouseArea {anchors.fill:sheetCrew;enabled:sheetCrew.visible;cursorShape:Qt.PointingHandCursor;onClicked:if(typeof root.shell.syncDetails==="function")root.shell.syncDetails()}
                CrewList {
                    id:sheetCrew;objectName:"sheetCrew";x:m.pad;y:roomSheet.at.list;width:m.inner;height:tall
                    visible:roomSheet.b>0&&opacity>0;opacity:foyer.ramp(.5,1,roomSheet.b)*(roomSheet.u===1?1:roomSheet.late)
                    room:deck.roomRest-166-roomSheet.big-(roomSheet.alone?46:0);talk:root.talk;motion:root.cardMotion&&root.mateS===1;says:root.standing
                    // Who is out of step comes first, so that nobody late is left out.
                    people:!roomSheet.visible&&!roomSheet.roomy?[]:m.members.map(p=>Object.assign({},Theme.roomIdentity(p,root.room,root.talk),{roomUid:p.uid}))
                        .map((p,i)=>({p,i,late:root.lagging.findIndex(q=>q.key===String(p.roomUid))}))
                        .sort((a,b)=>(a.late<0?99:a.late)-(b.late<0?99:b.late)||a.i-b.i).map(q=>q.p)
                }
            }
        }
        HeadKey {
            objectName:"foldRoomCard";visible:deck.side&&root.foldable&&!m.covered;shade:root.shade;x:m.keysX;awake:m.awake
            symbol:"down";rotation:180;tip:"折叠卡片，也可以双击卡片顶端";onClicked:root.foldCard(root.merged?"Joint":"Room",true)
        }
        MessageNote {
            id:filmNote;objectName:"filmNote";z:5;news:root.news;keys:!root.merged?["room"]:root.hallSays?["voice","room"]:["voice","room","private"];sticky:!deck.side;motion:root.cardMotion
            allowed:root.notes&&!!root.room.online&&!root.fusing&&!(root.docked&&(root.merged?root.foldJoint:root.foldRoom));opacity:deck.turned*root.shade
            pill:!deck.side&&m.notePill
            x:deck.side?8:m.plan.spread?m.plan.facesX-24-width:m.pad+m.copyWidth-width;y:deck.side?8:m.noteY;width:deck.side?m.width-16:m.noteW
            onOpened:(key,peer)=>{stop();root.shell.openTalk(key,peer)}
        }
        TalkKey {
            objectName:"roomTalkKey";visible:deck.side&&(m.joined?root.canTalkJ:root.canTalkR)&&!m.covered;shade:root.shade;awake:m.awake
            x:m.keysX-26;open:m.joined?root.chatJ:root.chatR
            count:(root.shell.roomTalk?.unread||0)+(m.joined?root.talk.channelBadge||0:0);onClicked:root.talkKey(m.joined?"Joint":"Room",open)
        }
        CardBar {
            objectName:"roomCardBar";shell:root.shell;anchors.fill:parent;visible:deck.side&&folded>0;folded:m.joined?root.fj:root.fr;bare:root.melting;shade:root.shade
            movie:true;both:m.joined;talk:root.talk;room:root.room;time:root.time;art:root.art;film:m.filmText+(m.episode?"  "+m.episode:"")
            speaker:deck.speaker;tone:deck.tone;timeless:root.besideRoom
            readonly property string words:root.barNote(m.joined?"joint":"room")
            note:words?words:!root.besideRoom||m.joined?"":root.lagging.length?root.lagging[0].name+" "+root.lagging[0].text+(root.lagging.length>1?"，另有 "+(root.lagging.length-1)+" 人":""):m.members.length+" 人已对齐"
            noteInk:words?Theme.accent:root.lagging.length?root.amber:Theme.green
            onUnfold:root.unfold(root.merged?"Joint":"Room")
        }
        Grip {pair:-1;start:true}
    }
    VoiceWave {
        id:voiceTrace;objectName:"homeVoiceWave"
        info:root.talk;visible:root.showVoice&&!root.simple&&shows>0&&(!deck.side||(root.blend>.5?root.fj:root.fv)<.5)
        animate:root.cardMotion&&root.showVoice&&(root.docked||root.viewportBottom>y&&root.viewportTop<y+height)
        readonly property real unison:root.blend
        // How much of the line is left while the merged card shares it.
        readonly property real shows:(root.blend>.5?foyer.ramp(.2,.55,m.waveShare):1-root.mateV)
        // Where the line rests: on the page, in the column, alone and merged.
        readonly property real way:foyer.ramp(.3,.7,deck.up)
        function between(a,b){return a+(b-a)*way}
        // On a wide home page the merged line leaves the right side to the names.
        readonly property real names:m.homeNames?m.crewWide(m.homeCopy)+16:0
        taper:names?110*unison:0
        property real rows:v.named?crew.rows:0
        Behavior on rows {enabled:root.cardMotion&&root.docked&&deck.t===1;NumberAnimation{duration:180;easing.type:Easing.OutCubic}}
        readonly property real dockTop:rows?88+36*rows:112
        readonly property real dockFoot:v.height-(rows?58:80)+(dockTop+58-v.height+(rows?58:80))*root.easeBoth(root.tv)
        readonly property real pageIdle:v.height*.5+14+(root.online&&!root.simple&&!v.wide?8:0)
        property real settled:root.online?1:0
        NumberAnimation {id:letGo;target:voiceTrace;property:"settled";to:0;duration:420;easing.type:Easing.InOutCubic}
        Connections {target:root;function onOnlineChanged(){letGo.stop();if(root.online||!root.cardMotion||!root.docked)voiceTrace.settled=root.online?1:0;else letGo.start()}}
        readonly property real idleY:between(pageIdle,v.height*.5+14+((dockTop+dockFoot)/2-v.height*.5-14)*settled*(root.simple?0:1))
        readonly property real idleH:between(Math.min(136,v.height*.44),Math.min(136,v.height*.44,root.online?Math.max(30,dockFoot-dockTop):136))
        readonly property real pageTop:128
        readonly property real centre:between((pageTop+m.height-108)/2,m.lineY)
        readonly property real joinedH:between(Math.min(64,m.height-102-pageTop),m.lineH)
        width:Math.max(0,v.width+(deck.width-v.width-between(m.printW+m.printEdge+names,0))*unison)
        height:idleH*(1-unison)+joinedH*unison
        y:idleY*(1-unison)+centre*unison-height/2
        z:unison>.42?2:0
        opacity:(root.merged||root.room.online?1:1-unison)*Math.max(.15,1-Math.sin(Math.PI*unison))*shows
    }
    Txt {
        objectName:"cardSpeaker";z:3;visible:deck.speaking&&!v.guard&&!(deck.side&&(m.joined||v.named))&&voiceTrace.visible&&!(!m.joined&&y+height>v.height-62)
        x:voiceTrace.x+12;width:Math.max(0,voiceTrace.width-24)
        y:voiceTrace.y+voiceTrace.height/2+(m.joined?22:Math.min(56,v.height*.12))
        color:deck.tone;font.pixelSize:12;font.bold:true;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter
        text:deck.speaker?"● "+deck.speaker.name+" 正在说话":""
        opacity:voiceTrace.opacity*root.shade
    }
    // The name of the channel, on its way from one card to the other.
    Row {
        id:nameTravel;objectName:"cardNameTravel";z:3;visible:root.fusing&&root.online;spacing:5
        function lerp(p,q){return p+(q-p)*root.blend}
        readonly property bool folded:deck.side&&root.foldVoice
        readonly property int big:folded?15:v.titleSize
        readonly property real pixels:lerp(big,14)
        x:lerp(folded?52:v.pad,root.padding(deck.side?deck.slim:deck.wide)+28)
        y:lerp(folded?21:v.titleY+v.titleH/2,26)-height/2;height:28
        Item {
            width:Math.max(0,Math.min(nameText.implicitWidth*nameText.scale,nameTravel.lerp(nameTravel.folded?v.width-140:channelButton.width-23,
                deck.side?m.frame(true,true).inner-28-m.arrowRoom-24:280)));height:28;clip:true
            Txt {
                id:nameText;text:root.talk.room||"";font.bold:true;font.pixelSize:20;renderType:Text.QtRendering
                transformOrigin:Item.Left;scale:nameTravel.pixels/font.pixelSize;height:28
                width:implicitWidth*scale<=parent.width+.5?implicitWidth:parent.width/scale
            }
        }
        Icon {anchors.verticalCenter:parent.verticalCenter;name:"down";size:17;tint:Theme.accent;opacity:nameTravel.folded?root.ramp(.56,1,root.seam):1}
    }
    // While the pointer is on the rings the edges of both cards light up.
    CardHalo {
        objectName:"cardHalo";z:7;width:visible?deck.width:0;height:visible?deck.height:0
        strength:rings.visible?rings.hover*(1-root.ramp(0,.3,root.seam)+root.ramp(.8,1,root.seam)):0
        seam:root.seam;lie:!deck.upright;gap:deck.gap;cut:deck.upright?v.height:deck.homeLeft
        neck:rings.neck;bend:rings.bend;at:Qt.point(rings.x+rings.width/2,rings.y+rings.height/2)
    }
    // The gap between the cards of the column can be dragged, like the one between the
    // cards of the home page. Pulled well past the smallest height a card folds.
    MouseArea {
        id:seamGrip;objectName:"cardSeam";z:4
        readonly property bool ready:deck.side&&!deck.flying&&deck.pair&&root.seam===0&&!root.merged&&!root.foldVoice&&!root.foldRoom&&root.fv===0&&root.fr===0
        visible:ready;y:v.height-1;width:deck.width;height:deck.gap+2
        property real was:.5
        property real wanted:0
        property real from:0
        property string goal:""
        readonly property bool lit:containsMouse||pressed
        cursorShape:Qt.SplitVCursor;hoverEnabled:true;preventStealing:true
        ToolTip.visible:containsMouse&&!pressed;ToolTip.delay:700;ToolTip.text:"上下拖动改变高度，双击恢复一样高"
        onPressed:mouse=>{was=root.part;wanted=deck.voiceHalf;from=mapToGlobal(mouse.x,mouse.y).y;goal=""}
        onPositionChanged:mouse=>{
            if(!pressed)return
            const y=mapToGlobal(mouse.x,mouse.y).y,all=deck.shared,low=deck.least
            wanted+=y-from;from=y
            goal=wanted<low-70?"Voice":wanted>all-low+70?"Room":""
            const h=Math.max(low,Math.min(all-low,wanted))
            root.setPart(Math.abs(h-all/2)<8?.5:h/all,false)
        }
        onReleased:{
            const end=goal
            goal=""
            if(end){root.setPart(was,false);root.foldCard(end,true)}
            else if(root.part!==was)root.setPart(root.part,true)
        }
        onCanceled:{goal="";root.setPart(was,false)}
        onDoubleClicked:root.setPart(.5,true)
        Repeater {
            model:2
            Rectangle {
                required property int index
                x:(index?parent.width*.75:parent.width*.25)-width/2;anchors.verticalCenter:parent.verticalCenter
                width:Math.min(46,parent.width*.18);height:3;radius:1.5;color:seamGrip.pressed?Theme.accent:Theme.bareDim
                opacity:seamGrip.lit?1:0
                Behavior on opacity {enabled:!Theme.still;NumberAnimation {duration:120}}
            }
        }
        Rectangle {
            objectName:"cardSeamHint";visible:!!seamGrip.goal;color:Theme.brand;height:34;radius:17
            width:Math.min(seamWord.implicitWidth+28,parent.width-16);anchors.horizontalCenter:parent.horizontalCenter
            y:seamGrip.goal==="Voice"?-52:32
            Txt {id:seamWord;anchors.centerIn:parent;font.pixelSize:Theme.textSmall;color:Theme.brandText;text:seamGrip.goal==="Voice"?"松开，收起语音卡片":"松开，收起影厅卡片"}
        }
    }
    RingKey {
        id:rings;objectName:"cardRings";z:6
        // In the middle between the cards, or at the head of the one card.
        readonly property bool home:!deck.upright
        readonly property real way:root.easeBoth(Math.max(0,Math.min(1,(root.seam-.2)/.76)))
        readonly property real fromX:home?deck.homeLeft+deck.gap/2:deck.width/2
        readonly property real fromY:home?deck.pageH/2:v.height+deck.gap/2
        property real presence:root.mergeable?1:0
        Behavior on presence {enabled:root.cardMotion;NumberAnimation {duration:165}}
        seam:root.seam;lie:home;turn:flight?flight.turn:home?0:90*(1-way);united:root.merged
        start:root.simple?Theme.sheet:Theme.mix(Theme.sheet,Theme.logoGreen,home?.085:.0425)
        width:root.seam>=.5?26:home?30:44;height:root.seam>=.5?26:home?44:30
        // Between the pages they stay the same two rings: from between the cards at
        // the right round the corner of the voice card to its foot, green always
        // towards that card. In the one card they stay in its head.
        readonly property var flight:{
            if(!deck.flying||root.seam>0||deck.wide<620||!deck.pair)return null
            const half=deck.gap/2,R=v.width+half,F=v.height+half,c=25,bend=c*Math.PI/2
            const d1=F-c-v.height/2,d2=R-c-deck.slim/2,go=deck.up*(d1+bend+d2),q=Math.max(0,Math.min(1,(go-d1)/bend))*Math.PI/2
            return {x:R-c+c*Math.cos(q)-Math.max(0,go-d1-bend),y:F-c+c*Math.sin(q)+Math.min(0,go-d1),
                turn:90*root.easeBoth(Math.max(0,Math.min(1,(go-d1+70)/(bend+140))))}
        }
        property real waist:1
        NumberAnimation {id:waistMove;target:rings;property:"waist";from:0;to:1;duration:180;easing.type:Easing.OutCubic}
        readonly property bool aloft:deck.flying
        onAloftChanged:if(!aloft&&root.cardMotion)waistMove.restart();else{waistMove.stop();waist=1}
        span:aloft?1-root.ramp(0,.1,root.docked?deck.t:1-deck.t):waist
        x:(flight?flight.x:fromX+(deck.rise(root.padding(deck.wide),root.padding(deck.slim))+11-fromX)*way)-width/2
        y:(flight?flight.y:fromY+(26-fromY)*way)-height/2
        opacity:presence
        visible:opacity>0&&root.showVoice&&root.showRoom&&!(deck.side&&root.seam===1&&(root.fj>0||filmNote.on))
        enabled:root.mergeable&&!deck.flying
        onClicked:root.joinOrPart()
    }
    }
    Repeater {
        model:StableRows {id:cardRows;keyField:"key";entries:root.cells}
        // The place on the home page. The card itself moves on to the second page of
        // the side bar and back, like the two session cards.
        Item {
            id:place
            required property string rowKey
            required property int index
            readonly property int row:Math.floor(index/root.columns)
            x:root.lowerX(index);width:root.lowerWidth(index);height:root.lowerH
            y:root.secondY+row*(height+root.gap)
        Panel {
            id:moduleCard
            readonly property string rowKey:place.rowKey
            readonly property int index:place.index
            readonly property var entry:cardRows.byKey[rowKey]
            readonly property int page:entry?.page??-1
            readonly property int col:index%root.columns
            readonly property int rowSize:root.rowCount(index)
            // The quick keys belong to the home page only.
            readonly property bool roams:rowKey!=="quick"&&!!root.slot?.modules
            readonly property bool aloft:deck.flying&&(roams||rowKey==="quick"&&!!root.slot?.modules)
            readonly property bool aside:!aloft&&roams&&root.docked
            readonly property bool awake:aside?root.slot.turn>0&&root.slot.visible&&!Theme.still&&!root.simple&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden&&root.shell.channelsShown!==false:
                root.motion&&visible&&root.viewportBottom>place.y&&root.viewportTop<place.y+height
            objectName:"homeCell-"+rowKey
            CardContext {cardKey:moduleCard.rowKey}
            parent:aloft?root.shell.flightLayer:aside?root.slot.modules:place
            // Its place in the side bar. The library has a list there instead of this card.
            readonly property var spot:roams&&root.slot.placeOf?root.slot.placeOf(rowKey):({y:0,h:place.height,shut:false,gone:false})
            readonly property bool listed:roams&&page===0&&!!root.slot.listed
            readonly property bool row:aside&&spot.shut
            readonly property real dockH:spot.h
            readonly property var flight:{
                if(!aloft)return null
                const E=deck.mix(deck.across,deck.column),gone=rowKey==="quick",base=16-root.shell.homeScroll
                const w=gone?Math.max(60,place.width*(1-deck.u)):place.width+(deck.slim-place.width)*deck.u
                const h=gone?place.height:deck.rise(place.height,dockH)
                const x=!col&&!gone?16+place.x+(deck.sideX-16-place.x)*deck.u:
                    E-deck.mix(16,deck.edge)-(root.width-place.x-place.width)*(1-deck.u)-w
                // Always below the cards that come down.
                const foot=deck.y-root.shell.headSize+deck.height+root.gap+place.row*(place.height+root.gap)*(1-deck.up)
                const y=Math.max(foot,deck.rise(base+place.y,root.slot.leafHeight+deck.sideY)-deck.lift)+(gone?0:(spot.gone?0:spot.y)*deck.up)
                return {x:root.shell.navSize+x,y:root.shell.headSize+y,w,h}
            }
            x:flight?flight.x:0
            y:flight?flight.y:aside?spot.y:0
            width:flight?flight.w:aside?root.slot.modules.width:place.width
            height:flight?flight.h:aside?dockH:place.height
            opacity:aloft?rowKey==="quick"?1-root.ramp(0,.35,deck.t):spot.gone||listed?1-root.ramp(.6,.95,deck.t):1:aside&&(listed||spot.gone)?0:1
            visible:opacity>0
            Behavior on y {enabled:moduleCard.aside&&moduleCard.awake&&!moduleCard.listed;NumberAnimation {duration:380;easing.type:Easing.OutCubic}}
            Behavior on height {enabled:moduleCard.aside&&moduleCard.awake&&!moduleCard.listed;NumberAnimation {duration:380;easing.type:Easing.OutCubic}}
            Btn {
                objectName:"moduleRow-"+moduleCard.rowKey
                anchors.fill:parent;rounding:18;fill:"transparent";visible:opacity>0;enabled:moduleCard.row;opacity:moduleCard.row?1:0
                Behavior on opacity {enabled:moduleCard.awake;NumberAnimation {duration:moduleCard.row?230:120}}
                readonly property var service:moduleCard.entry?.provider
                readonly property string say:moduleCard.entry?.source?.dormant?"休眠":service?.railActivity?.detail||(service?.railActivity?.state==="running"?"运行中":"未连接")
                Accessible.name:"展开"+(moduleCard.entry?.label||"")+"，"+say
                onClicked:root.slot.unfold(moduleCard.rowKey)
                contentItem:Item {
                    Icon {x:15;anchors.verticalCenter:parent.verticalCenter;name:Theme.bundledGlyph(moduleCard.entry?.source?.glyph)||"network";size:22;tint:Theme.dim}
                    Column {
                        x:49;width:parent.width-x-14;anchors.verticalCenter:parent.verticalCenter;spacing:1
                        Txt {width:parent.width;text:moduleCard.entry?.label||"";font.pixelSize:15;font.bold:true}
                        Txt {width:parent.width;text:parent.parent.parent.say;font.pixelSize:13;color:Theme.dim}
                    }
                }
            }
            // Two clicks on the first line fold it, as with the cards of voice and film.
            Item {
                z:5;width:parent.width;height:46;visible:moduleCard.aside&&!moduleCard.row&&!!root.slot.listed
                TapHandler {onDoubleTapped:root.slot.foldAway(moduleCard.rowKey)}
            }
            Loader {
                anchors.fill:parent;enabled:!moduleCard.row
                opacity:moduleCard.row?0:1;visible:opacity>0
                Behavior on opacity {enabled:moduleCard.awake;NumberAnimation {duration:moduleCard.row?120:260}}
                sourceComponent:!moduleCard.entry?null:moduleCard.rowKey==="quick"?quick:moduleCard.entry.legacy?network:provided
                Component {
                    id:provided
                    HomeCardSlot {
                        entry:moduleCard.entry;simple:root.simple;awake:moduleCard.awake
                        onOpen:if(moduleCard.page>=0)root.shell.openPage(moduleCard.page)
                    }
                }
                Component{id:network;SignalGlobe {simple:root.simple;awake:moduleCard.awake;provider:moduleCard.entry?.source;onOpen:root.shell.openPage(moduleCard.page)}}
                Component {id:quick
                    Item {
                        id:shortcuts
                        readonly property bool setup:root.firstUse
                        objectName:setup?"homeSetup":"homeQuick"
                        readonly property int pad:width<300?15:20
                        Row {
                            visible:!root.simple&&!shortcuts.setup;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-5;y:14;spacing:-17
                            Repeater {model:3
                                Icon {required property int index;name:"right";size:34;tint:Theme.accent;opacity:.6-index*.13}
                            }
                            property double began:0
                            // The same triangle wave, 24 steps a second: an idle
                            // page is not redrawn at the full refresh rate, and not
                            // at all behind the window somebody works or plays in.
                            Beat {
                                running:root.motion&&parent.Window.active&&!shortcuts.setup&&root.viewportBottom>place.y+parent.y&&root.viewportTop<place.y+parent.y+parent.height
                                onRunningChanged:if(running)parent.began=Date.now()
                                onPassed:{const c=((Date.now()-parent.began)%2900)/1450;parent.opacity=.55+.45*(c<1?c:2-c)}
                            }
                        }
                        Row {
                            x:shortcuts.pad;y:19;spacing:9
                            Txt {text:shortcuts.setup?"快速开始":"快速访问";font.pixelSize:14}
                            Txt {objectName:"homeGreeting";visible:shortcuts.width>(shortcuts.setup?338:255)
                                text:root.salutation;color:Theme.dim;font.pixelSize:12;anchors.verticalCenter:parent.verticalCenter}
                        }
                        Btn {visible:shortcuts.setup&&root.shell.hasLibrary&&Qt.platform.os==="windows";text:"添加目录";pixels:12;ink:Theme.accent;y:11;anchors.right:hideSetup.left;onClicked:desk.workspace.action("add",0)}
                        Btn {id:hideSetup;visible:shortcuts.setup;text:"不再显示";pixels:12;ink:Theme.dim;y:11;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-8
                            onClicked:{desk.preference("homeSetupHidden",true);root.hiddenByUser=true}}
                        Grid {
                            x:shortcuts.pad;y:54;width:parent.width-2*x;height:parent.height-y-shortcuts.pad
                            columns:2;spacing:9
                            Repeater {
                                model:shortcuts.setup?["添加服务器","导入 Mumble",Qt.platform.os==="windows"?"设置播放器":"打开影视库","浏览器扩展"]:[v.guard?"确认频道并保持闭麦":root.online?"切换频道":"加入语音","观看记录","管理追番","下载管理"]
                                AbstractButton {
                                    id:shortcut
                                    required property string modelData
                                    required property int index
                                    width:(parent.width-parent.spacing)/2;height:(parent.height-parent.spacing)/2
                                    text:modelData;hoverEnabled:true
                                    enabled:shortcuts.setup?(index<2?root.shell.hasVoice:index===2&&Qt.platform.os!=="windows"?root.shell.hasLibrary:root.shell.hasSync):(!index?root.shell.hasVoice:root.shell.hasLibrary)
                                    opacity:enabled?1:.46
                                    background:Rectangle {radius:10;color:shortcut.down?Theme.selected:shortcut.hovered?Theme.hover:Theme.bubble;border.color:shortcut.visualFocus?Theme.accent:"transparent"}
                                    contentItem:Column {
                                        spacing:5;topPadding:(height-(root.simple?0:26)-nameLabel.implicitHeight)/2
                                        Icon {visible:!root.simple;anchors.horizontalCenter:parent.horizontalCenter
                                            name:(shortcuts.setup?["plus","importFile","play","network"]:["head","clock","calendar","importFile"])[shortcut.index];size:21;tint:Theme.accent}
                                        Txt {id:nameLabel;width:parent.width;horizontalAlignment:Text.AlignHCenter;font.pixelSize:shortcut.width<115?12:14;text:shortcut.text;elide:Text.ElideRight}
                                    }
                                    onClicked:{
                                        if(shortcuts.setup){
                                            if(!index)desk.shellOptions("addServer")
                                            else if(index===1)voice.importMumble()
                                            else if(index===2){if(Qt.platform.os==="windows")Qt.callLater(desk.action,"player",0);else root.shell.openPage(0)}
                                            else root.shell.preferences(13)
                                        }else if(!index){if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else root.join()}
                                        else root.shell.homeLibrary(["","history","track","downloads"][index])
                                    }
                                }
                            }
                        }
                    }
                }
            }
            TapHandler {id:hold;acceptedButtons:Qt.LeftButton;gesturePolicy:TapHandler.WithinBounds}
            DragHandler {
                id:shift;enabled:!moduleCard.aside&&moduleCard.page>=0&&root.modules.length>1
                target:null;yAxis.enabled:root.lowerRows>1
                dragThreshold:hold.timeHeld>.42?10:10000
                acceptedButtons:Qt.LeftButton
                onActiveChanged:if(!active){
                    const dx=Math.abs(translation.x)>.65*moduleCard.width?Math.sign(translation.x):0
                    const dy=Math.abs(translation.y)>.65*moduleCard.height?Math.sign(translation.y):0
                    const to=moduleCard.index+dy*root.columns+dx
                    if(to<0||to>=root.modules.length||moduleCard.col+dx<0||moduleCard.col+dx>=root.columns)return
                    const i=root.shell.entryPages.indexOf(moduleCard.page),j=root.shell.entryPages.indexOf(root.modules[to].page)
                    if(i>=0&&j>=0)root.shell.reorder(root.shell.entryPages,i,j,true)
                }
            }
            Grip {visible:!moduleCard.aside&&moduleCard.col>0;pair:moduleCard.col-1;rowSize:moduleCard.rowSize;start:true}
            Grip {visible:!moduleCard.aside&&moduleCard.col<moduleCard.rowSize-1;pair:moduleCard.col;rowSize:moduleCard.rowSize}
        }
        }
    }
}
