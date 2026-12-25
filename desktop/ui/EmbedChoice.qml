import QtQuick
// Whether the film stands in this window. In a room and alone there is a habit each. They
// count when a room is left or entered without a film, and a picture that stands here
// already is taken along. An open film stays where it is, always.
QtObject {
    id:choice
    property bool seated:false
    property bool inRoom:false          // the two habits
    property bool alone:false
    property bool mini:false            // no page for it: the player gets its own window back
    property var film:()=>false
    property bool wanted:false
    readonly property bool on:wanted&&!mini
    property bool ready:false
    signal chosen(bool seated,bool on)
    onSeatedChanged:if(ready&&!film())wanted=seated?inRoom||wanted:alone
    // Changed here or in the settings.
    onInRoomChanged:if(ready&&seated)wanted=inRoom
    onAloneChanged:if(ready&&!seated)wanted=alone
    Component.onCompleted:{wanted=alone||seated&&inRoom;ready=true}
    function toggle(){wanted=!wanted;chosen(seated,wanted)}
}
