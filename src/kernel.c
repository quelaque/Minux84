/* Minux84 0.4.0-alpha - a tiny Unix-like desktop OS for the 1984 Macintosh
 * (MC68000, 128K RAM, 400K floppy). Bare metal: the boot loader uses the ROM
 * floppy driver to load the kernel and the user's files, then the kernel
 * takes the machine over and drives the VIA, SCC and screen itself. It hands
 * the machine back to the ROM only for floppy transfers (saving files,
 * loading programs), as the original system kept its disk driver in ROM.
 * -DHOST: terminal test harness.                                          */
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#include "font.h"
#include "pfont.h"
#include "logo.h"
#include "icons.h"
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
static u8 hostapp[0x4000], hostdata[0x3000]; static u32 host_doff, host_aoff;
#define APPAREA hostapp
#define DATAAREA hostdata
#define DATASIZE sizeof hostdata
#else
void *memcpy(void*,const void*,unsigned long); void *memset(void*,int,unsigned long); void *memmove(void*,const void*,unsigned long);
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
extern u32 m84_appbase, m84_appstore, m84_datastore, m84_dataoff, m84_datasize, m84_appsoff;
#define APPSTORE ((const u8*)m84_appstore)
/* the 16K app area: the running app, else the BASIC program and the bits
   saved under menus and dialogs (see AREA_*) */
#define APPAREA  ((u8*)m84_appbase)
#define DATAAREA ((u8*)m84_datastore)
#define DATASIZE m84_datasize
int m84_rom_io(int write,void *pb);
#endif
#define W 512
#define H 342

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

#define EQN 32      /* room for keys typed during the start-up screen */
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
/* ---- living next to the ROM ----
   The boot code we replaced would have set up the ROM's event queue; there
   is none, so its interrupt handlers must post nothing (SysEvtMask = 0) and
   must not draw the ROM's own pointer (CrsrBusy). The keyboard and the
   mouse lines are ours; the ROM keeps the VBL and one-second interrupts
   (its clock and its floppy driver's motor timer) while it has the machine. */
#define LM_TICKS (*(volatile u32*)0x16A)
#define LM_TIME  (*(volatile u32*)0x20C)
static u8 rom_ier, motor_forced;
static void sr_set(u16 v){ asm volatile("move.w %0,%%sr"::"d"(v):"memory","cc"); }
static u16 sr_get(void){ u16 v; asm volatile("move.w %%sr,%0":"=d"(v)); return v; }
static void rom_quiet(void){ *(volatile u16*)0x144=0; *(volatile u8*)0x8CD=1; }
/* IWM status register (Q6 high, Q7 low), bit 5: the drive is enabled, i.e.
   its motor runs. Read with interrupts masked: the ROM's floppy code must
   not run in the middle of the sequence. */
static int drive_on(void){ u16 s=sr_get(); u8 v; sr_set(s|0x0700); (void)IWM(13); v=IWM(14); (void)IWM(12); sr_set(s); return v&0x20; }
/* With the ROM's interrupts on: wait until its driver has switched the
   floppy off (it does that on its own a moment after the last transfer). */
static void rom_wait_motor(void){ u32 t=LM_TICKS, n=0; while(drive_on()&&LM_TICKS-t<180&&++n<400000); }
/* Take the machine (first: at start-up). After a floppy transfer the
   keyboard exchange just carries on (its watchdog restarts it if a reply
   was lost), so key releases made meanwhile still arrive; only auto-repeat
   stops, since we could not see the key go up. */
static void grab(int first){
  sr_set(0x2700); VIA(V_IER)=0x7F; VIA(V_IFR)=0x7F;   /* no VIA interrupts */
  if(drive_on()){ (void)IWM(8); motor_forced=1; }      /* the ROM took too long */
  scc_wr(SCC_A_CTL,15,0x00); scc_wr(SCC_A_CTL,0,0x10);  /* no ext/status interrupts, unlatch */
  scc_wr(SCC_B_CTL,15,0x00); scc_wr(SCC_B_CTL,0,0x10);
  dcd_a=scc_dcd(SCC_A_CTL); dcd_b=scc_dcd(SCC_B_CTL); btn=button_down();
  lm_mtemp=*(volatile u32*)0x828; lm_raw=*(volatile u32*)0x82C;
  krepc=0;
  if(first){ kpadn=0; kbd_send(0x16); }                 /* keyboard: Model (resets it) */
}
/* Leave the ROM behind: called once, after everything is loaded. */
static void takeover(void){
  rom_ier=VIA(V_IER)&0x7F;
  VIA(V_IER)=IFR_SR;                              /* the ROM's keyboard interrupt off */
  rom_wait_motor();
  clock0=LM_TIME;                                 /* Time, kept by the ROM so far */
  mouse_x=*(volatile short*)0x832; mouse_y=*(volatile short*)0x830;
  grab(1);
}
static void delay(int t);
/* Hand the machine back to the ROM for one floppy transfer (whole 512-byte
   blocks), then take it again. Returns the driver's result (0 = done). */
