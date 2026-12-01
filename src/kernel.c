/* Minux84 0.2.0-alpha - a tiny Unix-like desktop OS for the 1984 Macintosh
 * (MC68000, 128K RAM, 400K floppy). Bare metal: the boot loader uses the ROM
 * floppy driver to load everything, then the kernel takes the machine over
 * and drives the VIA, SCC and screen itself. -DHOST: terminal test harness. */
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#include "font.h"
#include "logo.h"
#include "minux84.h"

#ifdef HOST
static u8 hostscr[64*342]; static short hmv=100,hmh=100; static u32 hticks;
static void host_shot(void){ const char*p=getenv("M84SHOT"); if(!p)return; FILE*f=fopen(p,"wb"); if(!f)return;
  fprintf(f,"P4\n512 342\n"); fwrite(hostscr,1,sizeof hostscr,f); fclose(f); }
#define SCRBASE hostscr
#define MOUSEV hmv
#define MOUSEH hmh
#define TICKS (hticks+=1)
#define TIMEG ((u32)time(0)+2082844800u)
#define MEMTOP (131072u)
#define BOOTDRV 1
static const u8 *appstore;  /* set from the disk image in main() */
#define APPSTORE appstore
#else
void *memcpy(void*,const void*,unsigned long); void *memset(void*,int,unsigned long);
/* After start-up the kernel owns the machine: no ROM calls, interrupts off.
   Time, keyboard and mouse come from polling the VIA and SCC (see hw_poll). */
static short mouse_x, mouse_y; static u32 hw_ticks, hw_secs, clock0;
#define SCRBASE (*(u8**)0x824)
#define MOUSEV  mouse_y
#define MOUSEH  mouse_x
#define TICKS   hw_ticks
#define TIMEG   (clock0+hw_secs)
#define MEMTOP  (*(volatile u32*)0x108)
extern char __bss_end[], _start[];
extern u32 m84_appbase, m84_appstore;
#define APPSTORE ((const u8*)m84_appstore)
#endif
#define W 512
#define H 342
/* apps run in the 16K area the boot loader set aside (see src/boot.S) */
#ifdef HOST
#define APPBASE 0
#else
#define APPBASE m84_appbase
#endif

static int slen(const char*s){int n=0;while(s[n])n++;return n;}
static int scmp(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return (u8)*a-(u8)*b;}
static void scpy(char*d,const char*s,int max){int i=0;while(s[i]&&i<max-1){d[i]=s[i];i++;}d[i]=0;}
static int sicmp(const char*a,const char*b){for(;;){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 1;if(!x)return 0;}}

/* ---------------- hardware ---------------- */
/* progress code shown by the boot loader's crash screen (it lives at base-16):
 * 4xyz = kernel step xyz                                                  */
#ifdef HOST
static u32 hoststage; static u32 *stagep=&hoststage;
#else
#define stagep ((volatile u32*)((u32)_start-16))
#endif
static u32 step;
static void setstep(u32 s){ step=s; *stagep=s; }
typedef struct { u16 what; u32 message; u32 when; short v,h; u16 mods; } Event;
static void sysbeep(void);
#ifdef HOST
static int get_event(Event *e){ int c=getchar(); if(c==EOF) exit(0); e->what=3; e->message=(c=='\n')?'\r':c; e->mods=0; return 1; }
static int button_down(void){return 0;}
static void hw_poll(void){}
#else
/* Hardware of the 128K/512K/Plus, from Inside Macintosh III and the Guide to
 * the Macintosh Family Hardware; the keyboard and mouse sequences follow the
 * Nugget Linux drivers, which run on a real Mac Plus.                     */
#define VIA(n)    (*(volatile u8*)(0xEFE1FE + ((n)<<9)))
#define V_ORB 0
#define V_SR  10
#define V_ACR 11
#define V_IFR 13
#define V_IER 14
#define IFR_CA2 0x01    /* one-second tick (RTC) */
#define IFR_CA1 0x02    /* vertical blanking, 60.15 Hz */
#define IFR_SR  0x04    /* keyboard shift register */
#define SCC_RD(o) (*(volatile u8*)(0x9FFFF8+(o)))
#define SCC_WR(o) (*(volatile u8*)(0xBFFFF9+(o)))
#define SCC_B_CTL 0
#define SCC_A_CTL 2
#define IWM(n)    (*(volatile u8*)(0xDFE1FF + ((n)<<9)))

#define EQN 64      /* room for keys typed during the start-up screen */
static Event evq[EQN]; static int eqh, eqt;
static void post(u16 what,u32 msg,u16 mods){
  int n=(eqt+1)%EQN; if(n==eqh) return;
  evq[eqt].what=what; evq[eqt].message=msg; evq[eqt].when=hw_ticks;
  evq[eqt].h=mouse_x; evq[eqt].v=mouse_y; evq[eqt].mods=mods; eqt=n;
}

/* keyboard: M0110 protocol on the VIA shift register */
static const char kmap[64]  = "asdfhgzxc\0vbqweryt123465=97-80]ou[ip\rlj'k;\\,/nm.\t `\b\r";
static const char kmapS[64] = "ASDFHGZXC\0VBQWERYT!@#$^%+(&_*)}OU{IP\rLJ\"K:|<?NM>\t ~\b\r";
static u8 kstate, klast, kpadn, kshift, kcaps, kcmd, krepc; static u32 kact, krept;
static void kbd_send(u8 cmd){
  u8 acr=VIA(V_ACR)&~0x1C;            /* request to send: data line low ... */
  VIA(V_ACR)=acr; VIA(V_SR)=0;
  VIA(V_ACR)=acr|0x18; VIA(V_SR)=0;
  asm volatile("nop");
  VIA(V_ACR)=acr;
  VIA(V_ACR)=acr|0x1C; VIA(V_SR)=cmd; /* ... then shift out under the keyboard clock */
  klast=cmd; kstate=1; kact=hw_ticks;
}
static void kbd_key(u8 b){
  u8 code=(b>>1)&0x3F, up=b&0x80; char c=0;
  if(kpadn){ kpadn=0; code|=0x40; }
  if(code==0x38){ kshift=!up; return; }
  if(code==0x39){ kcaps=!up; return; }
  if(code==0x37){ kcmd=!up; return; }
  if(code==0x3A) return;              /* Option */
  if(up){ krepc=0; return; }
  if(code<0x40){ c=kshift?kmapS[code]:kmap[code]; if(kcaps&&c>='a'&&c<='z') c-=32; }
  else { static const char kp[]="\0.\0*\0+\0\0\0\0\0/\r\0-\0\0=0123456789"; /* 0x40.. */
    u8 i=code-0x40; if(i<sizeof kp-1) c=kp[i]; if(code==0x5B) c='8'; if(code==0x5C) c='9'; if(code==0x5A) c=0; }
  if(!c) return;
  post(3,(u8)c,kcmd?0x100:0); krepc=c; krept=hw_ticks+30;
}
static void kbd_poll(void){
  if(!(VIA(V_IFR)&IFR_SR)){
    if(hw_ticks-kact>60){ kpadn=0; kbd_send(kstate==0?0x16:0x10); }  /* keyboard silent: start over */
    return;
  }
  if(kstate==1){                       /* command out: wait ~250us, then shift the reply in */
    volatile int i; VIA(V_IFR)=IFR_SR;
    for(i=0;i<60;i++);
    VIA(V_ACR)=(VIA(V_ACR)&~0x1C)|0x0C; (void)VIA(V_SR);
    kstate=2; kact=hw_ticks; return;
  }
  if(kstate==2){
    u8 b=VIA(V_SR); kstate=0;
    if(klast==0x16){ kbd_send(0x10); return; }          /* model byte: start inquiring */
    if(b==0x79){ kpadn=1; kbd_send(0x14); return; }       /* keypad prefix */
    if(b!=0x7B) kbd_key(b);                               /* 0x7B: nothing to report */
    kbd_send(0x10); return;
  }
  (void)VIA(V_SR);
}

