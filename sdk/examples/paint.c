/* paint.c - Paint: draw pictures with the mouse.
 *     paint [picture.pnt]
 * Tools (left): pencil, brush, eraser, spray can, line, paint bucket,
 * rectangle, filled rectangle, oval, filled oval, text. The pattern (bottom)
 * is used by the brush, the spray, the bucket and the filled shapes.
 * File: New, Open, Save, Save As, Quit. Edit: Undo (one step), Erase All.
 * A picture file: "M84P", width and height (16-bit), then each row packed
 * with PackBits. Save also writes the floppy (os->sync).                  */
#include "minux84.h"

static const m84_api *os;
static unsigned char *scr;
#define CW 320                     /* the canvas */
#define CH 176
#define CX 136
#define CY 60
#define RB (CW/8)
static unsigned char undo[RB*CH];  /* the canvas before the last change */
static int tool, pat=1, dirty, can_undo;
static char fname[48];

static const unsigned short ticon[11][16]={
  {0x0006,0x0009,0x0016,0x002C,0x0058,0x00B0,0x0160,0x02C0,0x0580,0x0B00,0x1600,0x1C00,0x3800,0x3000,0x4000,0x0000}, /* pencil */
  {0x0038,0x007C,0x00FC,0x01F8,0x01F0,0x02E0,0x0500,0x0A00,0x1400,0x2800,0x7000,0xF000,0xE000,0xC000,0x0000,0x0000}, /* brush */
  {0x0000,0x01FE,0x0206,0x040A,0x0812,0x1024,0x2048,0x7F90,0x40A0,0x40C0,0x7F80,0x0000,0x0000,0x0000,0x0000,0x0000}, /* eraser */
  {0x0540,0x0A80,0x0540,0x0A80,0x0030,0x0078,0x00FC,0x01F8,0x03F0,0x07E0,0x0BC0,0x1180,0x2000,0x6000,0xE000,0x0000}, /* spray */
  {0xC000,0xE000,0x7000,0x3800,0x1C00,0x0E00,0x0700,0x0380,0x01C0,0x00E0,0x0070,0x0038,0x001C,0x000E,0x0006,0x0000}, /* line */
  {0x0300,0x0480,0x0B60,0x1490,0x2848,0x5024,0xA016,0xA00F,0x9017,0x8827,0x4447,0x2286,0x1104,0x0A00,0x0400,0x0000}, /* bucket */
  {0x0000,0xFFFE,0x8002,0x8002,0x8002,0x8002,0x8002,0x8002,0x8002,0x8002,0x8002,0xFFFE,0x0000,0x0000,0x0000,0x0000}, /* rect */
  {0x0000,0xFFFE,0xAAAA,0xD556,0xAAAA,0xD556,0xAAAA,0xD556,0xAAAA,0xD556,0xAAAA,0xFFFE,0x0000,0x0000,0x0000,0x0000}, /* frect */
  {0x0000,0x07C0,0x1830,0x2008,0x4004,0x8002,0x8002,0x8002,0x4004,0x2008,0x1830,0x07C0,0x0000,0x0000,0x0000,0x0000}, /* oval */
  {0x0000,0x07C0,0x1AB0,0x2AA8,0x6AAC,0xAAAA,0xD556,0xAAAA,0x6AAC,0x2AA8,0x1AB0,0x07C0,0x0000,0x0000,0x0000,0x0000}, /* foval */
  {0x0000,0x0180,0x0180,0x03C0,0x0240,0x0660,0x0420,0x0C30,0x0FF0,0x1818,0x1008,0x300C,0x781E,0x0000,0x0000,0x0000}, /* text */
};
static const unsigned char pats[12][8]={
  {0,0,0,0,0,0,0,0},{255,255,255,255,255,255,255,255},
  {0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55},{0x88,0x22,0x88,0x22,0x88,0x22,0x88,0x22},
  {0x77,0xDD,0x77,0xDD,0x77,0xDD,0x77,0xDD},{0xFF,0,0,0,0xFF,0,0,0},
  {0x88,0x88,0x88,0x88,0x88,0x88,0x88,0x88},{0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80},
  {0x80,0x40,0x20,0x10,0x08,0x04,0x02,0x01},{0xFF,0x80,0x80,0x80,0xFF,0x08,0x08,0x08},
  {0x00,0x22,0x00,0x88,0x00,0x22,0x00,0x88},{0xF0,0xF0,0xF0,0xF0,0x0F,0x0F,0x0F,0x0F}};

