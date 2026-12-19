import QtQuick

Library {
    id:rootView
    provider:desk.workspace
    day:desk.light
    closable:false
    savedListWidth:Number(provider.preferenceText("layout/libraryList"))||0
    downloadEnabled:provider.enabled
    downloadCount:(provider.jobs||[]).filter(r=>!r.completed).length
    syncEnabled:provider.installed("sync")
    searchEnabled:provider.installed("search")
    canOrganize:provider.installed("organize")
    aliases:provider.aliases
    artwork:provider.artwork
    rows:provider.movies
    summary:{
        let files=0,links=0
        for(const w of found) for(const file of w.files) {if(file.web)++links;else ++files}
        return workCount+" 部作品 · "+files+" 个文件"+(links?" · "+links+" 个在线入口":"")
    }
    posters:provider.posters
    filterName:provider.filter
    status:provider.status
    onListResized:value=>provider.resizeList(value)
    onAction:(key,ident)=>{if(key==="downloads")switchPage(2);else provider.action(key,ident)}
    onRequest:(op,value,index)=>provider.request(op,value,index)
    Connections {
        target:rootView.provider
        function onResultsReady(rows,message,waiting){
            rootView.results=rows;rootView.response=message;rootView.waiting=waiting
        }
    }
    downloadView:Component {
            Loader {
            id:tasks;anchors.fill:parent;source:rootView.provider.modulePage("download")
            onLoaded:{
                item.downloads=true;item.closable=false;item.day=Qt.binding(()=>desk.light);item.rows=Qt.binding(()=>rootView.provider.jobs)
                item.summary=Qt.binding(()=>item.rows.length+" 项")
                item.transferStatus=Qt.binding(()=>rootView.provider.transferStatus)
                item.setGroup(item.activeCount===0&&item.completedCount>0)
                item.status="点击任务查看选项。仅下载有权获取和分享的内容。"
            }
            Connections {
                target:rootView.provider
                function onOpenDownloads(){if(tasks.item)tasks.item.setGroup(!tasks.item.activeCount&&tasks.item.completedCount>0)}
            }
            Connections {
                target:tasks.item;ignoreUnknownSignals:true
                function onSearch(query){rootView.provider.search(query,true)}
                function onAction(key,ident){
                    if(key==="close"){rootView.switchPage(0)}
                    else if(key==="manage")rootView.provider.action("limits")
                    else rootView.provider.action("bt-"+key,ident)
                }
            }
            }
        }
}