static int rom_disk(int write,u32 off,void*buf,u32 len){
  static short pb[25];                            /* IOParam, 50 bytes */
  memset(pb,0,sizeof pb);
  pb[11]=*(volatile short*)0x210;                 /* ioVRefNum = BootDrive */
  pb[12]=-5;                                      /* ioRefNum = .Sony */
  *(u32*)(pb+16)=(u32)buf; *(u32*)(pb+18)=len;    /* ioBuffer, ioReqCount */
  pb[22]=1; *(u32*)(pb+23)=off;                   /* ioPosMode = fsFromStart, ioPosOffset */
  if(motor_forced){ (void)IWM(9); delay(30); motor_forced=0; }  /* as the driver believes */
  u32 t0=LM_TICKS, s0=LM_TIME; int r;
  VIA(V_IFR)=IFR_SR; VIA(V_IER)=0x80|(rom_ier&~IFR_SR);
  sr_set(0x2000);
  r=m84_rom_io(write,pb);
  rom_wait_motor();
  grab(0);
  hw_ticks+=LM_TICKS-t0; clock0+=LM_TIME-s0;
  return r;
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
static void dchar(int bx,int y,char c,u8 xo){ if(bx<0||bx>63)return; if(c<32||c>127)c='?'; const u8*g=font8[c-32]; int i;
  for(i=0;i<8;i++) if(y+i<H) scr[((y+i)<<6)+bx]=g[i]^xo; }
static void dstr(int bx,int y,const char*s,u8 xo){while(*s&&bx<64)dchar(bx++,y,*s++,xo);}
static void dctr(int y,const char*s){dstr(32-slen(s)/2,y,s,0);}
static void sysbeep(void){ u32 i,j; for(j=0;j<2;j++){ u32*p=(u32*)scr; for(i=0;i<64*342/4;i++) p[i]=~p[i]; } }  /* visual beep */
static void dim(int bx,int y,int n){ int r,b; for(r=0;r<8;r++){u8 m=((y+r)&1)?0xAA:0x55; for(b=bx;b<bx+n&&b<64;b++) scr[((y+r)<<6)+b]&=m;} }
/* gray out a pixel rectangle: keep every other pixel (disabled items) */
static void dimr(int x0,int y0,int x1,int y1){
  int y,b; if(x0<0)x0=0; if(x1>W)x1=W; if(x0>=x1) return;
  int b0=x0>>3, b1=(x1-1)>>3; u8 e0=0xFF>>(x0&7), e1=(u8)(0xFF<<(7-((x1-1)&7)));
  for(y=y0;y<y1;y++){ u8 m=(y&1)?0xAA:0x55; u8*r=scr+(y<<6);
    for(b=b0;b<=b1;b++){ u8 e=(b==b0?e0:0xFF)&(b==b1?e1:0xFF); r[b]&=(u8)~e|m; } } }

/* proportional text (src/pfont.h): FS is the system font (menus, titles,
   dialogs), FSM the small one (icon names, lists). y is the top of the
   line; white draws white ink (on black); xmax clips. Returns the end x. */
#define FS  (&F_SYS)
#define FSM (&F_SMALL)
static int ptw(const struct pfont*f,const char*s){ int w=0; for(;*s;s++){ u8 c=*s; if(c<32||c>f->last)c='?'; w+=f->loc[c-31]-f->loc[c-32]; } return w; }
static int ptext(const struct pfont*f,int x,int y,const char*s,int xmax,int white){
  for(;*s;s++){ u8 c=*s; if(c<32||c>f->last)c='?';
    int g0=f->loc[c-32], w=f->loc[c-31]-g0, r; if(x+w>xmax) break;
    if(x>=0&&x+w<=W) for(r=0;r<f->height;r++){ int yy=y+r; if(yy<0||yy>=H) continue;
      const u8*sb=f->bits+r*f->rowbytes+(g0>>3);
      u32 v=((((u32)sb[0]<<16)|((u32)sb[1]<<8)|sb[2])<<(g0&7))&(0xFFFFFFu&~(0xFFFFFFu>>w));
      if(!v) continue;
      v>>=x&7; u8*p=scr+(yy<<6)+(x>>3); int k;
      for(k=0;k<3&&(x>>3)+k<64;k++){ u8 b=v>>(16-8*k); if(white) p[k]&=~b; else p[k]|=b; } }
    x+=w; }
  return x; }
static void pctr(const struct pfont*f,int cx,int y,const char*s){ ptext(f,cx-ptw(f,s)/2,y,s,W,0); }

/* mouse pointer with save-under */
static const u16 adata[16]={0x0000,0x4000,0x6000,0x7000,0x7800,0x7C00,0x7E00,0x7F00,0x7F80,0x7C00,0x6C00,0x4600,0x0600,0x0300,0x0300,0x0000};
static const u16 amask[16]={0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00,0xFF80,0xFFC0,0xFFE0,0xFE00,0xEF00,0xCF00,0x8780,0x0780,0x0380};
/* the busy cursor: an hourglass */
static const u16 wdata[16]={0,0x7FFE,0x4002,0x2004,0x2FF4,0x17E8,0x0BD0,0x05A0,0x0240,0x0420,0x0990,0x13C8,0x27E4,0x4FF2,0x7FFE,0};
static const u16 wmask[16]={0,0x7FFE,0x7FFE,0x3FFC,0x3FFC,0x1FF8,0x0FF0,0x07E0,0x03C0,0x07E0,0x0FF0,0x1FF8,0x3FFC,0x7FFE,0x7FFE,0};
static const u16 *cdata=adata, *cmask=amask;
static u8 under[16][3]; static int mshown, mx, my;
static void mshow(void){ if(mshown)return; mx=MOUSEH; my=MOUSEV; if(mx<0)mx=0; if(my<0)my=0; if(mx>W-1)mx=W-1; if(my>H-1)my=H-1;
  int r,k,b=mx>>3,s=mx&7;
  for(r=0;r<16&&my+r<H;r++){ u8*row=scr+((my+r)<<6); u32 m=((u32)cmask[r]<<8)>>s, d=((u32)cdata[r]<<8)>>s;
    for(k=0;k<3&&b+k<64;k++){ int sh=16-8*k; u8 mb=m>>sh, db=d>>sh; under[r][k]=row[b+k]; row[b+k]=(row[b+k]&~mb)|db; } }
  mshown=1; }
static void mhide(void){ if(!mshown)return; int r,k,b=mx>>3; for(r=0;r<16&&my+r<H;r++){u8*row=scr+((my+r)<<6); for(k=0;k<3&&b+k<64;k++)row[b+k]=under[r][k];} mshown=0; }

/* ---------------- terminal ---------------- */
/* The Terminal is a window like any other. Its text lives in tbuf so the
   window can be moved, covered and redrawn; it is drawn straight to the
   screen only while nothing covers it (tvis). */
#define TCOLS 48
#define TROWS 26
#define LH 9
static char tbuf[TROWS][TCOLS];
static int tcol, trow, tcur;
static int tbx=4, tty=54, tvis;     /* text origin (byte column, pixel row); visible? */
static void tcursor(int on){ if(!tvis){ tcur=0; return; } if(tcur!=on){ inv(tbx*8+tcol*8,tty+trow*LH+8,tbx*8+tcol*8+8,tty+trow*LH+9); tcur=on; } }
static void tdraw(void){ int r,c; rect(tbx*8,tty,tbx*8+TCOLS*8,tty+TROWS*LH,P_WHITE);
  for(r=0;r<TROWS;r++) for(c=0;c<TCOLS;c++) if(tbuf[r][c]>' ') dchar(tbx+c,tty+r*LH,tbuf[r][c],0); tcur=0; }
static void tclear(void){ memset(tbuf,0,sizeof tbuf); tcol=trow=0; tcur=0; if(tvis) rect(tbx*8,tty,tbx*8+TCOLS*8,tty+TROWS*LH,P_WHITE); }
static void tnewline(void){
  tcol=0; if(++trow<TROWS) return;
  memmove(tbuf[0],tbuf[1],(TROWS-1)*TCOLS); memset(tbuf[TROWS-1],0,TCOLS); trow=TROWS-1;
  if(!tvis) return;
  int y; for(y=tty;y<tty+(TROWS-1)*LH;y++) memcpy(scr+(y<<6)+tbx,scr+((y+LH)<<6)+tbx,TCOLS);
  rect(tbx*8,tty+(TROWS-1)*LH,tbx*8+TCOLS*8,tty+TROWS*LH,P_WHITE);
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
  if(c=='\b'){ if(tcol>0){ tcol--; tbuf[trow][tcol]=0; if(tvis) dchar(tbx+tcol,tty+trow*LH,' ',0);} return; }
  tbuf[trow][tcol]=c; if(tvis) dchar(tbx+tcol,tty+trow*LH,c,0); if(++tcol>=TCOLS) tnewline();
}
static void kputs(const char*s){while(*s)kputc(*s++);}
static void kputn(u32 n){char b[12];int i=0;do{b[i++]='0'+n%10;n/=10;}while(n);while(i)kputc(b[--i]);}
static void num_str(u32 n,char*o){ char b[12]; int i=0,k=0; do{b[i++]='0'+n%10;n/=10;}while(n); while(i) o[k++]=b[--i]; o[k]=0; }
static void kputi(int n){ if(n<0){kputc('-');n=-n;} kputn(n); }
static void kput2(u32 n){kputc('0'+n/10);kputc('0'+n%10);}
static void kpad(const char*s,int w){kputs(s);w-=slen(s);while(w-->0)kputc(' ');}
static void kputpad(u32 v,int w){ char b[12]; int k=0; do{b[k++]='0'+v%10;v/=10;}while(v); while(w-->k) kputc(' '); while(k) kputc(b[--k]); }

/* ---------------- file system ----------------
   The user's files live in the data area: 12K of the floppy that the boot
   loader read into memory and that "sync" (or Save, Restart, Shut Down)
   writes back. A header, a table of 48 nodes and a pool where the files'
   bytes sit back to back, without gaps, in any order.                   */
#define NN 48
struct node { u32 mtime; char name[16]; short parent; u8 used, kind; u16 size, off; };   /* 28 bytes */
enum { K_FILE, K_DIR, K_APP };          /* an app's node: size = its size on disk, off = its number */
struct fshead { char magic[6]; u16 top; u8 deskpat, spare; u16 spare2; u32 spare3; };
static struct fshead *fsh; static struct node *fs; static char *pool; static int pool_max, fs_dirty;
#define isdir(i) (fs[i].kind==K_DIR)
static int cwd, appsdir, trashdir;
static char *fdata(int f){ return pool+fs[f].off; }
static void touch(int f){ fs[f].mtime=TIMEG; fs_dirty=1; }
static void rev(char*a,char*b){ while(a<--b){ char t=*a; *a++=*b; *b=t; } }
/* files that start after offset a move by d */
static void fs_shift(int a,int d){ int i; for(i=0;i<NN;i++) if(fs[i].used&&fs[i].kind==K_FILE&&fs[i].size&&fs[i].off>a) fs[i].off+=d; }
/* move a file's bytes to the end of the pool, where it can grow cheaply */
static void fs_tolast(int f){ struct node*n=&fs[f]; int a=n->off,k=n->size,t=fsh->top;
  if(!k){ n->off=t; return; } if(a+k==t) return;
  rev(pool+a,pool+a+k); rev(pool+a+k,pool+t); rev(pool+a,pool+t); fs_shift(a,-k); n->off=t-k; }
static int fs_ins(int f,int pos,const char*s,int k){
  if(k<=0) return 1; if(fsh->top+k>pool_max) return 0;
  fs_tolast(f); struct node*n=&fs[f]; char*p=pool+n->off+pos;
  memmove(p+k,p,n->size-pos); memcpy(p,s,k); n->size+=k; fsh->top+=k; touch(f); return 1; }
static void fs_cut(int f,int pos,int k){ struct node*n=&fs[f]; if(k<=0) return; int a=n->off+pos;
  memmove(pool+a,pool+a+k,fsh->top-a-k); fs_shift(n->off,-k); n->size-=k; fsh->top-=k; if(!n->size) n->off=0; touch(f); }
static int fs_set(int f,const char*s,int k){ fs_cut(f,0,fs[f].size); return fs_ins(f,0,s,k); }
static void fs_write(int f,const char*s){ if(f>=0) fs_set(f,s,slen(s)); }
static int fs_putc_err;
static void fs_putc(char c){ if(!fs_ins(outfile,fs[outfile].size,&c,1)) fs_putc_err=1; }
static int fs_new(int parent,const char*name,int kind){
  int i; for(i=1;i<NN;i++) if(!fs[i].used){ memset(&fs[i],0,sizeof fs[i]); fs[i].used=1; fs[i].kind=kind;
    fs[i].parent=parent; scpy(fs[i].name,name,sizeof fs[i].name); touch(i); return i; }
  return -1;
}
static void fs_free(int f){ if(fs[f].kind==K_FILE) fs_cut(f,0,fs[f].size); fs[f].used=0; fs_dirty=1; }
static int lookup(int d,const char*n){int i;for(i=1;i<NN;i++)if(fs[i].used&&fs[i].parent==d&&!scmp(fs[i].name,n))return i;return -1;}
static int resolve(const char*p){
  int cur = (*p=='/')?0:cwd; char c[16];
  while(*p){ while(*p=='/')p++; int n=0; while(*p&&*p!='/'){ if(n<15)c[n++]=*p; p++; } c[n]=0;
    if(!n) break; if(!scmp(c,".")) continue;
    if(!scmp(c,"..")){ cur=fs[cur].parent; continue; }
    if(!isdir(cur)) return -1; cur=lookup(cur,c); if(cur<0) return -1; }
  return cur;
}
static int rparent(const char*p,char*name){
  int i=slen(p)-1; while(i>0&&p[i]=='/')i--; int e=i; while(i>=0&&p[i]!='/')i--;
  int n=0,j; for(j=i+1;j<=e&&n<15;j++)name[n++]=p[j]; name[n]=0;
  if(i<0) return cwd; if(i==0) return 0;
  char d[64]; scpy(d,p,i+1<64?i+1:64); return resolve(d);
}
static int fs_create(const char*path){ int f=resolve(path); if(f>=0) return fs[f].kind==K_FILE?f:-2;
  char nm[16]; int d=rparent(path,nm); if(d<0||!isdir(d)||!nm[0]) return -1; return fs_new(d,nm,K_FILE); }
static void path_of(int n,char*buf){
  if(n==0){scpy(buf,"/",2);return;}
  char tmp[64]; path_of(fs[n].parent,tmp); int l=slen(tmp); if(l>1){ tmp[l]='/'; tmp[++l]=0; }
  scpy(tmp+l,fs[n].name,64-l); scpy(buf,tmp,64);
}
static int fs_valid(void){
  int i; u32 sum=0; const char*m="M84FS\1";
  for(i=0;i<6;i++) if(fsh->magic[i]!=m[i]) return 0;
  if(fsh->top>pool_max||!fs[0].used||fs[0].kind!=K_DIR) return 0;
  for(i=0;i<NN;i++) if(fs[i].used&&fs[i].kind==K_FILE&&fs[i].size){
    if(fs[i].off+fs[i].size>fsh->top) return 0; sum+=fs[i].size; }
  return sum==fsh->top;
}
static void fs_init(void){
  memset(fsh,0,DATASIZE); memcpy(fsh->magic,"M84FS\1",6);
  fs[0].used=1; fs[0].kind=K_DIR; scpy(fs[0].name,"/",2);
  int bin=fs_new(0,"bin",K_DIR), etc=fs_new(0,"etc",K_DIR), home=fs_new(0,"home",K_DIR);
  fs_new(0,"apps",K_DIR); fs_new(0,"tmp",K_DIR); fs_new(0,".trash",K_DIR);
  fs_write(fs_new(bin,"sh",K_FILE),"builtin\n"); fs_write(fs_new(bin,"basic",K_FILE),"builtin\n");
  fs_write(fs_new(etc,"hostname",K_FILE),"minux84\n");
  fs_write(fs_new(etc,"os-release",K_FILE),"NAME=\"Minux84\"\nVERSION=\"0.4.0-alpha\"\nID=minux84\nARCH=m68000\n");
  fs_write(fs_new(etc,"motd",K_FILE),"Welcome to Minux84! Type 'help'.\n");
  int u=fs_new(home,"user",K_DIR);
  fs_write(fs_new(u,"readme.txt",K_FILE),"Minux84 0.4.0-alpha\n\nA tiny Unix-like desktop OS for the 1984 Macintosh.\n\nYour files are kept on the floppy disk: choose Save from the File menu (or type sync) and they will be there the next time you start up.\n\nTry: ls, neofetch, basic hello.bas, ls /apps, paint\n");
  fs_write(fs_new(u,"hello.bas",K_FILE),"10 PRINT \"HELLO FROM MINUX84 BASIC!\"\n20 FOR I=1 TO 5\n30 PRINT I;\" SQUARED IS \";I*I\n40 NEXT I\n50 END\n");
  fs_write(fs_new(u,"guess.bas",K_FILE),"10 N=RND(100)+1\n20 T=0\n30 PRINT \"GUESS MY NUMBER (1-100)\"\n40 INPUT G\n50 T=T+1\n60 IF G<N THEN PRINT \"HIGHER\"\n70 IF G>N THEN PRINT \"LOWER\"\n80 IF G<>N THEN GOTO 40\n90 PRINT \"CORRECT IN \";T;\" TRIES\"\n");
}
static int named(int parent,const char*name){ int f=lookup(parent,name); return f>=0?f:fs_new(parent,name,K_DIR); }
static void fs_mount(void){
  fsh=(struct fshead*)DATAAREA; fs=(struct node*)(DATAAREA+sizeof(struct fshead));
  pool=(char*)(fs+NN); pool_max=DATASIZE-sizeof(struct fshead)-NN*sizeof(struct node);
  if(!fs_valid()) fs_init();
  appsdir=named(0,"apps"); trashdir=named(0,".trash");
  cwd=resolve("/home/user"); if(cwd<0) cwd=0;
  fs_dirty=0;
}

/* ---------------- apps on floppy ----------------
   The boot loader read the app directory; an app itself is read from the
   floppy when it is run (offsets in the directory are relative to it). */
static u32 be32(const u8*p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
static int napps;
static const u8 *app_ent(int i){ return APPSTORE+16+i*24; }
static void apps_init(void){
  const u8*d=APPSTORE; int i;
  for(i=1;i<NN;i++) if(fs[i].used&&fs[i].kind==K_APP) fs[i].used=0;   /* from an older disk */
  for(i=0;i<7;i++) if(!d||d[i]!=(u8)"M84APPS"[i]) return;
  napps=(d[8]<<8)|d[9]; if(napps>20)napps=20;
  for(i=0;i<napps;i++){ char nm[16]; memcpy(nm,app_ent(i),15); nm[15]=0;
    int f=fs_new(appsdir,nm,K_APP); if(f>=0){ fs[f].size=be32(app_ent(i)+20); fs[f].off=i; } }
  fs_dirty=0;
}

/* ---------------- forward decls ---------------- */
static int readline(char*buf,int max);
static void redraw_all(void);
static void term_home(void);
static void about(void);
static void shutdown(void);
static void save_all(int gui);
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
static int  a_fread(const char*p,char*b,int m){int f=resolve(p); if(f<0||fs[f].kind!=K_FILE)return -1; int n=fs[f].size<m?fs[f].size:m; memcpy(b,fdata(f),n); return n;}
static int  a_fwrite(const char*p,const char*b,int n){int f=fs_create(p); if(f<0)return -1; return fs_set(f,b,n)?n:-1;}
static unsigned char *a_screen(void){mhide();return scr;}
static void a_redraw(void){mhide();redraw_all();}
static int  a_random(int n){return n>0?rnd()%n:0;}
const struct m84_api m84_api_table = { M84_MAGIC, M84_API_VERSION, 0,
  a_putc,a_puts,a_putn,a_getline,a_getkey,a_pollkey,a_clear,
  a_fill,a_invert,a_frame,a_text,a_ticks,a_mouse,a_button,a_fread,a_fwrite,
  sysbeep,a_screen,a_redraw,a_random };

static int ac; static char *av[10];
static int nprog, in_basic, app_running;
static void wait_cursor(int on);
static int run_app(const char*name){
  int i; char nm[16];
  for(i=0;i<napps;i++){ memcpy(nm,app_ent(i),15); nm[15]=0; if(!sicmp(nm,name)) break; }
  if(i==napps) return 0;
  u32 size=be32(app_ent(i)+20), off=be32(app_ent(i)+16);
  if(size>M84_APP_MAX||size<12){ kputs(name); kputs(": bad app size\n"); return 1; }
  if(in_basic){ kputs("?QUIT BASIC FIRST\n"); return 1; }
#ifdef HOST
  (void)off; kputs("[host] would run app "); kputs(nm); kputc('\n');
#else
  u8 *base=APPAREA; int r;
  nprog=0;                                        /* the app area held the BASIC program */
  wait_cursor(1); r=rom_disk(0,m84_appsoff+off,base,(size+511)&~511); wait_cursor(0);
  if(r){ kputs(name); kputs(": cannot read it from the disk (error "); kputi(r); kputs(")\n"); return 1; }
  /* trailer: nrel, imglen, memsize; reloc entries (offset/2, u16) follow the image */
  const u8 *t=base+size-12; u32 nrel=be32(t), img=be32(t+4), mem=be32(t+8), k;
  if(mem>M84_APP_MAX||img+2*nrel+12>size){ kputs(name); kputs(": not a Minux84 app\n"); return 1; }
  for(k=0;k<nrel;k++){ const u8*e=base+img+2*k; u32 o=((u32)e[0]<<9)|((u32)e[1]<<1); *(u32*)(base+o)+=(u32)base; }
  term_home(); mhide(); tcursor(0);
  typedef int (*entry_t)(const struct m84_api*,int,char**);
  app_running=1; ((entry_t)base)(&m84_api_table,ac,av); app_running=0;
  redraw_all();
#endif
  return 1;
}

/* ---------------- BASIC ---------------- */
/* The program lives in the app area (running an app erases it). */
#define NPL 150
struct pline { u16 num; char t[58]; };
#define prog ((struct pline*)APPAREA)                  /* 150 x 60 = 9000 bytes */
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
static int bload(const char*path){ int f=resolve(path); if(f<0||fs[f].kind!=K_FILE){kputs("?FILE NOT FOUND\n");return 0;}
  nprog=0; char ln[64]; int j=0,k; for(k=0;k<=fs[f].size;k++){ char c=k<fs[f].size?fdata(f)[k]:'\n';
    if(c=='\n'){ ln[j]=0; bupper(ln); bline(ln); j=0; } else if(j<63) ln[j++]=c; } return 1; }
static void bsave(const char*path){ int f=fs_create(path); if(f<0){kputs("?CANNOT WRITE\n");return;}
  fs_cut(f,0,fs[f].size); fs_tolast(f); fs_putc_err=0; outfile=f; blist(); outfile=-1; kputs(fs_putc_err?"?DISK FULL\n":"SAVED\n"); }
static void bname(const char*o,char*out){ while(*o==' ')o++; if(*o=='"')o++; int n=0; while(*o&&*o!='"'&&n<47)out[n++]=*o++; out[n]=0; }
static void basic_main(void);
static void basic(void){ in_basic=1; basic_main(); in_basic=0; }
static void basic_main(void){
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
    bp=buf; if(kw("FILES")){ int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==cwd&&fs[i].name[0]!='.'){ if(n++%3==2){kputs(fs[i].name);kputc('\n');} else kpad(fs[i].name,16); } if(n%3)kputc('\n'); continue; }
    bp=buf; int r=bstmt(); if(r<0){ if(!berr)berr=1; berror(); }
  }
}

