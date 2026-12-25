import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// Home page: voice channel card first, then the room card and
// quick actions, then the running modules.
Flickable {
    id:home
    required property var shell
    readonly property bool cardsHere:cards.cardsHere
    function tuckCards(){return cards.tuckCards()}
    readonly property real foldShare:cards.docked?cards.foldShare:0
    readonly property string groundArt:cards.groundArt
    readonly property real cardsEnd:cards.deckEnd
    readonly property bool waveActive:visible&&cards.waveActive
    readonly property var talk:shell.talk
    readonly property int columns:width>=1040?3:width>=660?2:1
    // 继续观看 comes from the library module's diary when it is installed.
    readonly property var diary:shell.hasLibrary&&desk.workspace&&desk.workspace.diary?desk.workspace.diary:null
    readonly property var recent:{
        if(!visible||!diary||!shell.homeShows("recent"))return []
        diary.revision
        return diary.recent(8)
    }
    readonly property bool empty:cards.implicitHeight===0&&!recent.length&&!modules.count
    function cardMenu(key,item,point){
        entryMenu.cardKey=key
        const pos=item.mapToItem(page,point.x,point.y)
        entryMenu.popup(page,pos.x,pos.y)
    }
    ActionMenu {
        id:entryMenu
        property string cardKey:""
        MenuItem {text:"从首页移除";onTriggered:home.shell.setHomeCard(entryMenu.cardKey,false)}
        MenuItem {text:"管理首页卡片";onTriggered:home.shell.manageHomeCards()}
    }
    function clock(value){
        const sec=Math.max(0,Math.floor(value||0))
        return [Math.floor(sec/3600),Math.floor(sec/60)%60,sec%60].map(n=>("0"+n).slice(-2)).join(":")
    }
    function greeting(){
        const h=new Date().getHours()
        return h<5?"夜深了":h<11?"早上好":h<13?"中午好":h<18?"下午好":"晚上好"
    }
    function restoreCardWidths(){cards.restoreWidths()}
    function widths(){return [cards.topSize,cards.first,cards.last]}
    readonly property bool flying:cards.flying
    function land(){cards.land()}
    readonly property bool travels:cards.travels
    readonly property real docking:cards.docking
    // What does not travel along is gone early on the way.
    readonly property real rest:1-Math.min(1,cards.docking/.35)
    readonly property bool saying:cards.saying
    readonly property bool holdsSound:cards.holdsSound
    readonly property bool showsRoomChat:cards.showsRoomChat
    function replyHere(key,peer){cards.replyHere(key,peer)}
    function showTalk(key,peer,typing){return cards.showTalk(key,peer,typing)}
    readonly property bool showsChannelChat:cards.showsChannelChat
    readonly property bool showsVoiceChat:cards.showsVoiceChat
    function cardHabits(){return cards.habits()}
    function restoreHabits(all){cards.restoreHabits(all)}
    function undoWidths(w){cards.topSize=w[0];cards.first=w[1];cards.last=w[2];cards.persist()}
    function roomDraft(){return cards.roomDraft()}
    function updateDraft(d){cards.updateDraft(d)}
    readonly property bool cancelable:cards.cancelable
    function cancelJoin(){cards.cancelJoin()}
    readonly property real controlsY:page.y+cards.y+cards.controlsBottom-contentY
    property real fullViewport:height
    readonly property bool controlsVisible:visible&&cards.showRoom&&controlsY>=85&&controlsY<=fullViewport
    function verifyHomeVoice(){cards.verifyVoice()}
    contentHeight:page.height+32;clip:true
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:Scroll {}

    component Card:Rectangle {
        radius:18;color:Theme.sheet;border.color:Theme.line
        Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredHeight:Math.max(236,implicitHeight)
        Layout.minimumWidth:0
    }
    component Caption:Txt {font.pixelSize:Theme.textCaption;color:Theme.dim}

    ColumnLayout {
        id:page;x:16;y:16;width:Math.max(1,home.width-32);spacing:16

        // The last cell doubles as onboarding. Keep the same completion
        // conditions and saved dismissal, without a second setup checklist.
        Dashboard {
            id:cards;objectName:"homeCards";shell:home.shell;salutation:home.greeting();visible:implicitHeight>0
            viewportTop:home.contentY-page.y-cards.y
            viewportBottom:viewportTop+home.height
            firstUse:!hiddenByUser&&(
                (shell.hasVoice&&!voice.profiles.length&&!home.talk.online)||
                (shell.hasLibrary&&!(desk.workspace?.hasDirectories??((desk.workspace?.movies?.length||0)>0)))||
                (Qt.platform.os==="windows"&&!desk.playerInstalled())||
                (shell.hasSync&&!webPlayer.linked&&!webPlayer.extensionVersion))
            Layout.fillWidth:true
        }

        // Continue watching.
        ColumnLayout {
            objectName:"homeRecent";visible:home.recent.length>0;opacity:home.rest
            TapHandler {acceptedButtons:Qt.RightButton;onTapped:point=>home.cardMenu("recent",parent,point.position)}
            Layout.fillWidth:true;spacing:12
            RowLayout {
                spacing:12
                Txt {text:"继续观看";font.pixelSize:Theme.textTitle;font.bold:true}
                Txt {text:"打开影视库";color:Theme.accent;font.pixelSize:Theme.textSmall
                    MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:home.shell.openPage(0)}}
            }
            GridLayout {
                id:recentGrid
                Layout.fillWidth:true;columnSpacing:14;rowSpacing:14
                columns:Math.max(2,Math.floor((page.width+14)/(200+14)))
                readonly property real tileWidth:(page.width-columnSpacing*(columns-1))/columns
                Repeater {
                    model:home.recent.slice(0,Math.max(1,recentGrid.columns)*(home.columns>1?1:2))
                    ColumnLayout {
                        id:tile
                        required property var modelData
                        Layout.preferredWidth:recentGrid.tileWidth;Layout.maximumWidth:recentGrid.tileWidth;spacing:6
                        Accessible.role:Accessible.Button;Accessible.name:modelData.title+" "+modelData.note
                        Rectangle {
                            Layout.fillWidth:true;Layout.preferredHeight:width*10/16;radius:12;clip:true
                            color:Qt.hsla((modelData.title.charCodeAt(0)%360)/360,.35,Theme.day?.78:.24,1)
                            Image {
                                anchors.fill:parent;fillMode:Image.PreserveAspectCrop;asynchronous:true
                                // One decode size for the whole row, including while resizing.
                                sourceSize.width:640;sourceSize.height:400
                                source:modelData.banner||modelData.poster||"";visible:status===Image.Ready
                            }
                            Rectangle {anchors.fill:parent;gradient:Gradient {
                                GradientStop {position:.45;color:"transparent"}
                                GradientStop {position:1;color:Qt.rgba(0,0,0,.62)}}}
                            Txt {x:10;width:parent.width-20;anchors.bottom:parent.bottom;anchors.bottomMargin:8
                                text:tile.modelData.title;color:"#ffffff";font.pixelSize:Theme.textTitle;font.bold:true;elide:Text.ElideRight}
                            Rectangle {anchors.fill:parent;radius:12;color:"transparent";border.color:hit.containsMouse?Theme.accent:"transparent";border.width:2}
                            MouseArea {
                                id:hit;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor
                                onClicked:desk.workspace.action(tile.modelData.resume?"resume":"play",tile.modelData.ident)
                            }
                        }
                        Rectangle {
                            Layout.fillWidth:true;implicitHeight:4;radius:2;color:Theme.btn
                            Rectangle {width:parent.width*(tile.modelData.progress||0);height:4;radius:2;color:Theme.accent}
                        }
                        Txt {Layout.fillWidth:true;text:tile.modelData.note;color:Theme.dim;font.pixelSize:Theme.textCaption;elide:Text.ElideRight}
                    }
                }
            }
        }

        // Modules and extensions.
        Flow {
            objectName:"homeModules";Layout.fillWidth:true;spacing:8;opacity:home.rest
            visible:modules.count>0
            Caption {text:"模组与扩展";height:30;verticalAlignment:Text.AlignVCenter;font.pixelSize:Theme.textSmall}
            Repeater {
                id:modules
                model:home.shell.homeEntries.filter(p=>!p.card&&home.shell.homeShows(p.key))
                Btn {
                    required property var modelData
                    objectName:"homeButton-"+modelData.key
                    readonly property bool running:!!modelData.provider?.panel
                    kind:"normal";implicitHeight:30;pixels:Theme.textSmall
                    text:"      "+modelData.label+(running?" 运行中":" 未启动")
                    onClicked:home.shell.openPage(modelData.page)
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:point=>home.cardMenu(parent.modelData.key,parent,point.position)}
                    Rectangle {
                        x:12;anchors.verticalCenter:parent.verticalCenter;width:8;height:8;radius:4
                        color:parent.running?Theme.green:Theme.dim
                    }
                }
            }
        }
        ColumnLayout {
            opacity:home.rest
            Layout.alignment:home.empty?Qt.AlignHCenter:Qt.AlignRight
            Layout.topMargin:home.empty?Math.max(48,(home.height-190)/2):0
            spacing:14
            Txt {visible:home.empty;text:"首页暂无卡片";font.pixelSize:18;font.bold:true;Layout.alignment:Qt.AlignHCenter}
            Btn {
                objectName:"homeManage";Layout.alignment:Qt.AlignHCenter
                text:home.empty?"添加卡片":"管理首页卡片";kind:home.empty?"primary":"flat"
                ink:home.empty?Theme.onBrand:hovered?Theme.accent:Theme.bareDim
                symbol:"plus";size:15;pixels:13
                onClicked:home.shell.manageHomeCards()
            }
        }
    }
}
