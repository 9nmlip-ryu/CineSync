import QtQuick

// The & of M&C while a search runs. The sign belongs to the desktop client: one that is
// older than it shows the text alone.
Loader {
    property bool running:false
    property int side:26
    source:"qrc:/ui/LoadingMark.qml"
    visible:!!item&&(running||item.active)
    onLoaded:{item.side=Qt.binding(()=>side);item.running=Qt.binding(()=>running)}
}
