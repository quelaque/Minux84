/* Linux84 - tiny Unix-like GUI OS for the Macintosh 128K/512K/Plus (MC68000).
 * Runs bare-metal from a 400K floppy; uses only the Mac ROM event queue. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#include "font.h"

#define SCRBASE (*(u8**)0x824)
#define MOUSEV  (*(volatile short*)0x830)
#define MOUSEH  (*(volatile short*)0x832)
#define TICKS   (*(volatile u32*)0x16A)
#define TIMEG   (*(volatile u32*)0x20C)
#define MEMTOP  (*(volatile u32*)0x108)
#define W 512
#define H 342

/* ---------------- libc / libgcc replacements ---------------- */
void *memcpy(void *d, const void *s, unsigned long n){u8*a=d;const u8*b=s;while(n--)*a++=*b++;return d;}
void *memset(void *d, int c, unsigned long n){u8*a=d;while(n--)*a++=c;return d;}
static int slen(const char*s){int n=0;while(s[n])n++;return n;}
static int scmp(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return (u8)*a-(u8)*b;}
static void scpy(char*d,const char*s,int max){int i=0;while(s[i]&&i<max-1){d[i]=s[i];i++;}d[i]=0;}
u32 __mulsi3(u32 a,u32 b){u32 r=0;while(b){if(b&1)r+=a;a<<=1;b>>=1;}return r;}
u32 __udivsi3(u32 n,u32 d){u32 q=0,r=0;int i;for(i=31;i>=0;i--){r=(r<<1)|((n>>i)&1);if(r>=d){r-=d;q|=1UL<<i;}}return q;}
u32 __umodsi3(u32 n,u32 d){return n-__mulsi3(__udivsi3(n,d),d);}
long __divsi3(long a,long b){int neg=0;if(a<0){a=-a;neg^=1;}if(b<0){b=-b;neg^=1;}long q=__udivsi3(a,b);return neg?-q:q;}
long __modsi3(long a,long b){return a-__mulsi3(__divsi3(a,b),b);}

/* ---------------- Mac ROM traps ---------------- */
typedef struct { u16 what; u32 message; u32 when; short v,h; u16 mods; } __attribute__((packed)) Event;
static int get_event(Event *e){
  register long d0 asm("d0") = 0x2E;          /* mouseDown|mouseUp|keyDown|autoKey */
  register Event *a0 asm("a0") = e;
  asm volatile(".short 0xA031" : "+d"(d0), "+a"(a0) : : "d1","d2","a1","memory","cc");
  return (short)d0 == 0;
}

/* ---------------- graphics ---------------- */
static u8 *scr;
static const u8 P_WHITE[8]={0,0,0,0,0,0,0,0}, P_BLACK[8]={255,255,255,255,255,255,255,255},
                P_GRAY[8]={0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55},
                P_DESK[8]={0x88,0x22,0x88,0x22,0x88,0x22,0x88,0x22};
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
  rect(x0,y0,x1,y0+1,P_BLACK); rect(x0,y1-1,x1,y1,P_BLACK);
  rect(x0,y0,x0+1,y1,P_BLACK); rect(x1-1,y0,x1,y1,P_BLACK);
}
static void dchar(int bx,int y,char c,u8 xo){ /* bx = byte column */
  if(c<32||c>126)c='?'; const u8*g=font8[c-32]; int i;
  for(i=0;i<8;i++) if(y+i<H) scr[((y+i)<<6)+bx]=g[i]^xo;
}
static void dstr(int bx,int y,const char*s,u8 xo){while(*s&&bx<64)dchar(bx++,y,*s++,xo);}

/* mouse pointer (XOR) */
static const u16 arrow[11]={0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xF800,0xD800,0x8C00,0x0C00};
static int mshown, mx, my;
static void xor_arrow(int x,int y){
  int r; for(r=0;r<11;r++){ int yy=y+r; if(yy<0||yy>=H)continue;
    u32 v=((u32)arrow[r]<<8)>>(x&7); int b=x>>3; u8*row=scr+(yy<<6);
    if(b<64)row[b]^=v>>16; if(b+1<64)row[b+1]^=v>>8; if(b+2<64)row[b+2]^=v; }
}
static void mhide(void){ if(mshown){xor_arrow(mx,my);mshown=0;} }
static void mshow(void){ if(!mshown){mx=MOUSEH;my=MOUSEV;xor_arrow(mx,my);mshown=1;} }

