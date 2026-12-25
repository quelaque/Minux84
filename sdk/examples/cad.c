/* cad.c - CAD: technical drawings made of lines, rectangles, circles,
 * dimensions and labels.
 *     cad [drawing.cad]
 * Unlike Paint it keeps shapes, not dots: select one and move it, delete
 * or duplicate it, zoom in and out, snap to a 10 mm grid, and dimension
 * lines that show their length. Lengths are in millimetres (one unit).
 * Tools: arrow (select, move), line, rectangle, circle (from the centre),
 * dimension, label, hand (move the view).
 * File: New, Open, Save, Save As, Quit. Edit: Undo, Delete, Duplicate.
 * View: Zoom In, Zoom Out, Actual Size, Grid, Snap to Grid.
 * A drawing file: "M84C", the number of shapes (16-bit), 32 labels of 16
 * characters, then 10 bytes per shape.                                     */
#include "minux84.h"

static const m84_api *os;
static unsigned char *scr;
#define AX0 48                     /* the drawing area on the screen */
#define AY0 24
#define AX1 508
#define AY1 318
#define MAXO 200
#define GRID 10
enum { K_LINE=1, K_RECT, K_CIRC, K_DIM, K_TEXT };
struct obj { char k, t; short a, b, c, d; };   /* circle: a,b centre, c radius; text: t = label */
static struct obj ob[MAXO], uob[MAXO];
static int no, uno, can_undo, sel=-1, tool=1, dirty, z, ox, oy, grid=1, snap=1;
static char lab[32][16];
static char fname[48];
static const char *const tname[7]={"Select","Line","Rectangle","Circle","Dimension","Label","Move view"};

static const unsigned short ticon[7][16]={
  {0x0000,0x0800,0x0C00,0x0E00,0x0F00,0x0F80,0x0FC0,0x0FE0,0x0FF0,0x0F80,0x0DC0,0x09C0,0x00E0,0x00E0,0x0000,0x0000}, /* arrow */
  {0x0000,0x6000,0x6000,0x1000,0x0800,0x0400,0x0200,0x0100,0x0080,0x0040,0x0020,0x0010,0x000C,0x000C,0x0000,0x0000}, /* line */
  {0x0000,0x0000,0x3FFC,0x2004,0x2004,0x2004,0x2004,0x2004,0x2004,0x2004,0x2004,0x3FFC,0x0000,0x0000,0x0000,0x0000}, /* rect */
  {0x0000,0x07E0,0x1818,0x2004,0x2004,0x4002,0x4182,0x4182,0x4002,0x4002,0x2004,0x2004,0x1818,0x07E0,0x0000,0x0000}, /* circle */
  {0x0000,0x0000,0x8001,0x8001,0xA005,0xFFFF,0xA005,0x8001,0x8001,0x0000,0x0670,0x0910,0x0130,0x0210,0x0F70,0x0000}, /* dim */
  {0x0000,0x0000,0x0180,0x0180,0x0240,0x0240,0x0420,0x0420,0x0FF0,0x0810,0x1008,0x1008,0x381C,0x0000,0x0000,0x0000}, /* text */
  {0x0000,0x0180,0x1A70,0x2648,0x264A,0x124D,0x1249,0x6809,0x9801,0x8802,0x4002,0x2002,0x1004,0x0804,0x0408,0x07F8}, /* hand */
};
static const char *const titles[]={"File","Edit","View",0};
static const char *const m_file[]={"New|N","Open...|O","Save|S","Save As...","-","Quit|Q",0};
static const char *m_edit[]={"(Undo|Z","-","(Delete","(Duplicate|D",0};
static const char *m_view[]={"Zoom In|+","Zoom Out|-","Actual Size|1","-","!Grid","!Snap to Grid",0};
static const char *const *const items[]={m_file,(const char*const*)m_edit,(const char*const*)m_view};

/* ---- world (mm) and screen ---- */
static int sx(int w){ return AX0+((w-ox)<<z); }
static int sy(int w){ return AY0+((w-oy)<<z); }
static int wx(int s){ return ox+((s-AX0)>>z); }
static int wy(int s){ return oy+((s-AY0)>>z); }
static int snapv(int v){ if(v<0) v=0; if(v>4000) v=4000; return snap?(v+GRID/2)/GRID*GRID:v; }
static int isqrt(long v){ long r=0,b=1L<<30; while(b>v) b>>=2; while(b){ if(v>=r+b){ v-=r+b; r=(r>>1)+b; } else r>>=1; b>>=2; } return r; }
static int iabs(int v){ return v<0?-v:v; }

