#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
typedef struct {volatile LONG lock;uint32_t state,model,base;uint64_t plate,reserved;} CacheEntry;
__declspec(align(32)) CacheEntry g_cache[65536];
unsigned char g_events[8192*32];
volatile LONG g_count; volatile LONG g_epoch=1;
void *g_original,*g_continue;
extern void run_learn(void*,void*,uint64_t);
extern void *run_fallback(void*,void*,void*);
extern void old_leaf(void),learn_return(void);
static void init(unsigned char *src,unsigned char*out,unsigned rid,unsigned source,unsigned model,unsigned base){
 memset(src,0,256);memset(out,0,112);memcpy(src+0xf8,&source,2);memcpy(out+0x14,&rid,2);memcpy(out+0x18,&base,4);memcpy(out+0x1c,&model,4);
}
static void learn(unsigned rid,unsigned source,unsigned model,unsigned base,const char*p){
 unsigned char src[256],out[112];uint64_t q;
 init(src,out,rid,source,model,base);memcpy(&q,p,8);run_learn(src,out,q);
 if(memcmp(out+0x60,p,8)){puts("learn changed original output");ExitProcess(3);}
}
static int check(const char*name,unsigned rid,unsigned source,unsigned model,unsigned base,const char*expected){
 unsigned char src[256],out[112];init(src,out,rid,source,model,base);
 void *ret=run_fallback(out+0x60,src,out);int ok=ret==out+0x60&&!memcmp(out+0x60,expected,8);
 printf("%s: %s\n",name,ok?"PASS":"FAIL");return ok;
}
int main(void){
 g_original=old_leaf;g_continue=learn_return;
 const unsigned model=0x12345678,base=0x00011111;
 int ok=1;
 ok&=check("unseen vehicle left unchanged",1,1,model,base,"BOB  RU");
 learn(1,1,model,base,"ABC  123");
 ok&=check("learned plate restored",1,1,model,base,"ABC  123");
 learn(2,2,model,base,"NEW  CAR");
 ok&=check("same model different vehicle",2,2,model,base,"NEW  CAR");
 ok&=check("first vehicle unchanged",1,1,model,base,"ABC  123");
 learn(1,1,model,base,"LOI   RY");
 ok&=check("legitimate custom plate update",1,1,model,base,"LOI   RY");
 learn(1,1,model,base,"BOB  RU");
 ok&=check("placeholder not learned",1,1,model,base,"LOI   RY");
 ok&=check("different source/output",1,2,model,base,"BOB  RU");
 ok&=check("different model",1,1,model+1,base,"BOB  RU");
 ok&=check("unobserved base spec change",1,1,model,base+1,"BOB  RU");
 learn(1,1,model,base+1,"LOI   RY");
 ok&=check("valid new base spec learned",1,1,model,base+1,"LOI   RY");
 learn(1,1,model+1,base,"NEW  CAR");
 ok&=check("record conflict disabled",1,1,model+1,base,"BOB  RU");
 ok&=check("old model also disabled",1,1,model,base+1,"BOB  RU");
 learn(3,3,model,base,"        ");
 ok&=check("empty plate ignored",3,3,model,base,"BOB  RU");
 learn(10,10,model,base,"OLD  123"); InterlockedIncrement(&g_epoch);ok&=check("previous generation rejected",10,10,model,base,"BOB  RU");learn(10,10,model,base,"NEW  456");ok&=check("new generation relearned",10,10,model,base,"NEW  456");return ok?0:1;
}