/* ---------------- terminal ---------------- */
#define TX 4            /* byte column of text area  -> pixel 32 */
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
static int  outfile=-1, outappend;
static void fs_putc(char c);
static void kputc(char c){
  if(outfile>=0){ fs_putc(c); return; }
  tcursor(0);
  if(c=='\n'){tnewline();return;}
  if(c=='\b'){ if(tcol>0){tcol--; dchar(TX+tcol,TY+trow*LH,' ',0);} return; }
  dchar(TX+tcol,TY+trow*LH,c,0); if(++tcol>=TCOLS) tnewline();
}
static void kputs(const char*s){while(*s)kputc(*s++);}
static void kputn(u32 n){char b[12];int i=0;do{b[i++]='0'+__umodsi3(n,10);n=__udivsi3(n,10);}while(n);while(i)kputc(b[--i]);}
static void kput2(u32 n){kputc('0'+n/10);kputc('0'+n%10);}
static void kpad(const char*s,int w){kputs(s);w-=slen(s);while(w-->0)kputc(' ');}

/* ---------------- RAM filesystem ---------------- */
#define NN 40
#define FSZ 320
struct node { char name[14]; short parent; u8 used, dir; u16 size; char data[FSZ]; };
static struct node fs[NN];
static int cwd;
static int fs_new(int parent,const char*name,int dir){
  int i; for(i=1;i<NN;i++) if(!fs[i].used){ memset(&fs[i],0,sizeof fs[i]); fs[i].used=1; fs[i].dir=dir;
    fs[i].parent=parent; scpy(fs[i].name,name,sizeof fs[i].name); return i; }
  return -1;
}
static void fs_write(int f,const char*s){ fs[f].size=0; while(*s&&fs[f].size<FSZ) fs[f].data[fs[f].size++]=*s++; }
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
/* split path into parent dir + last name */
static int rparent(const char*p,char*name){
  int i=slen(p)-1; while(i>0&&p[i]=='/')i--; int e=i; while(i>=0&&p[i]!='/')i--;
  int n=0,j; for(j=i+1;j<=e&&n<13;j++)name[n++]=p[j]; name[n]=0;
  if(i<0) return cwd; if(i==0) return 0;
  char d[64]; scpy(d,p,i+1<64?i+1:64); return resolve(d);
}
static void path_of(int n,char*buf){
  if(n==0){scpy(buf,"/",2);return;}
  char tmp[64]; path_of(fs[n].parent,tmp); if(slen(tmp)>1) { int l=slen(tmp); tmp[l]='/'; tmp[l+1]=0; }
  int l=slen(tmp); scpy(tmp+l,fs[n].name,64-l); scpy(buf,tmp,64);
}
static void fs_init(void){
  memset(fs,0,sizeof fs); fs[0].used=1; fs[0].dir=1; fs[0].parent=0; scpy(fs[0].name,"/",2);
  int bin=fs_new(0,"bin",1), etc=fs_new(0,"etc",1), home=fs_new(0,"home",1);
  fs_new(0,"tmp",1); int dev=fs_new(0,"dev",1); fs_new(0,"proc",1);
  const char *cmds[]={"sh","ls","cat","echo","mkdir","rm","cp","mv","ps","uname",0}; int i;
  for(i=0;cmds[i];i++) fs_write(fs_new(bin,cmds[i],0),"\177ELF (builtin)\n");
  fs_new(dev,"null",0); fs_new(dev,"fd0",0);
  fs_write(fs_new(etc,"hostname",0),"linux84\n");
  fs_write(fs_new(etc,"os-release",0),"NAME=\"Linux84\"\nVERSION=\"1.0 (Macintosh)\"\nID=linux84\nARCH=m68000\n");
  fs_write(fs_new(etc,"motd",0),"Linux84'e hos geldiniz! 'help' yazin.\n");
  int u=fs_new(home,"user",1); cwd=u;
  fs_write(fs_new(u,"beni_oku.txt",0),"Linux84: 1984 Macintosh icin\nUnix benzeri, grafik arayuzlu\nkucuk isletim sistemi.\nDisket: 400K, RAM: 128K yeterli.\n");
}