/* ---- pixels, clipped to the drawing area ---- */
static int xorm;
static void plot(int x,int y){ if(x<AX0+1||x>=AX1-1||y<AY0+1||y>=AY1-1) return; unsigned char*p=scr+y*64+(x>>3), m=0x80>>(x&7); if(xorm)*p^=m; else *p|=m; }
static void line(int x0,int y0,int x1,int y1){
  int dx=iabs(x1-x0), dy=-iabs(y1-y0), sx_=x0<x1?1:-1, sy_=y0<y1?1:-1, e=dx+dy, n=0;
  for(;;){ plot(x0,y0); if((x0==x1&&y0==y1)||++n>9000) break; int e2=2*e; if(e2>=dy){ e+=dy; x0+=sx_; } if(e2<=dx){ e+=dx; y0+=sy_; } } }
static void circle(int cx,int cy,int r){ int x=r,y=0,e=1-r; if(r>9000) return;
  while(x>=y){ plot(cx+x,cy+y); plot(cx-x,cy+y); plot(cx+x,cy-y); plot(cx-x,cy-y); plot(cx+y,cy+x); plot(cx-y,cy+x); plot(cx+y,cy-x); plot(cx-y,cy-x);
    y++; if(e<0) e+=2*y+1; else { x--; e+=2*(y-x)+1; } } }
static void num(int v,char*o){ char b[8]; int i=0,k=0; if(v<0){ o[k++]='-'; v=-v; } do{ b[i++]='0'+v%10; v/=10; }while(v); while(i) o[k++]=b[--i]; o[k]=0; }
/* a label: drawn only if it fits inside the area; white behind it when boxed */
static void label(int x,int y,const char*s,int boxed){ int w=os->textwidth(s,M84_FONT_SMALL);
  if(x<AX0+2||y<AY0+2||x+w>AX1-2||y+11>AY1-2) return;
  if(boxed) os->fill(x-1,y,x+w+1,y+11,M84_WHITE); scr=os->screen(); os->text2(x,y+1,s,M84_FONT_SMALL,0); scr=os->screen(); }
/* one shape, in screen coordinates (also for the rubber band) */
static void shape(int k,int x0,int y0,int x1,int y1,int t){
  if(k==K_LINE) line(x0,y0,x1,y1);
  else if(k==K_RECT){ line(x0,y0,x1,y0); line(x1,y0,x1,y1); line(x1,y1,x0,y1); line(x0,y1,x0,y0); }
  else if(k==K_CIRC) circle(x0,y0,x1);
  else if(k==K_DIM){ int dx=x1-x0, dy=y1-y0, l=isqrt((long)dx*dx+(long)dy*dy); if(!l) return;
    int px=-dy*5/l, py=dx*5/l, ax=dx*6/l, ay=dy*6/l;
    line(x0,y0,x1,y1); line(x0-px,y0-py,x0+px,y0+py); line(x1-px,y1-py,x1+px,y1+py);
    line(x0,y0,x0+ax+px/2,y0+ay+py/2); line(x0,y0,x0+ax-px/2,y0+ay-py/2);
    line(x1,y1,x1-ax+px/2,y1-ay+py/2); line(x1,y1,x1-ax-px/2,y1-ay-py/2); }
  else if(k==K_TEXT&&!xorm) label(x0,y0-5,lab[t&31],1);
  else if(k==K_TEXT){ int w=os->textwidth(lab[t&31],M84_FONT_SMALL); line(x0,y0-5,x0+w,y0-5); line(x0,y0+6,x0+w,y0+6); } }
static void obj_screen(const struct obj*o,int*x0,int*y0,int*x1,int*y1){
  *x0=sx(o->a); *y0=sy(o->b); if(o->k==K_CIRC){ *x1=o->c<<z; *y1=0; } else { *x1=sx(o->c); *y1=sy(o->d); } }
static void draw_obj(int i){ int x0,y0,x1,y1; const struct obj*o=&ob[i]; obj_screen(o,&x0,&y0,&x1,&y1); shape(o->k,x0,y0,x1,y1,o->t);
  if(o->k==K_DIM&&!xorm){ char t[10]; int l=isqrt((long)(o->c-o->a)*(o->c-o->a)+(long)(o->d-o->b)*(o->d-o->b)); num(l,t);
    label((x0+x1)/2-os->textwidth(t,M84_FONT_SMALL)/2,(y0+y1)/2-12,t,1); } }