/* mouse: X1/Y1 on the SCC's DCD inputs, X2/Y2 and the button on VIA port B */
static u8 dcd_a, dcd_b, btn;
#define NOP() asm volatile("nop")
static void scc_wr(int ctl,u8 reg,u8 val){ if(reg){ SCC_WR(ctl)=reg; NOP(); } SCC_WR(ctl)=val; NOP(); }
/* RR0 bit 3 = DCD. With its interrupt enable off (WR15, set in takeover) the
   SCC shows the pin as it is, instead of latching it. */
static u8 scc_dcd(int ctl){ u8 v=SCC_RD(ctl); NOP(); return (v&0x08)?1:0; }
static int button_down(void){ return !(VIA(V_ORB)&0x08); }
/* Emulators with an "absolute" mouse (Mini vMac, Infinite Mac) don't make
   quadrature signals: they write the position into the ROM's low-memory
   mouse globals MTemp (0x828) and RawMouse (0x82C), as v,h. With the ROM
   asleep nothing else writes there, so a change means the mouse moved. */
static u32 lm_mtemp, lm_raw;
static void absmouse_poll(void){
  u32 t=*(volatile u32*)0x828, r=*(volatile u32*)0x82C, p=0;
  if(t!=lm_mtemp){ lm_mtemp=t; p=t; }
  if(r!=lm_raw){ lm_raw=r; p=r; }
  if(p){ mouse_y=(short)(p>>16); mouse_x=(short)p; }
}
static void mouse_poll(void){
  absmouse_poll();
  u8 now=scc_dcd(SCC_A_CTL), pb;
  if(now!=dcd_a){ dcd_a=now; pb=VIA(V_ORB); mouse_x+=(now==!!(pb&0x10))?-1:1; }
  now=scc_dcd(SCC_B_CTL);
  if(now!=dcd_b){ dcd_b=now; pb=VIA(V_ORB); mouse_y+=(now==!!(pb&0x20))?1:-1; }
  if(mouse_x<0)mouse_x=0; if(mouse_x>511)mouse_x=511; if(mouse_y<0)mouse_y=0; if(mouse_y>341)mouse_y=341;
  u8 d=button_down(); if(d!=btn){ btn=d; post(d?1:2,0,0); }
}
static void hw_poll(void){
  u8 f=VIA(V_IFR);
  if(f&IFR_CA1){ VIA(V_IFR)=IFR_CA1; hw_ticks++; }
  if(f&IFR_CA2){ VIA(V_IFR)=IFR_CA2; hw_secs++; }
  kbd_poll(); mouse_poll();
  if(krepc&&hw_ticks>=krept){ post(5,(u8)krepc,0); krept=hw_ticks+4; }
}
static int get_event(Event *e){
  hw_poll();
  if(eqh==eqt) return 0;
  *e=evq[eqh]; eqh=(eqh+1)%EQN; return 1;
}
/* Leave the ROM behind: called once, after everything is loaded. */
static void takeover(void){
  clock0=*(volatile u32*)0x20C;                  /* Time, kept by the ROM so far */
  mouse_x=*(volatile short*)0x832; mouse_y=*(volatile short*)0x830;
  asm volatile("move.w #0x2700,%%sr":::"memory");
  VIA(V_IER)=0x7F; VIA(V_IFR)=0x7F;              /* no VIA interrupts */
  (void)IWM(8);                                   /* floppy motor off */
  scc_wr(SCC_A_CTL,15,0x00); scc_wr(SCC_A_CTL,0,0x10);   /* no ext/status interrupts, unlatch */
  scc_wr(SCC_B_CTL,15,0x00); scc_wr(SCC_B_CTL,0,0x10);
  dcd_a=scc_dcd(SCC_A_CTL); dcd_b=scc_dcd(SCC_B_CTL); btn=button_down();
  lm_mtemp=*(volatile u32*)0x828; lm_raw=*(volatile u32*)0x82C;
  kbd_send(0x16);                                 /* keyboard: Model (resets it) */
}
#endif

/* ---------------- graphics ---------------- */
static u8 *scr;
static const u8 P_WHITE[8]={0,0,0,0,0,0,0,0}, P_BLACK[8]={255,255,255,255,255,255,255,255},
  P_GRAY[8]={0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55}, P_LT[8]={0x88,0x22,0x88,0x22,0x88,0x22,0x88,0x22};
static const u8 *pats[4]={P_WHITE,P_BLACK,P_GRAY,P_LT};
static void fill(int x0,int y0,int x1,int y1,const u8*pat,int xr){
  int y,b; if(x0<0)x0=0; if(y0<0)y0=0; if(x1>W)x1=W; if(y1>H)y1=H; if(x0>=x1||y0>=y1)return;
  int bx0=x0>>3,bx1=(x1-1)>>3; u8 m0=0xFF>>(x0&7), m1=(u8)(0xFF<<(7-((x1-1)&7)));
  for(y=y0;y<y1;y++){ u8 p=pat[y&7]; u8*r=scr+(y<<6);
    if(xr){ if(bx0==bx1) r[bx0]^=m0&m1; else { r[bx0]^=m0; for(b=bx0+1;b<bx1;b++) r[b]^=0xFF; r[bx1]^=m1; } continue; }
    if(bx0==bx1){u8 m=m0&m1; r[bx0]=(r[bx0]&~m)|(p&m);}
    else{ r[bx0]=(r[bx0]&~m0)|(p&m0); for(b=bx0+1;b<bx1;b++) r[b]=p; r[bx1]=(r[bx1]&~m1)|(p&m1); }
  }
}
static void rect(int x0,int y0,int x1,int y1,const u8*p){fill(x0,y0,x1,y1,p,0);}
static void inv(int x0,int y0,int x1,int y1){fill(x0,y0,x1,y1,P_BLACK,1);}
static void frame(int x0,int y0,int x1,int y1){
  rect(x0,y0,x1,y0+1,P_BLACK); rect(x0,y1-1,x1,y1,P_BLACK); rect(x0,y0,x0+1,y1,P_BLACK); rect(x1-1,y0,x1,y1,P_BLACK); }
static void dchar(int bx,int y,char c,u8 xo){ if(bx<0||bx>63)return; if(c<32||c>126)c='?'; const u8*g=font8[c-32]; int i;
  for(i=0;i<8;i++) if(y+i<H) scr[((y+i)<<6)+bx]=g[i]^xo; }
static void dstr(int bx,int y,const char*s,u8 xo){while(*s&&bx<64)dchar(bx++,y,*s++,xo);}
static void dctr(int y,const char*s){dstr(32-slen(s)/2,y,s,0);}
static void sysbeep(void){ u32 i,j; for(j=0;j<2;j++){ u32*p=(u32*)scr; for(i=0;i<64*342/4;i++) p[i]=~p[i]; } }  /* visual beep */
static void dim(int bx,int y,int n){ int r,b; for(r=0;r<8;r++){u8 m=((y+r)&1)?0xAA:0x55; for(b=bx;b<bx+n&&b<64;b++) scr[((y+r)<<6)+b]&=m;} }

/* mouse pointer with save-under */
static const u16 adata[16]={0x0000,0x4000,0x6000,0x7000,0x7800,0x7C00,0x7E00,0x7F00,0x7F80,0x7C00,0x6C00,0x4600,0x0600,0x0300,0x0300,0x0000};
static const u16 amask[16]={0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00,0xFF80,0xFFC0,0xFFE0,0xFE00,0xEF00,0xCF00,0x8780,0x0780,0x0380};
static u8 under[16][3]; static int mshown, mx, my;
static void mshow(void){ if(mshown)return; mx=MOUSEH; my=MOUSEV; if(mx<0)mx=0; if(my<0)my=0; if(mx>W-1)mx=W-1; if(my>H-1)my=H-1;
  int r,k,b=mx>>3,s=mx&7;
  for(r=0;r<16&&my+r<H;r++){ u8*row=scr+((my+r)<<6); u32 m=((u32)amask[r]<<8)>>s, d=((u32)adata[r]<<8)>>s;
    for(k=0;k<3&&b+k<64;k++){ int sh=16-8*k; u8 mb=m>>sh, db=d>>sh; under[r][k]=row[b+k]; row[b+k]=(row[b+k]&~mb)|db; } }
  mshown=1; }