/* ---------------- shell ---------------- */
static int ac; static char *av[10];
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
  int d=p?resolve(p):cwd; if(d<0){err("ls",p,"Boyle bir dosya ya da dizin yok");return;}
  if(!fs[d].dir){kputs(fs[d].name);kputc('\n');return;}
  int i,n=0; for(i=1;i<NN;i++) if(fs[i].used&&fs[i].parent==d&&i!=d){
    if(lng){ kputs(fs[i].dir?"drwxr-xr-x user ":"-rw-r--r-- user "); char b[8];int k=0;u32 v=fs[i].size;
      do{b[k++]='0'+v%10;v/=10;}while(v); while(k<5)b[k++]=' '; while(k)kputc(b[--k]); kputc(' ');
      kputs(fs[i].name); if(fs[i].dir)kputc('/'); kputc('\n'); }
    else { char t[16]; scpy(t,fs[i].name,14); if(fs[i].dir){int l=slen(t);t[l]='/';t[l+1]=0;} kpad(t,15); if(++n%3==0)kputc('\n'); }
  }
  if(!lng&&n%3)kputc('\n');
}
static void rm_rec(int n){int i;for(i=1;i<NN;i++)if(fs[i].used&&fs[i].parent==n&&i!=n)rm_rec(i);fs[n].used=0;}
static void neofetch(void){
  static const char *logo[]={"    .--.   ","   |o_o |  ","   |:_/ |  ","  //   \\ \\ "," (|     | )","/'\\_   _/`\\","\\___)=(___/"};
  const char *k[]={"user@linux84","------------","OS: Linux84 1.0","Host: Macintosh 128K/512K","CPU: Motorola 68000 8MHz","Ekran: 512x342 1-bit","Kabuk: ksh84"};
  int i; for(i=0;i<7;i++){kputs(logo[i]);kputc(' ');kputs(k[i]);kputc('\n');}
  kputs("            RAM: ");kputn(MEMTOP/1024);kputs("K\n");
}
static void reboot(void){ asm volatile("movea.l 0x400004,%%a0\n\tjmp (%%a0)":::"a0"); }
static void shutdown(void);
static void about(void);
static void help(void){
  kputs("Komutlar:\n ls [-l] cd pwd cat echo touch mkdir rmdir\n rm [-r] cp mv wc head clear uname [-a] whoami\n hostname date uptime free df ps neofetch\n history about reboot shutdown help\n Yonlendirme: komut > dosya, komut >> dosya\n");
}
static char hist[8][64]; static int nhist;
static void exec(char*line){
  /* history */
  if(*line){ if(nhist==8){int i;for(i=0;i<7;i++)scpy(hist[i],hist[i+1],64);nhist=7;} scpy(hist[nhist++],line,64); }
  ac=0; char*p=line; while(*p&&ac<10){ while(*p==' ')*p++=0; if(!*p)break; av[ac++]=p; while(*p&&*p!=' ')p++; }
  if(!ac) return;
  /* redirection */
  int i; for(i=0;i<ac;i++) if(!scmp(av[i],">")||!scmp(av[i],">>")){
    if(i+1>=ac){err("sh",0,"sozdizimi hatasi");return;}
    int app=av[i][1]=='>'; int f=resolve(av[i+1]);
    if(f<0){char nm[16];int d=rparent(av[i+1],nm); if(d<0||!fs[d].dir){err("sh",av[i+1],"dizin yok");return;} f=fs_new(d,nm,0);}
    if(f<0||fs[f].dir){err("sh",av[i+1],"yazilamiyor");return;}
    if(!app)fs[f].size=0; outfile=f; ac=i; break; }
  char *c=av[0]; char nm[16];
  if(!scmp(c,"help")) help();
  else if(!scmp(c,"ls")){ int l=ac>1&&!scmp(av[1],"-l"); do_ls(l,ac>1+l?av[1+l]:0); }
  else if(!scmp(c,"pwd")){char b[64];path_of(cwd,b);kputs(b);kputc('\n');}
  else if(!scmp(c,"cd")){ int d=resolve(ac>1?av[1]:"/home/user"); if(d<0||!fs[d].dir)err("cd",av[1],"Boyle bir dizin yok"); else cwd=d; }
  else if(!scmp(c,"echo")){ for(i=1;i<ac;i++){kputs(av[i]);if(i<ac-1)kputc(' ');} kputc('\n'); }
  else if(!scmp(c,"cat")||!scmp(c,"head")){ if(ac<2)err(c,0,"dosya gerekli");
    for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0){err(c,av[i],"Boyle bir dosya yok");continue;} if(fs[f].dir){err(c,av[i],"Bir dizin");continue;}
      int j,ln=0; for(j=0;j<fs[f].size;j++){ kputc(fs[f].data[j]); if(fs[f].data[j]=='\n'&&++ln>=10&&c[0]=='h')break; } } }
  else if(!scmp(c,"wc")){ for(i=1;i<ac;i++){int f=resolve(av[i]); if(f<0||fs[f].dir){err("wc",av[i],"dosya yok");continue;}
      int j,l=0,w=0,inw=0; for(j=0;j<fs[f].size;j++){char ch=fs[f].data[j]; if(ch=='\n')l++; if(ch==' '||ch=='\n'){inw=0;}else if(!inw){inw=1;w++;}}
      kputn(l);kputc(' ');kputn(w);kputc(' ');kputn(fs[f].size);kputc(' ');kputs(av[i]);kputc('\n'); } }
  else if(!scmp(c,"touch")||!scmp(c,"mkdir")){ int dir=c[0]=='m'; if(ac<2)err(c,0,"isim gerekli");
    for(i=1;i<ac;i++){ if(resolve(av[i])>=0){ if(dir)err(c,av[i],"Dosya zaten var"); continue; }
      int d=rparent(av[i],nm); if(d<0||!fs[d].dir||!nm[0]){err(c,av[i],"Boyle bir dizin yok");continue;}
      if(fs_new(d,nm,dir)<0)err(c,av[i],"Aygitta yer kalmadi"); } }
  else if(!scmp(c,"rm")||!scmp(c,"rmdir")){ int r=ac>1&&!scmp(av[1],"-r");
    for(i=1+r;i<ac;i++){ int f=resolve(av[i]); if(f<=0){err(c,av[i],"Boyle bir dosya yok");continue;}
      if(fs[f].dir&&c[1]=='m'&&!c[2]&&!r){err(c,av[i],"Bir dizin (rm -r kullanin)");continue;}
      if(f==cwd||(cwd!=0&&fs[cwd].parent==f)) cwd=fs[f].parent; rm_rec(f);} }
  else if(!scmp(c,"cp")||!scmp(c,"mv")){ if(ac<3){err(c,0,"kaynak ve hedef gerekli");return;}
    int s=resolve(av[1]); if(s<=0){err(c,av[1],"Boyle bir dosya yok");return;}
    int t=resolve(av[2]); int d; if(t>=0&&fs[t].dir){d=t;scpy(nm,fs[s].name,14);} else {d=rparent(av[2],nm); if(t>=0)fs[t].used=0;}
    if(d<0||!fs[d].dir){err(c,av[2],"Boyle bir dizin yok");return;}
    if(c[0]=='m'){fs[s].parent=d;scpy(fs[s].name,nm,14);}
    else { if(fs[s].dir){err("cp",av[1],"dizin kopyalanamaz");return;} int n2=fs_new(d,nm,0); if(n2<0){err("cp",0,"yer yok");return;}
      memcpy(fs[n2].data,fs[s].data,fs[s].size); fs[n2].size=fs[s].size; } }
  else if(!scmp(c,"clear")) { if(outfile<0) tclear(); }
  else if(!scmp(c,"uname")){ if(ac>1&&!scmp(av[1],"-a")) kputs("Linux84 linux84 1.0-m68k #1 Tue Jan 24 1984 m68000 Macintosh\n"); else kputs("Linux84\n"); }
  else if(!scmp(c,"whoami")) kputs("user\n");
  else if(!scmp(c,"hostname")) kputs("linux84\n");
  else if(!scmp(c,"date")) date_print();
  else if(!scmp(c,"uptime")){ u32 s=TICKS/60; kputs("up ");kputn(s/60);kputs(" dk ");kputn(s%60);kputs(" sn, 1 kullanici\n"); }
  else if(!scmp(c,"free")){ u32 tot=MEMTOP/1024, used=(u32)(sizeof fs)/1024+24;
    kputs("        toplam   kullanilan  bos\nMem:    ");kputn(tot);kputs("K    ");kputn(used);kputs("K        ");kputn(tot-used);kputs("K\n"); }
  else if(!scmp(c,"df")){ int n=0; for(i=0;i<NN;i++)n+=fs[i].used;
    kputs("Dosya sistemi  Inode  Kullanilan  Bagli\nramfs          ");kputn(NN);kputs("     ");kputn(n);kputs("          /\n/dev/fd0       400K   ro         /boot\n"); }
  else if(!scmp(c,"ps")) kputs("  PID TTY      CMD\n    1 ?        init\n    2 ?        desktop84\n    3 tty1     ksh84\n    4 tty1     ps\n");
  else if(!scmp(c,"neofetch")) neofetch();
  else if(!scmp(c,"history")){ for(i=0;i<nhist;i++){kputs("  ");kputn(i+1);kputs("  ");kputs(hist[i]);kputc('\n');} }
  else if(!scmp(c,"about")) about();
  else if(!scmp(c,"reboot")) reboot();
  else if(!scmp(c,"shutdown")||!scmp(c,"poweroff")||!scmp(c,"halt")) shutdown();
  else { kputs(c); kputs(": komut bulunamadi\n"); }
  outfile=-1;
}
static char line[64]; static int llen;
static void prompt(void){ char b[64]; path_of(cwd,b); kputs("user@linux84:"); kputs(b); kputs("$ "); }