static void handle(int x,int y){ int i,j; for(i=-2;i<=2;i++) for(j=-2;j<=2;j++){ int px=x+i,py=y+j; if(px>AX0&&px<AX1-1&&py>AY0&&py<AY1-1) scr[py*64+(px>>3)]^=0x80>>(px&7); } }
static void handles(void){ int x0,y0,x1,y1; if(sel<0) return; obj_screen(&ob[sel],&x0,&y0,&x1,&y1);
  if(ob[sel].k==K_CIRC){ handle(x0,y0); handle(x0+x1,y0); } else if(ob[sel].k==K_TEXT) handle(x0,y0); else { handle(x0,y0); handle(x1,y1); } }

/* ---- the screen ---- */
static const char *base_name(const char*p){ const char*b=p; for(;*p;p++) if(*p=='/') b=p+1; return b; }
static void status(int mx,int my,const char*extra){
  char b[64],t[10]; int k=0; const char*p;
  for(p=tname[tool];*p;) b[k++]=*p++; b[k++]=' '; b[k++]=' ';
  if(mx>=AX0&&mx<AX1&&my>=AY0&&my<AY1){ b[k++]='x'; b[k++]=' '; num(snapv(wx(mx)),t); for(p=t;*p;) b[k++]=*p++;
    b[k++]=' '; b[k++]=' '; b[k++]='y'; b[k++]=' '; num(snapv(wy(my)),t); for(p=t;*p;) b[k++]=*p++; }
  if(extra){ b[k++]=' '; b[k++]=' '; for(p=extra;*p&&k<60;) b[k++]=*p++; }
  b[k]=0; scr=os->screen(); os->fill(AX0,AY1+3,AX1,AY1+17,M84_WHITE); os->text2(AX0+4,AY1+5,b,M84_FONT_SMALL,0);
  k=0; for(p=fname[0]?base_name(fname):"Untitled";*p&&k<30;) b[k++]=*p++;
  b[k++]=' '; b[k++]=' '; b[k++]='x'; num(1<<z,t); for(p=t;*p;) b[k++]=*p++; b[k]=0;
  os->text2(AX1-4-os->textwidth(b,M84_FONT_SMALL),AY1+5,b,M84_FONT_SMALL,0); }
static void drawing(void){
  int i,x,y,g=GRID<<z;
  scr=os->screen(); os->fill(AX0+1,AY0+1,AX1-1,AY1-1,M84_WHITE); scr=os->screen(); xorm=0;
  if(grid&&g>=5) for(y=sy((oy+GRID-1)/GRID*GRID);y<AY1-1;y+=g) for(x=sx((ox+GRID-1)/GRID*GRID);x<AX1-1;x+=g) plot(x,y);
  for(i=0;i<no;i++) draw_obj(i);
  handles(); }
static void tools(void){ int k,r,c; for(k=0;k<7;k++){ int x=8, y=AY0+k*30;
    os->fill(x,y,x+32,y+30,M84_WHITE); os->frame(x,y,x+33,y+31); scr=os->screen();
    for(r=0;r<16;r++) for(c=0;c<16;c++){ int on=((ticon[k][r]>>(15-c))&1)^(k==tool); unsigned char*p=scr+(y+7+r)*64+((x+9+c)>>3), m=0x80>>((x+9+c)&7); if(on)*p|=m; else *p&=~m; }
    if(k==tool){ os->invert(x+1,y+1,x+32,y+30); scr=os->screen(); for(r=0;r<16;r++) for(c=0;c<16;c++){ unsigned char*p=scr+(y+7+r)*64+((x+9+c)>>3), m=0x80>>((x+9+c)&7); if((ticon[k][r]>>(15-c))&1)*p&=~m; } } } }
static void screen_all(void){
  scr=os->screen(); os->fill(0,20,512,342,M84_LTGRAY); os->menubar(titles,items);
  os->fill(AX0,AY0,AX1,AY1,M84_WHITE); os->frame(AX0,AY0,AX1,AY1); os->fill(AX0+2,AY1,AX1+2,AY1+2,M84_BLACK); os->fill(AX1,AY0+2,AX1+2,AY1,M84_BLACK);
  os->fill(AX0,AY1+3,AX1,AY1+17,M84_WHITE);
  tools(); drawing(); status(-1,-1,0); }