static const char *const titles[]={"File","Edit",0};
static const char *const m_file[]={"New|N","Open...|O","Save|S","Save As...","-","Quit|Q",0};
static const char *const m_edit[]={"Undo|Z","-","Erase All",0};
static const char *const *const items[]={m_file,m_edit};

/* ---- pixels (clipped to the canvas) ---- */
static int inside(int x,int y){ return x>=CX&&x<CX+CW&&y>=CY&&y<CY+CH; }
static void pset(int x,int y,int on){ if(!inside(x,y)) return; unsigned char*p=scr+y*64+(x>>3), m=0x80>>(x&7); if(on)*p|=m; else *p&=~m; }
static int pget(int x,int y){ return scr[y*64+(x>>3)]&(0x80>>(x&7)); }
static void pxor(int x,int y){ if(inside(x,y)) scr[y*64+(x>>3)]^=0x80>>(x&7); }
static void ppat(int x,int y){ pset(x,y,pats[pat][y&7]&(0x80>>(x&7))); }
static void pblack(int x,int y){ pset(x,y,1); }
static void span(int x0,int x1,int y){ int x; for(x=x0;x<=x1;x++) ppat(x,y); }
static void line(int x0,int y0,int x1,int y1,void(*plot)(int,int)){
  int dx=x1>x0?x1-x0:x0-x1, dy=y1>y0?y0-y1:y1-y0, sx=x0<x1?1:-1, sy=y0<y1?1:-1, e=dx+dy;
  for(;;){ plot(x0,y0); if(x0==x1&&y0==y1) break; int e2=2*e; if(e2>=dy){ e+=dy; x0+=sx; } if(e2<=dx){ e+=dx; y0+=sy; } } }
static void rect_out(int x0,int y0,int x1,int y1,void(*plot)(int,int)){
  int x,y; for(x=x0;x<=x1;x++){ plot(x,y0); if(y1!=y0) plot(x,y1); } for(y=y0+1;y<y1;y++){ plot(x0,y); if(x1!=x0) plot(x1,y); } }
static int isqrt(long v){ long r=0,b=1L<<22; while(b>v) b>>=2; while(b){ if(v>=r+b){ v-=r+b; r=(r>>1)+b; } else r>>=1; b>>=2; } return r; }
/* an oval in the box x0..x1, y0..y1: row by row (coordinates doubled so
   that odd sizes stay centred); the outline joins each row to the last */
static void oval(int x0,int y0,int x1,int y1,void(*plot)(int,int),int fill){
  int A=x1-x0, B=y1-y0, y, pl=0, pr=0, x;
  if(!A||!B){ rect_out(x0,y0,x1,y1,plot); return; }
  for(y=y0;y<=y1;y++){ long d=2*y-y0-y1; int w=A*isqrt((long)(B*B-d*d)*16)/(4*B), l=(x0+x1-w)/2, r=(x0+x1+w+1)/2;
    if(fill) span(l,r,y);
    else { plot(l,y); plot(r,y); if(y>y0){ for(x=l;x<pl;x++){ plot(x,y); plot(x0+x1-x,y); } for(x=pl;x<l;x++){ plot(x,y-1); plot(x0+x1-x,y-1); } } }
    pl=l; pr=r; } (void)pr; }

/* ---- the canvas and the undo copy ---- */
static void canvas_copy(int to_undo){ int r,k; scr=os->screen(); for(r=0;r<CH;r++){ unsigned char*s=scr+(CY+r)*64+CX/8,*u=undo+r*RB; for(k=0;k<RB;k++){ if(to_undo) u[k]=s[k]; else s[k]=u[k]; } } }
static void canvas_swap(void){ int r,k; scr=os->screen(); for(r=0;r<CH;r++){ unsigned char*s=scr+(CY+r)*64+CX/8,*u=undo+r*RB; for(k=0;k<RB;k++){ unsigned char t=s[k]; s[k]=u[k]; u[k]=t; } } }

/* ---- the paint bucket: fill the white area under x,y with the pattern.
   It is filled black first (black = done, so no extra memory), then each
   pixel that turned black takes the pattern, using the undo copy. ---- */
