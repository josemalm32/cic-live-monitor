/* Pages of the screens file (screens.h), drawn with the parts of ui.c. Included by it. */
#include "n57/screens.h"
static double shown(const N57Model *m,unsigned id,double v){return id==N57_POWER && m->units_cv?v*1.3596216173:v;}
/* Scale of a widget without its own, in the unit of the file. */
static void usual_range(const N57Model *m,const N57Widget *w,float *min,float *max)
{
 unsigned id=w->signal[0];const N57Definition *d=&n57_definition[id];
 if(w->ranged){*min=w->min;*max=w->max;return;}
 *min=d->min<0 && id!=N57_IGNITION && (id<N57_CORR1 || id>N57_CORR6)?0.0f:(float)d->min;*max=(float)d->max;
 if(id==N57_RPM)*max=!strncmp(m->identity,"DME / ",6)?(w->kind==N57_W_GAUGE?10000.0f:7500.0f):(w->kind==N57_W_GAUGE?6000.0f:5000.0f);
 else if(id==N57_BOOST)*max=w->kind==N57_W_GAUGE?3.0f:2.5f;
 else if(id==N57_COOLANT || id==N57_OIL){*min=40;*max=w->kind==N57_W_GAUGE?140.0f:130.0f;}
 else if(id==N57_POWER)*max=220;
 else if(id==N57_TORQUE)*max=800;
 else if(id==N57_LAMBDA1 || id==N57_LAMBDA2)*max=2;
}
static unsigned tint(const N57Widget *w){return w->colored?w->color:accent(w->signal[0]);}
static lv_obj_t *raw_label(lv_obj_t *p,const char *s,int x,int y,int w,const lv_font_t *font,unsigned color)
{
 lv_obj_t *o=label(p,"",x,y,w,font,color);lv_label_set_text(o,s);return o; /* the words of the user are not translated */
}
static void user_ticks(lv_event_t *event)
{
 lv_obj_draw_part_dsc_t *d=lv_event_get_draw_part_dsc(event);const N57UserUi *s=lv_event_get_user_data(event);
 if(d && d->type==LV_METER_DRAW_PART_TICK && d->text)
  snprintf(d->text,16,"%.*f",s->decimals,(double)d->value/(double)s->scale);
}
/* Divisions of a dial with round numbers: steps of 1, 2, 2.5 or 5 and their tens. */
static int divisions(float span,int most,int *decimals)
{
 int n;double unit;
 for(n=most;n>=3;n--)for(unit=0.01;unit<10000;unit*=10){
  static const double nice[]={1,2,2.5,5};unsigned i;
  for(i=0;i<4;i++){
   double step=nice[i]*unit,off=(double)span/n-step;
   if(off>-step*0.001 && off<step*0.001){
    *decimals=unit>=(i==2?10:1)*0.99?0:unit>=(i==2?1:0.1)*0.99?1:2;return n;
   }
  }
 }
 *decimals=span<=4?2:span<=40?1:0;return 4;
}
static void user_gauge(N57Ui *u,const N57Model *m,const N57Widget *w,N57UserUi *s,int x,int y,int width,int height)
{
 int size=width<height?width:height,edge[4],z,steps;char name[48];const char *unit=n57_display_unit(m,w->signal[0]);
 lv_obj_t *o=lv_meter_create(u->screen),*l;lv_meter_scale_t *scale;unsigned color[3];
 const lv_font_t *font=size>=280?&lv_font_montserrat_48:size>=200?&lv_font_montserrat_40:&lv_font_montserrat_28;
 x+=(width-size)/2;y+=(height-size)/2;
 /* LVGL meters are integer: small scales are drawn in hundredths. */
 s->gauge=o;s->scale=s->max-s->min<=20.0f?100.0f:1.0f;s->cached=-1;
 edge[0]=(int)(s->min*s->scale);edge[3]=(int)(s->max*s->scale);
 if(edge[3]<=edge[0])edge[3]=edge[0]+1;
 edge[1]=edge[0];edge[2]=edge[3];color[0]=GREEN;color[1]=w->zoned?AMBER:tint(w);color[2]=RED;
 if(w->zoned){edge[1]=(int)(shown(m,w->signal[0],w->zone[0])*s->scale);edge[2]=(int)(shown(m,w->signal[0],w->zone[1])*s->scale);}
 else if(!w->colored && (w->signal[0]==N57_RPM || !w->ranged)){
  Dial d;unsigned id=w->signal[0];
  if(id==N57_RPM){edge[1]=edge[0]+(edge[3]-edge[0])*60/100;edge[2]=edge[0]+(edge[3]-edge[0])*85/100;color[1]=AMBER;}
  else if(id==N57_BOOST || id==N57_COOLANT || id==N57_OIL){dial_scale(m,id,&d);edge[1]=d.edge[0];edge[2]=d.edge[1];memcpy(color,d.zone,sizeof color);}
 }
 lv_obj_set_pos(o,x,y);lv_obj_set_size(o,size,size);
 lv_obj_set_style_bg_opa(o,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(o,0,0);
 lv_obj_set_style_pad_all(o,10,0);lv_obj_set_style_text_color(o,lv_color_hex(MUTED),0);
 lv_obj_set_style_text_font(o,&lv_font_montserrat_14,0);
 lv_obj_set_style_bg_color(o,lv_color_hex(HOT),LV_PART_INDICATOR);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,LV_PART_INDICATOR);
 lv_obj_set_style_size(o,16,LV_PART_INDICATOR);lv_obj_set_style_radius(o,LV_RADIUS_CIRCLE,LV_PART_INDICATOR);
 scale=lv_meter_add_scale(o);steps=divisions(s->max-s->min,size<240?5:10,&s->decimals);
 lv_meter_set_scale_ticks(o,scale,(uint16_t)(steps*5+1),2,8,lv_color_hex(LINE));
 lv_meter_set_scale_major_ticks(o,scale,5,3,14,lv_color_hex(TEXT),12);
 lv_meter_set_scale_range(o,scale,edge[0],edge[3],250,145);
 lv_obj_add_event_cb(o,user_ticks,LV_EVENT_DRAW_PART_BEGIN,s);
 for(z=0;z<3;z++)if(edge[z+1]>edge[z]){
  lv_meter_indicator_t *arc=lv_meter_add_arc(o,scale,8,lv_color_hex(color[z]),0);
  lv_meter_set_indicator_start_value(o,arc,edge[z]);lv_meter_set_indicator_end_value(o,arc,edge[z+1]);
 }
 s->needle=lv_meter_add_needle_line(o,scale,5,lv_color_hex(HOT),-14);
 l=s->value=label(u->screen,"--",x+10,y+size*3/5,size-20,font,TEXT);s->font=font;
 lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
 if(w->signal[0]==N57_RPM || !*unit)snprintf(name,sizeof name,"%s",n57_definition[w->signal[0]].name);
 else snprintf(name,sizeof name,"%s / %s",n57_definition[w->signal[0]].name,unit);
 l=caps(label(u->screen,name,x+10,y+size*3/5+font->line_height,size-20,&lv_font_montserrat_14,MUTED));
 lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
}
static void user_chart(N57Ui *u,const N57Widget *w,N57UserUi *s,int x,int y,int width,int height)
{
 static const unsigned colors[]={AMBER,0x6bbaff,0x6ed6b6};unsigned i;
 lv_obj_t *p=panel(u->screen,x,y,width,height),*c=lv_chart_create(p);
 lv_obj_set_pos(c,8,30);lv_obj_set_size(c,width-18,height-40);
 lv_obj_set_style_bg_color(c,lv_color_hex(PANEL),0);lv_obj_set_style_bg_opa(c,LV_OPA_COVER,LV_PART_MAIN);
 lv_obj_set_style_border_width(c,0,0);lv_obj_set_style_pad_all(c,0,0);
 lv_obj_set_style_line_width(c,1,LV_PART_MAIN);lv_obj_set_style_line_opa(c,LV_OPA_COVER,LV_PART_MAIN);
 lv_obj_set_style_line_color(c,lv_color_hex(LINE),LV_PART_MAIN);
 lv_obj_set_style_line_width(c,2,LV_PART_ITEMS);lv_obj_set_style_line_opa(c,LV_OPA_COVER,LV_PART_ITEMS);
 lv_obj_set_style_size(c,0,LV_PART_INDICATOR);
 s->every=width-18<=(int)N57_HISTORY?2u:1u; /* LVGL needs more pixels than points */
 lv_chart_set_point_count(c,(uint16_t)((N57_HISTORY+s->every-1u)/s->every));lv_chart_set_range(c,LV_CHART_AXIS_PRIMARY_Y,0,1000);
 lv_chart_set_div_line_count(c,5,6);
 for(i=0;i<w->count;i++){
  unsigned color=!i && w->colored?w->color:colors[i];
  label(p,n57_definition[w->signal[i]].name,10+(int)i*(width-20)/w->count,8,(width-20)/w->count-4,&lv_font_montserrat_14,color);
  s->series[i]=lv_chart_add_series(c,lv_color_hex(color),LV_CHART_AXIS_PRIMARY_Y);
 }
 s->chart=c;s->drawn=0;
}
static void user_shift(lv_obj_t *p,N57UserUi *s,int x,int y,int w,int h)
{
 unsigned k,n=sizeof s->seg/sizeof *s->seg;int sw;
 while(n>8 && (w-(int)(n-1)*4)/(int)n<6)n-=4;
 sw=(w-(int)(n-1)*4)/(int)n;s->segments=n;s->lit=0;
 for(k=0;k<n;k++){
  lv_obj_t *o=lv_obj_create(p);lv_obj_remove_style_all(o);
  lv_obj_set_pos(o,x+(int)k*(w+4)/(int)n,y);lv_obj_set_size(o,sw,h);
  lv_obj_set_style_bg_color(o,lv_color_hex(SEG_OFF),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
  lv_obj_set_style_radius(o,2,0);s->seg[k]=o;
 }
}
void n57_ui_grid(const N57Ui *u,int out[4])
{
 out[1]=PAGE_TOP;out[2]=(u->width-48)/(int)N57_GRID_COLS;out[3]=(PAGE_BOTTOM(u->height)-PAGE_TOP)/(int)N57_GRID_ROWS;
 out[0]=(u->width-out[2]*(int)N57_GRID_COLS)/2;
}
static void user_build(N57Ui *u,const N57Model *m)
{
 const N57UserPage *page=&m->screens->page[m->page-N57_PAGES];unsigned i;
 int g[4],left,top,cw,ch;
 n57_ui_grid(u,g);left=g[0];top=g[1];cw=g[2];ch=g[3];
 u->user=page;
 for(i=0;i<page->count;i++){
  const N57Widget *w=page->widget+i;N57UserUi *s=u->widget+i;lv_obj_t *p;
  int x=left+w->x*cw+4,y=top+w->y*ch,width=w->w*cw-8,height=w->h*ch-8,bar_height=height>120?16:height>70?10:6,tight=w->kind==N57_W_BAR && height<=70;
  if(w->kind!=N57_W_TEXT && w->kind!=N57_W_CHART){
   usual_range(m,w,&s->min,&s->max);
   s->min=(float)shown(m,w->signal[0],s->min);s->max=(float)shown(m,w->signal[0],s->max);
  }
  switch(w->kind){
  case N57_W_GAUGE:user_gauge(u,m,w,s,x,y,width,height);break;
  case N57_W_CHART:user_chart(u,w,s,x,y,width,height);break;
  case N57_W_TEXT:{
   const lv_font_t *f=height>200?&lv_font_montserrat_40:height>100?&lv_font_montserrat_28:&lv_font_montserrat_20;
   p=raw_label(u->screen,w->text,x,y+(height-f->line_height)/2,width,f,w->colored?w->color:TEXT);
   lv_obj_set_style_text_align(p,LV_TEXT_ALIGN_CENTER,0);break;}
  case N57_W_SHIFT:
   p=panel(u->screen,x,y,width,height);user_shift(p,s,10,10,width-22,height-22);break;
  default:{ /* number and bar */
   int below=w->kind==N57_W_BAR?bar_height+(tight?6:12):0,room=height-below-28;
   const lv_font_t *f=room>=70?&lv_font_montserrat_48:room>=46?&lv_font_montserrat_40:room>=30?&lv_font_montserrat_28:&lv_font_montserrat_20;
   p=panel(u->screen,x,y,width,height);
   bar(p,0,0,width,3,tint(w));lv_obj_set_style_radius(lv_obj_get_child(p,-1),0,0);
   caps(label(p,n57_definition[w->signal[0]].name,14,tight?4:room<30?6:9,width-28,&lv_font_montserrat_14,MUTED));
   s->value=label(p,"--",14,tight?19:(room<30?22:26)+(room-f->line_height)/2,width-28,f,TEXT);s->font=f;
   if(w->kind==N57_W_BAR){
    lv_obj_t *b=s->bar=lv_bar_create(p);
    lv_obj_set_pos(b,14,height-bar_height-(tight?6:8));lv_obj_set_size(b,width-30,bar_height);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x0a1018),LV_PART_MAIN);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_set_style_radius(b,1,LV_PART_MAIN);lv_obj_set_style_radius(b,1,LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b,LV_OPA_COVER,LV_PART_INDICATOR);lv_obj_set_style_bg_color(b,lv_color_hex(tint(w)),LV_PART_INDICATOR);
    lv_bar_set_range(b,0,1000);
   }}
  }
 }
}
/* One point a second of every signal, while the graphic view is open: the charts of the user. */
static void user_trace(N57Ui *u,const N57Model *m,uint32_t now)
{
 unsigned i;
 if(!m->screens || !m->screens->pages)return;
 if(u->trace_mask!=m->available || u->trace_bank!=m->secondary){u->trace_mask=m->available;u->trace_bank=m->secondary;u->trace_count=0;}
 if(u->trace_count && (uint32_t)(now-u->trace_stamp)<1000u)return;
 for(i=0;i<N57_DPF_DIFF_FLT;i++)u->trace[i][u->trace_head]=n57_valid(m,i,now)?(float)m->sample[i].value:N57_NO_VALUE;
 u->trace_head=(u->trace_head+1u)%N57_HISTORY;if(u->trace_count<N57_HISTORY)u->trace_count++;
 u->trace_stamp=now;u->traced++;
}
static void user_series(const N57Ui *u,const N57Widget *w,N57UserUi *s)
{
 unsigned k,j;
 if(s->drawn==u->traced)return;
 s->drawn=u->traced;
 for(k=0;k<w->count;k++){
  const N57Definition *d=&n57_definition[w->signal[k]];lv_coord_t *points=lv_chart_get_y_array(s->chart,s->series[k]);
  for(j=0;j<N57_HISTORY;j+=s->every){
   float v=j<N57_HISTORY-u->trace_count?N57_NO_VALUE:u->trace[w->signal[k]][(u->trace_head+j)%N57_HISTORY];
   points[j/s->every]=v==N57_NO_VALUE?LV_CHART_POINT_NONE:(lv_coord_t)(((double)v-d->min)*1000.0/(d->max-d->min));
  }
 }
 lv_chart_refresh(s->chart);
}
static void user_update(N57Ui *u,const N57Model *m,uint32_t now)
{
 unsigned i,k;char b[128];
 for(i=0;i<u->user->count;i++){
  const N57Widget *w=u->user->widget+i;N57UserUi *s=u->widget+i;unsigned id=w->signal[0];int valid;float v,part;
  if(w->kind==N57_W_TEXT)continue;
  if(w->kind==N57_W_CHART){user_series(u,w,s);continue;}
  valid=n57_valid(m,id,now);v=valid?(float)n57_display_value(m,id):s->min;
  part=(v-s->min)/(s->max-s->min);part=part<0?0:part>1?1:part;
  if(s->value){
   if(valid)value_text(m,id,s->gauge!=NULL,b);else strcpy(b,"--");
   set_color(s->value,!valid?MUTED:w->colored?w->color:id==N57_POWER?HOT:TEXT);
   put_value(s->value,s->font,b);
  }
  if(s->bar && lv_bar_get_value(s->bar)!=(int)(part*1000.0f))lv_bar_set_value(s->bar,(int)(part*1000.0f),LV_ANIM_OFF);
  if(s->segments){
   unsigned lit=!valid?0u:(unsigned)(part*(float)s->segments+0.5f);
   float z1=w->zoned?((float)shown(m,id,w->zone[0])-s->min)/(s->max-s->min):0.60f;
   float z2=w->zoned?((float)shown(m,id,w->zone[1])-s->min)/(s->max-s->min):0.85f;
   for(k=0;k<s->segments && lit!=s->lit;k++)if((k<lit)!=(k<s->lit)){
    float at=(float)k/(float)s->segments;
    lv_obj_set_style_bg_color(s->seg[k],lv_color_hex(k>=lit?SEG_OFF:at<z1?(w->colored?w->color:GREEN):at<z2?0xffd21f:HOT),0);
   }
   s->lit=lit;
  }
  if(s->gauge){
   float target=(s->min+part*(s->max-s->min))*s->scale;int value,cached;
   if(s->cached==-1 || s->cached==-2 || !valid || !u->ease)s->needle_at=target;
   else {
    float step=(target-s->needle_at)*0.45f;
    s->needle_at=step<0.5f && step>-0.5f?target:s->needle_at+step;
   }
   value=(int)(s->needle_at<0?s->needle_at-0.5f:s->needle_at+0.5f);cached=valid?value-(int)(s->min*s->scale):-2;
   if(cached==-1)cached=0;
   if(s->cached==cached)continue;
   if((s->cached==-2)!=(cached==-2) || s->cached==-1){s->needle->opa=valid?LV_OPA_COVER:LV_OPA_TRANSP;lv_obj_invalidate(s->gauge);}
   s->cached=cached;lv_meter_set_indicator_value(s->gauge,s->needle,value);
  }
 }
}