/* ---------------- shell ---------------- */
static const char *bootmsg[]={
  "Minux84 version 0.4.0-alpha (m68k-gcc) #1",
  "CPU: Motorola MC68000 @ 7.83 MHz, no MMU",
  "Machine: Apple Macintosh (128K/512K/Plus)",
  "Console: 512x342 1bpp framebuffer",
  "fd0: 400K floppy via the ROM .Sony driver",
  "VFS: mounted root (m84fs, 12K) on /",
  "via6522: keyboard and mouse online",
  "sdk: apps load from fd0 on demand, API v1",
  "init: starting desktop84 and ksh84",0};
static void err(const char*c,const char*a,const char*m){kputs(c);kputs(": ");if(a){kputs(a);kputs(": ");}kputs(m);kputc('\n');}
/* "YYYY-MM-DD HH:MM:SS" for a Mac time (seconds since 1904) */
static void d2(char*p,u32 v){ p[0]='0'+v/10%10; p[1]='0'+v%10; }
static void date_str(u32 t,char*o){
  u32 days=t/86400, s=t%86400, y=1904;
  for(;;){ u32 dy=(y%4==0)?366:365; if(days<dy)break; days-=dy; y++; }
  static const u8 md[12]={31,28,31,30,31,30,31,31,30,31,30,31}; int m=0;
  for(;m<12;m++){ u32 d=md[m]+(m==1&&y%4==0); if(days<d)break; days-=d; }
  d2(o,y/100); d2(o+2,y); o[4]='-'; d2(o+5,m+1); o[7]='-'; d2(o+8,days+1); o[10]=' ';
  d2(o+11,s/3600); o[13]=':'; d2(o+14,s/60%60); o[16]=':'; d2(o+17,s%60); o[19]=0;
}
static void date_print(void){ char b[20]; date_str(TIMEG,b); kputs(b); kputc('\n'); }
static void do_ls(int lng,const char*p){
  int d=p?resolve(p):cwd; if(d<0){err("ls",p,"No such file or directory");return;}
  if(!isdir(d)){kputs(fs[d].name);kputc('\n');return;}
  int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==d&&fs[i].name[0]!='.'){
    if(lng){ kputs(isdir(i)?"drwxr-xr-x ":(fs[i].kind==K_APP?"-rwxr-xr-x ":"-rw-r--r-- "));
      char b[8];int k=0;u32 v=isdir(i)?0:fs[i].size; do{b[k++]='0'+v%10;v/=10;}while(v); while(k<5)b[k++]=' '; while(k)kputc(b[--k]); kputc(' ');
      char t[20]; date_str(fs[i].mtime,t); t[16]=0; kputs(t); kputc(' ');
      kputs(fs[i].name); if(isdir(i))kputc('/'); kputc('\n'); }
    else { char t[18]; scpy(t,fs[i].name,16); if(isdir(i)){int l=slen(t);t[l]='/';t[l+1]=0;} if(n++%3==2){kputs(t);kputc('\n');} else kpad(t,16); }
  }
  if(!lng&&n%3)kputc('\n');
}
static void rm_rec(int n){int i;for(i=1;i<NN;i++)if(fs[i].used&&fs[i].parent==n)rm_rec(i);fs_free(n);}
static void neofetch(void){
  static const char *logo[]={"  _______  "," | _____ | "," ||>_   || "," ||     || "," ||_____|| "," |   ==  | "," |_______| ","  |_____|  "};
  static const char *k[]={"user@minux84","------------","OS: Minux84 0.4.0-alpha","Host: Macintosh 128K/512K","CPU: MC68000 7.83 MHz","Display: 512x342 1-bit","Shell: ksh84 + BASIC",0};
  int i; for(i=0;i<8;i++){ kputs(logo[i]); kputc(' '); if(k[i])kputs(k[i]); else { kputs("Memory: "); kputn(MEMTOP/1024); kputs("K"); } kputc('\n'); }
}
static int save_before_leaving(void);
static void reboot(void){
  if(!save_before_leaving()) return;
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
    if(av[i][1]!='>') fs_cut(f,0,fs[f].size); fs_tolast(f); fs_putc_err=0; outfile=f; ac=i; break; }
  char *c=av[0]; char nm[16];
  if(!scmp(c,"help")) help();
  else if(!scmp(c,"ls")){ int l=ac>1&&!scmp(av[1],"-l"); do_ls(l,ac>1+l?av[1+l]:0); }
  else if(!scmp(c,"pwd")){char b[64];path_of(cwd,b);kputs(b);kputc('\n');}
  else if(!scmp(c,"cd")){ int d=resolve(ac>1?av[1]:"/home/user"); if(d<0||!isdir(d))err("cd",av[1],"No such directory"); else cwd=d; }
  else if(!scmp(c,"echo")){ for(i=1;i<ac;i++){kputs(av[i]);if(i<ac-1)kputc(' ');} kputc('\n'); }
  else if(!scmp(c,"cat")||!scmp(c,"head")){ if(ac<2)err(c,0,"missing file operand");
    for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0){err(c,av[i],"No such file or directory");continue;} if(isdir(f)){err(c,av[i],"Is a directory");continue;}
      if(fs[f].kind==K_APP){err(c,av[i],"Is a program");continue;} if(f==outfile){err(c,av[i],"input file is output file");continue;}
      int j,ln=0; for(j=0;j<fs[f].size;j++){ char ch=fdata(f)[j]; kputc(ch); if(ch=='\n'&&++ln>=10&&c[0]=='h')break; } } }
  else if(!scmp(c,"wc")){ for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0||fs[f].kind!=K_FILE){err("wc",av[i],"No such file");continue;}
      int j,l=0,w=0,inw=0; for(j=0;j<fs[f].size;j++){char ch=fdata(f)[j]; if(ch=='\n')l++; if(ch==' '||ch=='\n')inw=0; else if(!inw){inw=1;w++;}}
      kputn(l);kputc(' ');kputn(w);kputc(' ');kputn(fs[f].size);kputc(' ');kputs(av[i]);kputc('\n'); } }
  else if(!scmp(c,"touch")||!scmp(c,"mkdir")){ int dir=c[0]=='m'; if(ac<2)err(c,0,"missing operand");
    for(i=1;i<ac;i++){ if(resolve(av[i])>=0){ if(dir)err(c,av[i],"File exists"); continue; }
      int d=rparent(av[i],nm); if(d<0||!isdir(d)||!nm[0]){err(c,av[i],"No such directory");continue;}
      if(fs_new(d,nm,dir?K_DIR:K_FILE)<0)err(c,av[i],"No space left on device"); } }
  else if(!scmp(c,"rm")||!scmp(c,"rmdir")){ int r=ac>1&&!scmp(av[1],"-r");
    for(i=1+r;i<ac;i++){ int f=resolve(av[i]); if(f<=0){err(c,av[i],"No such file or directory");continue;}
      if(isdir(f)&&!c[2]&&!r){err(c,av[i],"Is a directory (use rm -r)");continue;}
      if(!isdir(f)&&c[2]){err(c,av[i],"Not a directory");continue;}
      if(fs[f].kind==K_APP||f==appsdir||f==trashdir){err(c,av[i],"Permission denied");continue;}
      int k=cwd; while(k){ if(k==f){cwd=fs[f].parent;break;} k=fs[k].parent; } rm_rec(f);} }
  else if(!scmp(c,"cp")||!scmp(c,"mv")){ if(ac<3){err(c,0,"missing destination");return;}
    int s=resolve(av[1]); if(s<=0){err(c,av[1],"No such file or directory");return;}
    if(fs[s].kind==K_APP||s==appsdir||s==trashdir){err(c,av[1],"Permission denied");return;}
    int t=resolve(av[2]); int d; if(t>=0&&isdir(t)){d=t;scpy(nm,fs[s].name,16);} else d=rparent(av[2],nm);
    if(d<0||!isdir(d)||d==appsdir){err(c,av[2],"No such directory");return;}
    { int k; for(k=d;k;k=fs[k].parent) if(k==s){err(c,av[2],"Cannot move a folder into itself");return;} }
    t=lookup(d,nm); if(t==s) return; if(t>=0){ if(fs[t].kind!=K_FILE){err(c,av[2],"File exists");return;} fs_free(t); }
    if(c[0]=='m'){fs[s].parent=d;scpy(fs[s].name,nm,16);touch(s);}
    else { if(isdir(s)){err("cp",av[1],"Is a directory");return;} int n2=fs_new(d,nm,K_FILE); if(n2<0){err("cp",0,"No space left on device");return;}
      if(!fs_ins(n2,0,fdata(s),fs[s].size)){ fs_free(n2); err("cp",0,"Disk full"); } } }
  else if(!scmp(c,"clear")) { if(outfile<0) tclear(); }
  else if(!scmp(c,"uname")){ kputs(ac>1&&!scmp(av[1],"-a")?"Minux84 minux84 0.4.0-alpha #1 m68000 Macintosh\n":"Minux84\n"); }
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
    kputs("Filesystem   Size  Used  Free  Files\n/dev/fd0    ");kputpad(pool_max,6);kputpad(fsh->top,6);kputpad(pool_max-fsh->top,6);kputs("  ");kputn(n);kputc('/');kputn(NN);
    kputs(fs_dirty?"\n(changed since the last save: type sync)\n":"\n"); }
  else if(!scmp(c,"sync")) save_all(0);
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