static void mhide(void){ if(!mshown)return; int r,k,b=mx>>3; for(r=0;r<16&&my+r<H;r++){u8*row=scr+((my+r)<<6); for(k=0;k<3&&b+k<64;k++)row[b+k]=under[r][k];} mshown=0; }

/* ---------------- terminal ---------------- */
#define TX 4
#define TY 54
#define TCOLS 48
#define TROWS 26
#define LH 9
static int tcol, trow, tcur;
static void tcursor(int on){ if(tcur!=on){ inv(TX*8+tcol*8,TY+trow*LH+8,TX*8+tcol*8+8,TY+trow*LH+9); tcur=on; } }
static void tclear(void){ rect(TX*8,TY,TX*8+TCOLS*8,TY+TROWS*LH,P_WHITE); tcol=trow=0; tcur=0; }
static void tnewline(void){
  tcol=0; if(++trow<TROWS) return;
  int y; for(y=TY;y<TY+(TROWS-1)*LH;y++) memcpy(scr+(y<<6)+TX,scr+((y+LH)<<6)+TX,TCOLS);
  rect(TX*8,TY+(TROWS-1)*LH,TX*8+TCOLS*8,TY+TROWS*LH,P_WHITE); trow=TROWS-1;
}
static int outfile=-1;
static void fs_putc(char c);
static void kputc(char c){
  if(outfile>=0){ fs_putc(c); return; }
#ifdef HOST
  putchar(c=='\b'?'\b':c);
#endif
  tcursor(0);
  if(c=='\n'){tnewline();return;}
  if(c=='\b'){ if(tcol>0){tcol--; dchar(TX+tcol,TY+trow*LH,' ',0);} return; }
  dchar(TX+tcol,TY+trow*LH,c,0); if(++tcol>=TCOLS) tnewline();
}
static void kputs(const char*s){while(*s)kputc(*s++);}
static void kputn(u32 n){char b[12];int i=0;do{b[i++]='0'+n%10;n/=10;}while(n);while(i)kputc(b[--i]);}
static void kputi(int n){ if(n<0){kputc('-');n=-n;} kputn(n); }
static void kput2(u32 n){kputc('0'+n/10);kputc('0'+n%10);}
static void kpad(const char*s,int w){kputs(s);w-=slen(s);while(w-->0)kputc(' ');}

/* ---------------- RAM filesystem ---------------- */
#define NN 32
#define FSZ 320
struct node { char name[14]; short parent; u8 used, dir; u16 size; char data[FSZ]; };
static struct node fs[NN];
static int cwd;
static int fs_new(int parent,const char*name,int dir){
  int i; for(i=1;i<NN;i++) if(!fs[i].used){ memset(&fs[i],0,sizeof fs[i]); fs[i].used=1; fs[i].dir=dir;
    fs[i].parent=parent; scpy(fs[i].name,name,sizeof fs[i].name); return i; }
  return -1;
}
static void fs_write(int f,const char*s){ if(f<0)return; fs[f].size=0; while(*s&&fs[f].size<FSZ) fs[f].data[fs[f].size++]=*s++; }
static void fs_putc(char c){ if(fs[outfile].size<FSZ) fs[outfile].data[fs[outfile].size++]=c; }
static int lookup(int d,const char*n){int i;for(i=1;i<NN;i++)if(fs[i].used&&fs[i].parent==d&&!scmp(fs[i].name,n))return i;return -1;}
static int resolve(const char*p){
  int cur = (*p=='/')?0:cwd; char c[16];
  while(*p){ while(*p=='/')p++; int n=0; while(*p&&*p!='/'){ if(n<15)c[n++]=*p; p++; } c[n]=0;
    if(!n) break; if(!scmp(c,".")) continue;
    if(!scmp(c,"..")){ cur=fs[cur].parent; continue; }
    if(!fs[cur].dir) return -1; cur=lookup(cur,c); if(cur<0) return -1; }
  return cur;
}
static int rparent(const char*p,char*name){
  int i=slen(p)-1; while(i>0&&p[i]=='/')i--; int e=i; while(i>=0&&p[i]!='/')i--;
  int n=0,j; for(j=i+1;j<=e&&n<13;j++)name[n++]=p[j]; name[n]=0;
  if(i<0) return cwd; if(i==0) return 0;
  char d[64]; scpy(d,p,i+1<64?i+1:64); return resolve(d);
}
static int fs_create(const char*path){ int f=resolve(path); if(f>=0) return fs[f].dir?-2:f;
  char nm[16]; int d=rparent(path,nm); if(d<0||!fs[d].dir||!nm[0]) return -1; return fs_new(d,nm,0); }
static void path_of(int n,char*buf){
  if(n==0){scpy(buf,"/",2);return;}
  char tmp[64]; path_of(fs[n].parent,tmp); int l=slen(tmp); if(l>1){ tmp[l]='/'; tmp[++l]=0; }
  scpy(tmp+l,fs[n].name,64-l); scpy(buf,tmp,64);
}
static int appsdir;
static void fs_init(void){
  memset(fs,0,sizeof fs); fs[0].used=1; fs[0].dir=1; scpy(fs[0].name,"/",2);
  int bin=fs_new(0,"bin",1), etc=fs_new(0,"etc",1), home=fs_new(0,"home",1);
  appsdir=fs_new(0,"apps",1); fs_new(0,"tmp",1); int dev=fs_new(0,"dev",1);
  fs_write(fs_new(bin,"sh",0),"builtin\n"); fs_write(fs_new(bin,"basic",0),"builtin\n");
  fs_new(dev,"null",0); fs_new(dev,"fd0",0);
  fs_write(fs_new(etc,"hostname",0),"minux84\n");
  fs_write(fs_new(etc,"os-release",0),"NAME=\"Minux84\"\nVERSION=\"0.2.0-alpha\"\nID=minux84\nARCH=m68000\n");
  fs_write(fs_new(etc,"motd",0),"Welcome to Minux84! Type 'help'.\n");
  int u=fs_new(home,"user",1); cwd=u;
  fs_write(fs_new(u,"readme.txt",0),"Minux84 0.2.0-alpha\nA tiny Unix-like desktop OS for the\n1984 Macintosh. Try: ls, neofetch,\nbasic hello.bas, ls /apps, hello\n");
  fs_write(fs_new(u,"hello.bas",0),"10 PRINT \"HELLO FROM MINUX84 BASIC!\"\n20 FOR I=1 TO 5\n30 PRINT I;\" SQUARED IS \";I*I\n40 NEXT I\n50 END\n");
  fs_write(fs_new(u,"guess.bas",0),"10 N=RND(100)+1\n20 T=0\n30 PRINT \"GUESS MY NUMBER (1-100)\"\n40 INPUT G\n50 T=T+1\n60 IF G<N THEN PRINT \"HIGHER\"\n70 IF G>N THEN PRINT \"LOWER\"\n80 IF G<>N THEN GOTO 40\n90 PRINT \"CORRECT IN \";T;\" TRIES\"\n");
}

