import {pump} from './canvas-host.js';
import React from 'react';
import {createRoot} from 'embedded-renderer';
import {windowRows} from 'ps5-window';

const View='View';
const ink=0xff0b1018, rail=0xff101824, card=0xff172231, line=0xff283747;
const white=0xfff6f8fc, muted=0xffa9bacb, accent=0xff77ccff, active=0xff203f5c;
const icons=['icon_home','action_search','icon_subscriptions','icon_channels','icon_history','icon_playlist','lb_ic_thumb_up','icon_music','icon_gaming','icon_live','icon_news','icon_shorts','icon_playlist','icon_history','icon_settings','action_screen_off'];
const settings=['Playback','SponsorBlock','DeArrow','Accounts','Network','Storage'];
const settingsInfo=['Quality, buffering and frame timing','Skip community-marked segments','Community titles and thumbnails','Sign in and switch profiles','Playback engine, DNS and proxy','Clear cache or video metadata'];
const settingsIcons=['icon_settings','lb_ic_skip_next','settings_dearrow','icon_channels','action_search','icon_playlist'];
const footerTop=1004;
const sponsorId=16;
function Op({op,x=0,y=0,w=0,h=0,value=0,index=-1,color=white,detail=0,label=''}) {
  return <View style={{op,x:Math.round(x),y:Math.round(y),w:Math.round(w),h:Math.round(h),value,index,color,detail,label}}/>;
}
function Box({x,y,w,h,r=0,color}){return <Op op={1} {...{x,y,w,h,color}} value={r}/>;}
function Text({x,y,w,size=24,color=white,source='',index=-1,children=''}) {
  return <Op op={2} {...{x,y,w,color,index}} value={size} label={source||children}/>;
}
function Icon({x,y,size,name,color=white}){return <Op op={3} {...{x,y,color}} w={size} h={size} label={name}/>;}
function Clip({x=0,y=0,w=1920,h=1080}){return <Op op={4} {...{x,y,w,h}}/>;}
function Rail({m,width}) {
  const open=m.expand>0.45;
  return <><Box x={0} y={0} w={width} h={1080} color={rail}/><Box x={width-1} y={0} w={1} h={1080} color={line}/>
    <Box x={24} y={34} w={50} h={50} r={15} color={active}/><Icon name="lb_ic_play" x={37} y={47} size={24} color={accent}/>
    {open&&<Text x={88} y={43} w={width-97} size={30}>PStube</Text>}
    <Box x={16} y={101} w={width-32} h={66} r={18} color={m.sidebar&&m.menu===-1?active:card}/>
    <Op op={6} x={28} y={111} w={46} h={46} value={23}/>
    {open&&<Text x={86} y={123} w={width-101} size={21} source="@account"/>}
    {m.menuItems.map((id,slot)=>{const y=185+slot*50,chosen=m.menu===id;
      if(id===sponsorId)return <React.Fragment key={id}>
        <Box x={16} y={991} w={width-32} h={46} r={15} color={chosen?active:card}/>
        <Text x={39} y={998} w={32} size={30} color={0xffff91be}>♥</Text>
        {open&&<Text x={85} y={1000} w={width-96} size={23} index={id} source="@menu" color={chosen?white:muted}/>}
        <Text x={0} y={1042} w={width} size={20} source="@version" color={muted}/>
      </React.Fragment>;
      return <React.Fragment key={id}>
      {chosen&&<Box x={16} y={y} w={width-32} h={46} r={14} color={active}/>}
      <Icon name={icons[id]} x={39} y={y+11} size={24} color={chosen?accent:muted}/>
      {open&&<Text x={85} y={y+9} w={width-96} size={23} index={id} source="@menu" color={chosen?white:muted}/>}
    </React.Fragment>;})}</>;
}
const shelfInfoHeight=100;
function Card({index,x,y,w,portrait=false,shelf=false,focus}) {
  const ih=Math.round(w*(portrait?16/9:9/16)),h=ih+(shelf?shelfInfoHeight:133);
  return <><Box x={x-3} y={y-3} w={w+6} h={h+6} r={17} color={focus?accent:card}/>
    <Box x={x} y={y} w={w} h={h} r={14} color={card}/>
    <Op op={5} {...{x,y,w,index}} h={ih} value={14} color={card}/>
    <Text x={x+15} y={y+ih+10} w={w-30} size={25} source={focus?'@focusedTitle':'@title'} index={index}/>
    <Text x={x+15} y={y+ih+43} w={w-30} size={20} source="@byline" index={index} color={muted}/>
    <Text x={x+15} y={y+ih+72} w={shelf?w*.55-20:w-30} size={20} source="@publication" index={index} color={muted}/>
    <Text x={x+(shelf?w*.55:15)} y={y+ih+(shelf?72:100)} w={shelf?w*.45-15:w-30} size={19} source="@ratings" index={index} color={muted}/></>;
}
function visible(count,stride,offset,viewport){
  const {required:[first,end]}=windowRows({rows:count,stride,top:0,scroll:offset*stride,viewport,focusedRow:-1,direction:0,ahead:0,behind:0});
  return Array.from({length:end-first},(_,i)=>first+i);
}
function Collection({m,left,width}) {
  const top=144,viewport=footerTop-14-top;
  const withChannels=m.channelList&&m.channelCount>0;
  const start=left+(withChannels?306:0),cols=withChannels?3:m.shorts?5:4;
  const gap=21,w=Math.floor((width-(start-left)-(cols-1)*gap)/cols);
  const shelfWidth=Math.floor((width-80-2*gap)/3);
  const cardHeight=Math.round(w*(m.shorts?16/9:9/16))+133;
  const cardRow=cardHeight+gap,channelRow=viewport/9;
  // The first row starts at the top. Subsequent focused cards sit halfway down the viewport.
  const scrollOffset=(stride,height,inset=0)=>m.vertical-Math.min(1,m.vertical)*((viewport-height)/2-inset)/stride;
  const selected=i=>!m.sidebar&&(!withChannels||!m.channelFocus)&&m.selected===i;
  const cards=[];
  if(m.shelves.length && !m.channelList){
    const portraitWidth=Math.floor((width-80-4*gap)/5);
    const rowHeight=r=>Math.round(m.shelves[r]?.[3]?portraitWidth*16/9:shelfWidth*9/16)+shelfInfoHeight;
    const focus=Math.min(Math.floor(m.vertical),m.shelves.length-1);
    const anchor=r=>r===0?top:top+(viewport-rowHeight(r))/2-48;
    const stride=r=>48+rowHeight(r)+gap;
    const fraction=Math.min(1,m.vertical-focus);
    let y=anchor(focus)+fraction*(anchor(focus+1)-anchor(focus)-stride(focus));
    const firstRow=Math.max(0,focus-1);
    if(firstRow<focus)y-=stride(firstRow);
    for(let r=firstRow;r<m.shelves.length && y<top+viewport;y+=stride(r),r++){
      if(!m.shelves[r] || y+stride(r)<=top)continue;
      const [first,count,offset,portrait]=m.shelves[r];
      const cols=portrait?5:3,cardWidth=portrait?portraitWidth:shelfWidth,pitch=cardWidth+gap;
      cards.push(<Text key={'s'+r} x={left} y={y} w={width} size={29} index={r} source="@shelf"/>);
      const begin=Math.max(0,Math.floor(offset)-1),end=Math.min(count,Math.floor(offset)+cols+3);
      for(let j=begin;j<end;j++)cards.push(<Card key={'v'+r+'-'+j} index={first+j} x={left+(offset>0?36:0)+(j-offset)*pitch} y={y+48} w={cardWidth} portrait={portrait} shelf focus={selected(first+j)}/>);
    }
  }else if(m.channelList&&!withChannels){
    for(const i of visible(m.count,channelRow,m.vertical,viewport))cards.push(<Channel key={i} index={i} x={left} y={top+(i-m.vertical)*channelRow} w={width} focus={selected(i)} fromRail={false}/>);
  }else{
    const offsetY=scrollOffset(cardRow,cardHeight);
    for(const row of visible(Math.ceil(m.count/cols),cardRow,offsetY,viewport)){
      for(let c=0;c<cols;c++){
        const i=row*cols+c;if(i<m.count)cards.push(<Card key={i} index={i} x={start+c*(w+gap)} y={top+(row-offsetY)*cardRow} w={w} portrait={m.shorts} focus={selected(i)}/>);
      }
    }
  }
  return <><Clip x={left-5} y={top-5} w={width+11} h={viewport+7}/>
    {withChannels&&visible(m.channelCount,channelRow,m.channelOffset,viewport).map(i=><Channel key={i} index={i} x={left} y={top+(i-m.channelOffset)*channelRow} w={280} focus={i===m.channelCursor} fromRail/>)}
    {cards}
    {!m.count&&<Text x={start+16} y={top+85} w={width-330} size={30} source="@empty"/>}
    <Clip/></>;
}
function Channel({index,x,y,w,focus,fromRail}){
  return <><Box x={x} y={y} w={w} h={76} r={14} color={focus?active:card}/>
    <Op op={7} x={x+12} y={y+10} w={56} h={56} index={index} value={fromRail?1:0}/>
    <Text x={x+84} y={y+24} w={w-98} size={22} index={index} source={fromRail?'@channelRail':'@title'}/></>;
}
function Settings({m,left,width}){
  if(m.group<0){
    const stride=Math.floor((width+24)/2);
    return settings.map((name,i)=>{let x=left+i%2*stride,y=175+Math.floor(i/2)*206;return <React.Fragment key={name}>
      <Box {...{x,y}} w={stride-24} h={175} r={23} color={i===m.setting?active:card}/>
      <Icon x={x+26} y={y+29} name={settingsIcons[i]} size={38} color={accent}/>
      <Text x={x+84} y={y+28} size={32} w={stride-130}>{name}</Text>
      <Text x={x+26} y={y+104} w={stride-68} color={muted}>{settingsInfo[i]}</Text>
    </React.Fragment>});
  }
  return <><Text x={left} y={158} w={width} size={28}>{settings[m.group]}</Text>
    {m.options.map((s,i)=><React.Fragment key={i}><Box x={left} y={222+i*94} w={width} h={76} r={16} color={i===m.setting?active:card}/>
      <Text x={left+24} y={242+i*94} w={width-60} size={26}>{s}</Text></React.Fragment>)}</>;
}
function SearchScreen({m}){
  const left=326,width=1268,top=272,stride=76;
  const sheetTop=1080-Math.round(544*m.sheet);
  const rows=Math.min(m.historyRows,m.historyCount,Math.floor((sheetTop-top)/stride));
  const listHeight=rows*stride;
  return <><Box x={0} y={0} w={1920} h={1080} color={ink}/>
    <Box x={left} y={72} w={width} h={88} r={26} color={m.historyIndex<0?accent:line}/>
    <Box x={left+3} y={75} w={width-6} h={82} r={23} color={card}/>
    <Icon name="action_search" x={left+29} y={100} size={32} color={accent}/>
    <Text x={left+84} y={94} w={width-124} size={33} source="@query"/>
    <Text x={left} y={209} w={width} size={29}>Recent searches</Text>
    {!rows&&<Text x={left+26} y={286} w={width-52} color={muted}>Your recent searches will appear here.</Text>}
    {Array.from({length:rows},(_,i)=>{
      const index=m.historyFirst+i,y=top+i*stride,focus=index===m.historyIndex;
      return <React.Fragment key={index}>
        {focus&&<Box x={left} y={y} w={width} h={68} r={14} color={active}/>}
        <Icon x={left+28} y={y+20} size={28} name="icon_history" color={focus?accent:muted}/>
        <Text x={left+82} y={y+16} w={width-130} size={26} index={index} source="@recentSearch"/>
      </React.Fragment>;
    })}
    {m.sheet===0&&m.historyCount>rows&&<><Box x={left+width+16} y={top} w={5} h={listHeight} r={2} color={line}/>
      <Box x={left+width+16} y={top+listHeight*m.historyFirst/m.historyCount} w={5} h={listHeight*rows/m.historyCount} r={2} color={accent}/></>}
    <Text x={left} y={1006} w={width} size={23} color={muted}>Cross  Select     Circle  Back</Text>
    {m.sheet>0&&<><Box x={0} y={sheetTop} w={1920} h={544} color={rail}/>
      <Box x={0} y={sheetTop} w={1920} h={2} color={line}/>
      <Op op={8} y={sheetTop+40}/>
      <Text x={left} y={sheetTop+445} w={width} size={23} color={muted}>Square  Shift     L1  Delete     R1  Search     Circle  Hide keyboard</Text>
    </>}
  </>;
}
function Browse({m}){
  if(m.keyboard)return <SearchScreen m={m}/>;
  const railWidth=Math.round(100+205*m.expand), left=railWidth+42,width=1920-left-42;
  return <><Box x={0} y={0} w={1920} h={1080} color={ink}/><Rail m={m} width={railWidth}/>
    {m.expand>0&&<Op op={9} x={1586} y={118*m.expand-98} w={292} h={92}/>}
    <Text x={left} y={42} w={width-(m.expand>0?400:200)} size={49} source="@heading"/>
    <Text x={left} y={103} w={width-250} size={21} source={m.settings?'@settingsSub':'@sectionInfo'} color={muted}/>
    {m.settings?(m.sidebar?null:<Settings {...{m,left,width}}/>):<Collection {...{m,left,width}}/>}
    <Box x={left} y={footerTop} w={width} h={1} color={line}/>
    <Text x={left} y={footerTop+21} w={Math.floor(width*.44)-24} size={23} source="@detail"/>
    <Text x={left+Math.floor(width*.44)} y={footerTop+23} w={width-Math.floor(width*.44)} size={20} source="@summary" color={muted}/>
  </>;
}
const root=createRoot({});
globalThis.renderPStube=(m)=>{pump();root.render(<Browse m={m}/>);pump();};
