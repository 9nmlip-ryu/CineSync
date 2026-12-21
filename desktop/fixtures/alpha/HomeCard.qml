import QtQuick

Item {
    id: card
    objectName: "fixtureHome-" + (provider?.label || "")
    required property var provider
    required property bool simple
    required property bool awake
    signal open()

    readonly property string scheme: provider?.colors?.theme || ""
    Text {
        anchors.centerIn: parent
        text: card.provider?.label || ""
        color: card.provider?.colors?.text || "white"
    }
    TapHandler { onTapped: card.open() }
}