/* ---------------- apps on floppy ---------------- */
struct appent { char name[16]; u32 off, size; };
static struct appent apps[20]; static int napps;
static u32 be32(const u8*p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
/* The boot loader read the app section (directory + apps) into memory and
   passed its address; offsets in the directory are relative to it. */
static void apps_init(void){
  const u8*d=APPSTORE; if(!d) return;
  if(d[0]!='M'||d[1]!='8'||d[2]!='4'||d[3]!='A'||d[4]!='P'||d[5]!='P'||d[6]!='S') return;
  napps=(d[8]<<8)|d[9]; if(napps>20)napps=20; int i;
  for(i=0;i<napps;i++){ const u8*e=d+16+i*24; memcpy(apps[i].name,e,16); apps[i].name[15]=0;
    apps[i].off=be32(e+16); apps[i].size=be32(e+20);
    int f=fs_new(appsdir,apps[i].name,0); if(f>=0){ fs_write(f,"Minux84 app (68000 binary on fd0)\n"); } }
}

/* ---------------- forward decls ---------------- */
static int readline(char*buf,int max);
static void draw_desktop(void);
static void about(void);
static void shutdown(void);
static u32 seed=12345;
static int rnd(void){ seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; return seed&0x7FFFFFFF; }

/* ---------------- SDK API table ---------------- */
static void idle(void);
static void a_putc(char c){mhide();kputc(c);}
static void a_puts(const char*s){mhide();kputs(s);}
static void a_putn(int n){mhide();kputi(n);}
static int  a_getline(char*b,int m){return readline(b,m);}
static int next_event(Event*e);
static int  a_pollkey(void){Event e; while(next_event(&e)) if(e.what==3||e.what==5) return e.message&0xFF; return -1;}
static int  a_getkey(void){int c; while((c=a_pollkey())<0) idle(); return c;}
static void a_clear(void){mhide();tclear();}
static void a_fill(int x0,int y0,int x1,int y1,int p){mhide();rect(x0,y0,x1,y1,pats[p&3]);}
static void a_invert(int x0,int y0,int x1,int y1){mhide();inv(x0,y0,x1,y1);}
static void a_frame(int x0,int y0,int x1,int y1){mhide();frame(x0,y0,x1,y1);}
static void a_text(int c,int y,const char*s){mhide();dstr(c,y,s,0);}
static unsigned long a_ticks(void){hw_poll();return TICKS;}
static void a_mouse(int*x,int*y){ hw_poll(); if(MOUSEH!=mx||MOUSEV!=my) mhide(); mshow(); *x=MOUSEH; *y=MOUSEV; }
static int  a_button(void){return button_down();}
static int  a_fread(const char*p,char*b,int m){int f=resolve(p); if(f<0||fs[f].dir)return -1; int n=fs[f].size<m?fs[f].size:m; memcpy(b,fs[f].data,n); return n;}
static int  a_fwrite(const char*p,const char*b,int n){int f=fs_create(p); if(f<0)return -1; if(n>FSZ)n=FSZ; memcpy(fs[f].data,b,n); fs[f].size=n; return n;}
static unsigned char *a_screen(void){mhide();return scr;}
static void a_redraw(void){mhide();draw_desktop();}
static int  a_random(int n){return n>0?rnd()%n:0;}
const struct m84_api m84_api_table = { M84_MAGIC, M84_API_VERSION, 0,
  a_putc,a_puts,a_putn,a_getline,a_getkey,a_pollkey,a_clear,
  a_fill,a_invert,a_frame,a_text,a_ticks,a_mouse,a_button,a_fread,a_fwrite,
  sysbeep,a_screen,a_redraw,a_random };

static int ac; static char *av[10];
static int run_app(const char*name){
  int i; for(i=0;i<napps;i++) if(!sicmp(apps[i].name,name)) break;
  if(i==napps) return 0;
  if(apps[i].size>M84_APP_MAX||apps[i].size<12){ kputs(name); kputs(": bad app size\n"); return 1; }
#ifdef HOST
  kputs("[host] would run app "); kputs(apps[i].name); kputc('\n');
#else
  mhide(); tcursor(0);
  u8 *base=(u8*)APPBASE;
  memcpy(base,APPSTORE+apps[i].off,apps[i].size);
  /* trailer: nrel, imglen, memsize; reloc offsets follow the image */
  const u8 *t=base+apps[i].size-12; u32 nrel=be32(t), img=be32(t+4), mem=be32(t+8), r;
  if(mem>M84_APP_MAX||img+4*nrel+12>apps[i].size){ kputs(name); kputs(": not a Minux84 app\n"); return 1; }
  for(r=0;r<nrel;r++){ u32 off=be32(base+img+4*r); *(u32*)(base+off)+=(u32)base; }
  typedef int (*entry_t)(const struct m84_api*,int,char**);
  ((entry_t)base)(&m84_api_table,ac,av);
#endif
  return 1;
}

/* ---------------- BASIC ---------------- */
#define NPL 56
struct pline { u16 num; char t[58]; };
static struct pline prog[NPL]; static int nprog;
static int vars[26]; static const char *bp; static int berr, bpc, brun;
static int gstk[16], gsp; struct ffr { int v, lim, step, line; }; static struct ffr fstk[8]; static int fsp;
static void bsp(void){while(*bp==' ')bp++;}
static int kw(const char*k){ bsp(); int i=0; while(k[i]&&bp[i]==k[i])i++; if(k[i])return 0; bp+=i; return 1; }
static int bexpr(void);
static int bclose(int v){ bsp(); if(*bp==')')bp++; else berr=1; return v; }
static int bprim(void){ bsp(); int v=0;
  if(*bp=='('){bp++; return bclose(bexpr());}
  if(*bp=='-'){bp++; return -bprim();}
  if(*bp>='0'&&*bp<='9'){ while(*bp>='0'&&*bp<='9') v=v*10+(*bp++-'0'); return v; }
  if(kw("RND(")){ int n=bclose(bexpr()); return n>0?rnd()%n:0; }
  if(kw("ABS(")){ int n=bclose(bexpr()); return n<0?-n:n; }
  if(*bp>='A'&&*bp<='Z') return vars[*bp++-'A'];
  berr=1; return 0; }
static int bmul(void){ int v=bprim(); for(;;){ bsp();
  if(*bp=='*'){bp++; v=v*bprim();}
  else if(*bp=='/'){bp++; int d=bprim(); if(!d){berr=2;return 0;} v=v/d;}
  else return v; } }
static int badd(void){ int v=bmul(); for(;;){ bsp(); if(*bp=='+'){bp++;v+=bmul();} else if(*bp=='-'){bp++;v-=bmul();} else return v; } }
static int bexpr(void){ int a=badd(); bsp();
  if(bp[0]=='<'&&bp[1]=='>'){bp+=2;return a!=badd();}
  if(bp[0]=='<'&&bp[1]=='='){bp+=2;return a<=badd();}
  if(bp[0]=='>'&&bp[1]=='='){bp+=2;return a>=badd();}
  if(*bp=='<'){bp++;return a<badd();}
  if(*bp=='>'){bp++;return a>badd();}
  if(*bp=='='){bp++;return a==badd();}
  return a; }
static int findline(int n){int i;for(i=0;i<nprog;i++)if(prog[i].num==n)return i;return -1;}
static int bgoto(int n){ int i=findline(n); if(i<0){berr=3;return -1;} bpc=i; return 1; }
static int bvar(void){ bsp(); if(*bp<'A'||*bp>'Z'){berr=1;return -1;} return *bp++-'A'; }
static int bstmt(void){
  bsp(); if(!*bp||kw("REM")) return 0;
  if(kw("PRINT")||kw("?")){ int nl=1; for(;;){ bsp(); if(!*bp)break;
      if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; }
      else { int v=bexpr(); if(berr)return -1; kputi(v); }
      nl=1; bsp(); if(*bp==';'){bp++;nl=0;} else if(*bp==','){bp++;kputc(' ');nl=0;} else break; }
    if(nl)kputc('\n'); return *bp?-1:0; }
  if(kw("CLS")){ mhide(); tclear(); return 0; }
  if(kw("BEEP")){ sysbeep(); return 0; }
  if(kw("END")||kw("STOP")) return 2;
  if(kw("GOTO")){ int n=bexpr(); if(berr)return -1; if(!brun){berr=4;return -1;} return bgoto(n); }
  if(kw("GOSUB")){ int n=bexpr(); if(berr)return -1; if(!brun||gsp>=16){berr=4;return -1;} gstk[gsp++]=bpc+1; return bgoto(n); }
  if(kw("RETURN")){ if(!gsp){berr=5;return -1;} bpc=gstk[--gsp]; return 1; }
  if(kw("IF")){ int c=bexpr(); if(berr)return -1; if(!kw("THEN")){berr=1;return -1;} bsp();
    if(*bp>='0'&&*bp<='9'){ int n=bexpr(); if(!c)return 0; if(!brun){berr=4;return -1;} return bgoto(n); }
    return c?bstmt():0; }
  if(kw("FOR")){ int v=bvar(); if(v<0)return -1; bsp(); if(*bp!='='){berr=1;return -1;} bp++;
    vars[v]=bexpr(); if(!kw("TO")){berr=1;return -1;} int lim=bexpr(), st=1; if(kw("STEP")) st=bexpr();
    if(berr)return -1; if(!brun||fsp>=8){berr=4;return -1;}
    fstk[fsp].v=v; fstk[fsp].lim=lim; fstk[fsp].step=st; fstk[fsp].line=bpc+1; fsp++; return 0; }
  if(kw("NEXT")){ if(!fsp){berr=6;return -1;} struct ffr*f=&fstk[fsp-1]; vars[f->v]+=f->step;
    if(f->step>=0?vars[f->v]<=f->lim:vars[f->v]>=f->lim){ bpc=f->line; return 1; } fsp--; return 0; }
  if(kw("INPUT")){ bsp(); if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; bsp(); if(*bp==';'||*bp==',')bp++; }
    int v=bvar(); if(v<0)return -1; char b[32]; kputs("? "); readline(b,32);
    const char*sv=bp; bp=b; bsp(); int neg=0,x=0; if(*bp=='-'){neg=1;bp++;} while(*bp>='0'&&*bp<='9')x=x*10+(*bp++-'0');
    vars[v]=neg?-x:x; bp=sv; return 0; }
  kw("LET"); bsp();
  if(*bp>='A'&&*bp<='Z'){ int v=*bp++-'A'; bsp(); if(*bp=='='){ bp++; int x=bexpr(); if(berr)return -1; vars[v]=x; bsp(); return *bp?-1:0; } }
  berr=1; return -1;
}
static const char *berrs[7]={"SYNTAX ERROR","SYNTAX ERROR","DIVISION BY ZERO","UNDEFINED LINE","ILLEGAL DIRECT","RETURN WITHOUT GOSUB","NEXT WITHOUT FOR"};
static void berror(void){ kputc('?'); kputs(berrs[berr>0&&berr<7?berr:0]); if(brun&&bpc<nprog){kputs(" IN ");kputi(prog[bpc].num);} kputc('\n'); }
static char tahead[32]; static int tah, tat;   /* keys typed while a program runs */
static int bbreak(void){
#ifdef HOST
  return 0;
#else
  Event e; while(get_event(&e)) if(e.what==3||e.what==5){
    if((e.mods&0x100)&&(e.message&0xFF)=='.') return 1;
    if(((tat+1)&31)!=tah){ tahead[tat]=e.message&0xFF; tat=(tat+1)&31; } }
  return 0;
#endif
}
static int next_event(Event*e){
  if(tah!=tat){ e->what=3; e->message=(u8)tahead[tah]; e->mods=0; tah=(tah+1)&31; return 1; }
  return get_event(e);
}
static void brun_prog(void){
  memset(vars,0,sizeof vars); gsp=fsp=0; bpc=0; brun=1; seed^=TICKS|1;
  while(bpc<nprog){ bp=prog[bpc].t; berr=0; int r=bstmt();
    if(r<0){ if(!berr)berr=1; berror(); break; }
    if(r==2) break; if(r==0) bpc++;
    if(bbreak()){ kputs("\nBREAK\n"); break; } }
  brun=0; }