static short fx[100], fy[100];
static void bucket(int x,int y){
  int n=0,r,k; if(pget(x,y)) return;
  fx[n]=x; fy[n++]=y;
  while(n){ x=fx[--n]; y=fy[n]; if(pget(x,y)) continue;
    int l=x, rr=x; while(l>CX&&!pget(l-1,y)) l--; while(rr<CX+CW-1&&!pget(rr+1,y)) rr++;
    for(k=l;k<=rr;k++) pset(k,y,1);
    for(k=l;k<=rr;k++){ int d; for(d=-1;d<=1;d+=2){ int yy=y+d; if(yy<CY||yy>=CY+CH||pget(k,yy)) continue;
        if((k==l||pget(k-1,yy))&&n<100){ fx[n]=k; fy[n++]=yy; } } } }
  for(r=0;r<CH;r++){ unsigned char*s=scr+(CY+r)*64+CX/8,*u=undo+r*RB, p=pats[pat][(CY+r)&7];
    for(k=0;k<RB;k++){ unsigned char m=s[k]&~u[k]; s[k]=u[k]|(p&m); } } }

/* ---- the screen around the canvas ---- */
static void icon16(int x,int y,const unsigned short*d,int inv){ int r,c; for(r=0;r<16;r++) for(c=0;c<16;c++){ int on=(d[r]>>(15-c))&1; unsigned char*p=scr+(y+r)*64+((x+c)>>3), m=0x80>>((x+c)&7); if(on^inv)*p|=m; else *p&=~m; } }
static void tools(void){ int k; for(k=0;k<11;k++){ int x=24+(k&1)*30, y=CY+(k>>1)*30;
    os->fill(x,y,x+30,y+30,M84_WHITE); os->frame(x,y,x+31,y+31); if(k==tool) os->invert(x+1,y+1,x+30,y+30);
    scr=os->screen(); icon16(x+7,y+7,ticon[k],k==tool); } }
static void patbox(int x0,int y0,int x1,int y1,int p){ int r,c; for(r=y0;r<y1;r++) for(c=x0;c<x1;c++){ unsigned char*q=scr+r*64+(c>>3),m=0x80>>(c&7); if(pats[p][r&7]&m)*q|=m; else *q&=~m; } }
static void patterns(void){ int k,y=CY+CH+14; scr=os->screen(); os->fill(20,y-4,CX+12*27+4,y+25,M84_WHITE);
  os->frame(24,y-2,84,y+23); scr=os->screen(); patbox(26,y,82,y+21,pat);
  for(k=0;k<12;k++){ int x=CX+k*27; os->frame(x,y,x+25,y+21); scr=os->screen(); patbox(x+1,y+1,x+24,y+20,k);
    if(k==pat){ os->frame(x-2,y-2,x+27,y+23); os->frame(x-3,y-3,x+28,y+24); } } }
static const char *base_name(const char*p){ const char*b=p; for(;*p;p++) if(*p=='/') b=p+1; return b; }
static void title(void){ int y=CY-20, x;
  os->fill(CX-1,y,CX+CW+1,CY,M84_WHITE); os->frame(CX-1,y,CX+CW+1,CY+CH+1);
  for(x=y+4;x<y+16;x+=2) os->fill(CX+1,x,CX+CW-1,x+1,M84_BLACK);
  const char*t=fname[0]?base_name(fname):"Untitled"; int w=os->textwidth(t,M84_FONT_SYSTEM), tx=CX+CW/2-w/2;
  os->fill(tx-6,y+3,tx+w+6,y+17,M84_WHITE); os->text2(tx,y+4,t,M84_FONT_SYSTEM,0);
  os->fill(CX-1,CY-1,CX+CW+1,CY,M84_BLACK); }
static void screen_all(int keep){            /* keep: the canvas is in the undo copy */
  scr=os->screen(); os->fill(0,20,512,342,M84_LTGRAY); os->menubar(titles,items);
  os->fill(CX+1,CY+CH+1,CX+CW+2,CY+CH+2,M84_BLACK); os->fill(CX+CW+1,CY-19,CX+CW+2,CY+CH+2,M84_BLACK);
  title(); scr=os->screen(); if(keep) canvas_copy(0); else os->fill(CX,CY,CX+CW,CY+CH,M84_WHITE);
  tools(); patterns(); }

