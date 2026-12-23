import QtQuick
import QtQuick.Controls.Basic
import CineSync.Frames 1.0
import "Land.js" as Land

Item {
    id:net
    required property var provider
    required property bool awake
    required property bool simple
    signal open()
    readonly property bool dormant:!!provider?.dormant
    readonly property var activity:dormant?({}):(provider?.plugin?.railActivity||{})
    readonly property string status:dormant?"休眠":activity.state==="error"?"运行异常":
        activity.state==="busy"?"处理中":activity.state==="running"?"运行中":"状态未知"
    readonly property int pad:Math.max(14,Math.min(24,width*.055))
    readonly property int textWidth:simple?Math.max(0,width-2*pad):Math.max(120,width-pad-298)

    // The globe is a local illustration, independent of the provider state.
    DotGlobe {
        id:globe;objectName:"dotGlobe"
        anchors.fill:parent;anchors.margins:1
        visible:!net.simple
        longitude:93
        color:Theme.day?"#4b4b4b":"#cecece"
        textEnd:net.pad+net.textWidth
        land:net.simple?[]:Land.points
        Timer {
            interval:50;repeat:true
            running:net.awake&&globe.visible&&!Theme.still&&globe.Window.visibility!==Window.Minimized
            onTriggered:globe.longitude=(globe.longitude+4.9*interval/1000)%360
        }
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
        x:net.pad;y:net.height-height-(net.simple?24:50);width:119;height:40
        kind:"primary";symbol:"route";size:16;text:"打开网络代理"
        onClicked:net.open()
    }
}
