#pragma once
#include "Recovery.h"

namespace pf {
// Zero-initialized, single simulation thread. Keys are opaque identities only.
// Index 0 terminates a chain. No allocation or object reads during reclamation.
template<unsigned Capacity=8192>
struct Episodes {
    struct Node { uintptr_t key; Episode data; unsigned next; };
    Node nodes[Capacity+1];
    unsigned heads[4096], used, freeHead, sweptAt;
    uintptr_t sweptGame;

    static unsigned bucket(uintptr_t key) {
        return (uint32_t(key>>3)*2654435761u)>>20;
    }
    Episode* find(uintptr_t key) {
        for(unsigned i=heads[bucket(key)];i;i=nodes[i].next)
            if(nodes[i].key==key)return &nodes[i].data;
        return nullptr;
    }
    void release(unsigned& link) {
        unsigned i=link;
        link=nodes[i].next;
        nodes[i].next=freeHead;
        freeHead=i;
    }
    unsigned erase(uintptr_t key,unsigned* priorUnit=nullptr) {
        unsigned* link=&heads[bucket(key)];
        while(*link){
            Node& n=nodes[*link];
            if(n.key==key){
                unsigned retries=n.data.retries;
                if(priorUnit)*priorUnit=n.data.id;
                release(*link);
                return retries;
            }
            link=&n.next;
        }
        return 0;
    }
    Episode* acquire(uintptr_t key,uintptr_t game,unsigned now,bool& collision) {
        unsigned& head=heads[bucket(key)];
        collision=false;
        for(unsigned i=head;i;i=nodes[i].next)
            if(nodes[i].key==key)return &nodes[i].data;
        if(!freeHead && used==Capacity){
            if(sweptGame==game && sweptAt==now)return nullptr;
            sweptGame=game;
            sweptAt=now;
            for(unsigned& chain:heads){
                unsigned* link=&chain;
                while(*link){
                    Node& n=nodes[*link];
                    const Episode& e=n.data;
                    if(e.game!=game || now<e.sample || now-e.sample>=90)release(*link);
                    else link=&n.next;
                }
            }
            if(!freeHead)return nullptr;
        }
        unsigned i=freeHead;
        if(i)freeHead=nodes[i].next;
        else i=++used;
        collision=head!=0;
        nodes[i]={key,{},head};
        head=i;
        return &nodes[i].data;
    }
};
}
