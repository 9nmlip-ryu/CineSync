import QtQuick
// Pictures of works that are not in the library, see src/covers.h. `look` may be used in
// a binding: what comes in later changes `told`.
QtObject {
    id:covers
    property var desk:null
    property int told:0
    function look(title,url,series){const again=told;return desk?desk.get(title||"",url||"",!!series):({state:"none",cover:""})}
    function about(title){const again=told;return desk?desk.about(title):({})}
    property bool due:false
    readonly property Connections words:Connections {
        target:covers.desk
        // Many arrive together, one look at them is enough.
        function onTold(){if(!covers.due){covers.due=true;Qt.callLater(()=>{covers.due=false;++covers.told})}}
    }
}