/* ---------------- desktop / window manager ---------------- */
static void draw_menubar(void){
  rect(0,0,W,19,P_WHITE); rect(0,19,W,20,P_BLACK);
  /* round-ish screen corners */
  dstr(1,6,"@",0); dstr(4,6,"Dosya",0); dstr(11,6,"Terminal",0); dstr(21,6,"Yardim",0);
}
static void draw_clock(void){ u32 s=TIMEG%86400; char b[6]; b[0]='0'+s/36000; b[1]='0'+(s/3600)%10; b[2]=':'; b[3]='0'+(s/600)%6; b[4]='0'+(s/60)%10; b[5]=0; dstr(58,6,b,0); }
static void draw_icon(int x,int y,const char*label,int trash){
  rect(x,y,x+32,y+26,P_WHITE); frame(x,y,x+32,y+26);
  if(trash){ rect(x+4,y+4,x+28,y+6,P_BLACK); int i; for(i=x+8;i<x+26;i+=6) rect(i,y+8,i+1,y+23,P_BLACK); }
  else { rect(x+4,y+4,x+28,y+14,P_GRAY); frame(x+4,y+4,x+28,y+14); rect(x+20,y+18,x+28,y+20,P_BLACK); }
  int bx=(x+16)/8-slen(label)/2; rect(bx*8-2,y+29,(bx+slen(label))*8+2,y+39,P_WHITE); dstr(bx,y+30,label,0);
}
static void draw_window(void){
  int x0=TX*8-8, y0=32, x1=TX*8+TCOLS*8+8, y1=TY+TROWS*LH+6;
  rect(x0+2,y0+2,x1+2,y1+2,P_BLACK);              /* drop shadow */
  rect(x0,y0,x1,y1,P_WHITE); frame(x0,y0,x1,y1);
  int y; for(y=y0+4;y<y0+16;y+=2) rect(x0+2,y,x1-2,y+1,P_BLACK);   /* title stripes */
  rect(x0+8,y0+3,x0+20,y0+15,P_WHITE); frame(x0+9,y0+4,x0+19,y0+14); /* close box */
  const char*t=" Terminal - ksh84 "; int bx=(x0+x1)/16-slen(t)/2; dstr(bx,y0+5,t,0);
  rect(x0,y0+19,x1,y0+20,P_BLACK);
}
static void draw_desktop(void){
  scr=SCRBASE; rect(0,0,W,H,P_DESK); draw_menubar(); draw_clock();
  draw_icon(456,30,"Linux84",0); draw_icon(456,290,"Cop",1); draw_window(); tclear();
}

