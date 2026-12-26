import QtQuick
import QtQuick.Controls.Basic

Item {
    id:net
    required property var provider
    required property bool awake
    required property bool simple
    signal open()
    // The globe is beside the words on a wide card, below them on a tall one (DotGlobe has the same rule).
    readonly property real tall:{const n=Math.max(0,Math.min(1,(height/Math.max(1,width)-.62)/.42));return n<.5?4*n*n*n:1-Math.pow(2-2*n,3)/2}
    function between(a,b,t){return a+(b-a)*t}
    readonly property bool dormant:!!provider?.dormant
    readonly property var activity:dormant?({}):(provider?.plugin?.railActivity||{})
    readonly property string status:dormant?"休眠":activity.state==="error"?"运行异常":
        activity.state==="busy"?"处理中":activity.state==="running"?"运行中":"状态未知"
    readonly property int pad:Math.max(14,Math.min(24,width*.055))
    readonly property int textWidth:simple?Math.max(0,width-2*pad):Math.max(120,width-pad-298)

    // Turns on its own until a module says where it is connected.
    PlaceGlobe {
        objectName:"networkGlobe"
        anchors.fill:parent;anchors.margins:1
        visible:!net.simple;awake:net.awake
        place:net.activity.state==="running"?net.activity.place||null:null
        origin:net.activity.state==="running"?net.activity.origin||null:null
        textEnd:net.pad+net.textWidth
    }

    Txt {
        x:net.pad;y:net.simple?15:20;width:net.textWidth
        text:"网络代理";font.pixelSize:net.width>415?14:13
    }
    Txt {
        x:net.pad;y:net.simple?43:55;width:net.textWidth
        font.pixelSize:Math.max(20,Math.min(24,net.width*.053));font.bold:true
        text:net.status;color:net.activity.state==="error"?Theme.dangerInk:Theme.ink
    }
    Txt {
        id:details
        x:net.pad;y:net.simple?76:91;width:net.textWidth
        text:net.activity.detail||"";color:Theme.dim;font.pixelSize:13
        wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight
        HoverHandler {id:detailHover}
        ToolTip.visible:truncated&&detailHover.hovered
        ToolTip.text:details.text
    }
    Btn {
        x:net.pad;y:net.height-height-(net.simple?24:net.between(50,20,net.tall));width:119;height:40
        kind:"normal";symbol:"route";size:16;text:"打开网络代理"
        onClicked:net.open()
    }
}