static void bstore(int num,const char*t){ int i=findline(num); while(*t==' ')t++;
  if(!*t){ if(i>=0){ for(;i<nprog-1;i++)prog[i]=prog[i+1]; nprog--; } return; }
  if(i<0){ if(nprog>=NPL){kputs("?OUT OF MEMORY\n");return;} i=nprog; while(i>0&&prog[i-1].num>num){prog[i]=prog[i-1];i--;} nprog++; prog[i].num=num; }
  scpy(prog[i].t,t,58); }
static void bupper(char*s){ int q=0; for(;*s;s++){ if(*s=='"')q=!q; else if(!q&&*s>='a'&&*s<='z')*s-=32; } }
static int bline(char*s){ while(*s==' ')s++; if(*s<'0'||*s>'9')return 0; int n=0; while(*s>='0'&&*s<='9')n=n*10+(*s++-'0'); bstore(n,s); return 1; }
static void blist(void){ int i; for(i=0;i<nprog;i++){ kputi(prog[i].num); kputc(' '); kputs(prog[i].t); kputc('\n'); } }
static int bload(const char*path){ int f=resolve(path); if(f<0||fs[f].dir){kputs("?FILE NOT FOUND\n");return 0;}
  nprog=0; char ln[64]; int j=0,k; for(k=0;k<=fs[f].size;k++){ char c=k<fs[f].size?fs[f].data[k]:'\n';
    if(c=='\n'){ ln[j]=0; bupper(ln); bline(ln); j=0; } else if(j<63) ln[j++]=c; } return 1; }
static void bsave(const char*path){ int f=fs_create(path); if(f<0){kputs("?CANNOT WRITE\n");return;}
  fs[f].size=0; outfile=f; blist(); outfile=-1; kputs(fs[f].size>=FSZ?"?FILE TRUNCATED\n":"SAVED\n"); }
static void bname(const char*o,char*out){ while(*o==' ')o++; if(*o=='"')o++; int n=0; while(*o&&*o!='"'&&n<47)out[n++]=*o++; out[n]=0; }
static void basic(void){
  if(ac>1){ if(bload(av[1])) brun_prog(); return; }
  kputs("Minux84 BASIC 0.1   Cmd-. = break\nNEW LIST RUN SAVE LOAD FILES BYE\n");
  char buf[64], orig[64];
  for(;;){ kputs("] "); readline(buf,64); scpy(orig,buf,64); bupper(buf);
    if(bline(buf)) continue;
    bp=buf; berr=0;
    if(kw("BYE")||kw("EXIT")||kw("QUIT")) return;
    if(kw("RUN")){ brun_prog(); continue; }
    if(kw("LIST")){ blist(); continue; }
    if(kw("NEW")){ nprog=0; continue; }
    if(kw("SAVE")){ char n[48]; bname(orig+(bp-buf),n); bsave(n); continue; }
    if(kw("LOAD")){ char n[48]; bname(orig+(bp-buf),n); if(bload(n)) kputs("LOADED\n"); continue; }
    if(kw("FILES")){ bp=buf; outfile=-1; }
    bp=buf; if(kw("FILES")){ int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==cwd){ kpad(fs[i].name,15); if(++n%3==0)kputc('\n'); } if(n%3)kputc('\n'); continue; }
    bp=buf; int r=bstmt(); if(r<0){ if(!berr)berr=1; berror(); }
  }
}

/* ---------------- shell ---------------- */
static const char *bootmsg[]={
  "Minux84 version 0.2.0-alpha (m68k-gcc) #1",
  "CPU: Motorola MC68000 @ 7.83 MHz, no MMU",
  "Machine: Apple Macintosh (128K/512K/Plus)",
  "Console: 512x342 1bpp framebuffer",
  "fd0: 400K GCR floppy via ROM .Sony driver",
  "VFS: mounted root (ramfs) on /",
  "via6522: keyboard and mouse online",
  "sdk: relocating app loader, API v1",
  "init: starting desktop84 and ksh84",0};