/* save/restore under popups */
static u8 save[3200]; static int sx0,sy0,sbw,sh;
static void save_rect(int bx,int y,int bw,int h){ int r; sx0=bx;sy0=y;sbw=bw;sh=h; for(r=0;r<h;r++) memcpy(save+r*bw,scr+((y+r)<<6)+bx,bw); }
static void restore_rect(void){ int r; for(r=0;r<sh;r++) memcpy(scr+((sy0+r)<<6)+sx0,save+r*sbw,sbw); }

static int button_down(void){ return !(*(volatile u8*)0x172 & 0x80); }  /* MBState */
static void wait_click(void){
  Event e; for(;;){ if(get_event(&e)&&(e.what==1||e.what==3))break; if(MOUSEH!=mx||MOUSEV!=my){mhide();mshow();} }
  while(button_down()); while(get_event(&e));
}
static void about(void){
  mhide(); tcursor(0);
  int bx=16,y=100,bw=32,h=110; save_rect(bx-1,y-1,bw+2,h+4);
  rect(bx*8,y,(bx+bw)*8,y+h,P_WHITE); frame(bx*8,y,(bx+bw)*8,y+h); frame(bx*8+3,y+3,(bx+bw)*8-3,y+h-3);
  rect(bx*8+2,y+h,(bx+bw)*8+2,y+h+2,P_BLACK);
  dstr(bx+11,y+12,"Linux84 1.0",0);
  dstr(bx+2,y+30,"1984 Macintosh icin modern,",0);
  dstr(bx+2,y+42,"Unix benzeri grafik isletim",0);
  dstr(bx+2,y+54,"sistemi. 68000 / 128K RAM.",0);
  dstr(bx+2,y+66,"400K disketten acilir.",0);
  inv((bx+12)*8,y+86,(bx+20)*8,y+100); dstr(bx+14,y+89,"Tamam",0xFF);
  mshow(); wait_click(); mhide(); restore_rect(); mshow();
}
static void shutdown(void){
  mhide(); rect(0,0,W,H,P_BLACK);
  const char*a="Sistem durduruldu."; const char*b="Artik Macintosh'unuzu kapatabilirsiniz.";
  rect(96,140,416,200,P_WHITE); frame(98,142,414,198);
  dstr(32-slen(a)/2,156,a,0); dstr(32-slen(b)/2,176,b,0);
  for(;;);
}

