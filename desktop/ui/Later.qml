import QtQuick

// A popup, menu or window that is built when it is first wanted and kept from
// then on. Hidden ones used to be built with the page, and most are never opened.
QtObject {
    required property QtObject owner        // what the finished object belongs to
    default property Component body
    property QtObject item:null             // null until it was wanted once
    function need(){
        if(!item)item=body.createObject(owner)
        return item
    }
}
