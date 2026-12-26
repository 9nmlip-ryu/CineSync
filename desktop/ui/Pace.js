.pragma library
// Slow motion that never stops, like the quiet voice line. Whatever moves this way moves
// in the same frames: two clocks of their own would make the window draw twice as often.
const step=42
// Milliseconds until the next beat, which is the same one for everybody.
function wait(){const left=step-Date.now()%step;return left<step*.4?left+step:left}

// Fast motion keeps to 75 pictures a second: every second refresh up to 165 Hz, every
// third one at 240 Hz. All that ask during one refresh get the same answer.
let count=0,seen=0
function due(frame){
    frame=Math.max(.001,frame)
    const now=Date.now()
    if(now-seen>frame*400||now<seen){seen=now;++count}
    return count%Math.max(1,Math.round(1/75/frame))===0
}
