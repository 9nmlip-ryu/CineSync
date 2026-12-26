import QtQuick

// Microphone or headphone toggle with a hover gain popup. Click toggles,
// wheel changes the level, right click opens the voice settings.
Btn {
    id:gain
    required property var shell
    property bool input:false
    // "right": popup opens beside the button (navigation rail);
    // "above": popup opens above it (side panel only window).
    property string popupSide:"right"
    readonly property bool sheetOpen:volume.visible
    readonly property var talk:shell.talk
    symbol:input?(talk.mic?"mic":"mute"):(talk.deaf?"deaf":"head")
    ink:input?(!talk.mic&&talk.online?Theme.red:Theme.dim):(talk.deaf?Theme.red:Theme.dim)
    Accessible.name:input?"麦克风":"耳机"
    onClicked:{
        if(!talk.online)shell.openPage(3)
        else if(input)voice.setMic(!talk.mic)
        else voice.setDeaf(!talk.deaf)
    }
    onHoveredChanged:if(hovered)volume.show()
    WheelHandler {
        onWheel:event=>{volume.turn(event.angleDelta.y>0);event.accepted=true}
    }
    TapHandler {acceptedButtons:Qt.RightButton;onTapped:gain.shell.preferences(3)}
    GainSheet {id:volume;shell:gain.shell;input:gain.input;side:gain.popupSide;hovered:gain.hovered}
}
