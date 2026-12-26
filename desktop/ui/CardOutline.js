.pragma library

// The outline of the two session cards while they are apart, joined by the bridge
// under the rings, or one. `across` runs along the gap, `down` from the first card
// to the second. Both change places on the home page, where the cards lie side by side.
function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
function shape(width,height,lie,seam,cut,gap,neck,bend){
    const across=(lie?height:width)-1,down=(lie?width:height)-1
    if(across<40||down<40||cut<=0)return null
    const s=seam,r=Math.min(18,across/2),y1=cut-1,y2=cut+gap,mid=(y1+y2)/2,g=y2-y1
    const n=neck+(across/2-neck)*ramp(.06,.74,s)
    const f=(bend+(15-bend)*ramp(0,.2,s))*Math.min(1,n/11)
    const drop=n>across/2-1?2.2*Math.sin(Math.PI*Math.max(0,Math.min(1,(s-.7)/.28))):0
    return {lie,across,down,s,r,y1,y2,mid,g,n,f,deep:across/2-n-drop}
}
function pen(c,lie){
    return {
        move:(a,b)=>lie?c.moveTo(b,a):c.moveTo(a,b),
        to:(a,b)=>lie?c.lineTo(b,a):c.lineTo(a,b),
        corner:(a,b,x,y,r)=>lie?c.arcTo(b,a,y,x,r):c.arcTo(a,b,x,y,r),
        curve:(a,b,p,q,x,y)=>lie?c.bezierCurveTo(b,a,q,p,y,x):c.bezierCurveTo(a,b,p,q,x,y)
    }
}
// One side of the gap, seen from the edge inwards. The other side is the
// same turned by half a circle around the middle of the gap.
function side(c,o,back,open){
    const {across,r,y1,y2,mid,g,f,deep}=o,{move,to,corner,curve}=pen(c,o.lie)
    const X=a=>back?a:across-a,Y=b=>back?y1+y2-b:b
    if(deep>r+f){
        const from=Math.max(r,deep-f-34)
        if(open)move(X(from),Y(y1))
        else{to(X(0),Y(y1-r));corner(X(0),Y(y1),X(r),Y(y1),r)}
        to(X(deep-f),Y(y1))
        curve(X(deep-f*.35),Y(y1),X(deep),Y(mid-g*.28),X(deep),Y(mid))
        curve(X(deep),Y(mid+g*.28),X(deep-f*.35),Y(y2),X(deep-f),Y(y2))
        if(open)to(X(from),Y(y2))
        else{to(X(r),Y(y2));corner(X(0),Y(y2),X(0),Y(y2+r),r)}
        return
    }
    const a=r*1.25*Math.max(.55,Math.min(1,Math.abs(deep)/(r+f)))
    if(open)move(X(0),Y(y1-a));else to(X(0),Y(y1-a))
    curve(X(0),Y(y1-a*.35),X(deep),Y(mid-g*.5),X(deep),Y(mid))
    curve(X(deep),Y(mid+g*.5),X(0),Y(y2+a*.35),X(0),Y(y2+a))
}
function whole(c,o){
    const {across,down,r,y1,y2,n}=o,{move,to,corner}=pen(c,o.lie)
    function box(from,end){
        move(r,from);to(across-r,from);corner(across,from,across,from+r,r);to(across,end-r);corner(across,end,across-r,end,r)
        to(r,end);corner(0,end,0,end-r,r);to(0,from+r);corner(0,from,r,from,r);c.closePath()
    }
    c.beginPath()
    if(n<.5){box(0,y1);box(y2,down);return}
    move(r,0);to(across-r,0);corner(across,0,across,r,r)
    side(c,o,false,false)
    to(across,down-r);corner(across,down,across-r,down,r)
    to(r,down);corner(0,down,0,down-r,r)
    side(c,o,true,false)
    to(0,r);corner(0,0,r,0,r);c.closePath()
}