/* menus */
static const char *mt[4]={"@","Dosya","Terminal","Yardim"};
static const u8 mbx[4]={1,4,11,21};
static const char *mi[4][4]={{"Linux84 Hakkinda",0},{"Ekrani Temizle","Yeniden Baslat","Kapat",0},
                             {"neofetch","ls -l","uname -a","date"},{"Komutlar (help)",0}};
static void run_cmd(const char*s){ char b[64]; scpy(b,s,64); kputs(b); kputc('\n'); llen=0; exec(b); prompt(); }
static void menu_action(int m,int i){
  if(m==0) about();
  else if(m==1){ if(i==0){tclear();prompt();llen=0;} else if(i==1) reboot(); else if(i==2) shutdown(); }
  else if(m==2) run_cmd(mi[2][i]);
  else run_cmd("help");
}
static void do_menu(int m){
  int n=0; while(n<4&&mi[m][n])n++;
  int bx=mbx[m], bw=20, h=n*14+4, y0=20;
  mhide(); tcursor(0);
  inv(bx*8-4,1,(bx+slen(mt[m]))*8+4,19);
  save_rect(bx-1,y0,bw+2,h+3);
  rect((bx-1)*8,y0,(bx+bw-1)*8,y0+h,P_WHITE); frame((bx-1)*8,y0-1,(bx+bw-1)*8,y0+h);
  rect((bx-1)*8+2,y0+h,(bx+bw-1)*8+2,y0+h+2,P_BLACK);
  int i; for(i=0;i<n;i++) dstr(bx,y0+5+i*14,mi[m][i],0);
  mshow();
  int sel=-1; Event e;
  for(;;){
    int x=MOUSEH,y=MOUSEV, ns=-1;
    if(x>=(bx-1)*8&&x<(bx+bw-1)*8&&y>=y0+2&&y<y0+2+n*14) ns=(y-y0-2)/14;
    if(ns!=sel||x!=mx||y!=my){ mhide();
      if(sel>=0) inv((bx-1)*8+1,y0+2+sel*14,(bx+bw-1)*8-1,y0+16+sel*14);
      sel=ns; if(sel>=0) inv((bx-1)*8+1,y0+2+sel*14,(bx+bw-1)*8-1,y0+16+sel*14); mshow(); }
    if(get_event(&e)&&e.what==2) break;
    if(!button_down()) break;
  }
  mhide(); restore_rect(); inv(bx*8-4,1,(bx+slen(mt[m]))*8+4,19); mshow();
  if(sel>=0) menu_action(m,sel);
}
static void click(int x,int y){
  if(y<20){ int m; for(m=3;m>=0;m--) if(x>=mbx[m]*8-4){ do_menu(m); return; } return; }
  if(x>=456&&x<488&&y>=30&&y<70){ run_cmd("ls /"); return; }
  if(x>=456&&x<488&&y>=290&&y<330){ run_cmd("ls /tmp"); return; }
}

