// Browser stand-in for the bits of Sony's react-native the panel uses.
const {React,createRoot}=R; const h=React.createElement;
const flat=s=>Array.isArray(s)?Object.assign({},...s.map(flat)):s||{};
const css=s=>{s={...flat(s)};const o={};
 for(let[k,v]of Object.entries(s)){
  if(k==='paddingHorizontal'){o.paddingLeft??=v;o.paddingRight??=v}
  else if(k==='paddingVertical'){o.paddingTop??=v;o.paddingBottom??=v}
  else if(k==='marginHorizontal'){o.marginLeft??=v;o.marginRight??=v}
  else if(k==='marginVertical'){o.marginTop??=v;o.marginBottom??=v}
  else if(k==='lineHeight')o.lineHeight=v+'px'; else if(k==='flex'){o.flexGrow=v;o.flexShrink=1;o.flexBasis=0} else o[k]=v}
 if(['borderWidth','borderTopWidth','borderBottomWidth','borderLeftWidth','borderRightWidth'].some(k=>k in s)){const w=s.borderWidth||0;delete o.borderWidth;for(const e of['Top','Right','Bottom','Left'])o['border'+e+'Width']=s['border'+e+'Width']??w;o.borderStyle='solid'}
 return o};
const View=React.forwardRef((p,ref)=>{const el=React.useRef();
 React.useImperativeHandle(ref,()=>({focus(){el.current&&el.current.focus()}}));
 const key=e=>{const m={ArrowLeft:'onLeftKeyDown',ArrowRight:'onRightKeyDown',ArrowUp:'onUpKeyDown',ArrowDown:'onDownKeyDown',Escape:'onBackKeyDown',s:'onSquareKeyDown'}[e.key];
  if(m&&p[m]){if(p[m]({keyEventType:e.repeat?'Repeat':'Down'})===false)e.stopPropagation()} else if(e.key==='Enter'&&p.focusable){p.onPress&&p.onPress();e.stopPropagation()}};
 return h('div',{ref:el,className:'v'+(p.focusable?' f':''),tabIndex:p.focusable?0:undefined,'data-id':p.testID,'aria-label':p.accessibilityLabel,style:css(p.style),onFocus:p.onFocus?e=>{e.stopPropagation();p.onFocus()}:undefined,onClick:p.onPress?e=>{e.stopPropagation();p.onPress()}:undefined,onKeyDown:key},p.children)});
const FS={Size3XSmall:20,Size2XSmall:22,SizeXSmall:24,SizeSmall:26,SizeNormal:30,SizeMedium:34};
const Text=p=>{const f=flat(p.style).fontSize;if(!Object.values(FS).includes(f))throw Error('Unsupported fontSize: '+f);return h('div',{className:p.numberOfLines?'t':'t w',style:css(p.style)},p.children)};
const Image=p=>h('img',{src:p.source.uri.replace('/user/data/dcord-panel-poc/','../../assets/').replace('/user/data/dcord/overlay/av/','../../assets/'),style:css(p.style)});
const TextInput=React.forwardRef((p,ref)=>h('input',{ref,onFocus:e=>{e.stopPropagation();p.onFocus&&p.onFocus()},style:css(p.style),placeholder:p.placeholder,'data-id':p.testID,defaultValue:p.defaultValue,onChange:e=>p.onChangeText(e.target.value),onKeyDown:e=>{if(e.key==='Enter')p.onSubmitEditing()}}));
 const Selectable=()=>null;
const PopupMenuPS=p=>{const r=React.useRef();React.useEffect(()=>{r.current.children[p.initialFocusItem.itemIndex].focus()},[]);
 return h('div',{ref:r,className:'menu',style:{position:'absolute',right:0,top:200,background:'#2b3032',zIndex:9,padding:8,minWidth:280},onKeyDown:e=>{e.stopPropagation();if(e.key==='Escape'){p.onRequestClose();p.onClose()}}},p.contextItems.map((c,i)=>h('div',{key:i,tabIndex:0,'data-id':'opt'+i,style:{height:70,fontSize:28},onKeyDown:e=>{if(e.key==='Enter'){e.stopPropagation();p.onItemSelect({nativeEvent:{position:i}});p.onRequestClose({});p.onClose({})}}},(c.props.checked?'\u2713 ':'')+c.props.label)))};
