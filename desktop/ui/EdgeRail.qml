import QtQuick
import QtQuick.Controls.Basic

// A rail that is away and slides over the picture when the pointer touches the edge of the
// window: cinema mode. An embedded film is a native window above everything drawn here, so
// the rail then comes in a small window of its own. The film never changes its size.
Item {
    id:edge
    property bool atRight:false
    property bool allowed:false
    property real span:78
    // Something the rail has opened is still in use.
    property bool held:false
    // The rail lies in here while it is away.
    readonly property alias slot:slot
    readonly property bool out:pop.visible
    // How far it has come, 0 to 1.
    property real share:0
    width:8
    function leave(){dwell.stop();linger.stop();pop.close()}
    onAllowedChanged:if(!allowed)leave()
    HoverHandler {id:touch;enabled:edge.allowed;onHoveredChanged:if(hovered)dwell.restart();else dwell.stop()}
    // Passing the edge on the way to something else opens nothing.
    Timer {id:dwell;interval:90;onTriggered:if(edge.allowed&&touch.hovered)pop.open()}
    Timer {
        id:linger;interval:320;repeat:true;running:pop.opened
        onTriggered:if(!touch.hovered&&!over.hovered&&!edge.held)pop.close()
    }
    Popup {
        id:pop;objectName:edge.atRight?"edgeRight":"edgeLeft"
        parent:edge
        popupType:desk.embedding.active?Popup.Window:Popup.Item
        x:edge.atRight?edge.width-width:0;y:0;width:edge.span;height:edge.height
        padding:0;margins:-1;focus:false;modal:false;closePolicy:Popup.NoAutoClose
        background:Item {}
        contentItem:Item {
            clip:true
            HoverHandler {id:over}
            Item {id:slot;width:edge.span;height:parent.height;x:(edge.atRight?1:-1)*edge.span*(1-edge.share)}
        }
        enter:Transition {NumberAnimation {target:edge;property:"share";to:1;duration:Theme.motion;easing.type:Easing.OutCubic}}
        exit:Transition {NumberAnimation {target:edge;property:"share";to:0;duration:Theme.fast;easing.type:Easing.InCubic}}
    }
}