/* ---- files ---- */
static unsigned char io[128]; static int ion, iop; static long ioff;
static int put(int b){ io[ion++]=b; if(ion<(int)sizeof io) return 1; if(os->fappend(fname,(char*)io,ion)<0) return 0; ion=0; return 1; }
static int save(void){
  int r,i,ok; unsigned char row[RB];
  os->busy(1); ion=0; ok=os->fwrite(fname,"M84P\001\100\000\260",8)>=0;
  for(r=0;r<CH&&ok;r++){ for(i=0;i<RB;i++) row[i]=undo[r*RB+i];
    for(i=0;i<RB&&ok;){ int j=i; while(j<RB-1&&j-i<127&&row[j]==row[j+1]) j++;
      if(j>i){ ok=put(1-(j-i+1))&&put(row[i]); i=j+1; }
      else { int k=i; while(k<RB&&k-i<128&&!(k+1<RB&&row[k]==row[k+1])) k++; ok=put(k-i-1); while(ok&&i<k) ok=put(row[i++]); } } }
  if(ok&&ion) ok=os->fappend(fname,(char*)io,ion)>=0;
  int e=ok?os->sync():0; os->busy(0);
  if(!ok){ os->alert("The disk is full.","The picture was not saved.",0); return 0; }
  if(e) os->alert(e==-44?"The disk is locked.":"The disk could not be written.","The picture is kept until you quit.",0);
  dirty=0; return 1; }
static int get(void){ if(iop>=ion){ ion=os->fread_at(fname,ioff,(char*)io,sizeof io); if(ion<=0) return -1; ioff+=ion; iop=0; } return io[iop++]; }
static int load(void){                     /* into the undo copy */
  int r,i,c,n; ion=iop=0; ioff=0;
  if(get()!='M'||get()!='8'||get()!='4'||get()!='P'){ return 0; } for(i=0;i<4;i++) get();
  for(i=0;i<RB*CH;i++) undo[i]=0;
  for(r=0;r<CH;r++) for(i=0;i<RB;){ if((c=get())<0) return 1;
      if(c<128){ for(n=c+1;n--&&(c=get())>=0;) if(i<RB) undo[r*RB+i++]=c; }
      else if(c>128){ int v=get(); for(n=257-c;n--;) if(i<RB) undo[r*RB+i++]=v; } }
  return 1; }

/* ---- menus ---- */
static int ask_name(const char*prompt){
  char b[48]; int i; for(i=0;(b[i]=fname[i]);i++); if(!b[0]){ const char*d="picture.pnt"; for(i=0;(b[i]=d[i]);i++); }
  canvas_copy(1); int ok=os->ask(prompt,b,48)&&b[0]; screen_all(1);   /* the dialog may have left white */
  if(ok) for(i=0;(fname[i]=b[i]);i++); return ok; }
static int command(int m,int it){             /* 0: quit */
  if(m==0){
    if(it==0||it==1||it==5){ if(dirty){ canvas_copy(1); if(!os->alert("Your picture is not saved.","Go on and lose it?",1)){ screen_all(1); return 1; } } }
    if(it==0){ fname[0]=0; screen_all(0); can_undo=dirty=0; }
    else if(it==1){ char keep[48]; int i; for(i=0;(keep[i]=fname[i]);i++);
      if(ask_name("Open which picture?")){ if(!load()){ for(i=0;(fname[i]=keep[i]);i++); screen_all(1); os->alert("That is not a picture","made with Paint.",0); }
        else { screen_all(1); can_undo=dirty=0; } } }
    else if(it==2||it==3){ if(it==3||!fname[0]){ if(!ask_name("Save this picture as:")) return 1; }
      else canvas_copy(1);
      save(); screen_all(1); can_undo=0; }
    else if(it==5) return 0;
  }
  if(m==1){ if(it==0&&can_undo){ scr=os->screen(); canvas_swap(); dirty=1; }
    if(it==2){ scr=os->screen(); canvas_copy(1); can_undo=1; os->fill(CX,CY,CX+CW,CY+CH,M84_WHITE); dirty=1; } }
  return 1; }