/* ---------------- desktop: windows, Finder, desk accessories ---------------- */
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
static void pset(int x,int y,int v){ if(x<0||y<0||x>=W||y>=H)return; u8*p=scr+(y<<6)+(x>>3); u8 m=0x80>>(x&7); if(v)*p|=m; else *p&=~m; }
/* a 32x32 icon at any x: black pixels, white inside each row's outline;
   a selected icon is drawn inverted, as in the Finder */
static void blit32(int x,int y,const u32*rows,int sel){
  int r,c; for(r=0;r<32;r++){ u32 v=rows[r]; if(!v) continue; int c0=0,c1=31;
    while(!(v&(0x80000000UL>>c0)))c0++; while(!(v&(0x80000000UL>>c1)))c1--;
    for(c=c0;c<=c1;c++) pset(x+c,y+r,(int)((v>>(31-c))&1)^sel); } }
static void icon_label(int x,int y,const char*s,int sel){
  int w=ptw(FSM,s), lx=x+16-w/2; if(lx<2)lx=2; if(lx+w>W-2)lx=W-2-w;
  rect(lx-2,y,lx+w+2,y+11,sel?P_BLACK:P_WHITE); ptext(FSM,lx,y+1,s,W,sel); }
static void glyph8(int bx,int y,const u8*g){ int i; for(i=0;i<8;i++) scr[((y+i)<<6)+bx]|=g[i]; }
static const u8 G_CHECK[8]={0x00,0x01,0x02,0x44,0x28,0x10,0x00,0x00};

/* desktop patterns (Control Panel) */
static const u8 P_DIAG[8]={0x11,0x22,0x44,0x88,0x11,0x22,0x44,0x88}, P_WEAVE[8]={0xF8,0x74,0x22,0x47,0x8F,0x17,0x22,0x71};
static const u8 *desk_pats[4]={P_GRAY,P_LT,P_DIAG,P_WEAVE};
static int desk_pat;

/* windows */
enum { WK_TERM=1, WK_FOLDER, WK_TEXT, WK_CALC, WK_CLOCK, WK_PUZZLE, WK_CTRL };
#define MAXW 8
struct win { u8 kind, view, op, ent; short x0,y0,x1,y1; char title[16]; short node, sel; int a,b; u8 t[16]; };
static struct win wins[MAXW]; static int wz[MAXW], nwz, term_win=-1, dsel=-1;
static int front(void){ return nwz?wz[nwz-1]:-1; }
static int covered(int i){
  int k=0,j; while(k<nwz&&wz[k]!=i)k++;
  for(k++;k<nwz;k++){ struct win*a=&wins[i],*b=&wins[wz[k]];
    if(b->x0<=a->x1+1&&b->x1+1>=a->x0&&b->y0<=a->y1+1&&b->y1+1>=a->y0) return 1; }
  (void)j; return 0; }