static void err(const char*c,const char*a,const char*m){kputs(c);kputs(": ");if(a){kputs(a);kputs(": ");}kputs(m);kputc('\n');}
static void date_print(void){
  u32 t=TIMEG, days=t/86400, s=t%86400, y=1904;
  for(;;){ u32 dy=(y%4==0)?366:365; if(days<dy)break; days-=dy; y++; }
  static const u8 md[12]={31,28,31,30,31,30,31,31,30,31,30,31}; int m=0;
  for(;m<12;m++){ u32 d=md[m]+(m==1&&y%4==0); if(days<d)break; days-=d; }
  kputn(y);kputc('-');kput2(m+1);kputc('-');kput2(days+1);kputc(' ');
  kput2(s/3600);kputc(':');kput2((s/60)%60);kputc(':');kput2(s%60);kputc('\n');
}
static void do_ls(int lng,const char*p){
  int d=p?resolve(p):cwd; if(d<0){err("ls",p,"No such file or directory");return;}
  if(!fs[d].dir){kputs(fs[d].name);kputc('\n');return;}
  int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==d){
    if(lng){ kputs(fs[i].dir?"drwxr-xr-x user ":(d==appsdir?"-rwxr-xr-x user ":"-rw-r--r-- user "));
      char b[8];int k=0;u32 v=fs[i].size; do{b[k++]='0'+v%10;v/=10;}while(v); while(k<5)b[k++]=' '; while(k)kputc(b[--k]); kputc(' ');
      kputs(fs[i].name); if(fs[i].dir)kputc('/'); kputc('\n'); }
    else { char t[16]; scpy(t,fs[i].name,14); if(fs[i].dir){int l=slen(t);t[l]='/';t[l+1]=0;} kpad(t,15); if(++n%3==0)kputc('\n'); }
  }
  if(!lng&&n%3)kputc('\n');
}
static void rm_rec(int n){int i;for(i=1;i<NN;i++)if(fs[i].used&&fs[i].parent==n)rm_rec(i);fs[n].used=0;}
static void neofetch(void){
  static const char *logo[]={"  _______  "," | _____ | "," ||>_   || "," ||     || "," ||_____|| "," |   ==  | "," |_______| ","  |_____|  "};
  static const char *k[]={"user@minux84","------------","OS: Minux84 0.2.0-alpha","Host: Macintosh 128K/512K","CPU: MC68000 7.83 MHz","Display: 512x342 1-bit","Shell: ksh84 + BASIC",0};
  int i; for(i=0;i<8;i++){ kputs(logo[i]); kputc(' '); if(k[i])kputs(k[i]); else { kputs("Memory: "); kputn(MEMTOP/1024); kputs("K"); } kputc('\n'); }
}
static void reboot(void){
#ifdef HOST
  exit(0);
#else
  asm volatile("movea.l 0x400004,%%a0\n\tjmp (%%a0)":::"a0");
#endif
}
static void help(void){
  kputs("Commands:\n"
        " ls [-l] cd pwd cat head echo touch mkdir\n"
        " rmdir rm [-r] cp mv wc clear uname [-a]\n"
        " whoami hostname date uptime free df ps\n"
        " dmesg neofetch history about basic [file]\n"
        " reboot shutdown help\n"
        "Apps in /apps run by name (see SDK).\n"
        "Redirect: cmd > file   cmd >> file\n");
}
static char hist[8][64]; static int nhist;
static void exec(char*line){
  if(*line){ if(nhist==8){int i;for(i=0;i<7;i++)scpy(hist[i],hist[i+1],64);nhist=7;} scpy(hist[nhist++],line,64); }
  ac=0; char*p=line; while(*p&&ac<10){ while(*p==' ')*p++=0; if(!*p)break; av[ac++]=p; while(*p&&*p!=' ')p++; }
  if(!ac) return;
  int i; for(i=0;i<ac;i++) if(!scmp(av[i],">")||!scmp(av[i],">>")){
    if(i+1>=ac){err("sh",0,"syntax error near '>'");return;}
    int f=fs_create(av[i+1]); if(f==-2){err("sh",av[i+1],"Is a directory");return;} if(f<0){err("sh",av[i+1],"No such directory");return;}
    if(av[i][1]!='>')fs[f].size=0; outfile=f; ac=i; break; }
  char *c=av[0]; char nm[16];
  if(!scmp(c,"help")) help();
  else if(!scmp(c,"ls")){ int l=ac>1&&!scmp(av[1],"-l"); do_ls(l,ac>1+l?av[1+l]:0); }
  else if(!scmp(c,"pwd")){char b[64];path_of(cwd,b);kputs(b);kputc('\n');}
  else if(!scmp(c,"cd")){ int d=resolve(ac>1?av[1]:"/home/user"); if(d<0||!fs[d].dir)err("cd",av[1],"No such directory"); else cwd=d; }
  else if(!scmp(c,"echo")){ for(i=1;i<ac;i++){kputs(av[i]);if(i<ac-1)kputc(' ');} kputc('\n'); }
  else if(!scmp(c,"cat")||!scmp(c,"head")){ if(ac<2)err(c,0,"missing file operand");
    for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0){err(c,av[i],"No such file or directory");continue;} if(fs[f].dir){err(c,av[i],"Is a directory");continue;}
      int j,ln=0; for(j=0;j<fs[f].size;j++){ kputc(fs[f].data[j]); if(fs[f].data[j]=='\n'&&++ln>=10&&c[0]=='h')break; } } }
  else if(!scmp(c,"wc")){ for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0||fs[f].dir){err("wc",av[i],"No such file");continue;}
      int j,l=0,w=0,inw=0; for(j=0;j<fs[f].size;j++){char ch=fs[f].data[j]; if(ch=='\n')l++; if(ch==' '||ch=='\n')inw=0; else if(!inw){inw=1;w++;}}
      kputn(l);kputc(' ');kputn(w);kputc(' ');kputn(fs[f].size);kputc(' ');kputs(av[i]);kputc('\n'); } }
  else if(!scmp(c,"touch")||!scmp(c,"mkdir")){ int dir=c[0]=='m'; if(ac<2)err(c,0,"missing operand");
    for(i=1;i<ac;i++){ if(resolve(av[i])>=0){ if(dir)err(c,av[i],"File exists"); continue; }
      int d=rparent(av[i],nm); if(d<0||!fs[d].dir||!nm[0]){err(c,av[i],"No such directory");continue;}
      if(fs_new(d,nm,dir)<0)err(c,av[i],"No space left on device"); } }
  else if(!scmp(c,"rm")||!scmp(c,"rmdir")){ int r=ac>1&&!scmp(av[1],"-r");
    for(i=1+r;i<ac;i++){ int f=resolve(av[i]); if(f<=0){err(c,av[i],"No such file or directory");continue;}
      if(fs[f].dir&&!c[2]&&!r){err(c,av[i],"Is a directory (use rm -r)");continue;}
      if(!fs[f].dir&&c[2]){err(c,av[i],"Not a directory");continue;}
      int k=cwd; while(k){ if(k==f){cwd=fs[f].parent;break;} k=fs[k].parent; } rm_rec(f);} }
  else if(!scmp(c,"cp")||!scmp(c,"mv")){ if(ac<3){err(c,0,"missing destination");return;}
    int s=resolve(av[1]); if(s<=0){err(c,av[1],"No such file or directory");return;}
    int t=resolve(av[2]); int d; if(t>=0&&fs[t].dir){d=t;scpy(nm,fs[s].name,14);} else {d=rparent(av[2],nm); if(t>=0)fs[t].used=0;}
    if(d<0||!fs[d].dir){err(c,av[2],"No such directory");return;}
    if(c[0]=='m'){fs[s].parent=d;scpy(fs[s].name,nm,14);}
    else { if(fs[s].dir){err("cp",av[1],"Is a directory");return;} int n2=fs_new(d,nm,0); if(n2<0){err("cp",0,"No space left on device");return;}
      memcpy(fs[n2].data,fs[s].data,fs[s].size); fs[n2].size=fs[s].size; } }
  else if(!scmp(c,"clear")) { if(outfile<0) tclear(); }
  else if(!scmp(c,"uname")){ kputs(ac>1&&!scmp(av[1],"-a")?"Minux84 minux84 0.2.0-alpha #1 m68000 Macintosh\n":"Minux84\n"); }
  else if(!scmp(c,"whoami")) kputs("user\n");
  else if(!scmp(c,"hostname")) kputs("minux84\n");
  else if(!scmp(c,"date")) date_print();
  else if(!scmp(c,"uptime")){ u32 s=TICKS/60; kputs("up ");kputn(s/60);kputs(" min ");kputn(s%60);kputs(" sec, 1 user\n"); }
  else if(!scmp(c,"free")){ u32 tot=MEMTOP/1024;
#ifdef HOST
    u32 used=48;
#else
    u32 used=(MEMTOP-((u32)_start-1024))/1024; /* loader up to top of RAM */
#endif
    kputs("        total     used     free\nMem:    ");kputn(tot);kputs("K     ");kputn(used);kputs("K      ");kputn(tot-used);kputs("K\n"); }
  else if(!scmp(c,"df")){ int n=0; for(i=0;i<NN;i++)n+=fs[i].used;
    kputs("Filesystem  Inodes  Used  Mounted on\nramfs       ");kputn(NN);kputs("      ");kputn(n);kputs("    /\n/dev/fd0    400K    ro    /apps\n"); }
  else if(!scmp(c,"ps")) kputs("  PID TTY      CMD\n    1 ?        init\n    2 ?        desktop84\n    3 tty1     ksh84\n    4 tty1     ps\n");
  else if(!scmp(c,"dmesg")){ for(i=0;bootmsg[i];i++){ kputs("[  OK  ] "); kputs(bootmsg[i]); kputc('\n'); } }
  else if(!scmp(c,"neofetch")) neofetch();
  else if(!scmp(c,"history")){ for(i=0;i<nhist;i++){kputs("  ");kputn(i+1);kputs("  ");kputs(hist[i]);kputc('\n');} }
  else if(!scmp(c,"about")) about();
  else if(!scmp(c,"basic")) basic();
  else if(!scmp(c,"reboot")) reboot();
