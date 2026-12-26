import QtQuick
Image {
    id: glyph
    retainWhileLoading: true
    property string name
    property color tint: Theme.ink
    property int size: 18
    width: size
    height: size
    sourceSize.width: Math.ceil(size*Screen.devicePixelRatio)
    sourceSize.height: Math.ceil(size*Screen.devicePixelRatio)
    source: !name ? "" : "data:image/svg+xml;charset=utf-8," + encodeURIComponent(
        '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><path stroke="'+tint+
        '" stroke-width="'+(name==="pause"?3.6:name==="voice"?3.4:1.8)+'" stroke-linejoin="round" stroke-linecap="round" fill="'+
        (name==="play"?tint:"none")+'" d="'+(Theme.paths[name]||'')+'"/></svg>')
    // Only the ten-second arrows carry digits. An icon without them does not
    // pay for a text item, and the interface holds several hundred icons.
    property Item digits
    onNameChanged: if(!digits&&(name==="back"||name==="next"))digits=tenth.createObject(glyph)
    Component {
        id: tenth
        Text {
            visible: glyph.name==="back"||glyph.name==="next"
            text: "10"; color: glyph.tint; font.pixelSize: Math.round(glyph.size*.32); font.bold: true
            anchors.centerIn: parent; anchors.verticalCenterOffset: glyph.size*.075
        }
    }
}
