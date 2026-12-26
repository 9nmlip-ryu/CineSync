import QtQuick
import CineSync.Frames

// The main window in small, in the colours and on the ground that are chosen right now.
// A made up desktop stands behind it, so that the see-through ground has something to show.
Item {
    id:look
    readonly property real u:height/200
    readonly property bool playing:replay.active
    function play(){replay.active=true}
    readonly property color ink:Theme.ink
    component Bar:Rectangle {height:4*look.u;radius:height/2;color:look.ink;opacity:.5}
    DeskSample {anchors.fill:parent;radius:14}
    Rectangle {anchors.fill:parent;radius:14;color:"transparent";border.color:Theme.line}
    Item {
        id:pane;objectName:"previewWindow"
        width:Math.min(parent.width-56*look.u,330*look.u);height:parent.height-44*look.u;anchors.centerIn:parent
        readonly property real round:9*look.u
        Rectangle {x:-1;y:-1;width:parent.width+2;height:parent.height+2;radius:pane.round+1;color:"#38000000"}
        // ---- the ground, as in Main.qml
        DeskSample {
            anchors.fill:parent;radius:pane.round;softness:Theme.glassSoft;visible:Theme.cover<1
            part:Qt.rect(pane.x/look.width,pane.y/look.height,pane.width/look.width,pane.height/look.height)
        }
        Rectangle {anchors.fill:parent;radius:pane.round;color:Theme.bg;opacity:1-Theme.glassShow/100;visible:Theme.cover<1}
        Rectangle {
            anchors.fill:parent;radius:pane.round;visible:Theme.cover>0;opacity:Theme.cover
            gradient:Gradient {
                GradientStop {position:0;color:Theme.mix(Theme.bg,"#a8c4ff",Theme.day?.05:.06)}
                GradientStop {position:.7;color:Theme.bg}
            }
        }
        // ---- rail
        Rectangle {
            id:rail;width:30*look.u;height:parent.height;radius:pane.round;color:Theme.veil
            Column {
                y:22*look.u;width:parent.width;spacing:(Theme.railNames?6:9)*look.u
                Repeater {
                    model:4
                    Item {
                        required property int index
                        width:rail.width;height:(Theme.railNames?21:16)*look.u
                        Rectangle {anchors.centerIn:parent;width:24*look.u;height:parent.height+4*look.u;radius:5*look.u;color:Theme.selected;visible:parent.index===0}
                        Icon {visible:parent.index===0||parent.index===3;name:parent.index?"library":"home";size:Math.round(13*look.u);tint:parent.index?Theme.bareDim:Theme.accent;anchors.horizontalCenter:parent.horizontalCenter;y:look.u}
                        Sign {visible:parent.index===1||parent.index===2;film:parent.index===2;size:Math.round(13*look.u);anchors.horizontalCenter:parent.horizontalCenter;y:look.u}
                        Bar {visible:Theme.railNames;width:12*look.u;height:2.6*look.u;y:16.5*look.u;anchors.horizontalCenter:parent.horizontalCenter;color:parent.index?Theme.bareDim:Theme.accent;opacity:1}
                    }
                }
            }
            Rectangle {width:15*look.u;height:width;radius:width/2;color:Theme.edge;anchors.horizontalCenter:parent.horizontalCenter;y:parent.height-22*look.u}
        }
        // ---- side bar: voice and film
        Column {
            id:side;x:rail.width+6*look.u;y:20*look.u;width:(pane.width-rail.width)*.3;spacing:6*look.u
            readonly property real half:(pane.height-y-8*look.u-spacing)/2
            Card {
                width:side.width;height:side.half;radius:7*look.u
                Sign {x:7*look.u;y:7*look.u;size:Math.round(12*look.u)}
                Bar {x:24*look.u;y:11*look.u;width:parent.width*.4}
                Row {
                    x:7*look.u;y:28*look.u;spacing:5*look.u
                    Repeater {model:3;Rectangle {required property int index;width:15*look.u;height:width;radius:width/2;color:[Theme.selected,Theme.edge,Theme.edge][index];border.color:index?"transparent":Theme.logoGreen}}
                }
                Bar {x:7*look.u;y:parent.height-12*look.u;width:parent.width*.6;opacity:.22}
            }
            Card {
                width:side.width;height:side.half;radius:7*look.u
                Sign {film:true;x:7*look.u;y:7*look.u;size:Math.round(12*look.u)}
                Bar {x:24*look.u;y:11*look.u;width:parent.width*.5}
                Bar {x:7*look.u;y:29*look.u;width:parent.width*.7;opacity:.22}
                Rectangle {
                    x:7*look.u;y:parent.height-12*look.u;width:parent.width-14*look.u;height:3*look.u;radius:height/2;color:Theme.edge
                    Rectangle {width:parent.width*.6;height:parent.height;radius:parent.radius;color:Theme.brand}
                }
            }
        }
        // ---- the page
        Item {
            x:side.x+side.width+9*look.u;y:20*look.u;width:pane.width-x-9*look.u;height:pane.height-y-8*look.u
            Txt {text:"周末放映室";font.pixelSize:Math.max(9,Math.round(11*look.u));font.weight:Font.DemiBold;height:14*look.u;verticalAlignment:Text.AlignVCenter}
            Txt {y:14*look.u;text:"3 人在影厅内";font.pixelSize:Math.max(8,Math.round(8.5*look.u));color:Theme.bareDim;height:13*look.u;verticalAlignment:Text.AlignVCenter}
            Card {
                y:33*look.u;width:parent.width;height:parent.height-y;radius:7*look.u
                Rectangle {
                    x:8*look.u;y:8*look.u;height:parent.height-16*look.u;width:height*.68;radius:4*look.u;color:Theme.selected
                    Icon {anchors.centerIn:parent;name:"film";size:Math.round(18*look.u);tint:Theme.accent}
                }
                Column {
                    x:(parent.height-16*look.u)*.68+18*look.u;y:12*look.u;width:parent.width-x-10*look.u;spacing:8*look.u
                    Bar {width:parent.width*.7}
                    Bar {width:parent.width;opacity:.22}
                    Bar {width:parent.width*.85;opacity:.22}
                    Rectangle {width:Math.min(parent.width,46*look.u);height:17*look.u;radius:5*look.u;color:Theme.brand
                        Icon {anchors.centerIn:parent;name:"play";size:Math.round(8*look.u);tint:Theme.luminance(Theme.brand)>.4?"#11161f":"white"}}
                }
            }
        }
        Loader {
            id:replay;active:false;anchors.fill:parent
            sourceComponent:Rectangle {
                id:cover;radius:pane.round;color:Theme.bg
                SteadySign {anchors.centerIn:parent;width:74*look.u;height:width;paint:Theme.logoColors(Theme.bg);still:Theme.still}
                // One round, then it opens again.
                SequentialAnimation {
                    running:true;onFinished:replay.active=false
                    PauseAnimation {duration:Theme.still?900:2750}
                    NumberAnimation {target:cover;property:"opacity";to:0;duration:Theme.still?0:320;easing.type:Easing.OutCubic}
                }
            }
        }
    }
}