#ifndef HOST
  else if(!scmp(c,"crashtest")) asm volatile("illegal");   /* shows the crash screen */
#endif
  else if(!scmp(c,"shutdown")||!scmp(c,"poweroff")||!scmp(c,"halt")) shutdown();
  else if(!run_app(c)) { kputs(c); kputs(": command not found\n"); }
  outfile=-1;
}
static void prompt(void){ char b[64]; path_of(cwd,b); kputs("user@minux84:"); kputs(b); kputs("$ "); }

/* ---------------- desktop ---------------- */
/* the 32x32 logo at byte column bx, row y; scale 2 doubles every pixel */
static void draw_logo32(int bx,int y,int scale){
  int r,c;
  if(scale==1){ for(r=0;r<32;r++){ u8*p=scr+((y+r)<<6)+bx; u32 v=logo32[r]; p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v; } return; }
  for(r=0;r<32;r++){ int c0=-1,c1=-1;            /* paint white only inside the outline */
    for(c=0;c<32;c++) if(logo32[r]&(0x80000000UL>>c)){ if(c0<0)c0=c; c1=c; }
    for(c=c0;c>=0&&c<=c1;c++) rect(bx*8+c*2,y+r*2,bx*8+c*2+2,y+r*2+2,(logo32[r]&(0x80000000UL>>c))?P_BLACK:P_WHITE); }
}
static void corners(void){ static const u8 cw[5]={5,3,2,1,1}; int i;
  for(i=0;i<5;i++){ rect(0,i,cw[i],i+1,P_BLACK); rect(W-cw[i],i,W,i+1,P_BLACK); rect(0,H-1-i,cw[i],H-i,P_BLACK); rect(W-cw[i],H-1-i,W,H-i,P_BLACK); } }
#define NM 5
static const char *mt[NM]={"","File","Edit","View","Special"};
static const u8 mbx[NM]={1,4,9,14,19}, mtw[NM]={2,4,4,4,7};
static const char *mi[NM][6]={
  {"About Minux84...","-","Command List",0},
  {"New Terminal","BASIC","-","(Print...",0},
  {"(Undo","-","(Cut","(Copy","(Paste",0},
  {"neofetch","ls -l","uname -a","date",0},
  {"Clear Screen","-","Restart","Shut Down",0}};
static void draw_menubar(void){
  rect(0,0,W,19,P_WHITE); rect(0,19,W,20,P_BLACK); int r,m;
  for(r=0;r<16;r++){ scr[((2+r)<<6)+1]=logo16[r]>>8; scr[((2+r)<<6)+2]=logo16[r]&0xFF; }
  for(m=1;m<NM;m++) dstr(mbx[m],6,mt[m],0);
}
static void draw_clock(void){ u32 s=TIMEG%86400; char b[6]; b[0]='0'+s/36000; b[1]='0'+(s/3600)%10; b[2]=':'; b[3]='0'+(s/600)%6; b[4]='0'+(s/60)%10; b[5]=0; dstr(58,6,b,0); }
static void label(int x,int y,const char*s){ int bx=(x+16)/8-slen(s)/2; rect(bx*8-2,y,(bx+slen(s))*8+2,y+10,P_WHITE); dstr(bx,y+1,s,0); }
static void icon_disk(int x,int y){ rect(x+2,y,x+30,y+30,P_WHITE); frame(x+2,y,x+30,y+30); rect(x+9,y+1,x+23,y+11,P_BLACK); rect(x+18,y+3,x+21,y+9,P_WHITE); frame(x+7,y+16,x+25,y+30); rect(x+10,y+20,x+22,y+21,P_BLACK); rect(x+10,y+24,x+22,y+25,P_BLACK); label(x,y+32,"Minux84"); }
static void icon_trash(int x,int y){ int i; rect(x+13,y,x+19,y+4,P_WHITE); frame(x+13,y,x+19,y+4); rect(x+4,y+3,x+28,y+8,P_WHITE); frame(x+4,y+3,x+28,y+8);
  rect(x+6,y+8,x+26,y+30,P_WHITE); frame(x+6,y+7,x+26,y+30); for(i=x+10;i<x+24;i+=4) rect(i,y+11,i+1,y+27,P_BLACK); label(x,y+32,"Trash"); }
#define WX0 24
#define WY0 32
#define WX1 440
#define WY1 294
static void draw_window(void){
  int y,k,cx=WX1-8;
  rect(WX0+1,WY0+1,WX1+1,WY1+1,P_BLACK); rect(WX0,WY0,WX1,WY1,P_WHITE); frame(WX0,WY0,WX1,WY1);
  for(y=WY0+4;y<WY0+16;y+=2) rect(WX0+2,y,WX1-2,y+1,P_BLACK);
  rect(WX0+8,WY0+3,WX0+21,WY0+16,P_WHITE); frame(WX0+9,WY0+4,WX0+20,WY0+15);
  const char*t=" Terminal "; dstr((WX0+WX1)/16-slen(t)/2,WY0+6,t,0);
  rect(WX0,WY0+19,WX1,WY0+20,P_BLACK);
  rect(WX1-16,WY0+19,WX1-15,WY1,P_BLACK); rect(WX1-15,WY0+20,WX1-1,WY1-1,P_GRAY);
  rect(WX1-15,WY0+20,WX1-1,WY0+35,P_WHITE); rect(WX1-16,WY0+35,WX1,WY0+36,P_BLACK);
  rect(WX1-15,WY1-31,WX1-1,WY1-16,P_WHITE); rect(WX1-16,WY1-32,WX1,WY1-31,P_BLACK); rect(WX1-16,WY1-16,WX1,WY1-15,P_BLACK);
  for(k=0;k<5;k++){ rect(cx-k,WY0+24+k,cx+k+1,WY0+25+k,P_BLACK); rect(cx-k,WY1-20-k,cx+k+1,WY1-19-k,P_BLACK); }
  rect(WX1-15,WY1-15,WX1-1,WY1-1,P_WHITE); frame(WX1-13,WY1-13,WX1-6,WY1-6); rect(WX1-10,WY1-10,WX1-3,WY1-3,P_WHITE); frame(WX1-10,WY1-10,WX1-3,WY1-3);
}
static void draw_desktop(void){
  scr=SCRBASE; rect(0,0,W,H,P_GRAY); draw_menubar(); draw_clock();
  icon_disk(456,28); icon_trash(456,290); draw_window(); tclear(); corners();
}
static u8 save[3700]; static int sx0,sy0,sbw,sh;
static void save_rect(int bx,int y,int bw,int h){ int r; sx0=bx;sy0=y;sbw=bw;sh=h; for(r=0;r<h;r++) memcpy(save+r*bw,scr+((y+r)<<6)+bx,bw); }
static void restore_rect(void){ int r; for(r=0;r<sh;r++) memcpy(scr+((sy0+r)<<6)+sx0,save+r*sbw,sbw); }
static void wait_click(void){
#ifndef HOST
  Event e; for(;;){ if(get_event(&e)&&(e.what==1||e.what==3))break; if(MOUSEH!=mx||MOUSEV!=my){mhide();mshow();} }
  while(button_down()); while(get_event(&e));
#endif
}
static void button(int bx,int y,int bw,const char*s){ int x0=bx*8,x1=(bx+bw)*8;
  frame(x0,y,x1,y+20); frame(x0-3,y-3,x1+3,y+23); frame(x0-2,y-2,x1+2,y+22);
  rect(x0,y,x0+1,y+1,P_WHITE); rect(x1-1,y,x1,y+1,P_WHITE); rect(x0,y+19,x0+1,y+20,P_WHITE); rect(x1-1,y+19,x1,y+20,P_WHITE);
  dstr(bx+(bw-slen(s))/2,y+6,s,0); }
