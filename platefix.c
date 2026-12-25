#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <share.h>

typedef struct { volatile LONG lock; uint32_t state, model, base; uint64_t plate, reserved; } CacheEntry;
typedef struct { volatile LONG ready; uint32_t action, record, model, base, reserved; uint64_t plate; } Event;
_Static_assert(sizeof(CacheEntry)==32,"entry layout");
_Static_assert(sizeof(Event)==32,"event layout");
__declspec(align(32)) CacheEntry g_cache[65536];
Event g_events[8192];
volatile LONG g_count; volatile LONG g_epoch=1; volatile LONG g_last_slot=-1; volatile LONG g_read_count=0;
void *g_original, *g_continue;
extern void learn_entry(void);
extern void fallback_entry(void);
static HMODULE self;
typedef HANDLE (WINAPI *OpenFileWFn)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
static OpenFileWFn orig_open;
static int is_sep(wchar_t c){return c==L'\\'||c==L'/';}
static int digit(wchar_t c){return c>=L'0'&&c<=L'9';}
static int hex_digit(wchar_t c){return digit(c)||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F');}
static wchar_t lower_ascii(wchar_t c){return c>=L'A'&&c<=L'Z'?c+32:c;}
/* Only a gameplay save blob: .../SARC####~hex/v####/0. Never inspect file data. */
static int game_save_slot(const wchar_t *p){
 if(!p)return -1; size_t len=wcsnlen(p,32768); if(len>=32768)return -1;
 for(size_t i=0;i+16<len;i++){
  if(i&&!is_sep(p[i-1]))continue;
  if(lower_ascii(p[i])!=L's'||lower_ascii(p[i+1])!=L'a'||lower_ascii(p[i+2])!=L'r'||lower_ascii(p[i+3])!=L'c')continue;
  size_t j=i+4;int slot=0,ok=1;
  for(int k=0;k<4;k++){if(!digit(p[j])){ok=0;break;}slot=slot*10+p[j++]-L'0';}
  if(!ok||p[j++]!=L'~')continue;
  size_t h=j;while(j<len&&hex_digit(p[j]))j++;
  if(j==h||j>=len||!is_sep(p[j++])||j>=len||lower_ascii(p[j++])!=L'v')continue;
  size_t v=j;while(j<len&&digit(p[j]))j++;
  if(j==v||j>=len||!is_sep(p[j++]))continue;
  if(j+1==len&&p[j]==L'0')return slot;
 }return -1;
}
static HANDLE WINAPI watch_open(LPCWSTR name,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES sa,DWORD disposition,DWORD flags,HANDLE tmpl){
 HANDLE h=orig_open(name,access,share,sa,disposition,flags,tmpl);
 DWORD last=GetLastError();
 if(h!=INVALID_HANDLE_VALUE&&h&&disposition==OPEN_EXISTING&&(access&(GENERIC_READ|FILE_READ_DATA))&&!(access&(GENERIC_WRITE|FILE_WRITE_DATA|FILE_APPEND_DATA))){
  int slot=game_save_slot(name);
  if(slot>=0){InterlockedExchange(&g_last_slot,slot);InterlockedIncrement(&g_epoch);InterlockedIncrement(&g_read_count);}
 }
 SetLastError(last);return h;
}
static int install_save_watch(FILE*f){
 unsigned char*b=(unsigned char*)GetModuleHandleW(NULL);
 if(!b)return 0;
 IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER*)b;if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0)return 0;
 IMAGE_NT_HEADERS64* nt=(IMAGE_NT_HEADERS64*)(b+dos->e_lfanew);if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return 0;
 DWORD size=nt->OptionalHeader.SizeOfImage; IMAGE_DATA_DIRECTORY d=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
 if(!d.VirtualAddress||d.VirtualAddress>=size||d.Size>size-d.VirtualAddress)return 0;
 IMAGE_IMPORT_DESCRIPTOR* imp=(IMAGE_IMPORT_DESCRIPTOR*)(b+d.VirtualAddress);
 size_t max=d.Size/sizeof(*imp);
 for(size_t i=0;i<max&&imp[i].Name;i++){
  DWORD names=imp[i].OriginalFirstThunk,values=imp[i].FirstThunk;
  if(!names||!values||names>=size||values>=size)continue;
  IMAGE_THUNK_DATA64 *lots=(IMAGE_THUNK_DATA64*)(b+names),*iat=(IMAGE_THUNK_DATA64*)(b+values);
  size_t count=(size-names)/sizeof(*lots);size_t c2=(size-values)/sizeof(*iat);if(c2<count)count=c2;
  for(size_t k=0;k<count&&lots[k].u1.AddressOfData;k++){
   ULONGLONG a=lots[k].u1.AddressOfData;if(IMAGE_SNAP_BY_ORDINAL64(a)||a>=size-2-12)continue;
   IMAGE_IMPORT_BY_NAME* n=(IMAGE_IMPORT_BY_NAME*)(b+(size_t)a);
   if(memcmp(n->Name,"CreateFileW",12))continue;
   void **slot=(void**)&iat[k].u1.Function;void *original=*slot;if(!original)return 0;
   orig_open=(OpenFileWFn)original;DWORD prev;
   if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&prev))return 0;
   void *prior=InterlockedCompareExchangePointer((PVOID volatile*)slot,(void*)&watch_open,original);
   DWORD unused;VirtualProtect(slot,sizeof(void*),prev,&unused);
   if(prior!=original)return 0;
   fputs("SAVE WATCH READY: read-only gameplay-save blob opens invalidate previous cache generation.\n",f);fflush(f);return 1;
  }
 }return 0;
}
static const unsigned char fallback_signature[8]={0xe8,0x0b,0x87,0xcd,0x03,0xf6,0xc3,0x04};
static const unsigned char learn_signature[8]={0x8b,0x00,0x48,0x89,0x47,0x60,0xe9,0x52};
static const unsigned char leaf_signature[]={0x48,0x89,0xc8,0x48,0xba,0x42,0x4f,0x42,0x20,0x20,0x52,0x55,0x00,0x48,0x89,0x10,0xc3};
static const unsigned char getter_signature[]={0xe8,0x89,0x14,0x62,0xff,0x48,0x8b,0x00,0x48,0x89,0x47,0x60,0xe9,0x52,0xfd,0xff,0xff};