/* ---- shapes ---- */
static void save_undo(void){ int i; for(i=0;i<no;i++) uob[i]=ob[i]; uno=no; can_undo=1; dirty=1; }
static int add(int k,int a,int b,int c,int d,int t){ if(no>=MAXO){ os->alert("The drawing is full","(200 shapes).",0); screen_all(); return -1; }
  ob[no].k=k; ob[no].t=t; ob[no].a=a; ob[no].b=b; ob[no].c=c; ob[no].d=d; return no++; }
static int near_seg(int qx,int qy,int x0,int y0,int x1,int y1){
  long vx=x1-x0, vy=y1-y0, wx_=qx-x0, wy_=qy-y0, c1=vx*wx_+vy*wy_, c2=vx*vx+vy*vy;
  if(c1<0) return wx_*wx_+wy_*wy_<=16; if(c1>c2) return (long)(qx-x1)*(qx-x1)+(long)(qy-y1)*(qy-y1)<=16;
  long cr=vx*wy_-vy*wx_; if(cr<0) cr=-cr; return cr<=3L*isqrt(c2)+3; }
static int hit(int x,int y){ int i;
  for(i=no-1;i>=0;i--){ int x0,y0,x1,y1; const struct obj*o=&ob[i]; obj_screen(o,&x0,&y0,&x1,&y1);
    if(o->k==K_LINE||o->k==K_DIM){ if(near_seg(x,y,x0,y0,x1,y1)) return i; }
    else if(o->k==K_RECT){ if(near_seg(x,y,x0,y0,x1,y0)||near_seg(x,y,x1,y0,x1,y1)||near_seg(x,y,x1,y1,x0,y1)||near_seg(x,y,x0,y1,x0,y0)) return i; }
    else if(o->k==K_CIRC){ int d=isqrt((long)(x-x0)*(x-x0)+(long)(y-y0)*(y-y0)); if(iabs(d-x1)<=3) return i; }
    else if(o->k==K_TEXT){ int w=os->textwidth(lab[o->t&31],M84_FONT_SMALL); if(x>=x0-2&&x<=x0+w+2&&y>=y0-7&&y<=y0+7) return i; } }
  return -1; }
static int new_label(void){ int i,j,used; for(i=0;i<32;i++){ used=0; for(j=0;j<no;j++) if(ob[j].k==K_TEXT&&ob[j].t==i) used=1; if(!used) return i; } return -1; }

/* drag from the press at x,y: rubber band for the drawing tools, a moving
   outline for the arrow, the view for the hand */