static void win_unlink(int i){ int k,m=0; for(k=0;k<nwz;k++) if(wz[k]!=i) wz[m++]=wz[k]; nwz=m; }
static void redraw_all(void);
static void win_raise(int i){ win_unlink(i); wz[nwz++]=i; redraw_all(); }
static int win_open(int kind,int x,int y,int w,int h,const char*title){
  int i; for(i=0;i<MAXW&&wins[i].kind;i++); if(i==MAXW){ sysbeep(); return -1; }
  struct win*p=&wins[i]; memset(p,0,sizeof *p); p->kind=kind; p->sel=-1; p->node=-1;
  x&=~7; if(x+w>W-8)x=(W-8-w)&~7; if(y+h>H-2)y=H-2-h; if(y<22)y=22;
  p->x0=x; p->y0=y; p->x1=x+w; p->y1=y+h; scpy(p->title,title,16);
  wz[nwz++]=i; return i; }
static void win_close(int i){ win_unlink(i); if(i==term_win){ term_win=-1; tvis=0; } wins[i].kind=0; redraw_all(); }
static int win_at(int x,int y){ int k; for(k=nwz-1;k>=0;k--){ struct win*p=&wins[wz[k]]; if(x>=p->x0&&x<=p->x1&&y>=p->y0&&y<=p->y1) return wz[k]; } return -1; }

/* the Finder's view of the file system */
static int fold_items(int node,int*out){ int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==node&&fs[i].name[0]!='.') out[n++]=i; return n; }
static int endswith(const char*s,const char*e){ int a=slen(s),b=slen(e); return a>=b&&!scmp(s+a-b,e); }
static const u32 *item_icon(int n){ if(isdir(n)) return ic_folder; if(fs[n].kind==K_APP) return logo32; if(endswith(fs[n].name,".bas")) return ic_basdoc; return ic_doc; }
static const char *item_kind(int n){ if(isdir(n)) return "folder"; if(fs[n].kind==K_APP) return "program"; if(endswith(fs[n].name,".bas")) return "BASIC"; return "document"; }
static int trash_full(void){ int it[NN]; return fold_items(trashdir,it)>0; }
/* icon view: 88x50 cells; list view: 12-pixel rows below a header */
static int fold_cols(struct win*w){ int c=(w->x1-w->x0-8)/88; return c<1?1:c; }
static void cell_xy(struct win*w,int k,int*x,int*y){ int c=fold_cols(w); *x=w->x0+32+(k%c)*88; *y=w->y0+26+(k/c)*50; }
static int fold_hit(struct win*w,int x,int y){
  int it[NN],n=fold_items(w->node,it),k;
  if(w->view){ k=(y-(w->y0+36))/12; return (y>=w->y0+36&&k<n)?it[k]:-1; }
  for(k=0;k<n;k++){ int ix,iy; cell_xy(w,k,&ix,&iy); if(x>=ix-8&&x<ix+40&&y>=iy&&y<iy+44) return it[k]; }
  return -1; }
static void draw_folder(struct win*w){
  int it[NN],n=fold_items(w->node,it),k,bx=w->x0/8+1;
  if(!w->view){ for(k=0;k<n;k++){ int ix,iy; cell_xy(w,k,&ix,&iy); if(iy+44>w->y1) break;
      blit32(ix,iy,item_icon(it[k]),w->sel==it[k]); icon_label(ix,iy+33,fs[it[k]].name,w->sel==it[k]); } return; }
  int xs=w->x0+150, xk=w->x0+162; (void)bx;
  ptext(FSM,w->x0+10,w->y0+23,"Name",W,0); ptext(FSM,xs-ptw(FSM,"Size"),w->y0+23,"Size",W,0); ptext(FSM,xk,w->y0+23,"Kind",W,0);
  rect(w->x0+1,w->y0+34,w->x1,w->y0+35,P_GRAY);
  if(w->view==2){ int i,j; for(i=0;i<n;i++) for(j=i+1;j<n;j++) if(fs[it[j]].size>fs[it[i]].size){ int t=it[i];it[i]=it[j];it[j]=t; } }
  for(k=0;k<n;k++){ int y=w->y0+38+k*12; if(y+11>w->y1) break;
    char t[12]; num_str(fs[it[k]].size,t);
    ptext(FSM,w->x0+10,y,fs[it[k]].name,xs-34,0); if(!isdir(it[k])) ptext(FSM,xs-ptw(FSM,t),y,t,W,0); ptext(FSM,xk,y,item_kind(it[k]),w->x1-2,0);
    if(w->sel==it[k]) inv(w->x0+2,y-1,w->x1-1,y+11); } }

/* text editor (documents and the Note Pad): typing adds at the end */
static void draw_text(struct win*w){
  int cpl=(w->x1-w->x0-16)/8, bx=w->x0/8+1, y=w->y0+24, c=0, i; struct node*f=&fs[w->node]; const char*d=fdata(w->node);
  for(i=0;i<f->size&&y+9<w->y1;i++){ char ch=d[i];
    if(ch!=' '&&ch!='\n'&&(i==0||d[i-1]==' '||d[i-1]=='\n')){   /* a word: wrap before it if it won't fit */
      int l=0; while(i+l<f->size&&d[i+l]!=' '&&d[i+l]!='\n') l++;
      if(c>0&&c+l>cpl){ y+=10; c=0; if(y+9>=w->y1) break; } }
    if(ch=='\n'||c>=cpl){ y+=10; c=0; if(ch=='\n') continue; if(y+9>=w->y1) break; }
    if(ch==' '&&c==0&&i>0&&d[i-1]!='\n') continue;          /* no space at the start of a wrapped line */
    dchar(bx+c++,y,ch,0); }
  if(y+9<w->y1) rect((bx+c)*8,y,(bx+c)*8+1,y+9,P_BLACK); }      /* insertion point */
static void text_key(struct win*w,char ch){ int f=w->node;
  if(ch==8||ch==127){ if(fs[f].size) fs_cut(f,fs[f].size-1,1); }
  else if(ch=='\r'){ if(!fs_ins(f,fs[f].size,"\n",1)) sysbeep(); }
  else if(ch>=32&&ch<127){ if(!fs_ins(f,fs[f].size,&ch,1)) sysbeep(); } }

/* Calculator */
static const char calc_keys[]="789/456*123-0C=+";
static int calc_apply(int a,int b,u8 op){ switch(op){ case '+':return a+b; case '-':return a-b; case '*':return a*b; case '/':return b?a/b:0; } return b; }
static void calc_key(struct win*w,char k){
  if(k>='0'&&k<='9'){ if(!w->ent){ w->b=0; w->ent=1; } if(w->b<9999999&&w->b>-9999999) w->b=w->b*10+(w->b<0?-(k-'0'):(k-'0')); }
  else if(k=='C'||k=='c'||k==27){ w->a=w->b=0; w->op=0; w->ent=0; }
  else if(k=='+'||k=='-'||k=='*'||k=='/'||k=='='||k=='\r'){
    if(w->op&&w->ent) w->a=calc_apply(w->a,w->b,w->op); else if(w->ent||!w->op) w->a=w->b;
    w->op=(k=='='||k=='\r')?0:k; w->ent=0; w->b=w->a; } }
static void draw_calc(struct win*w){
  int x=w->x0+8,y=w->y0+26,k; char s[13]; int v=w->ent?w->b:w->a;
  frame(x,y,w->x1-7,y+18); if(v<0){ s[0]='-'; num_str(-v,s+1); } else num_str(v,s);
  ptext(FS,w->x1-12-ptw(FS,s),y+3,s,W,0);
  for(k=0;k<16;k++){ int bx=x+(k%4)*24, by=y+24+(k/4)*20; char c[2]={calc_keys[k],0}; frame(bx,by,bx+22,by+18);
    rect(bx,by,bx+1,by+1,P_WHITE); rect(bx+21,by,bx+22,by+1,P_WHITE); rect(bx,by+17,bx+1,by+18,P_WHITE); rect(bx+21,by+17,bx+22,by+18,P_WHITE);
    pctr(FS,bx+11,by+3,c); } }

/* Alarm Clock */
static void draw_clockwin(struct win*w){
  char b[20]; date_str(TIMEG,b); int cx=(w->x0+w->x1)/2;
  pctr(FS,cx,w->y0+23,b+11); b[10]=0; pctr(FSM,cx,w->y0+37,b); }

/* Puzzle: slide the numbered tiles into order */
static void puzzle_move(struct win*w,int c){ int z,k; for(z=0;z<16&&w->t[z];z++);
  k=(c==z-4||c==z+4||(c==z-1&&z%4)||(c==z+1&&c%4)); if(k){ w->t[z]=w->t[c]; w->t[c]=0; } }
static void draw_puzzle(struct win*w){ int k,ok=1;
  for(k=0;k<16;k++){ int x=w->x0+8+(k%4)*24, y=w->y0+24+(k/4)*24, v=w->t[k];
    if(!v){ rect(x,y,x+24,y+24,P_GRAY); continue; }
    frame(x,y,x+24,y+24); if(v!=k+1) ok=0;
    char t[4]; num_str(v,t); pctr(FS,x+12,y+6,t); }
  scpy(w->title,ok&&!w->t[15]?"Solved!":"Puzzle",16); }

/* Control Panel: the desktop pattern */
static void draw_ctrl(struct win*w){ int k;
  ptext(FS,w->x0+16,w->y0+24,"Desktop pattern",W,0);
  for(k=0;k<4;k++){ int x=w->x0+16+k*44, y=w->y0+42; rect(x,y,x+32,y+24,desk_pats[k]); frame(x,y,x+32,y+24);
    if(k==desk_pat){ frame(x-3,y-3,x+35,y+27); frame(x-2,y-2,x+34,y+26); } }
  ptext(FSM,w->x0+16,w->y0+74,"Click a pattern to use it.",W,0); }

static void draw_term_win(struct win*w){
  int k,cx=w->x1-8;
  tbx=w->x0/8+1; tty=w->y0+22; tdraw();
  rect(w->x1-16,w->y0+19,w->x1-15,w->y1,P_BLACK); rect(w->x1-15,w->y0+20,w->x1-1,w->y1-1,P_GRAY);
  rect(w->x1-15,w->y0+20,w->x1-1,w->y0+35,P_WHITE); rect(w->x1-16,w->y0+35,w->x1,w->y0+36,P_BLACK);
  rect(w->x1-15,w->y1-31,w->x1-1,w->y1-16,P_WHITE); rect(w->x1-16,w->y1-32,w->x1,w->y1-31,P_BLACK); rect(w->x1-16,w->y1-16,w->x1,w->y1-15,P_BLACK);
  for(k=0;k<5;k++){ rect(cx-k,w->y0+24+k,cx+k+1,w->y0+25+k,P_BLACK); rect(cx-k,w->y1-20-k,cx+k+1,w->y1-19-k,P_BLACK); }
  rect(w->x1-15,w->y1-15,w->x1-1,w->y1-1,P_WHITE); frame(w->x1-13,w->y1-13,w->x1-6,w->y1-6); rect(w->x1-10,w->y1-10,w->x1-3,w->y1-3,P_WHITE); frame(w->x1-10,w->y1-10,w->x1-3,w->y1-3); }