static int matches(const unsigned char* p,const unsigned char* expected,size_t n){
 MEMORY_BASIC_INFORMATION m;
 if(!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return 0;
 if((uintptr_t)p+n>(uintptr_t)m.BaseAddress+m.RegionSize)return 0;
 return !memcmp(p,expected,n);
}
static unsigned char* locate_game(void){
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,GetCurrentProcessId());
 if(snap==INVALID_HANDLE_VALUE)return NULL;
 MODULEENTRY32W m={0};m.dwSize=sizeof(m);
 unsigned char *found=NULL;
 if(Module32FirstW(snap,&m))do{
  unsigned char *b=m.modBaseAddr;
  if(m.modBaseSize<0x594b1e1)continue;
  if(matches(b+0x1c72ac0,fallback_signature,8)&&matches(b+0x1c72d68,learn_signature,8)&&matches(b+0x1c72d62,getter_signature,sizeof(getter_signature))&&matches(b+0x594b1d0,leaf_signature,sizeof(leaf_signature))){
   if(found){found=NULL;break;}found=b;
  }
 }while(Module32NextW(snap,&m));
 CloseHandle(snap);return found;
}
static unsigned char* near_relay(const unsigned char *site,void *entry){
 SYSTEM_INFO si;GetSystemInfo(&si);uintptr_t gran=si.dwAllocationGranularity,base=(uintptr_t)site&~(gran-1);
 for(uintptr_t d=0x100000;d<0x70000000;d+=0x100000)for(int side=0;side<2;side++){
   uintptr_t addr=side?base-d:base+d;if(addr<0x10000)continue;
   unsigned char *p=VirtualAlloc((void*)addr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
   if(!p)continue;
   intptr_t rel=p-(site+5);
   if(rel<INT32_MIN||rel>INT32_MAX){VirtualFree(p,0,MEM_RELEASE);continue;}
   unsigned char j[14]={0xff,0x25,0,0,0,0};memcpy(j+6,&entry,8);memcpy(p,j,14);
   DWORD old;if(!VirtualProtect(p,4096,PAGE_EXECUTE_READ,&old)){VirtualFree(p,0,MEM_RELEASE);continue;}
   FlushInstructionCache(GetCurrentProcess(),p,14);return p;
 }return NULL;
}
static int swap8(unsigned char* site,const unsigned char expected[8],const unsigned char replacement[8]){
 if(((uintptr_t)site&7)!=0)return 0;
 DWORD old;if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&old))return 0;
 LONG64 a,b;memcpy(&a,expected,8);memcpy(&b,replacement,8);
 int ok=InterlockedCompareExchange64((volatile LONG64*)site,b,a)==a;
 FlushInstructionCache(GetCurrentProcess(),site,8);DWORD ignored;VirtualProtect(site,8,old,&ignored);return ok;
}
static int install(unsigned char *b,FILE*f){
 unsigned char *learn=b+0x1c72d68,*fall=b+0x1c72ac0;
 unsigned char *lr=near_relay(learn+2,(void*)&learn_entry),*fr=near_relay(fall,(void*)&fallback_entry);
 if(!lr||!fr){if(lr)VirtualFree(lr,0,MEM_RELEASE);if(fr)VirtualFree(fr,0,MEM_RELEASE);fputs("SKIP: unable to allocate relay\n",f);return 0;}
 g_original=b+0x594b1d0;g_continue=b+0x1c72ac5;
 unsigned char l[8],a[8];memcpy(l,learn_signature,8);memcpy(a,fallback_signature,8);
 l[2]=0xe9;int32_t x=(int32_t)(lr-(learn+7));memcpy(l+3,&x,4);
 x=(int32_t)(fr-(fall+5));memcpy(a+1,&x,4);
 if(!swap8(learn,learn_signature,l)){VirtualFree(lr,0,MEM_RELEASE);VirtualFree(fr,0,MEM_RELEASE);fputs("SKIP: learning instruction changed\n",f);return 0;}
 if(!swap8(fall,fallback_signature,a)){/* Leave relay allocated for possible in-flight instruction. */swap8(learn,l,learn_signature);VirtualFree(fr,0,MEM_RELEASE);fputs("SKIP: fallback instruction changed\n",f);return 0;}
 fputs("READY: automatic in-memory learning and guarded fallback; save-generation watcher active. No seed file.\n",f);fflush(f);return 1;
}
static DWORD WINAPI worker(void* unused){
 (void)unused;HMODULE pin;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,(LPCWSTR)(uintptr_t)&worker,&pin);
 wchar_t path[MAX_PATH];DWORD n=GetModuleFileNameW(self,path,MAX_PATH);if(n<5||n>=MAX_PATH)return 0;
 path[n-3]=L'l';path[n-2]=L'o';path[n-1]=L'g';
 FILE*f=_wfsopen(path,L"a",_SH_DENYNO);if(!f)return 0;
 SYSTEMTIME now;GetLocalTime(&now);fprintf(f,"\nSESSION %04u-%02u-%02u %02u:%02u:%02u\n",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond);fflush(f);
 unsigned char *b=NULL;
 for(unsigned retry=0;retry<120&&!b;retry++){b=locate_game();if(!b)Sleep(250);}
 if(!b){fputs("SKIP: supported unmodified game code not found; no hooks applied.\n",f);fclose(f);return 0;}
 fprintf(f,"Supported game image found (base=%p)\n",b);
 if(!install_save_watch(f)){fputs("SKIP: save watcher unsupported by this runner; safe mode (no plate hooks).\n",f);fclose(f);return 0;} if(!install(b,f)){fclose(f);return 0;}
 unsigned i=0; LONG last_reads=0;
 while(i<8192){ LONG reads=InterlockedCompareExchange(&g_read_count,0,0);if(reads!=last_reads){GetLocalTime(&now);fprintf(f,"%02u:%02u:%02u SAVE_READ slot=%04ld generation=%ld count=%ld\n",now.wHour,now.wMinute,now.wSecond,InterlockedCompareExchange(&g_last_slot,0,0),InterlockedCompareExchange(&g_epoch,0,0),reads);fflush(f);last_reads=reads;}
  LONG total=InterlockedCompareExchange(&g_count,0,0);if(total>8192)total=8192;
  while(i<(unsigned)total&&InterlockedCompareExchange(&g_events[i].ready,0,0)){
   Event*e=&g_events[i++];GetLocalTime(&now);
   const char* name=e->action==1?"LEARNED":e->action==2?"RESTORED":e->action==3?"NO_CACHE":"CONFLICT";
   fprintf(f,"%02u:%02u:%02u %s record=%u model=%08X base=%08X generation=%u plate=",now.wHour,now.wMinute,now.wSecond,name,e->record,e->model,e->base,e->reserved);
   for(unsigned j=0;j<8;j++)fprintf(f,"%02X",((unsigned char*)&e->plate)[j]);fputc('\n',f);fflush(f);
  }Sleep(200);
 }
 fputs("Log buffer full; hooks still operate.\n",f);fclose(f);return 0;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD why,LPVOID reserved){
 (void)reserved;if(why==DLL_PROCESS_ATTACH){self=h;DisableThreadLibraryCalls(h);HANDLE th=CreateThread(NULL,0,worker,NULL,0,NULL);if(th)CloseHandle(th);}return TRUE;
}
