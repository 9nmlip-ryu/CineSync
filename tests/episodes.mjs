import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import vm from 'node:vm';
const get=name=>readFileSync(new URL('../extension/'+name,import.meta.url),'utf8');
const ctx=vm.createContext({URL,URLSearchParams,TextEncoder,crypto});
vm.runInContext(get('bookmark.js'),ctx);
const {inferBookmark:parse,episodeAddress,episodeFromUrl,bookmarkKey}=ctx;
for(const [page,title,category,episode] of [
  [{title:'正在播放：GNOSIA 第05集 1080P - 星光动漫',tags:'Animation, TVEpisode'},'GNOSIA','动画','第05集'],
  [{title:'《尼古喵喵》第 05 话 在线播放',site:'番剧乐园'},'尼古喵喵','动画','第 05 话'],
  [{title:'Fool Night - 03 [1080p]',tags:'动画'},'Fool Night','动画','第03集'],
  [{title:'地球脉动 第2集 - 视频站',tags:'纪录片'},'地球脉动','纪录片','第2集'],
  [{title:'Drama S02E04 - Video',types:'TVSeries'},'Drama','电视剧','S02E04'],
  [{title:'2001 太空漫游 | 视频站',tags:'Movie'},'2001 太空漫游','电影',''],
  [{title:'无标签的影片'},'无标签的影片','',''],
  [{title:'孤独摇滚！ 第01话',series:'孤独摇滚！',tags:'Animation'},'孤独摇滚！','动画','第01话'],
  [{title:'剧名 第1集',selected:'第十二集'},'剧名','电视剧','第十二集'],
  [{title:'剧名 第０３話'},'剧名','动画','第03話'],
  [{title:'播放页',heading:'剧集名称',selected:'13'},'剧集名称','电视剧','第13集'],
  [{title:'一段副标题',series:'主标题',episode:4,types:'TVEpisode'},'主标题','电视剧','第4集'],
  [{title:'动画 EP.12 | 站点',tags:'动画'},'动画','动画','EP.12'],
  [{title:'剧集名称',href:'https://example.org/vodplay/27-2-31.html'},'剧集名称','电视剧','第31集'],
]){
  const item=parse(page,page.title);
  assert.deepEqual([item.title,item.category,item.episode],[title,category,episode]);
}
assert.equal(parse({title:'剧名 第1集'},'剧名 第2集').episode,'第2集');
assert.equal(parse({title:'测试影片',types:'video.movie',keywords:'免费电影 动漫 电视剧'},'').category,'电影');
assert.equal(parse({title:'测试影片',keywords:'免费电影 动漫 电视剧'},'').category,'');
for(const path of ['/episode/8','/play/id/7/sid/2/nid/8.html','/play/7/2/8','/watch?ep=8','/#/play?episode=8','/#ep=8']){
  assert.equal(episodeFromUrl('https://a.test'+path),'第8集',path);
}
for(const path of ['/movie/2026','/watch?id=230','/video/123?time=12','/ep1234567']){
  assert.equal(episodeFromUrl('https://a.test'+path),'',path);
}
for(const address of ['file:///film','javascript:alert(1)','http://foo:pw@a.test','https://a.test/?access_token=1',
  'https://a.test/#/play?session=abc','https://a.test/?passkey=abc'])assert.equal(episodeAddress(address),'');
assert.equal(episodeAddress('https://a.test/watch?id=123&ep=4&utm_source=test&t=59#t=10'),'https://a.test/watch?id=123&ep=4');
assert.equal(episodeAddress('https://a.test/#/watch?ep=7&start=10'),'https://a.test/#/watch?ep=7');
assert.equal(await bookmarkKey('a.test','Drama'),await bookmarkKey('a.test','drama'));
assert.notEqual(await bookmarkKey('b.test','Drama'),await bookmarkKey('a.test','Drama'));
console.log('Episode metadata, title cleanup, routing, origin keys and tracking URL filters passed');

// Simulate visibility, playback gaps and duplicate timeupdate events without
// exposing a video position to the observer.
let clock=0;
const doc={hidden:false,title:'剧名 第6集'};
const page={protocol:'https:',href:'https://a.test/play?ep=6'};
const sent=[];
const chrome={extension:{inIncognitoContext:false},runtime:{sendMessage:async m=>{
  sent.push({...m});return {done:true};
}}};
Object.assign(ctx,{document:doc,location:page,chrome,performance:{now:()=>clock}});
vm.runInContext(get('watch.js'),ctx);
ctx.watchMetadata=()=>({title:doc.title,href:page.href});
const pulse=ctx.watchObserver();
async function play(count){
  for(let i=0;i<count;i++){clock+=1200;await pulse({pos:clock/1000});}
}
doc.hidden=true;await play(10);
doc.hidden=false;chrome.extension.inIncognitoContext=true;await play(10);
chrome.extension.inIncognitoContext=false;await play(3);
clock+=10000;await play(4);
assert.equal(sent.length,0);
for(let n=0;n<12;n++){page.href='https://a.test/play?ep=6&t='+n;await play(1);}
assert.deepEqual(sent,[{t:'episode',title:'剧名',episode:'第6集',href:'https://a.test/play?ep=6'}]);
doc.title='剧名 第7集';await play(10);
assert.equal(sent.length,2);assert.equal(sent[1].episode,'第7集');
doc.title='剧名 第8集';page.href='https://a.test/play?token=private';await play(10);
assert.equal(sent.length,2);
console.log('Visibility, private mode, brief previews, playback interruptions, duplicate events and same-address changes passed');

// Synthetic submission. Only actual links in the current list may become entries.
{
 const title='4K简中【赛博朋克：边缘行者 第二季】全10话（未删减）';
 const base='https://www.bilibili.com/video/BVexample/';
 const links=[];
 const fixture=vm.createContext({URL,URLSearchParams,TextEncoder,crypto,location:new URL(base),
   document:{querySelectorAll:()=>links}});
 vm.runInContext(get('bookmark.js')+'\n'+get('watch.js'),fixture);
 const info=fixture.biliTitle(title,base);
 assert.deepEqual([info.title,info.season,info.quality,info.subtitles,info.claimed],['赛博朋克：边缘行者',2,'4K','简中',10]);
 function add(n,label,url=base+'?p='+n+'&t=30'){
   links.push({href:url,title:label,getClientRects:()=>[1],closest:s=>s.includes('.active')&&n===1});
 }
 for(let i=1;i<=6;i++)add(i,'P'+i+' 40:21');
 add(5,'重复');add(7,'推荐','https://www.bilibili.com/video/BVother/?p=7');
 let list=fixture.collectParts(title);
 assert.equal(list.parts.length,6);assert.equal(list.activePart,'');assert.equal(list.parts[0].candidate,1);
 assert.equal(list.parts[0].url,base+'?p=1');
 links.length=0;
 for(let i=1;i<=10;i++)add(i,'P'+i+' 第'+i+'话');
 add(11,'PV 预告');add(12,'花絮');add(13,'访谈','javascript:void(0)');
 list=fixture.collectParts(title);
 assert.equal(list.parts.length,12);assert.equal(list.parts.filter(p=>p.episode).length,10);
 assert.equal(list.activePart,'S2E1');assert.equal(list.parts[10].extra,true);
 console.log('Bili P1–6 candidates, 10 confirmed episodes, duplicate, wrong source, bonus and invalid links passed');
}