static void drag(int x,int y){
  int sxw=snapv(wx(x)), syw=snapv(wy(y)), ex=sxw, ey=syw, nx, ny, mx, my, k=0;
  char info[24];
  if(tool==0){ sel=hit(x,y); drawing(); if(sel<0){ while(os->button()) os->mouse(&mx,&my); return; } }
  for(;;){
    os->mouse(&mx,&my); if(!os->button()) break;
    if(tool==6) continue;                       /* the view moves once, when the button goes up */
    nx=snapv(wx(mx)); ny=snapv(wy(my));
    if(nx==ex&&ny==ey&&k) continue;
    ex=nx; ey=ny; k=1; info[0]=0;
    int dx=ex-sxw, dy=ey-syw;
    if(tool==1||tool==4){ num(isqrt((long)dx*dx+(long)dy*dy),info); }
    else if(tool==2){ num(iabs(dx),info); int l=0; while(info[l]) l++; info[l++]=' '; info[l++]='x'; info[l++]=' '; num(iabs(dy),info+l); }
    else if(tool==3){ info[0]='r'; info[1]=' '; num(isqrt((long)dx*dx+(long)dy*dy),info+2); }
    status(mx,my,info);
    scr=os->screen(); xorm=1;
    int a0=sx(sxw),b0=sy(syw),a1=sx(ex),b1=sy(ey), kk=tool==1?K_LINE:tool==2?K_RECT:tool==3?K_CIRC:K_DIM, r=isqrt((long)(a1-a0)*(a1-a0)+(long)(b1-b0)*(b1-b0));
    const struct obj*o=sel>=0?&ob[sel]:0; int p0=0,q0=0,p1=0,q1=0;
    if(tool==0){ obj_screen(o,&p0,&q0,&p1,&q1); p0+=a1-a0; q0+=b1-b0; if(o->k!=K_CIRC){ p1+=a1-a0; q1+=b1-b0; } }
    for(int pass=0;pass<2;pass++){
      if(tool==0) shape(o->k,p0,q0,p1,q1,o->t); else if(tool==3) shape(kk,a0,b0,r,0,0); else if(tool<5) shape(kk,a0,b0,a1,b1,0);
      if(!pass){ unsigned long t=os->ticks()+1; while(os->ticks()<t&&os->button()); scr=os->screen(); } }
    xorm=0; }
  if(tool<5){ ex=snapv(wx(mx)); ey=snapv(wy(my)); }           /* where the button went up */
  if(tool==6){ ox-=(mx-x)>>z; oy-=(my-y)>>z; if(ox<0)ox=0; if(oy<0)oy=0; drawing(); status(mx,my,0); return; }
  int dx=ex-sxw, dy=ey-syw;
  if(tool==0){ if(dx||dy){ save_undo(); struct obj*o=&ob[sel]; o->a+=dx; o->b+=dy; if(o->k!=K_CIRC){ o->c+=dx; o->d+=dy; } } }
  else if(tool>=1&&tool<=4&&(dx||dy)){ save_undo();
    if(tool==3) sel=add(K_CIRC,sxw,syw,isqrt((long)dx*dx+(long)dy*dy),0,0);
    else sel=add(tool==1?K_LINE:tool==2?K_RECT:K_DIM,sxw,syw,ex,ey,0); }
  else if(tool==5){ char b[16]; int t=new_label(); b[0]=0;
    if(t<0){ os->alert("There are 32 labels already.",0,0); }
    else if(os->ask("Label:",b,16)&&b[0]){ save_undo(); int i; for(i=0;i<16;i++) lab[t][i]=b[i]; sel=add(K_TEXT,sxw,syw,0,0,t); }
    screen_all(); return; }
  drawing(); status(mx,my,0); }

/* ---- files ---- */
static int ask_name(const char*prompt){
  char b[48]; int i,ok; for(i=0;(b[i]=fname[i]);i++); if(!b[0]){ const char*d="drawing.cad"; for(i=0;(b[i]=d[i]);i++); }
  ok=os->ask(prompt,b,48)&&b[0]; screen_all(); if(ok) for(i=0;(fname[i]=b[i]);i++); return ok; }
static int save(void){
  static char h[6]; int ok,e; h[0]='M'; h[1]='8'; h[2]='4'; h[3]='C'; h[4]=no>>8; h[5]=no;
  os->busy(1);
  ok=os->fwrite(fname,h,6)>=0&&os->fappend(fname,&lab[0][0],sizeof lab)>=0&&(!no||os->fappend(fname,(char*)ob,no*(int)sizeof(struct obj))>=0);
  e=ok?os->sync():0; os->busy(0);
  if(!ok){ os->alert("The disk is full.","The drawing was not saved.",0); screen_all(); return 0; }
  if(e){ os->alert(e==-44?"The disk is locked.":"The disk could not be written.","The drawing is kept until you quit.",0); screen_all(); }
  dirty=0; return 1; }
static int load(void){
  static char h[6]; int n;
  if(os->fread_at(fname,0,h,6)!=6||h[0]!='M'||h[1]!='8'||h[2]!='4'||h[3]!='C') return 0;
  n=((unsigned char)h[4]<<8)|(unsigned char)h[5]; if(n>MAXO) n=MAXO;
  os->fread_at(fname,6,&lab[0][0],sizeof lab);
  no=os->fread_at(fname,6+sizeof lab,(char*)ob,n*(int)sizeof(struct obj))/(int)sizeof(struct obj); if(no<0) no=0;
  sel=-1; can_undo=dirty=0; ox=oy=0; return 1; }

/* ---- menus ---- */
/* "(" dims an item, "!" checks it */
static void menu_marks(void){
  m_edit[0]=can_undo?"Undo|Z":"(Undo|Z"; m_edit[2]=sel>=0?"Delete":"(Delete"; m_edit[3]=sel>=0?"Duplicate|D":"(Duplicate|D";
  m_view[4]=grid?"!Grid":"Grid"; m_view[5]=snap?"!Snap to Grid":"Snap to Grid"; }
