import QtQuick
import QtQuick.Window
import CineSync.Frames
// The interface is a picture with a transparent ground; only the ground differs.
Window {
    id:win
    property int kind:1                     // 0 plain, 1 real, 2 Windows' acrylic, 3 plain blur, 4 today's glass
    property int show:30
    property int softness:0
    property bool whole:true
    property bool restWhenBig:true
    property int trial:0
    onTrialChanged:apply()
    property int behind:0                   // 0 nothing, 1 black, 2 red, 3 white, 4 moving
    property bool film:false
    readonly property bool big:visibility===Window.Maximized
    readonly property int now:big&&restWhenBig&&kind!==4?0:kind
    readonly property color base:"#0c1016"
    readonly property bool seen:now===1||now===3||now===5
    width:1240;height:810;visible:true;title:"M&C 背景测试";color:"transparent"
    flags:Qt.Window|Qt.FramelessWindowHint|Qt.WindowMinMaxButtonsHint|Qt.WindowSystemMenuHint
    x:Math.max(0,(Screen.desktopAvailableWidth-width-panel.width-20)/2);y:Math.max(0,(Screen.desktopAvailableHeight-height)/2)
    function tint(clear){return Qt.rgba(base.r,base.g,base.b,clear?1-show/100:1)}
    function apply(){probe.apply(win,now>3?0:now,[0,16,40][softness],whole,420,37,trial);probe.round(win,!big)}
    onNowChanged:apply()
    onSoftnessChanged:apply()
    onWholeChanged:apply()
    onBigChanged:apply()
    onClosing:Qt.quit()
    Component.onCompleted:Qt.callLater(apply)
    WindowGround {
        anchors.fill:parent;visible:win.now===4;glass:true;source:probe.ground;base:win.base
        show:win.show/100;place:Qt.point(win.x,win.y)
    }
    Item {
        anchors.fill:parent;visible:win.now!==4&&win.now!==2
        readonly property bool part:win.now===1&&!win.whole
        id:cover
        Rectangle {width:parent.width;height:37;color:win.tint(win.seen)}
        Rectangle {y:37;width:420;height:parent.height-37;color:win.tint(win.seen)}
        Rectangle {x:420;y:37;width:parent.width-420;height:parent.height-37;color:win.tint(win.seen&&!cover.part)}
        Image {anchors.fill:parent;source:"grain.png";fillMode:Image.Tile}
    }
    Image {
        anchors.fill:parent;source:win.width>1500?"ui-big.png":"ui.png"
        mipmap:true
    }
    // As in the app: the player is a window of its own above the picture's place.
    Window {
        id:player;transientParent:win;visible:win.film&&win.visibility!==Window.Minimized;color:"#05060a"
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint
        x:win.x+434;y:win.y+49;width:win.width-1240+439;height:win.height-810+675
        Rectangle {
            id:light;width:parent.width*.6;height:width;radius:width/2;y:parent.height*.2;color:"#d9a441"
            NumberAnimation on x {running:player.visible;from:-light.width;to:player.width;duration:6000;loops:Animation.Infinite}
            SequentialAnimation on color {running:player.visible;loops:Animation.Infinite;ColorAnimation{to:"#3b6fd1";duration:3000}ColorAnimation{to:"#d9a441";duration:3000}}
        }
        Text {anchors.centerIn:parent;text:"播放器替身";color:"white";font.pixelSize:18}
    }
    // Something to look at behind the window.
    Window {
        id:ground;visible:win.behind>0&&win.visibility!==Window.Minimized;transientParent:null
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowDoesNotAcceptFocus
        x:win.x-70;y:win.y-50;width:win.width+140;height:win.height+100
        color:["black","black","#d01818","white","#101418","black"][win.behind]
        function low(){if(visible)probe.under(ground,win)}
        onVisibleChanged:Qt.callLater(low)
        Row {Repeater {model:win.behind===5?Math.ceil(ground.width/80):0;Row {Rectangle{width:40;height:ground.height;color:"white"}Item{width:40;height:1}}}}
        Repeater {
            model:win.behind===4?5:0
            Rectangle {
                id:ball;required property int index
                width:ground.height*.4;height:width;radius:width/2;y:(index%3)*ground.height*.3
                color:["#ff5252","#ffd740","#40c4ff","#69f0ae","#e040fb"][index]
                SequentialAnimation on x {
                    running:ground.visible;loops:Animation.Infinite
                    NumberAnimation {from:index*140;to:ground.width-ball.width;duration:3000+index*700;easing.type:Easing.InOutSine}
                    NumberAnimation {to:index*140;duration:3000+index*700;easing.type:Easing.InOutSine}
                }
            }
        }
    }
    onActiveChanged:ground.low()
    onXChanged:ground.low()
    MouseArea {
        width:parent.width;height:37
        onPressed:m=>{
            const right=win.width-m.x
            if(right<46)win.close()
            else if(right<92)win.big?win.showNormal():win.showMaximized()
            else if(right<138)win.showMinimized()
            else win.startSystemMove()
        }
        onDoubleClicked:win.big?win.showNormal():win.showMaximized()
    }
    MouseArea {
        anchors.right:parent.right;anchors.bottom:parent.bottom;width:14;height:14;cursorShape:Qt.SizeFDiagCursor;enabled:!win.big
        onPressed:win.startSystemResize(Qt.RightEdge|Qt.BottomEdge)
    }
    Panel {id:panel;test:win}
    // The check on the build machine: every kind over black, red and white, with and without the focus.
    Timer {
        property int step:0
        property var plan:{
            const list=[{kind:5,behind:2,whole:true,soft:0,away:false},{kind:5,behind:0,whole:true,soft:0,away:false}]
            list.push({kind:5,behind:5,whole:true,soft:0,away:false},{kind:3,behind:5,whole:true,soft:0,away:false},{kind:3,behind:5,whole:true,soft:0,away:true})
            for(const t of [0,2,3,6])for(const s of [0,1,2])list.push({kind:1,behind:5,whole:true,soft:s,away:false,trial:t})
            for(const k of [0,1,2,3,4])for(const b of [1,2,3])list.push({kind:k,behind:b,whole:true,soft:0,away:false})
            list.push({kind:1,behind:2,whole:false,soft:0,away:false},{kind:1,behind:2,whole:true,soft:2,away:false},{kind:1,behind:4,whole:true,soft:0,away:false},{kind:1,behind:4,whole:true,soft:2,away:false},{kind:2,behind:4,whole:true,soft:0,away:false},{kind:3,behind:4,whole:true,soft:0,away:false})
            for(const k of [1,2,3])list.push({kind:k,behind:2,whole:true,soft:0,away:true})
            return list
        }
        running:checking;interval:1100;repeat:true
        onTriggered:{
            if(step>0&&step<=plan.length){
                const p=plan[step-1],name=[p.kind,p.behind,p.whole?"whole":"side",p.soft,p.away?"away":"here",p.trial||0].join("-")
                probe.say(name+"  "+probe.picture(win,name,p.behind>3)+"  active "+win.active+"  "+JSON.stringify(probe.usage())+" "+probe.failure)
            }
            if(step>=plan.length){
                if(step===plan.length){probe.say(probe.system());panel.measure(1);++step}
                else if(!panel.measuring){probe.say(panel.report);probe.picture(panel,"panel");Qt.quit()}
                return
            }
            const p=plan[step++]
            win.kind=p.kind;win.behind=p.behind;win.whole=p.whole;win.softness=p.soft;win.trial=p.trial||0
            if(p.away)panel.requestActivate();else win.requestActivate()
            ground.low()
        }
    }
}
