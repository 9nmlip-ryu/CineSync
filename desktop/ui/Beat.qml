import QtQuick
import "Pace.js" as Pace

// Twenty-four pictures a second for a line that only breathes, together with all others.
Timer {
    id:beat
    property double last:0
    signal passed(real seconds)
    interval:Pace.step;repeat:true
    onRunningChanged:{last=Date.now();if(running)interval=Pace.wait()}
    onTriggered:{
        const now=Date.now(),seconds=Math.max(.001,Math.min(.1,(now-last)/1000))
        last=now;interval=Pace.wait();passed(seconds)
    }
}
