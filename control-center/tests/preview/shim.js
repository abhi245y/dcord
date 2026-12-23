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
 const key=e=>{const m={ArrowLeft:'onLeftKeyDown',ArrowRight:'onRightKeyDown',Escape:'onBackKeyDown',s:'onSquareKeyDown'}[e.key];
  if(m&&p[m]){if(p[m]({keyEventType:e.repeat?'Repeat':'Down'})===false)e.stopPropagation()} else if(e.key==='Enter'&&p.focusable){p.onPress&&p.onPress();e.stopPropagation()}};
 return h('div',{ref:el,className:'v'+(p.focusable?' f':''),tabIndex:p.focusable?0:undefined,'data-id':p.testID,'aria-label':p.accessibilityLabel,style:css(p.style),onFocus:p.onFocus?e=>{e.stopPropagation();p.onFocus()}:undefined,onClick:p.onPress?e=>{e.stopPropagation();p.onPress()}:undefined,onKeyDown:key},p.children)});
const FS={Size3XSmall:20,Size2XSmall:22,SizeXSmall:24,SizeSmall:26,SizeNormal:30,SizeMedium:34};
const Text=p=>{const f=flat(p.style).fontSize;if(!Object.values(FS).includes(f))throw Error('Unsupported fontSize: '+f);return h('div',{className:p.numberOfLines?'t':'t w',style:css(p.style)},p.children)};
const Image=p=>h('img',{src:p.source.uri.replace('/user/data/dcord-panel-poc/','../../assets/'),style:css(p.style)});
const TextInput=p=>h('input',{style:css(p.style),placeholder:p.placeholder,'data-id':p.testID,defaultValue:p.defaultValue,onChange:e=>p.onChangeText(e.target.value),onKeyDown:e=>{if(e.key==='Enter')p.onSubmitEditing()}});
 const Selectable=()=>null;
const PopupMenuPS=p=>{const r=React.useRef();React.useEffect(()=>{r.current.children[p.initialFocusItem.itemIndex].focus()},[]);
 return h('div',{ref:r,className:'menu',style:{position:'absolute',right:0,top:200,background:'#2b3032',zIndex:9,padding:8,minWidth:280},onKeyDown:e=>{e.stopPropagation();if(e.key==='Escape'){p.onRequestClose();p.onClose()}}},p.contextItems.map((c,i)=>h('div',{key:i,tabIndex:0,'data-id':'opt'+i,style:{height:70,fontSize:28},onKeyDown:e=>{if(e.key==='Enter'){e.stopPropagation();p.onItemSelect({nativeEvent:{position:i}});p.onRequestClose({});p.onClose({})}}},(c.props.checked?'\u2713 ':'')+c.props.label)))};
const jsx={jsx:(t,p,k)=>h(t,k===undefined?p:{...p,key:k}),jsxs:(t,p,k)=>h(t,k===undefined?p:{...p,key:k})};
const RNmod={View,Text,Image,TextInput,StyleSheet:{create:x=>x},FontSizePS:FS,FocusLayerPS:View,PopupMenuPS,MenuListItemPS:{Selectable},findNodeHandle:x=>x};
const ReactMod={...React};
globalThis.base_dll={c:{r:{exports:ReactMod},j:{exports:jsx}}};
globalThis.__dcordRequire={c:{1:{exports:RNmod}}};
globalThis.logs=[];const ol=console.log;console.log=(...a)=>{logs.push(a.join(' '));ol(...a)};
globalThis.StockButton=function(p){return h('div',{id:'popup',style:{position:'absolute',left:67,bottom:178,width:p.menuWidth||652,height:p.menuHeight,maxHeight:810}},h(React.Fragment,{},globalThis.__open===false?null:p.getMenu({})))};
globalThis.start=()=>{ // sniff ControlButton exactly as Control Center would
 base_dll.c.j.exports.jsx(StockButton,{label:'x',icon:'y',getMenu(){}});
 globalThis.root=createRoot(document.getElementById('root'));root.render(h(__dcordPanel.DcordControl,{}))};
