import QtQuick
import CineSync.Frames 1.0

// The voice sign of the rail. The ring stays; on connecting the three bars inside
// open into one line, and from then on that line follows the voices.
VoiceSign {
    property bool live:false
    property bool speaking:false
    off:Theme.bareOff
    on:Theme.logoGreen
    opened:live?1:0
    voiced:live&&speaking&&opened===1?1:0
    Behavior on opened {enabled:!Theme.still;NumberAnimation {duration:400}}
    Behavior on voiced {enabled:!Theme.still;NumberAnimation {duration:220}}
    width:32;height:32
    Accessible.ignored:true
}