static void draw_content(int i){ struct win*w=&wins[i];
  switch(w->kind){ case WK_TERM: draw_term_win(w); break; case WK_FOLDER: draw_folder(w); break; case WK_TEXT: draw_text(w); break;
    case WK_CALC: draw_calc(w); break; case WK_CLOCK: draw_clockwin(w); break; case WK_PUZZLE: draw_puzzle(w); break; case WK_CTRL: draw_ctrl(w); break; } }
/* System 1 windows: the active one has a striped title bar and a close box */
static void draw_win(int i){
  struct win*w=&wins[i]; int act=(i==front()), y, n;
  rect(w->x0+1,w->y0+1,w->x1+2,w->y1+2,P_BLACK); rect(w->x0,w->y0,w->x1,w->y1,P_WHITE); frame(w->x0,w->y0,w->x1+1,w->y1+1);
  if(w->kind==WK_PUZZLE) draw_content(i);                     /* sets the title */
  if(act){ for(y=w->y0+4;y<w->y0+16;y+=2) rect(w->x0+2,y,w->x1-1,y+1,P_BLACK);
    rect(w->x0+8,w->y0+3,w->x0+21,w->y0+16,P_WHITE); frame(w->x0+9,w->y0+4,w->x0+20,w->y0+15); }
  { int tw=ptw(FS,w->title), tx=(w->x0+w->x1)/2-tw/2; if(tx<w->x0+30) tx=w->x0+30;   /* clear of the close box */
    if(tx+tw>w->x1-8) tw=w->x1-8-tx;
    rect(tx-6,w->y0+3,tx+tw+6,w->y0+17,P_WHITE); ptext(FS,tx,w->y0+4,w->title,tx+tw,0); }
  (void)n;
  rect(w->x0,w->y0+19,w->x1+1,w->y0+20,P_BLACK);
  draw_content(i); }
static void content_refresh(int i){ if(i<0||covered(i)) { if(i>=0) redraw_all(); return; }
  mhide(); struct win*w=&wins[i]; rect(w->x0+1,w->y0+20,w->x1,w->y1,P_WHITE); draw_content(i); }

/* desktop icons along the right edge */
#define DIX 464
static const short diy[3]={26,96,288};
static void draw_menubar(void);
static void draw_clock(void);
static void redraw_all(void);
static void desk_icons(void){ static const char*nm[3]={"Minux84","Terminal","Trash"};
  int k; for(k=0;k<3;k++){ const u32*ic=k==0?ic_disk:k==1?logo32:(trash_full()?ic_trashfull:ic_trash);
    blit32(DIX,diy[k],ic,dsel==k); icon_label(DIX,diy[k]+33,nm[k],dsel==k); } }
static int desk_hit(int x,int y){ int k; for(k=0;k<3;k++) if(x>=DIX-8&&x<DIX+40&&y>=diy[k]&&y<diy[k]+44) return k; return -1; }
/* redraw just the icons, unless a window lies over them */
static void desk_refresh(void){ int k; for(k=0;k<nwz;k++) if(wins[wz[k]].x1>=DIX-12){ redraw_all(); return; } mhide(); desk_icons(); }
static void redraw_all(void){
  int k; mhide(); tcur=0;
  rect(0,20,W,H,desk_pats[desk_pat]); desk_icons();
  for(k=0;k<nwz;k++) draw_win(wz[k]);
  tvis=term_win>=0&&!covered(term_win);
  if(term_win>=0){ tbx=wins[term_win].x0/8+1; tty=wins[term_win].y0+22; }
  draw_menubar(); draw_clock(); corners(); }

/* drag an outline with the mouse until the button is released */
static int track(int x0,int y0,int x1,int y1,int*dx,int*dy){
  int sx=MOUSEH,sy=MOUSEV,ox=0,oy=0,moved=0; mhide();
  #define XFRAME(a,b) do{ fill(x0+(a),y0+(b),x1+(a),y0+(b)+1,P_BLACK,1); fill(x0+(a),y1+(b)-1,x1+(a),y1+(b),P_BLACK,1); \
    fill(x0+(a),y0+(b)+1,x0+(a)+1,y1+(b)-1,P_BLACK,1); fill(x1+(a)-1,y0+(b)+1,x1+(a),y1+(b)-1,P_BLACK,1); }while(0)
  XFRAME(0,0);
  while(button_down()){ hw_poll(); int nx=MOUSEH-sx, ny=MOUSEV-sy;
    if(nx!=ox||ny!=oy){ XFRAME(ox,oy); ox=nx; oy=ny; XFRAME(ox,oy); if(ox>3||ox<-3||oy>3||oy<-3) moved=1; } }
  XFRAME(ox,oy);
  #undef XFRAME
  *dx=ox; *dy=oy; return moved; }

/* opening things */
static char injbuf[64]; static const char *inject;
static int find_win(int kind,int node){ int i; for(i=0;i<MAXW;i++) if(wins[i].kind==kind&&(node<0||wins[i].node==node)) return i; return -1; }
static void term_show(void){
  if(term_win<0) term_win=win_open(WK_TERM,24,32,415,261,"Terminal");
  else { win_unlink(term_win); wz[nwz++]=term_win; }
  redraw_all(); }
/* SDK apps draw at the Terminal's home position: put it back there first */
static void term_home(void){
  if(term_win<0) term_win=win_open(WK_TERM,24,32,415,261,"Terminal");
  struct win*w=&wins[term_win]; w->x0=24; w->y0=32; w->x1=24+415; w->y1=32+261;
  win_unlink(term_win); wz[nwz++]=term_win; redraw_all(); }
static void open_folder(int n){
  int i=find_win(WK_FOLDER,n); if(i>=0){ win_raise(i); return; }
  int it[NN], c=fold_items(n,it), rows=(c+2)/3; if(rows<1)rows=1; if(rows>4)rows=4;
  i=win_open(WK_FOLDER,48+nwz*16,40+nwz*14,304,34+rows*50,n==0?"Minux84":n==trashdir?"Trash":fs[n].name);
  if(i>=0) wins[i].node=n; redraw_all(); }
static void open_text(int n,const char*title){
  int i=find_win(WK_TEXT,n); if(i>=0){ win_raise(i); return; }
  i=win_open(WK_TEXT,72+nwz*12,60+nwz*12,272,150,title?title:fs[n].name); if(i>=0) wins[i].node=n; redraw_all(); }
static void open_item(int n){
  char p[64];
  if(isdir(n)){ open_folder(n); return; }
  if(fs[n].kind==K_APP){ scpy(injbuf,fs[n].name,64); inject=injbuf; term_show(); return; }
  if(endswith(fs[n].name,".bas")){ path_of(n,p); scpy(injbuf,"basic ",64); scpy(injbuf+6,p,58); inject=injbuf; term_show(); return; }
  open_text(n,0); }
static void open_da(int kind){
  int i=find_win(kind,-1); if(i>=0){ win_raise(i); return; }
  static const char*t[]={0,0,0,0,"Calculator","Alarm Clock","Puzzle","Control Panel"};
  /* size and home position of each desk accessory: x, y, width, height */
  static const short sz[][4]={{0},{0},{0},{0},{320,30,112,138},{40,250,120,50},{176,150,112,128},{24,30,208,92}};
  i=win_open(kind,sz[kind][0],sz[kind][1],sz[kind][2],sz[kind][3],t[kind]); if(i<0) return;
  if(kind==WK_PUZZLE){ int k,c; for(k=0;k<15;k++) wins[i].t[k]=k+1; wins[i].t[15]=0;
    for(k=0;k<300;k++){ c=rnd()%16; puzzle_move(&wins[i],c); } }
  redraw_all(); }
static int notepad_node(void){ int f=resolve("/home/user/notepad.txt"); if(f<0) f=fs_create("/home/user/notepad.txt"); return f; }

/* modal boxes */
#define save (APPAREA+0x2400)        /* up to 7K, after the BASIC program */
static int sx0,sy0,sbw,sh;
static void save_rect(int bx,int y,int bw,int h){ int r; sx0=bx;sy0=y;sbw=bw;sh=h; for(r=0;r<h;r++) memcpy(save+r*bw,scr+((y+r)<<6)+bx,bw); }
static void restore_rect(void){ int r; for(r=0;r<sh;r++) memcpy(scr+((sy0+r)<<6)+sx0,save+r*sbw,sbw); }
static void wait_click(void){
#ifndef HOST
  Event e; for(;;){ if(get_event(&e)&&(e.what==1||e.what==3))break; if(MOUSEH!=mx||MOUSEV!=my){mhide();mshow();} }
  while(button_down()); while(get_event(&e));
#endif
}
/* rounded rectangles: inset of each corner row */
static const u8 RR5[5]={5,3,2,1,1}, RR4[5]={4,2,1,1,0}, RR8[8]={8,6,4,3,2,2,1,1}, RR6[6]={6,4,2,2,1,1};
static void rrfill(int x0,int y0,int x1,int y1,const u8*p,const u8*o,int n){
  int y,h=y1-y0; for(y=0;y<h;y++){ int k=y<n?o[y]:h-1-y<n?o[h-1-y]:0; rect(x0+k,y0+y,x1-k,y0+y+1,p); } }
/* a push button; the default one (Return) has a thick ring */
static void button(int x0,int y,int x1,const char*s,int dflt){
  if(dflt){ rrfill(x0-4,y-4,x1+4,y+24,P_BLACK,RR8,8); rrfill(x0-1,y-1,x1+1,y+21,P_WHITE,RR6,6); }
  rrfill(x0,y,x1,y+20,P_BLACK,RR5,5); rrfill(x0+1,y+1,x1-1,y+19,P_WHITE,RR4,5);
  pctr(FS,(x0+x1)/2,y+4,s); }