static void about(void){
  mhide(); tcursor(0);
  int bx=16,y=96,bw=32,h=104; save_rect(bx-1,y-1,bw+2,h+3);
  rect(bx*8,y,(bx+bw)*8,y+h,P_WHITE); frame(bx*8,y,(bx+bw)*8,y+h); frame(bx*8+3,y+3,(bx+bw)*8-3,y+h-3); frame(bx*8+4,y+4,(bx+bw)*8-4,y+h-4);
  draw_logo32(bx+2,y+9,1);
  dstr(bx+7,y+15,"Minux84 0.2.0-alpha",0);
  dstr(bx+7,y+27,"mini Unix for 1984",0);
  dstr(bx+2,y+48,"A tiny desktop OS for the",0);
  dstr(bx+2,y+58,"Mac: 128K RAM, 400K disk.",0);
  button(bx+12,y+74,8,"OK");
  mshow(); wait_click(); mhide(); restore_rect(); mshow();
}
static void shutdown(void){
  mhide(); rect(0,0,W,H,P_GRAY); corners();
  rect(112,136,400,200,P_WHITE); frame(112,136,400,200); frame(115,139,397,197);
  dctr(152,"Minux84 has shut down."); dctr(172,"You may now switch off your computer.");
#ifdef HOST
  exit(0);
#endif
  for(;;);
}
static const char *inject;
static void menu_action(const char*s){
  if(!scmp(s,"About Minux84...")) about();
  else if(!scmp(s,"Command List")) inject="help";
  else if(!scmp(s,"New Terminal")||!scmp(s,"Clear Screen")) inject="clear";
  else if(!scmp(s,"BASIC")) inject="basic";
  else if(!scmp(s,"Restart")) reboot();
  else if(!scmp(s,"Shut Down")) shutdown();
  else inject=s;
}
static void do_menu(int m){
  int n=0; while(n<5&&mi[m][n])n++;
  int bx=mbx[m], bw=20, h=n*14+4, y0=20, i;
  mhide(); tcursor(0);
  inv(bx*8-4,1,(bx+mtw[m])*8+4,19);
  save_rect(bx-1,y0,bw+2,h+3);
  rect((bx-1)*8,y0,(bx+bw-1)*8,y0+h,P_WHITE); frame((bx-1)*8,y0-1,(bx+bw-1)*8,y0+h);
  rect((bx-1)*8+2,y0+h,(bx+bw-1)*8+2,y0+h+2,P_BLACK);
  for(i=0;i<n;i++){ const char*s=mi[m][i]; int y=y0+5+i*14;
    if(s[0]=='-') rect((bx-1)*8+1,y+3,(bx+bw-1)*8-1,y+4,P_GRAY);
    else if(s[0]=='('){ dstr(bx,y,s+1,0); dim(bx,y,slen(s+1)); }
    else dstr(bx,y,s,0); }
  mshow();
  int sel=-1; Event e;
  for(;;){
    int x=MOUSEH,y=MOUSEV, ns=-1;
    if(x>=(bx-1)*8&&x<(bx+bw-1)*8&&y>=y0+2&&y<y0+2+n*14){ ns=(y-y0-2)/14; if(mi[m][ns][0]=='-'||mi[m][ns][0]=='(') ns=-1; }
    if(ns!=sel||x!=mx||y!=my){ mhide();
      if(sel>=0) inv((bx-1)*8+1,y0+2+sel*14,(bx+bw-1)*8-1,y0+16+sel*14);
      sel=ns; if(sel>=0) inv((bx-1)*8+1,y0+2+sel*14,(bx+bw-1)*8-1,y0+16+sel*14); mshow(); }
    if(get_event(&e)&&e.what==2) break;
    if(!button_down()) break;
  }
  mhide(); restore_rect(); inv(bx*8-4,1,(bx+mtw[m])*8+4,19); mshow();
  if(sel>=0) menu_action(mi[m][sel]);
}
static void click(int x,int y){
  if(y<20){ int m; for(m=NM-1;m>=0;m--) if(x>=mbx[m]*8-4){ if(x<(mbx[m]+mtw[m])*8+4) do_menu(m); return; } return; }
  if(x>=456&&x<488&&y>=28&&y<72){ inject="ls /"; return; }
  if(x>=456&&x<488&&y>=290&&y<334){ inject="ls /tmp"; return; }
}
static u32 lastblink,lastclock;
static void idle(void){
  hw_poll();
  if(!mshown||MOUSEH!=mx||MOUSEV!=my){mhide();mshow();}
  if(TICKS-lastclock>=60){lastclock=TICKS;mhide();draw_clock();mshow();}
  if(TICKS-lastblink>=30){lastblink=TICKS;mhide();tcursor(!tcur);mshow();}
}
static int readline(char*buf,int max){
  int n=0; Event e;
  for(;;){
    idle();
    if(inject){ const char*s=inject; inject=0; mhide(); while(n){kputc('\b');n--;} scpy(buf,s,max); kputs(buf); kputc('\n'); return 1; }
    if(!next_event(&e)) continue;
    if(e.what==1){ click(e.h,e.v); continue; }
    if(e.what==3||e.what==5){ char ch=e.message&0xFF; mhide();
      if(ch=='\r'||ch==3){ kputc('\n'); buf[n]=0; return 1; }
      if(ch==8||ch==127){ if(n){n--;kputc('\b');} }
      else if(ch>=32&&ch<127&&n<max-1){ buf[n++]=ch; kputc(ch); } }
  }
}

/* ---------------- boot ---------------- */
static void delay(int t){ u32 e=TICKS+t; while(TICKS<e) hw_poll(); }
static void splash(void){
  rect(0,0,W,H,P_GRAY); corners(); draw_logo32(28,138,2); delay(60);
  rect(0,0,W,H,P_GRAY); corners();
  rect(160,140,352,188,P_WHITE); frame(160,140,352,188); frame(163,143,349,185);
  dctr(154,"Welcome to Minux84"); dctr(168,"0.2.0-alpha"); delay(90);
}
static char line[64];
int main(void){
  scr=SCRBASE;
#ifndef HOST
  setstep(0x4001); takeover();      /* from here on: no ROM, interrupts off */
#endif
#ifdef HOST
  { static u8 store[0x8000]; const char*p=getenv("M84DISK"); FILE*f=fopen(p?p:"build/minux84.dsk","rb");
    if(f){ fseek(f,0x12000,0); if(fread(store,1,sizeof store,f)){} fclose(f); appstore=store; } }
  atexit(host_shot); if(getenv("M84MOUSE")){ hmh=atoi(getenv("M84MOUSE")); hmv=hmh/2; }
#endif
#ifndef HOST
  { Event e; while(get_event(&e)); }
#endif
  setstep(0x4002); splash(); setstep(0x4003); fs_init(); setstep(0x4004); apps_init();
  setstep(0x4005); draw_desktop(); setstep(0x4006);
  kputs("Minux84 0.2.0-alpha  tty1\nWelcome! Type 'help' for a list of commands.\n\n");
  for(;;){ prompt(); readline(line,64); exec(line); }
}
