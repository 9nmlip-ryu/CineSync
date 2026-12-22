import QtQuick

// Two contents that change places sideways: the old one steps out first
// (95 ms, 12 px), the new one follows (after 45 ms, from 18 px).
QtObject {
    id:step
    property string now
    property string was
    property int way:1
    property real age:230
    readonly property real leaveShare:{const x=1-Math.min(1,age/95);return x*x*(3-2*x)}
    readonly property real comeShare:1-Math.pow(1-Math.max(0,Math.min(1,(age-45)/185)),3)
    function to(key,direction,moving){
        if(key===now)return
        run.stop()
        was=now;now=key;way=direction
        if(moving)run.restart()
        else age=230
    }
    function shows(key){return key!==""&&(key===now||key===was&&age<95)}
    function share(key){return key===now?comeShare:key===was?leaveShare:0}
    function shift(key){return key===now?way*18*(1-comeShare):-way*12*Math.min(1,age/95)}
    property NumberAnimation run:NumberAnimation {target:step;property:"age";from:0;to:230;duration:230}
}