/* ---------------- boot ---------------- */
static void delay(int t){ u32 e=TICKS+t; while(TICKS<e); }
static void bootlog(void){
  scr=SCRBASE; rect(0,0,W,H,P_BLACK);
  static const char *msg[]={
    "Linux84 version 1.0-m68k (gcc) #1 1984",
    "CPU: Motorola MC68000 @ 7.83 MHz",
    "Machine: Apple Macintosh (ROM ok)",
    "Memory: RAM detected",
    "Console: 512x342 1bpp framebuffer, 64x38",
    "sony: 400K floppy drive fd0",
    "VFS: Mounted root (ramfs) on /",
    "via6522: keyboard + mouse online",
    "Freeing init memory... done",
    "Starting init: desktop84 + ksh84",
    0};
  int i; for(i=0;msg[i];i++){ dstr(1,8+i*10,"[  OK  ]",0xFF); dstr(10,8+i*10,msg[i],0xFF);
    if(i==3){ char b[8]; u32 k=MEMTOP/1024; int n=0; do{b[n++]='0'+k%10;k/=10;}while(k); int j; for(j=0;j<n;j++) dchar(32+j,8+i*10,b[n-1-j],0xFF); dstr(32+n,8+i*10,"K",0xFF); }
    delay(10); }
  delay(40);
}

int main(void){
  Event e;
  scr=SCRBASE; mshown=0;
  while(get_event(&e));
  bootlog(); fs_init(); draw_desktop();
  kputs("Linux84 1.0 - tty1\n"); kputs("Linux84'e hos geldiniz! 'help' yazin.\n\n"); prompt();
  mshow();
  u32 lastblink=0, lastclock=0;
  for(;;){
    if(MOUSEH!=mx||MOUSEV!=my){ mhide(); mshow(); }
    if(TICKS-lastclock>=60){ lastclock=TICKS; mhide(); draw_clock(); mshow(); }
    if(TICKS-lastblink>=30){ lastblink=TICKS; mhide(); tcursor(!tcur); mshow(); }
    if(!get_event(&e)) continue;
    if(e.what==1){ click(e.h,e.v); continue; }
    if(e.what==3||e.what==5){
      char ch=e.message&0xFF; mhide();
      if(ch=='\r'||ch=='\n'){ kputc('\n'); line[llen]=0; exec(line); llen=0; prompt(); }
      else if(ch==8||ch==127){ if(llen>0){llen--;kputc('\b');} }
      else if(ch>=32&&ch<127&&llen<62){ line[llen++]=ch; kputc(ch); }
      mshow();
    }
  }
}
