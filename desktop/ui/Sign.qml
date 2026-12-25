import QtQuick

// The logo in halves: a green ring with three bars is voice, a blue ring with a play
// key is watching. The one sign for a connection everywhere; grey while there is none.
Image {
    id:sign
    property bool film:false
    property bool live:true
    property int size:22
    property color off:Theme.off
    property color tint:!live?off:film?Theme.logoBlue:Theme.logoGreen
    Behavior on tint {enabled:!Theme.still;ColorAnimation{duration:Theme.motion}}
    width:size;height:size
    sourceSize.width:Math.ceil(size*Screen.devicePixelRatio);sourceSize.height:Math.ceil(size*Screen.devicePixelRatio)
    retainWhileLoading:true
    Accessible.role:Accessible.Graphic;Accessible.name:film?"影厅":"语音"
    source:"data:image/svg+xml;charset=utf-8,"+encodeURIComponent(
        '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="'+tint+'" stroke="'+tint+'">'+
        '<circle cx="12" cy="12" r="9.3" fill="none" stroke-width="2.5"/>'+(film?
        '<path d="M9.9 8.1L16.1 12L9.9 15.9Z" stroke-width="1" stroke-linejoin="round"/>':
        '<g stroke="none"><rect x="7.2" y="9.2" width="2" height="5.6" rx=".5"/><rect x="11" y="6.7" width="2" height="10.6" rx=".5"/><rect x="14.8" y="8.4" width="2" height="7.2" rx=".5"/></g>')+'</svg>')
}