const jsx={jsx:(t,p,k)=>h(t,k===undefined?p:{...p,key:k}),jsxs:(t,p,k)=>h(t,k===undefined?p:{...p,key:k})};
const RNmod={View,Text,Image,TextInput,StyleSheet:{create:x=>x},FontSizePS:FS,FocusLayerPS:View,PopupMenuPS,MenuListItemPS:{Selectable},findNodeHandle:x=>x};
const ReactMod={...React};
globalThis.base_dll={c:{r:{exports:ReactMod},j:{exports:jsx}}};
globalThis.__dcordRequire={c:{1:{exports:RNmod}}};
globalThis.logs=[];const ol=console.log;console.log=(...a)=>{if(a[0]==='[dcord] key')return __dcordKey('ab'.repeat(32));if(a[0]==='[dcord] pull')return;logs.push(a.join(' '));ol(...a)};
// A pretend core with long names, a full call and more rooms than fit.
const who=(id,name,o)=>({id,name,self:false,avatar:'',mute:false,deaf:false,volume:100,silenced:false,...o});
globalThis.fake={ready:true,icons:{9:'dcord',50:'',51:'dcord'},rooms_total:14,rooms_live:4,prefs:{mic_gain:4,call_volume:5,headset_volume:10,golive_quality:0,notify_dm:1,notify_server:1,overlay_hold:3},
 call:{state:'connected',channel:'1',guild:'9',name:'Squad Lounge',server:'Night Shift',icon:'dcord',mute:false,system_mute:false,deaf:false,since_ms:Date.now()-768000,live:'off',viewers:0,speaking:['2'],
  people:[who('1','Me',{self:true}),who('2','Nova'),who('3','Rin the Magnificent',{mute:true}),who('4','Kai'),who('5','\u00c9lodie'),who('6','\ud83d\ude80 Zed')]},
 rooms:['Squad Lounge','A very long voice channel name that never ends','Midnight Crew','Ember','Lantern','Pier','Free Play','AFK','Music','General','Lounge','Duo 1','Duo 2','Trio'].map((name,i)=>({guild:i===2?'':'9',channel:String(i+1),name,server:i===2?'Group call':'Night Shift',owned:false,names:i<4?'Nova, Rin the Magnificent, Kai':'',count:i<4?6-i:0,faces:i<4?[{name:'Nova',avatar:'dcord'},{name:'Rin',avatar:''},{name:'Kai',avatar:''}]:[]})).concat(['My own server','Cinder Circuit','Mosslight','A server with a really long name that never ends','Zed'].map((server,i)=>({guild:String(50+i),channel:String(500+i),name:'General',server,owned:!i,names:'',count:0})))};
globalThis.settingsList=globalThis.settingsList||[]; // run.py: tests/settings.json
globalThis.XMLHttpRequest=class{open(m,u){this.m=m;this.u=u}setRequestHeader(){}abort(){}send(b){setTimeout(()=>{const f=globalThis.fake,p=new URL(this.u).pathname;b=b&&JSON.parse(b);
 if(this.m==='POST'){if(p==='/api/voice/set')Object.assign(f.call,b);if(p==='/api/voice/leave')Object.assign(f.call,{state:'idle',channel:'',people:[],live:'off'});if(p==='/api/voice/broadcast')f.call.live=b.on?'live':'off';if(p==='/api/prefs')Object.assign(f.prefs,b);
  if(p==='/api/voice/person'){const q=f.call.people.find(x=>x.id===b.user);if('muted'in b)q.silenced=b.muted;else q.volume=b.volume}
  if(p==='/api/menu/join'){const r=f.rooms.find(x=>x.channel===b.channel);Object.assign(f.call,{state:'connected',channel:r.channel,name:r.name,server:r.server,live:'off',since_ms:Date.now(),people:[who('1','Me',{self:true})]})}}
 this.readyState=4;this.status=this.m==='POST'?202:200;this.responseText=JSON.stringify(this.m==='POST'?{}:{...f,settings:this.u.includes('settings=1')?globalThis.settingsList:undefined});this.onreadystatechange()},20)}};
globalThis.StockButton=function(p){return h('div',{id:'popup',style:{position:'absolute',left:67,bottom:178,width:p.menuWidth||652,height:p.menuHeight,maxHeight:810}},h(React.Fragment,{},globalThis.__open===false?null:p.getMenu({})))};
globalThis.start=()=>{ // sniff ControlButton exactly as Control Center would
 base_dll.c.j.exports.jsx(StockButton,{label:'x',icon:'y',getMenu(){}});
 globalThis.root=createRoot(document.getElementById('root'));root.render(h(__dcordPanel.DcordControl,{}))};
