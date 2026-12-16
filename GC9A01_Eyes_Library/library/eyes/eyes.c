#include "eyes.h"
#include "gc9a01_internal.h"
#include <string.h>
#define ROWS 8
#define EMPTY 0
#define READY 1
#define FLIGHT 2
typedef struct { uint8_t bytes[240*ROWS*2]; uint8_t state,target; uint16_t x,y,w; uint32_t size; } strip_t;
static strip_t strips[2] __attribute__((aligned(4)));
static eyes_config_t cfg;
static eyes_stats_t stats;
static eyes_pose_t desired,current,previous;
static bool initialized,active,valid,broadcast;
static int panel_count(void){return cfg.panel_mask==3&&!broadcast?2:1;}
static bool same_panels(const eyes_asset_t *a){
 const eyes_asset_panel_t *p=&a->panel[0],*q=&a->panel[1];
 return p->composite==q->composite&&p->composite_alpha==q->composite_alpha&&p->background==q->background&&p->iris==q->iris&&p->shine==q->shine&&
 p->iris_alpha==q->iris_alpha&&p->pupil_alpha==q->pupil_alpha&&p->shine_alpha==q->shine_alpha&&
 p->upper_open==q->upper_open&&p->lower_open==q->lower_open&&p->upper_closed==q->upper_closed&&p->lower_closed==q->lower_closed&&p->pupil_cx==q->pupil_cx&&p->pupil_cy==q->pupil_cy;
}
static uint8_t next_eye;
static uint16_t next_y;
static uint32_t next_frame,frame_start;
static unsigned pupil_frame;
static int16_t xmap[2][240],ymap[240],pmap_x[2][240],pmap_y[2][240];
static int16_t lid_top[2][240],lid_bottom[2][240];
static uint32_t random_state=0x75A341U,auto_start,auto_next,blink_start,next_blink;
static int16_t auto_from_x,auto_from_y,auto_to_x,auto_to_y;
static uint32_t random32(void) { random_state^=random_state<<13;random_state^=random_state>>17;random_state^=random_state<<5;return random_state; }
static bool asset_ok(const eyes_asset_t *a)
{
  if(!a || a->version!=EYES_ASSET_VERSION || (a->texture_size!=128 && a->texture_size!=240) ||
     !a->blink_ms || a->blink_max_ms<a->blink_min_ms || a->iris_radius>120 || a->gaze_x>70 || a->gaze_y>60) return false;
  for(int i=0;i<2;++i){const eyes_asset_panel_t *p=&a->panel[i];
    if(!p->composite||!p->composite_alpha||!p->background||!p->iris||!p->shine||!p->iris_alpha||!p->pupil_alpha||!p->shine_alpha||
       !p->upper_open||!p->upper_closed||!p->lower_open||!p->lower_closed) return false;
  }return true;
}
gc9a01_status_t Eyes_Init(const eyes_config_t *c)
{
  if(active) return GC9A01_NOT_READY;
  if(!c||!asset_ok(c->asset)||!c->fps||c->fps>60||(c->panel_mask!=1&&c->panel_mask!=3))return GC9A01_INVALID_ARGUMENT;
  cfg=*c;broadcast=same_panels(c->asset);memset(strips,0,sizeof(strips));stats=(eyes_stats_t){0};desired=(eyes_pose_t){0,0,0,256};
  valid=false;active=false;initialized=true;next_frame=gc9a01_millis();
  auto_start=auto_next=next_frame;next_blink=next_frame+2000;blink_start=0;
  auto_from_x=auto_from_y=auto_to_x=auto_to_y=0;random_state=0x75A341U;
  return GC9A01_OK;
}
gc9a01_status_t Eyes_SetPose(eyes_pose_t p)
{
  if(p.x < -70||p.x>70||p.y < -60||p.y>60||p.blink>256||p.pupil<128||p.pupil>384)return GC9A01_INVALID_ARGUMENT;
  desired=p;return GC9A01_OK;
}
gc9a01_status_t Eyes_SetAsset(const eyes_asset_t *a)
{
  if(!initialized)return GC9A01_NOT_READY;
  if(active)return GC9A01_NOT_READY;
  if(!asset_ok(a))return GC9A01_INVALID_ARGUMENT;
  cfg.asset=a;broadcast=same_panels(a);valid=false;return GC9A01_OK;
}
bool Eyes_IsIdle(void){return !active;}
const eyes_stats_t *Eyes_GetStats(void){return &stats;}
static void animate(uint32_t now)
{
  if((int32_t)(now-auto_next)>=0){auto_from_x=desired.x;auto_from_y=desired.y;
    auto_to_x=(int)(random32()%(2U*cfg.asset->gaze_x+1U))-cfg.asset->gaze_x;
    auto_to_y=(int)(random32()%(2U*cfg.asset->gaze_y+1U))-cfg.asset->gaze_y;
    auto_start=now;auto_next=now+1200U+random32()%2000U;
  }
  uint32_t t=now-auto_start;if(t>450)t=450;
  int u=(int)t*256/450,ease=u*u*(768-2*u)/65536;
  desired.x=auto_from_x+(auto_to_x-auto_from_x)*ease/256;
  desired.y=auto_from_y+(auto_to_y-auto_from_y)*ease/256;
  if(!blink_start && (int32_t)(now-next_blink)>=0)blink_start=now?now:1;
  desired.blink=0;
  if(blink_start){uint32_t t=now-blink_start,d=cfg.asset->blink_ms;
    if(t<d/2)desired.blink=t*512/d;
    else if(t<d)desired.blink=(d-t)*512/d;
    else{blink_start=0;next_blink=now+cfg.asset->blink_min_ms+random32()%(1U+cfg.asset->blink_max_ms-cfg.asset->blink_min_ms);}
  }
  int pulse=(now/35)%64;if(pulse>32)pulse=64-pulse;desired.pupil=240+pulse;
}
static void maps(void)
{
  const eyes_asset_t *a=cfg.asset;int n=a->texture_size;
  pupil_frame=(current.pupil-128U+16U)/32U;if(pupil_frame>8)pupil_frame=8;
  for(int y=0;y<240;++y){int v=y-current.y;ymap[y]=(v>=0&&v<240)?v*n/240:-1;}
  for(int e=0;e<2;++e){const eyes_asset_panel_t *p=&a->panel[e];
    for(int x=0;x<240;++x){int v=x-current.x;xmap[e][x]=(v>=0&&v<240)?v*n/240:-1;
      int pv=p->pupil_cx+(x-current.x-p->pupil_cx)*256/(int)current.pupil;
      pmap_x[e][x]=(pv>=0&&pv<240)?pv*n/240:-1;
      int py=p->pupil_cy+(x-current.y-p->pupil_cy)*256/(int)current.pupil;
      pmap_y[e][x]=(py>=0&&py<240)?py*n/240:-1;
      lid_top[e][x]=p->upper_open[x]+(p->upper_closed[x]-p->upper_open[x])*current.blink/256;
      lid_bottom[e][x]=p->lower_open[x]+(p->lower_closed[x]-p->lower_open[x])*current.blink/256;
    }
  }
}
static uint16_t blend(uint16_t bg,uint16_t fg,unsigned alpha)
{
  if(!alpha)return bg;
  if(alpha==255)return fg;
  unsigned inv=255-alpha;
  unsigned r=(((fg>>11)*alpha+(bg>>11)*inv+127)/255);
  unsigned g=((((fg>>5)&63)*alpha+((bg>>5)&63)*inv+127)/255);
  unsigned b=(((fg&31)*alpha+(bg&31)*inv+127)/255);
  return (uint16_t)((r<<11)|(g<<5)|b);
}
static void render(strip_t *b,int e,int y,int x0,int x1)
{
  const eyes_asset_t *a=cfg.asset;const eyes_asset_panel_t *p=&a->panel[e];unsigned n=a->texture_size,o=0;
  for(int yy=y;yy<y+ROWS;++yy)for(int x=x0;x<=x1;++x){uint16_t color;
    if(yy<=lid_top[e][x]||yy>=lid_bottom[e][x])color=a->lid_color;
    else if(yy<=lid_top[e][x]+a->lash_width)color=a->lash_color;
    else{color=p->background[yy*240+x];int tx=xmap[e][x],ty=ymap[yy];
      if(a->iris_fixed){
        unsigned k=(unsigned)yy*n/240*n+(unsigned)x*n/240;
        unsigned alpha=p->iris_alpha[k];if(alpha)color=blend(color,p->iris[k],alpha);
        int px=pmap_x[e][x],py=pmap_y[e][yy];
        if(px>=0&&py>=0){alpha=p->pupil_alpha[(unsigned)py*n+px];if(alpha)color=blend(color,a->pupil_color,alpha);}
        if(tx>=0&&ty>=0){k=(unsigned)ty*n+tx;alpha=p->shine_alpha[k];if(alpha)color=blend(color,p->shine[k],alpha);}
      }else if(tx>=0&&ty>=0){unsigned k=pupil_frame*n*n+(unsigned)ty*n+tx;
        unsigned alpha=p->composite_alpha[k];
        if(alpha)color=alpha==255?p->composite[k]:blend(color,p->composite[k],alpha);
      }
    }
    b->bytes[o++]=(uint8_t)(color>>8);b->bytes[o++]=(uint8_t)color;
  }
  b->x=x0;b->y=y;b->w=x1-x0+1;b->size=o;b->target=broadcast?cfg.panel_mask:(uint8_t)(1U<<e);b->state=READY;
}
static bool render_next(strip_t *b)
{
  int count=panel_count();
  while(next_eye<count){int e=next_eye,y=next_y;next_y+=ROWS;if(next_y>=240){next_y=0;++next_eye;}
    int x0=0,x1=239;
    if(valid&&current.blink==previous.blink){
      if(current.x==previous.x&&current.y==previous.y&&current.pupil==previous.pupil)continue;
      const eyes_asset_panel_t *p=&cfg.asset->panel[e];
      int ymin=p->bounds_y0+(current.y<previous.y?current.y:previous.y);
      int ymax=p->bounds_y1+(current.y>previous.y?current.y:previous.y);
      if(y+ROWS-1<ymin||y>ymax)continue;
      x0=p->bounds_x0+(current.x<previous.x?current.x:previous.x);
      x1=p->bounds_x1+(current.x>previous.x?current.x:previous.x);
      if(x0<0)x0=0;
      if(x1>239)x1=239;
      if(x0>x1)continue;
    }
    render(b,e,y,x0,x1);return true;
  }return false;
}
bool Eyes_NeedsService(void)
{
  if(!initialized)return false;
  if(!active)return (int32_t)(gc9a01_millis()-next_frame)>=0;
  bool flight=false,empty=false;
  for(int i=0;i<2;++i){flight|=strips[i].state==FLIGHT;empty|=strips[i].state==EMPTY;}
  bool complete=false;if(GC9A01_Poll(&complete)!=GC9A01_OK)return true;
  return complete || (flight&&empty&&next_eye<panel_count());
}
gc9a01_status_t Eyes_Process(void)
{
  if(!initialized)return GC9A01_NOT_READY;
  uint32_t enter=gc9a01_micros();gc9a01_status_t status=GC9A01_OK;bool complete=false;
  status=GC9A01_Poll(&complete);if(status!=GC9A01_OK)goto done;
  if(complete)for(int i=0;i<2;++i)if(strips[i].state==FLIGHT)strips[i].state=EMPTY;
  if(!active){uint32_t now=gc9a01_millis();if((int32_t)(now-next_frame)<0)goto done;
    if(cfg.automatic)animate(now);
    current=desired;frame_start=gc9a01_millis();next_frame=now+1000U/cfg.fps;
    next_y=0;next_eye=0;active=true;maps();
  }
  if(complete)for(int i=0;i<2;++i)if(strips[i].state==READY){strip_t *b=&strips[i];
    status=GC9A01_Select(b->target);if(status==GC9A01_OK)status=GC9A01_SetWindow(b->x,b->y,b->x+b->w-1,b->y+ROWS-1);
    if(status==GC9A01_OK)status=GC9A01_WritePixels(b->bytes,b->size,true);
    if(status!=GC9A01_OK)goto done;
    b->state=FLIGHT;break;
  }
  for(int i=0;i<2;++i)if(strips[i].state==EMPTY){(void)render_next(&strips[i]);break;}
  if(next_eye>=panel_count()&&strips[0].state==EMPTY&&strips[1].state==EMPTY){
    active=false;valid=true;previous=current;++stats.frames;stats.last_frame_us=(gc9a01_millis()-frame_start)*1000U;
  }
done:
  stats.service_us+=(uint32_t)(gc9a01_micros()-enter);
  if(status!=GC9A01_OK){active=false;valid=false;}
  return status;
}
