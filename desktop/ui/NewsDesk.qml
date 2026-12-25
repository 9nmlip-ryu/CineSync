import QtQuick

// What is new in the two shared conversations, the room's and the voice channel's,
// and in the private ones, which are taken together.
Item {
    id:news
    visible:false
    required property var line       // RoomTalk
    required property var talk
    property var lastVoice:null
    property int serial:0
    readonly property int voiceCount:talk.online?talk.channelBadge||0:0
    // {voice:{count,last},room:{count,last}}. last holds {key,who,text,stamp,order}.
    readonly property var voiceNews:({count:voiceCount,last:lastVoice})
    readonly property var roomNews:({count:line.unread,last:lastRoom})
    property var lastRoom:null
    property var lastPrivate:null
    function badge(peer){return talk.online?talk.all?.find(p=>p.id===peer)?.badge||0:0}
    readonly property var privateNews:{
        const last=lastPrivate
        if(!last||!badge(last.peer))return {count:0,last:null}
        return {count:talk.all.reduce((n,p)=>n+(p.badge||0),0),last}
    }
    readonly property int total:voiceCount+line.unread+privateNews.count
    signal arrived(string key)
    // The last message of these conversations that nobody has seen.
    function newest(keys){
        let best=null
        for(const k of keys){const n=of(k);if(n.count>0&&n.last&&(!best||n.last.order>best.order))best=n.last}
        return best
    }
    function of(key){return key==="voice"?voiceNews:key==="private"?privateNews:roomNews}
    function note(key,row){
        const said=String(row.text||row.body||"").replace(/\s+/g," ").trim()
        return {key,who:row.name||"",text:said||(row.image?"[图片]":""),stamp:row.stamp||"",order:++serial,
            person:talk.all?.find(p=>p.name===row.name)||{name:row.name||"?"}}
    }
    property int heard:0
    onVoiceCountChanged:{
        const more=voiceCount>heard;heard=voiceCount
        if(!more)return
        const rows=voice.channelMessages
        for(let i=rows.length-1;i>=0;i--)if(!rows[i].mine){lastVoice=note("voice",rows[i]);arrived("voice");return}
    }
    Connections {
        target:voice;ignoreUnknownSignals:true
        function onPrivateArrived(peer,row){news.lastPrivate=Object.assign(news.note("private",row),{peer});news.arrived("private")}
    }
    Connections {target:news.line;function onCame(row){news.lastRoom=news.note("room",row);news.arrived("room")}}
}
