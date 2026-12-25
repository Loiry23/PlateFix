#include "platefix.c"
int main(void){
 int ok=1;
 struct {const wchar_t *p;int expected;} cases[]={
 {L"E:\\game\\data\\SARC0015~f3ad35e1a05a7da0\\v873\\0",15},
 {L"E:/game/SARC0003~1234/v4/0",3},
 {L"E:/game/SARC0003~1234/v4/1",-1},
 {L"E:/game/SARC0003~1234/v4/manifest",-1},
 {L"E:/game/SARC0003~1234/v4/0.old",-1},
 {L"E:/game/data/0",-1}};
 for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++){int got=game_save_slot(cases[i].p);printf("path %u: %s\n",i,got==cases[i].expected?"PASS":"FAIL");ok&=got==cases[i].expected;}
 return ok?0:1;
}
