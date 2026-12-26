import QtQuick
Rectangle {
    radius:15
    // On the ground of the window a card lets a little of it through; over a page it does not.
    property bool raised:false
    color:raised?Theme.card:Theme.sheet
    border.color:Theme.stroke
}
