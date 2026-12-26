import QtQuick

Library {
    id:rootView
    provider:desk.workspace
    day:desk.light
    downloadEnabled:provider.enabled
    downloadCount:(provider.jobs||[]).filter(r=>!r.completed).length
    syncEnabled:provider.installed("sync")
    searchEnabled:provider.installed("search")
    canOrganize:provider.installed("organize")
    aliases:provider.aliases
    artwork:provider.artwork
    rows:provider.movies
    filterName:provider.filter
    status:provider.status
    working:!!provider.working
    onAction:(key,ident)=>{if(key==="downloads")switchPage(2);else provider.action(key,ident)}
    onRequest:(op,value,index)=>provider.request(op,value,index)
    Connections {
        target:rootView.provider
        function onResultsReady(rows,message,waiting){
            rootView.results=rows;rootView.response=message;rootView.waiting=waiting
        }
    }
    downloadView:Component {Downloads {page:rootView;desk:rootView.provider.downloads}}
}
