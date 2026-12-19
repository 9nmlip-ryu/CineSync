import QtQuick
import CineSync.Frames 1.0

// Settings in their own window, used while the main window shows only the
// side panel or only the theatre. The full window shows Preferences as a page.
// The content only exists while the window is open, so the main window's
// settings page stays the only instance otherwise.
Window {
    id:w
    objectName:"optionsWindow"
    required property var shell
    property int requestedPage:0
    readonly property int page:pane.item?pane.item.page:requestedPage
    function go(n){requestedPage=Number(n)||0;if(pane.item)pane.item.go(requestedPage)}
    width:Math.min(772,screen.width);height:Math.min(692,screen.height-30)
    minimumWidth:650;minimumHeight:588
    title:"设置  ·  CineSync"
    color:Theme.bg
    transientParent:shell
    modality:Qt.WindowModal
    flags:Qt.Dialog|Qt.FramelessWindowHint
    Loader {
        id:pane;anchors.fill:parent;active:w.visible
        sourceComponent:Preferences {
            shell:w.shell;windowed:true;requestedPage:w.requestedPage
            onDone:w.close()
        }
    }
    ResizeFrame{}
}
