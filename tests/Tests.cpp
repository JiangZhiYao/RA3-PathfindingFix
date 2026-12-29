#include "../src/Episodes.h"
#include <stdio.h>
#include <cassert>
#include <cmath>
using namespace pf;
static void testPool(){
  Episodes<3> pool={};
  uintptr_t keys[4]={8,0,0,0};
  for(unsigned j=1;j<4;++j){
    uintptr_t k=keys[j-1]+8;
    while(pool.bucket(k)!=pool.bucket(keys[0]))k+=8;
    keys[j]=k;
  }
  bool collision;
  for(unsigned j=0;j<3;++j){
    Episode* entry=pool.acquire(keys[j],1,5,collision);
    assert(entry && collision==(j!=0));
    entry->state=keys[j];entry->game=1;entry->sample=5;entry->retries=j+1;
  }
  assert(!pool.acquire(keys[3],1,94,collision));
  assert(pool.erase(keys[1])==2);
  assert(pool.acquire(keys[0],1,94,collision)->retries==1);
  assert(pool.acquire(keys[2],1,94,collision)->retries==3);
  Episode* fresh=pool.acquire(keys[3],1,94,collision);
  assert(fresh && !fresh->retries && collision);
  fresh->state=keys[3];fresh->game=1;fresh->sample=94;fresh->retries=77;
  assert(pool.acquire(keys[1],1,95,collision) && collision);
  assert(pool.erase(keys[3])==77);
  assert(!pool.erase(keys[0]) && !pool.erase(keys[2]));
  puts("Same-bucket chain, capacity guard, unlink, reuse and stale reclamation passed.");
}
int main(){
  testPool();
  Settings c;
  Point here={100,200,10},far={1300,700,10};
  Episode e={};
  auto step=[&](unsigned t,int code=0,bool busy=false){return e.step(c,1,2,6,t,here,far,code,busy);};
  for(unsigned t=0;t<30;t++)assert(step(t)==Action::Native);
  assert(step(30)==Action::Retry);
  assert(step(31,-2)==Action::Wait);
  assert(step(48,-2)==Action::Retry);
  assert(step(66,-1)==Action::Retry);
  assert(step(84)==Action::Retry);
  assert(c.limit==100 && e.retries==4);
  for(unsigned count=5;count<=100;++count){
    const unsigned t=30+18*(count-1);
    assert(step(t-1,-2)==Action::Wait);
    assert(step(t,-2)==Action::Retry && e.retries==count);
  }
  assert(step(1813,-2)==Action::Exhausted);
  here.x+=14;
  assert(step(1814,-2)==Action::Retry && e.retries==1);
  e.clear();
  c.limit=4;
  for(unsigned t=30;t<=84;t+=18)assert(step(t,-2)==Action::Retry);
  assert(step(85,-2)==Action::Exhausted);
  c.limit=retryLimit;
  here.x+=14;
  assert(step(86)==Action::Native && !e.retries);
  assert(step(116,0,true)==Action::Native);
  assert(step(117,-2)==Action::Retry);
  assert(step(119,0)==Action::Native);
  far.x+=40;
  assert(step(120)==Action::Native && !e.retries);
  e.clear();
  assert(step(1000)==Action::Native);
  assert(step(1001,-2)==Action::Retry);
  assert(step(1002,1)==Action::Native);
  far=here;
  assert(step(1003,-1)==Action::Native);
  far.x+=110;
  assert(step(1004,-2)==Action::Native);
  far.x+=200;
  assert(step(1005,-1)==Action::Retry);
  assert(step(1)==Action::Native && !e.retries);
  for(unsigned t=2;t<101;t++){ here.y+=1;assert(step(t)==Action::Native); }
  assert(step(102,-2)==Action::Retry);
  assert(e.step(c,1,2,8,103,here,far,0,false)==Action::Native && !e.retries);
  assert(e.step(c,1,3,8,208,here,far,0,false)==Action::Native && !e.retries);
  far.x=NAN;
  assert(step(209,-2)==Action::Native);
  puts("Movement policy passed: stall, bounded retries, native failure, goal change, progress, arrival, invalid goal, pending path, new match/unit.");
}
