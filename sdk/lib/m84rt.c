/* m84rt.c - tiny runtime for freestanding 68000 code (kernel and apps):
 * memcpy/memset and the 32-bit multiply/divide helpers GCC calls on 68000. */
void *memcpy(void *d, const void *s, unsigned long n){unsigned char*a=d;const unsigned char*b=s;while(n--)*a++=*b++;return d;}
void *memset(void *d, int c, unsigned long n){unsigned char*a=d;while(n--)*a++=c;return d;}
unsigned int __mulsi3(unsigned int a,unsigned int b){unsigned int r=0;while(b){if(b&1)r+=a;a<<=1;b>>=1;}return r;}
unsigned int __udivsi3(unsigned int n,unsigned int d){unsigned int q=0,r=0;int i;if(!d)return 0;
  for(i=31;i>=0;i--){r=(r<<1)|((n>>i)&1);if(r>=d){r-=d;q|=1U<<i;}}return q;}
unsigned int __umodsi3(unsigned int n,unsigned int d){return n-__mulsi3(__udivsi3(n,d),d);}
int __divsi3(int a,int b){int neg=0;if(a<0){a=-a;neg^=1;}if(b<0){b=-b;neg^=1;}int q=(int)__udivsi3(a,b);return neg?-q:q;}
int __modsi3(int a,int b){return a-(int)__mulsi3(__divsi3(a,b),b);}
void *memmove(void *d, const void *s, unsigned long n){unsigned char*a=d;const unsigned char*b=s;
  if(a<b){while(n--)*a++=*b++;} else {a+=n;b+=n;while(n--)*--a=*--b;} return d;}