static int command(int m,int it){
  if(m==0){
    if((it==0||it==1||it==5)&&dirty){ if(!os->alert("Your drawing is not saved.","Go on and lose it?",1)){ screen_all(); return 1; } screen_all(); }
    if(it==0){ no=0; sel=-1; fname[0]=0; ox=oy=0; can_undo=dirty=0; screen_all(); }
    else if(it==1){ char keep[48]; int i; for(i=0;(keep[i]=fname[i]);i++);
      if(ask_name("Open which drawing?")){ if(!load()){ for(i=0;(fname[i]=keep[i]);i++); os->alert("That is not a drawing","made with CAD.",0); } screen_all(); } }
    else if(it==2||it==3){ if((it==3||!fname[0])&&!ask_name("Save this drawing as:")) return 1; save(); screen_all(); }
    else if(it==5) return 0; }
  if(m==1){
    if(it==0&&can_undo){ int i,n=no; struct obj t; for(i=0;i<MAXO;i++){ t=ob[i]; ob[i]=uob[i]; uob[i]=t; } no=uno; uno=n; sel=-1; dirty=1; }
    else if(it==2&&sel>=0){ int i; save_undo(); for(i=sel;i<no-1;i++) ob[i]=ob[i+1]; no--; sel=-1; }
    else if(it==3&&sel>=0){ struct obj o=ob[sel]; int t=o.t,i;
      if(o.k==K_TEXT){ t=new_label(); if(t<0){ os->beep(); return 1; } for(i=0;i<16;i++) lab[t][i]=lab[o.t&31][i]; }
      save_undo(); i=add(o.k,o.a+GRID,o.b+GRID,o.k==K_CIRC?o.c:o.c+GRID,o.k==K_CIRC?o.d:o.d+GRID,t); if(i>=0) sel=i; }
    drawing(); }
  if(m==2){ int cx=ox+(((AX1-AX0)/2)>>z), cy=oy+(((AY1-AY0)/2)>>z);   /* zoom about the middle of the view */
    if(it==0&&z<2) z++; else if(it==1&&z>0) z--; else if(it==2){ z=0; cx=(AX1-AX0)/2; cy=(AY1-AY0)/2; }
    if(it<3){ ox=cx-(((AX1-AX0)/2)>>z); oy=cy-(((AY1-AY0)/2)>>z); if(ox<0) ox=0; if(oy<0) oy=0; }
    else if(it==4) grid=!grid; else if(it==5) snap=!snap;
    menu_marks(); os->menubar(titles,items); drawing(); status(-1,-1,0); }
  return 1; }

int main(const m84_api *api,int argc,char**argv){
  int x,y,lx=-1,ly=-1,i; os=api;
  if(os->version<2||!os->menubar){ os->puts("cad: needs Minux84 0.4 or later\n"); return 1; }
  if(argc>1){ for(i=0;i<47&&(fname[i]=argv[1][i]);i++); fname[i]=0; if(!load()) no=0; }
  menu_marks(); screen_all();
  for(;;){
    int k=os->pollkey2();
    if(k>=0){ char c=k&0xFF; int r=1;
      if(k&M84_CMD){ if(c>='a') c-=32;
        if(c=='N') r=command(0,0); else if(c=='O') r=command(0,1); else if(c=='S') r=command(0,2); else if(c=='Q') r=command(0,5);
        else if(c=='Z') r=command(1,0); else if(c=='D') r=command(1,3); else if(c=='+'||c=='=') r=command(2,0); else if(c=='-') r=command(2,1); else if(c=='1') r=command(2,2);
        if(!r) break; }
      else if(c==8&&sel>=0) command(1,2);
      menu_marks(); }
    os->mouse(&x,&y);
    if(x!=lx||y!=ly){ lx=x; ly=y; status(x,y,0); }
    if(!os->button()) continue;
    if(y<20){ menu_marks(); os->menubar(titles,items); int r=os->menuselect(x,y); if(r>=0&&!command(r>>8,r&255)) break; continue; }
    if(x>=8&&x<41&&y>=AY0&&y<AY0+7*30){ tool=(y-AY0)/30; if(tool) sel=-1; scr=os->screen(); tools(); drawing(); status(x,y,0); }
    else if(x>AX0&&x<AX1-1&&y>AY0&&y<AY1-1){ drag(x,y); continue; }
    while(os->button()) os->mouse(&x,&y);
  }
  os->redraw();
  return 0;
}
