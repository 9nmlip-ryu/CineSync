import QtQuick

// What is new in the two shared conversations, the room's and the voice channel's.
// Private messages are not among them: they must not show up on a card.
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
    signal arrived(string key)
    function of(key){return key==="voice"?voiceNews:roomNews}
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
    Connections {target:news.line;function onCame(row){news.lastRoom=news.note("room",row);news.arrived("room")}}
}