/* a modal box (saves what it covers; restore_rect puts it back) */
static void box(int x0,int y0,int x1,int y1){
  save_rect(x0>>3,y0,((x1+7)>>3)-(x0>>3)+1,y1-y0+1);
  rect(x0,y0,x1,y1,P_WHITE); frame(x0,y0,x1,y1); frame(x0+3,y0+3,x1-3,y1-3); frame(x0+4,y0+4,x1-4,y1-4); }
static void about(void){
  mhide(); tcursor(0);
  int x0=128,y=92,x1=384; box(x0,y,x1,y+124);
  draw_logo32(x0/8+2,y+14,1);
  ptext(FS,x0+64,y+16,"Minux84",W,0); ptext(FSM,x0+64+ptw(FS,"Minux84 "),y+18,"version 0.4.0-alpha",W,0);
  ptext(FSM,x0+64,y+34,"A little Unix for the 1984 Macintosh:",W,0);
  ptext(FSM,x0+64,y+46,"128K of memory, a 400K disk.",W,0);
  ptext(FSM,x0+16,y+64,"Your files are kept on the disk; choose",W,0);
  ptext(FSM,x0+16,y+76,"Save in the File menu to keep changes.",W,0);
  button(x1-80,y+94,x1-20,"OK",1);
  mshow(); wait_click(); mhide(); restore_rect(); mshow();
}
/* OK (and Cancel); Return means OK. An alert: the "!" sign, two lines. */
static int ok_box(const char*l1,const char*l2,int cancel){
  mhide(); tcursor(0); int x0=112,y=112,x1=400,r=-1, okx=cancel?x1-168:x1-84; box(x0,y,x1,y+100);
  rrfill(x0+20,y+18,x0+48,y+46,P_BLACK,RR5,5); rrfill(x0+22,y+20,x0+46,y+44,P_WHITE,RR4,5);
  rect(x0+32,y+24,x0+36,y+36,P_BLACK); rect(x0+32,y+38,x0+36,y+41,P_BLACK);
  ptext(FS,x0+64,y+18,l1,x1-12,0); if(l2) ptext(FS,x0+64,y+34,l2,x1-12,0);
  button(okx,y+64,okx+64,"OK",1); if(cancel) button(x1-84,y+64,x1-20,"Cancel",0); mshow();
#ifdef HOST
  r=1;
#else
  Event e; while(r<0){ if(MOUSEH!=mx||MOUSEV!=my){mhide();mshow();}
    if(!get_event(&e)) continue;
    if(e.what==3) r=((e.message&0xFF)=='\r')||!cancel;
    else if(e.what==1&&e.v>=y+64&&e.v<y+84){ if(e.h>=okx&&e.h<okx+64) r=1; if(cancel&&e.h>=x1-84&&e.h<x1-20) r=0; } }
#endif
  mhide(); restore_rect(); mshow(); return r; }
static int alert(const char*l1,const char*l2){ return ok_box(l1,l2,1); }
/* ---- saving: the data area goes back to the floppy ---- */
static void wait_cursor(int on){ mhide(); cdata=on?wdata:adata; cmask=on?wmask:amask; mshow(); }
static int save_data(void){
  int r;
#ifdef HOST
  FILE*f=fopen(getenv("M84DISK")?getenv("M84DISK"):"build/minux84.dsk","r+b"); r=-36;
  if(f){ fseek(f,host_doff,0); r=fwrite(hostdata,1,sizeof hostdata,f)==sizeof hostdata?0:-36; fclose(f); }
#else
  wait_cursor(1); r=rom_disk(1,m84_dataoff,DATAAREA,DATASIZE); wait_cursor(0);
#endif
  if(!r) fs_dirty=0; return r; }
static const char *disk_err(int r){ return r==-44?"The disk is locked.":r==-65||r==-56?"There is no disk in the drive.":"The disk could not be written."; }
static int ok_box(const char*l1,const char*l2,int cancel);
/* gui: a box while saving and an alert on failure; else messages in the
   Terminal. Returns 1 if the files are on the disk. */
static int save_now(int gui){
  int r;
  if(!gui){ r=save_data(); if(r){ kputs("sync: "); kputs(disk_err(r)); kputs(" (error "); kputi(r); kputs(")\n"); }
    else kputs("sync: your files are saved on the disk\n"); return !r; }
  mhide(); tcursor(0); box(144,136,368,176); pctr(FS,256,150,"Saving your files on the disk...");
  r=save_data(); mhide(); restore_rect(); mshow();
  if(r) ok_box(disk_err(r),"Your files were not saved.",0);
  return !r; }
static void save_all(int gui){ save_now(gui); }
/* before Restart or Shut Down: 1 = go ahead */
static int save_before_leaving(void){
  if(!fs_dirty) return 1;
  if(save_now(1)) return 1;
  return ok_box("Your files are not saved.","Continue anyway?",1); }
static void shutdown(void){
  if(!save_before_leaving()) return;
  mhide(); rect(0,0,W,H,P_GRAY); corners();
  rect(112,136,400,200,P_WHITE); frame(112,136,400,200); frame(115,139,397,197); frame(116,140,396,196);
  pctr(FS,256,150,"Minux84 has shut down."); pctr(FS,256,170,"You may now switch off your computer.");
#ifdef HOST
  exit(0);
#endif
  for(;;);
}

/* menus: "(" = disabled, "-" = separator, "|K" = command-K shortcut */
#define NM 5
static const char *mt[NM]={"","File","Edit","View","Special"};
static short mtx[NM], mtw[NM];                 /* where each title is, its width */
static void menu_layout(void){ int m,x=38; mtx[0]=8; mtw[0]=16; for(m=1;m<NM;m++){ mtx[m]=x; mtw[m]=ptw(FS,mt[m]); x+=mtw[m]+20; } }
static const char *mi[NM][10]={
  {"About Minux84...","-","Calculator","Note Pad","Alarm Clock","Puzzle","Control Panel",0},
  {"Open|O","Close|W","Save|S","New Folder|N","-","Terminal|T","-","(Print...",0},
  {"(Undo|Z","-","(Cut|X","(Copy|C","(Paste|V","(Clear",0},
  {"by Icon","by Name","by Size",0},
  {"Clean Up","Empty Trash","-","Restart","Shut Down",0}};
static void draw_menubar(void){
  rect(0,0,W,19,P_WHITE); rect(0,19,W,20,P_BLACK); int r,m;
  for(r=0;r<16;r++){ scr[((2+r)<<6)+1]=logo16[r]>>8; scr[((2+r)<<6)+2]=logo16[r]&0xFF; }
  for(m=1;m<NM;m++) ptext(FS,mtx[m],4,mt[m],W,0);
}
static void draw_clock(void){ char b[20]; date_str(TIMEG,b); b[16]=0; rect(456,2,506,18,P_WHITE); ptext(FS,506-ptw(FS,b+11),4,b+11,W,0); }
static void new_folder(int i){
  char nm[16]; int k; for(k=1;k<20;k++){ scpy(nm,"Empty Folder",16); if(k>1){ nm[12]=' '; nm[13]='0'+k; nm[14]=0; } if(lookup(wins[i].node,nm)<0) break; }
  int f=fs_new(wins[i].node,nm,K_DIR); if(f<0){ sysbeep(); return; } wins[i].sel=f; redraw_all(); }
static void menu_action(int m,int it){
  const char*s=mi[m][it]; int f=front(); struct win*w=f>=0?&wins[f]:0;
  if(m==0){ if(it==0) about(); else if(it==2) open_da(WK_CALC); else if(it==3){ int n=notepad_node(); if(n>=0) open_text(n,"Note Pad"); }
    else if(it==4) open_da(WK_CLOCK); else if(it==5) open_da(WK_PUZZLE); else if(it==6) open_da(WK_CTRL); return; }
  if(m==1){ if(s[0]=='O'){ if(w&&w->kind==WK_FOLDER&&w->sel>=0) open_item(w->sel); else if(dsel==0) open_folder(0); else if(dsel==1) term_show(); else if(dsel==2) open_folder(trashdir); }
    else if(s[0]=='C'){ if(f>=0) win_close(f); }
    else if(s[0]=='N'){ if(w&&w->kind==WK_FOLDER&&w->node!=trashdir) new_folder(f); else sysbeep(); }
    else if(s[0]=='S') save_all(1);
    else if(s[0]=='T') term_show(); return; }
  if(m==3){ if(w&&w->kind==WK_FOLDER){ w->view=it; w->sel=-1; redraw_all(); } return; }
  if(m==4){ if(it==0) redraw_all();
    else if(it==1){ if(trash_full()&&alert("Empty the Trash?","Its items will be gone.")){ int k; for(k=1;k<NN;k++) if(fs[k].used&&fs[k].parent==trashdir) rm_rec(k); redraw_all(); } }
    else if(it==3) reboot(); else if(it==4) shutdown(); } }
static int item_ok(int m,int i){ const char*s=mi[m][i]; if(s[0]=='-'||s[0]=='(') return 0;
  int f=front(); if(m==3) return f>=0&&wins[f].kind==WK_FOLDER; if(m==1&&s[0]=='C') return f>=0;
  if(m==4&&i==1) return trash_full(); return 1; }
/* an item's text without its marks; *key = its command key or 0 */
static void item_text(const char*s,char*t,char*key){ int n=0; if(*s=='('||*s=='-') s++;
  while(s[n]&&s[n]!='|'&&n<23){ t[n]=s[n]; n++; } t[n]=0; *key=s[n]=='|'?s[n+1]:0; }
#define MIH 16                                   /* menu item height */
static void draw_item(int m,int i,int x0,int x1,int y){
  char t[24],k; item_text(mi[m][i],t,&k); ptext(FS,x0+14,y+2,t,W,0);
  if(k){ char c[3]={127,k,0}; ptext(FS,x1-32,y+2,c,W,0); }
  int f=front(); if(m==3&&f>=0&&wins[f].kind==WK_FOLDER&&wins[f].view==i){ char c[2]={(char)128,0}; ptext(FS,x0+2,y+2,c,W,0); }
  if(!item_ok(m,i)) dimr(x0+1,y,x1-1,y+MIH); }