/* ---- drawing with the mouse ---- */
static void dot(int x,int y){ int i,j; for(i=-2;i<2;i++) for(j=-2;j<2;j++) if(!((i==-2||i==1)&&(j==-2||j==1))) ppat(x+i,y+j); }
static void erase(int x,int y){ int i,j; for(i=-8;i<8;i++) for(j=-8;j<8;j++) pset(x+i,y+j,0); }
static int pen_on;
static void pen(int x,int y){ pset(x,y,pen_on); }
static void stroke(int x,int y){
  int ox=x,oy=y,nx,ny,sx=x,sy=y;
  scr=os->screen(); canvas_copy(1); can_undo=1; dirty=1;
  if(tool==0) pen_on=!pget(x,y);
  if(tool==5){ bucket(x,y); while(os->button()) os->mouse(&nx,&ny); return; }
  if(tool==10){ static char t[40]; int w;                /* text, in the system font, where you clicked */
    while(os->button()) os->mouse(&nx,&ny);
    if(os->ask("Type the text:",t,40)&&t[0]){ screen_all(1); scr=os->screen();
      w=os->textwidth(t,M84_FONT_SYSTEM); if(x+w>CX+CW-2) x=CX+CW-2-w; if(x<CX+1) x=CX+1; y-=6; if(y<CY+1) y=CY+1; if(y>CY+CH-14) y=CY+CH-14;
      os->text2(x,y,t,M84_FONT_SYSTEM,0); }
    else { screen_all(1); can_undo=0; }
    return; }
  for(;;){ scr=os->screen();
    if(tool==0) line(ox,oy,x,y,pen); else if(tool==1) line(ox,oy,x,y,dot); else if(tool==2) line(ox,oy,x,y,erase);
    else if(tool==3){ int k; for(k=0;k<6;k++){ int dx=os->random(17)-8, dy=os->random(17)-8; if(dx*dx+dy*dy<=64) ppat(x+dx,y+dy); } }
    os->mouse(&nx,&ny); if(!os->button()){ x=nx; y=ny; break; }
    if(tool>=4){                                 /* rubber band: XOR the shape, wait, XOR it off */
      int x0=sx<nx?sx:nx, x1=sx<nx?nx:sx, y0=sy<ny?sy:ny, y1=sy<ny?ny:sy; scr=os->screen();
      if(tool==4) line(sx,sy,nx,ny,pxor); else if(tool<8) rect_out(x0,y0,x1,y1,pxor); else oval(x0,y0,x1,y1,pxor,0);
      unsigned long t=os->ticks()+1; while(os->ticks()<t&&os->button()); scr=os->screen();
      if(tool==4) line(sx,sy,nx,ny,pxor); else if(tool<8) rect_out(x0,y0,x1,y1,pxor); else oval(x0,y0,x1,y1,pxor,0); }
    ox=x; oy=y; x=nx; y=ny; }
  if(tool>=4){ int x0=sx<x?sx:x, x1=sx<x?x:sx, y0=sy<y?sy:y, y1=sy<y?y:sy; scr=os->screen();
    if(tool==4) line(sx,sy,x,y,pblack);
    else if(tool==6) rect_out(x0,y0,x1,y1,pblack);
    else if(tool==7){ int r; for(r=y0;r<=y1;r++) span(x0,x1,r); rect_out(x0,y0,x1,y1,pblack); }
    else if(tool==8) oval(x0,y0,x1,y1,pblack,0);
    else { oval(x0,y0,x1,y1,pblack,1); oval(x0,y0,x1,y1,pblack,0); } } }

int main(const m84_api *api,int argc,char**argv){
  int x,y,i; os=api;
  if(os->version<2||!os->menubar){ os->puts("paint: needs Minux84 0.4 or later\n"); return 1; }
  if(argc>1){ for(i=0;i<47&&(fname[i]=argv[1][i]);i++); fname[i]=0; }
  if(fname[0]&&load()) screen_all(1); else { if(fname[0]) for(i=0;i<RB*CH;i++) undo[i]=0; screen_all(0); }
  for(;;){
    int k=os->pollkey2();
    if(k>=0&&(k&M84_CMD)){ char c=k&0xFF; if(c>='a') c-=32; int r=1;
      if(c=='N') r=command(0,0); else if(c=='O') r=command(0,1); else if(c=='S') r=command(0,2); else if(c=='Q') r=command(0,5); else if(c=='Z') r=command(1,0);
      if(!r) break; }
    os->mouse(&x,&y);
    if(!os->button()) continue;
    if(y<20){ int r=os->menuselect(x,y); if(r>=0&&!command(r>>8,r&255)) break; continue; }
    if(x>=24&&x<84&&y>=CY&&y<CY+180){ int t=((y-CY)/30)*2+(x-24)/30; if(t<11){ tool=t; scr=os->screen(); tools(); } }
    else if(y>=CY+CH+14&&y<CY+CH+35&&x>=CX&&x<CX+12*27){ pat=(x-CX)/27; scr=os->screen(); patterns(); }
    else if(inside(x,y)){ stroke(x,y); continue; }
    while(os->button()) os->mouse(&x,&y);
  }
  os->redraw();
  return 0;
}