static void title_inv(int m){ inv(mtx[m]-7,1,mtx[m]+mtw[m]+7,19); }
static void do_menu(int m){
  int n=0,i,wd=0,hk=0; while(n<9&&mi[m][n])n++;
  for(i=0;i<n;i++){ char t[24],k; item_text(mi[m][i],t,&k); int w=ptw(FS,t); if(w>wd)wd=w; if(k)hk=1; }
  int x0=mtx[m]-7, x1=x0+wd+(hk?62:30), y0=20, h=n*MIH;
  if(x1>W-4){ x0-=x1-(W-4); x1=W-4; }
  mhide(); tcursor(0);
  title_inv(m);
  save_rect(x0>>3,y0,((x1+1)>>3)-(x0>>3)+1,h+2);
  rect(x0,y0,x1,y0+h,P_WHITE); frame(x0,y0-1,x1,y0+h);
  rect(x1,y0+1,x1+1,y0+h+1,P_BLACK); rect(x0+1,y0+h,x1+1,y0+h+1,P_BLACK);   /* shadow */
  for(i=0;i<n;i++){ int y=y0+i*MIH; if(mi[m][i][0]=='-') rect(x0+1,y+7,x1-1,y+8,P_GRAY); else draw_item(m,i,x0,x1,y); }
  mshow();
  int sel=-1; Event e;
  for(;;){
    hw_poll(); int x=MOUSEH,y=MOUSEV, ns=-1;
    if(x>=x0&&x<x1&&y>=y0&&y<y0+h){ ns=(y-y0)/MIH; if(!item_ok(m,ns)) ns=-1; }
    if(ns!=sel||x!=mx||y!=my){ mhide();
      if(sel>=0) inv(x0+1,y0+sel*MIH,x1-1,y0+(sel+1)*MIH);
      sel=ns; if(sel>=0) inv(x0+1,y0+sel*MIH,x1-1,y0+(sel+1)*MIH); mshow(); }
    if(get_event(&e)&&e.what==2) break;
    if(!button_down()) break;
  }
  if(sel>=0){ int k; for(k=0;k<3;k++){ u32 t=TICKS+3; mhide(); inv(x0+1,y0+sel*MIH,x1-1,y0+(sel+1)*MIH); mshow(); while(TICKS<t) hw_poll(); } }  /* blink */
  mhide(); restore_rect(); title_inv(m); mshow();
  if(sel>=0) menu_action(m,sel);
}
static int shortcut(char k){ int m,i; if(k>='a'&&k<='z') k-=32;
  for(m=0;m<NM;m++) for(i=0;mi[m][i];i++){ const char*s=mi[m][i]; int n=slen(s); if(n>2&&s[n-2]=='|'&&s[n-1]==k&&item_ok(m,i)){ menu_action(m,i); return 1; } }
  return 0; }

/* mouse */
static u32 last_click; static int last_id=-1000;
static int dbl(int id){ int d=(id==last_id&&TICKS-last_click<40); last_id=d?-1000:id; last_click=TICKS; return d; }
static void drop_item(int n,int x,int y){
  int t=-1, k=desk_hit(x,y), i;
  if(k==2) t=trashdir; else if(k<0&&(i=win_at(x,y))>=0&&wins[i].kind==WK_FOLDER){
    int h=fold_hit(&wins[i],x,y); t=(h>=0&&isdir(h)&&h!=n)?h:wins[i].node; }
  if(t<0||t==fs[n].parent) return;
  for(i=t;i;i=fs[i].parent) if(i==n) return;               /* not into itself */
  if(fs[n].kind==K_APP||t==appsdir||n==appsdir){ sysbeep(); return; }
  if(lookup(t,fs[n].name)>=0){ sysbeep(); return; }
  fs[n].parent=t; touch(n); }
static void content_click(int i,int x,int y){
  struct win*w=&wins[i];
  if(w->kind==WK_FOLDER){ int n=fold_hit(w,x,y);
    if(n<0){ if(w->sel>=0){ w->sel=-1; content_refresh(i); } return; }
    if(dbl(n)){ open_item(n); return; }
    if(w->sel!=n){ w->sel=n; content_refresh(i); }
    if(!w->view){ int it[NN],c=fold_items(w->node,it),k,ix=0,iy=0,dx,dy; for(k=0;k<c&&it[k]!=n;k++); cell_xy(w,k,&ix,&iy);
      if(track(ix,iy,ix+32,iy+32,&dx,&dy)){ drop_item(n,ix+16+dx,iy+16+dy); redraw_all(); } }
    return; }
  if(w->kind==WK_CALC){ int c=(x-(w->x0+8))/24, r=(y-(w->y0+50))/20; if(x>=w->x0+8&&c<4&&y>=w->y0+50&&r<4){ calc_key(w,calc_keys[r*4+c]); content_refresh(i); } return; }
  if(w->kind==WK_PUZZLE){ int c=(x-(w->x0+8))/24, r=(y-(w->y0+24))/24; if(x>=w->x0+8&&c<4&&y>=w->y0+24&&r<4){ puzzle_move(w,r*4+c); redraw_all(); } return; }
  if(w->kind==WK_CTRL){ int k=(x-(w->x0+16))/44; if(x>=w->x0+16&&k<4&&y>=w->y0+42&&y<w->y0+66){ desk_pat=k; fsh->deskpat=k; fs_dirty=1; redraw_all(); } return; } }
static void click(int x,int y){
  if(y<20){ int m; for(m=NM-1;m>=0;m--) if(x>=mtx[m]-7){ if(x<mtx[m]+mtw[m]+7) do_menu(m); return; } return; }
  int i=win_at(x,y);
  if(i<0){ int k=desk_hit(x,y);
    if(k!=dsel){ dsel=k; desk_refresh(); }
    if(k>=0&&dbl(100+k)){ if(k==0) open_folder(0); else if(k==1) term_show(); else open_folder(trashdir); }
    return; }
  if(dsel>=0){ dsel=-1; desk_refresh(); }
  struct win*w=&wins[i];
  if(i!=front()){ win_raise(i); return; }                      /* the first click only activates */
  if(y<w->y0+20){
    if(x>=w->x0+8&&x<w->x0+22&&y>=w->y0+3&&y<w->y0+17){ win_close(i); return; }
    int dx,dy; if(track(w->x0,w->y0,w->x1+2,w->y1+2,&dx,&dy)||dx||dy){
      int nx=(w->x0+dx+4)&~7, ny=w->y0+dy, wd=w->x1-w->x0, ht=w->y1-w->y0;
      if(ny<21)ny=21; if(ny>H-24)ny=H-24; if(nx<-wd+32)nx=(-wd+32)&~7; if(nx>W-32)nx=W-32;
      w->x0=nx; w->y0=ny; w->x1=nx+wd; w->y1=ny+ht; redraw_all(); }
    return; }
  content_click(i,x,y); }

static u32 lastblink,lastclock;
static void idle(void){
  hw_poll();
  if(!mshown||MOUSEH!=mx||MOUSEV!=my){mhide();mshow();}
  if(TICKS-lastclock>=60){ int c; lastclock=TICKS; mhide(); draw_clock(); c=find_win(WK_CLOCK,-1); if(c>=0&&!covered(c)) content_refresh(c); mshow(); }
  if(TICKS-lastblink>=30){ lastblink=TICKS; if(front()==term_win){ mhide(); tcursor(!tcur); mshow(); } }
}
/* the event loop: runs the desktop until a line is typed into the Terminal */
static int readline(char*buf,int max){
  int n=0; Event e;
  for(;;){
    idle();
    if(inject){ const char*s=inject; inject=0; if(front()!=term_win) term_show(); mhide(); while(n){kputc('\b');n--;} scpy(buf,s,max); kputs(buf); kputc('\n'); return 1; }
    if(!next_event(&e)) continue;
    if(e.what==1){ if(app_running) sysbeep(); else click(e.h,e.v); continue; }
    if(e.what==3||e.what==5){ char ch=e.message&0xFF; int f=front();
      if(e.mods&0x100){ if(app_running||!shortcut(ch)) sysbeep(); continue; }
      if(f>=0&&f!=term_win){ struct win*w=&wins[f];
        if(w->kind==WK_TEXT){ text_key(w,ch); content_refresh(f); continue; }
        if(w->kind==WK_CALC){ calc_key(w,ch); content_refresh(f); continue; } }
      if(front()!=term_win) term_show();
      mhide();
      if(ch=='\r'||ch==3){ kputc('\n'); buf[n]=0; return 1; }
      if(ch==8||ch==127){ if(n){n--;kputc('\b');} }
      else if(ch>=32&&ch<127&&n<max-1){ buf[n++]=ch; kputc(ch); } }
  }
}

/* ---------------- boot ---------------- */
static void delay(int t){ u32 e=TICKS+t; while(TICKS<e) hw_poll(); }
static void splash(void){
  rect(0,0,W,H,P_GRAY); corners();
  rect(160,140,352,188,P_WHITE); frame(160,140,352,188); frame(163,143,349,185);
  pctr(FS,256,150,"Welcome to Minux84"); pctr(FSM,256,168,"version 0.4.0-alpha"); delay(60);
}
static char line[64];
int main(void){
  scr=SCRBASE;
#ifndef HOST
  rom_quiet(); setstep(0x4001);
  rect(0,0,W,H,P_GRAY); corners(); draw_logo32(28,138,2);
  setstep(0x4002); takeover();      /* from here on the ROM sleeps, interrupts off */
  { Event e; while(get_event(&e)); }
#else
  { static u8 store[512]; const char*p=getenv("M84DISK"); FILE*f=fopen(p?p:"build/minux84.dsk","rb"); u8 h[20];
    if(f){ fseek(f,0x2000,0); if(fread(h,1,20,f)){} host_doff=be32(h+8); host_aoff=be32(h+16);
      fseek(f,host_aoff,0); if(fread(store,1,sizeof store,f)){} fseek(f,host_doff,0); if(fread(hostdata,1,sizeof hostdata,f)){} fclose(f); appstore=store; } }
  atexit(host_shot); if(getenv("M84MOUSE")){ hmh=atoi(getenv("M84MOUSE")); hmv=hmh/2; }
#endif
  menu_layout();
  setstep(0x4003); splash(); setstep(0x4004); fs_mount(); apps_init(); desk_pat=fsh->deskpat&3;
  setstep(0x4005); term_win=win_open(WK_TERM,24,32,415,261,"Terminal"); redraw_all(); setstep(0x4006);
  kputs("Minux84 0.4.0-alpha  tty1\nWelcome! Type 'help' for a list of commands.\n\n");
  for(;;){ prompt(); readline(line,64); exec(line); }
}
