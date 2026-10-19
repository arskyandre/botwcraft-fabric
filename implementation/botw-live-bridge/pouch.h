// Link's inventory, read (report 87: BOTW's inventory is the owner of its items; Minecraft will show mirrors).
//
// Source (the decompilation, uiPauseMenuDataMgr.h): the inventory is a list of PouchItem (sead::OffsetList, the
// node first). Observed (route-409, the Sheikah Slate found by lab/memfind.txt): on the Wii U a PouchItem is
//   +0x00 the next and previous nodes' places (sead::ListNode), +0x08 type (0 sword, 1 bow, 2 arrow, 3 shield,
//   4..6 armour head, upper, lower, 7 material, 8 food, 9 key item), +0x0C use, +0x10 value (the count, or a
//   weapon's durability), +0x14 equipped (byte), +0x15 in the inventory (byte), +0x18 the name (sead's
//   FixedSafeString<64>: the text's place, the class word 0x1021B524, 0x40, the 64 bytes of text).
// Found by a search of the memory on a thread of its own: a FixedSafeString<64> whose place is its own text, with a
// type 0..9 before it, whose nodes go round back to it through items and exactly one node that is not an item (the
// list's head, in the inventory's manager). Then read from the head every half second. Read only.
// What is read goes to lab/pouch.json (when it changes) and a `pouch` event (how many, a hash), and to Minecraft:
// the protocol's PouchTable (version 23). Minecraft's requests (PouchRequest: add, remove) are done by the game's own
// functions (spawn.h, pouch-add and pouch-remove); the table's `done` says which request the game has answered.
namespace spawn {static void pouchAsk(const char* name,int kind,int value,uint32_t serial);static void armorAsk(const char* name,int slot,int value);static void gearAsk(const char* name,int value);static void cookAsk(const std::vector<std::string>& things,uint32_t serial);static void effectAsk(int id,int level,int seconds,uint32_t serial);}
namespace swing {static void hold(const char* name,int value);}
namespace pouch {
constexpr uint32_t kStringWord=0x1021B524,kMost=420;
// cook: a dish's CookData (+0x64: heal in quarter hearts, effect time, price, effect id and level as floats' bits).
struct Item{int type,value;bool equipped;char name[65];int32_t cook[5];};
static std::atomic<uint32_t> head{0};static std::atomic<bool> scanning{false};
static bool item(uint32_t at,Item& out){
    uint8_t w[0x78];if(!nativeDamage::read(at,w,sizeof(w)))return false;
    if(nativeDamage::be(w+0x1C)!=kStringWord||nativeDamage::be(w+0x20)!=0x40||nativeDamage::be(w+0x18)!=at+0x24)return false;
    int type=int(nativeDamage::be(w+8));if(type<0||type>9)return false;
    out.type=type;out.value=int(nativeDamage::be(w+0x10));out.equipped=w[0x14]!=0;
    memcpy(out.name,w+0x24,64);out.name[64]=0;
    for(int i=0;i<5;i++)out.cook[i]=int32_t(nativeDamage::be(w+0x64+4*i));
    return true;
}
// Report 88, step 7: the BOTW weapon Steve holds is Link's equipped one (swing.h keeps it). Written into the game's own
// list: an item's equipped byte (+0x14) and its value (+0x10: the durability, a hundred a point, as the weapon's life).
static bool poke(uint32_t p,const void* v,size_t n){
    auto base=static_cast<uint8_t*>(getGuest());SIZE_T written=0;
    return base&&p>=0x10000000&&uint64_t(p)+n<=0x50000000&&WriteProcessMemory(GetCurrentProcess(),base+p,v,n,&written)&&written==n;
}
// The place of an item of that name: the equipped one first, else the one whose value is nearest; 0 for none.
static uint32_t next(uint32_t node);
static uint32_t find(const char* name,int value){
    uint32_t h=head.load(),at=h,best=0;long bestScore=-2;Item it;if(!h)return 0;
    for(unsigned k=0;k<=kMost;k++){
        at=next(at);if(!at||at==h)break;
        if(!item(at,it))return 0;
        if(strncmp(it.name,name,64))continue;
        long score=it.equipped?-1:std::labs(long(it.value)-value);
        if(bestScore==-2||score<bestScore){bestScore=score;best=at;}
    }
    return best;
}
// The item at `at` equipped, every other of its type not.
static bool equip(uint32_t at){
    uint32_t h=head.load(),node=h;Item it,mine;if(!h||!item(at,mine))return false;
    for(unsigned k=0;k<=kMost;k++){
        node=next(node);if(!node||node==h)break;
        if(!item(node,it))return false;
        if(it.type!=mine.type)continue;
        uint8_t want=node==at?1:0;if(uint8_t(it.equipped)!=want&&!poke(node+0x14,&want,1))return false;
    }
    return true;
}
// The item's value, if it is still that thing (its name).
static bool setValue(uint32_t at,const char* name,int value){
    Item it;if(!item(at,it)||strncmp(it.name,name,64))return false;
    uint32_t v=__builtin_bswap32(uint32_t(value));return poke(at+0x10,&v,4);
}
// Report 88, step 8: the armour Steve wears is Link's (type 4 head, 5 upper, 6 lower). Equipped in the list as the
// weapons are, then made and put on by the game's own functions (spawn.h, armor); none: the game's default for the part.
static bool wear(const char* name,int type){
    if(type<4||type>6)return false;
    if(name[0]){
        uint32_t at=find(name,0);Item it;
        if(!at||!item(at,it)||it.type!=type){event("{\"event\":\"pouch_change\",\"state\":\"wear-refused\",\"name\":\"%s\",\"type\":%d,\"found\":%u}",name,type,at);return false;}
        if(!equip(at))return false;
        spawn::armorAsk(name,type-1,it.value);return true;
    }
    uint32_t h=head.load(),node=h;Item it;bool worn=false;if(!h)return false;
    for(unsigned k=0;k<=kMost;k++){
        node=next(node);if(!node||node==h)break;
        if(!item(node,it))return false;
        if(it.type!=type||!it.equipped)continue;
        uint8_t none=0;if(!poke(node+0x14,&none,1))return false;worn=true;
    }
    if(worn)spawn::armorAsk("",type-1,0);
    return true;
}
// Report 88, step 13: the bow or shield Steve holds is Link's (kPouchGear): equipped in the list with Minecraft's durability,
// and made on Link by the game (spawn.h, gear) when it is another one or Minecraft wore it (the game's own wear comes back
// through the list). Empty name: none of that type (value 1 bow, 3 shield) in the list; Link keeps the last one's model.
static char geared[2][64];static int gearedValue[2];
static bool gear(const char* name,int value){
    if(!name[0]){
        int type=value;if(type!=1&&type!=3)return false;
        uint32_t h=head.load(),node=h;Item it;if(!h)return false;
        for(unsigned k=0;k<=kMost;k++){
            node=next(node);if(!node||node==h)break;
            if(!item(node,it))return false;
            if(it.type!=type||!it.equipped)continue;
            uint8_t none=0;if(!poke(node+0x14,&none,1))return false;
        }
        geared[type==1?0:1][0]=0;return true;
    }
    uint32_t at=find(name,value);Item it;
    if(!at||!item(at,it)||(it.type!=1&&it.type!=3)){event("{\"event\":\"pouch_change\",\"state\":\"gear-refused\",\"name\":\"%s\",\"found\":%u}",name,at);return false;}
    int k=it.type==1?0:1;
    bool fresh=!it.equipped||strncmp(geared[k],name,64)||gearedValue[k]!=value;
    if(value>0&&it.value!=value&&!setValue(at,name,value))return false;
    if(!equip(at))return false;
    if(fresh){spawn::gearAsk(name,value>0?value:it.value);strncpy(geared[k],name,63);geared[k][63]=0;gearedValue[k]=value;}
    return true;
}
// After the game put a new bow or shield on Link (spawn.h): the game wrote the last one's life into the equipped item of
// that type, which is already the new one (route-472: a bow of 2000 became 1600); its own value again.
static void settle(const char* name,int value){
    uint32_t at=find(name,value);Item it;if(!at||!item(at,it)||!it.equipped||it.value==value)return;
    setValue(at,name,value);
    event("{\"event\":\"pouch_change\",\"state\":\"gear-value-kept\",\"name\":\"%s\",\"game_wrote\":%d,\"value\":%d}",name,it.value,value);
}
static int valueOf(uint32_t at,const char* name){Item it;return item(at,it)&&!strncmp(it.name,name,64)?it.value:-1;}
static std::atomic<uint32_t> doneSerial{0};
// Report 88, step 11: the things named for the pot so far (kPouchCookThing), cooked by kPouchCook.
static std::vector<std::string> cooking;
static void done(uint32_t serial){if(serial)doneSerial.store(serial);}
// The list to Minecraft (seqlock), or that there is none (live 0).
static void publish(const std::vector<Item>& items,bool ok){
    if(!live::base)return;
    auto table=live::at<botwcraft::proto::PouchTable>(botwcraft::proto::kOffPouch);auto seq=live::atom(table->seq);auto value=seq.load(std::memory_order_relaxed);
    seq.store(value+1,std::memory_order_relaxed);std::atomic_thread_fence(std::memory_order_release);
    uint32_t count=ok?uint32_t(std::min<size_t>(items.size(),botwcraft::proto::kPouchMost)):0;
    for(uint32_t k=0;k<count;k++){auto& r=table->items[k];r={};r.type=items[k].type;r.value=items[k].value;r.flags=items[k].equipped?botwcraft::proto::kPouchEquipped:0;memcpy(r.name,items[k].name,64);r.name[63]=0;
        if(items[k].type==botwcraft::proto::kPouchFood){auto& c=items[k].cook;r.heal=c[0];r.effectTime=c[1];r.price=c[2];memcpy(&r.effect,&c[3],4);memcpy(&r.effectLevel,&c[4],4);}}
    table->count=count;table->live=ok?1:0;table->done=doneSerial.load();
    std::atomic_thread_fence(std::memory_order_release);seq.store(value+2,std::memory_order_release);
}
// Minecraft's requests: each to the game's own functions.
static void requests(){
    if(!live::base)return;
    auto ring=live::base+botwcraft::proto::kOffPouch+botwcraft::proto::kOffPouchRequests;auto& h=*reinterpret_cast<uint64_t*>(ring);auto& t=*reinterpret_cast<uint64_t*>(ring+0x40);
    auto headAt=live::atom(h).load(std::memory_order_acquire),tail=live::atom(t).load(std::memory_order_relaxed);
    if(headAt<tail||headAt-tail>botwcraft::proto::kPouchRequestEntries){live::atom(t).store(headAt,std::memory_order_release);event("{\"event\":\"pouch_change\",\"state\":\"ring-reset\"}");return;}
    while(tail<headAt){
        botwcraft::proto::PouchRequest r;memcpy(&r,ring+0x80+(tail&(botwcraft::proto::kPouchRequestEntries-1))*sizeof(r),sizeof(r));r.name[63]=0;
        bool plain=r.name[0]!=0;for(const char* c=r.name;*c;c++)plain&=*c>0x20&&*c<0x7F&&*c!='"'&&*c!=92;
        if(r.kind==botwcraft::proto::kPouchEquip&&(plain||!r.name[0])){swing::hold(r.name,r.value);done(r.serial);}
        else if(r.kind==botwcraft::proto::kPouchWear&&(plain||!r.name[0])){wear(r.name,r.value);done(r.serial);}
        else if(r.kind==botwcraft::proto::kPouchGear&&(plain||!r.name[0])){gear(r.name,r.value);done(r.serial);}
        else if(r.kind==botwcraft::proto::kPouchCookThing&&plain&&r.value>=0&&r.value<5){if(cooking.size()<=size_t(r.value))cooking.resize(r.value+1);cooking[r.value]=r.name;done(r.serial);}
        else if(r.kind==botwcraft::proto::kPouchEffect)spawn::effectAsk(r.value&0xFF,(r.value>>8)&0xFF,(r.value>>16)&0xFFFF,r.serial);
        else if(r.kind==botwcraft::proto::kPouchCook&&r.value>0&&r.value<=5&&cooking.size()>=size_t(r.value)){cooking.resize(r.value);spawn::cookAsk(cooking,r.serial);cooking.clear();}
        else if(plain&&(r.kind==botwcraft::proto::kPouchAdd&&r.value>=0||r.kind==botwcraft::proto::kPouchRemove&&r.value>0))spawn::pouchAsk(r.name,int(r.kind),r.value,r.serial);   // add 0: a piece of armour, undyed
        else{event("{\"event\":\"pouch_change\",\"state\":\"request-refused\",\"kind\":%u,\"value\":%d,\"serial\":%u}",r.kind,r.value,r.serial);done(r.serial);}
        live::atom(t).store(++tail,std::memory_order_release);
    }
}
static uint32_t next(uint32_t node){uint8_t w[4];return nativeDamage::read(node,w,4)?nativeDamage::be(w):0;}
// From an item: round the list; the one node that is not an item is the head.
static uint32_t headFrom(uint32_t start){
    uint32_t at=start,found=0;Item it;
    for(unsigned k=0;k<=kMost+1;k++){
        at=next(at);if(!at||at&3)return 0;
        if(at==start)return found;
        if(!item(at,it)){if(found)return 0;found=at;}
    }
    return 0;
}
static DWORD WINAPI locate(void*){
    std::vector<uint8_t> chunk((1u<<20)+0x40);uint32_t result=0;
    for(uint64_t at=0x10000000;at<0x50000000&&!result;at+=1u<<20){
        size_t n=size_t(std::min<uint64_t>(chunk.size(),0x50000000-at));
        if(!nativeDamage::read(uint32_t(at),chunk.data(),n))continue;
        for(size_t i=0x18;i+12<=n&&i<(1u<<20)&&!result;i+=4){
            if(nativeDamage::be(&chunk[i+4])!=kStringWord||nativeDamage::be(&chunk[i+8])!=0x40)continue;
            uint32_t base=uint32_t(at+i)-0x18;Item it;
            if(nativeDamage::be(&chunk[i])!=base+0x24||!item(base,it)||!it.name[0])continue;
            result=headFrom(base);
        }
    }
    head=result;scanning=false;return 0;
}
static void poll(){
    static uint64_t checked=0,nextScan=0;static uint32_t told=~0u,toldDone=0;static uint8_t* toldTo=nullptr;
    auto now=GetTickCount64();if(now-checked<100)return;checked=now;
    requests();
    uint32_t h=head.load();std::vector<Item> items;bool ok=h!=0;
    if(ok){
        uint32_t at=h;Item it;
        for(unsigned k=0;k<=kMost;k++){
            at=next(at);if(!at){ok=false;break;}
            if(at==h)break;
            if(!item(at,it)){ok=false;break;}
            items.push_back(it);
        }
        if(items.size()>kMost)ok=false;
    }
    if(!ok){
        if(h||toldTo!=live::base){publish(items,false);toldTo=live::base;told=~0u;}
        if(h)head=0;
        if(!scanning.load()&&now>=nextScan&&body::identityActor.load()){scanning=true;nextScan=now+5000;if(auto thread=CreateThread(nullptr,0,locate,nullptr,0,nullptr))CloseHandle(thread);else scanning=false;}
        return;
    }
    uint32_t hash=2166136261u;
    for(auto& it:items){for(const char* c=it.name;*c;c++)hash=(hash^uint8_t(*c))*16777619u;hash=(hash^uint32_t(it.value))*16777619u;hash=(hash^uint32_t(it.type*2+it.equipped))*16777619u;}
    if(hash!=told||toldTo!=live::base||toldDone!=doneSerial.load()){toldTo=live::base;toldDone=doneSerial.load();publish(items,true);}
    if(hash==told)return;told=hash;
    if(FILE* f=fopen((directory+"/pouch.json").c_str(),"w")){
        fprintf(f,"{\"head\":%u,\"items\":[",h);
        for(size_t k=0;k<items.size();k++){
            fprintf(f,"%s\n{\"type\":%d,\"name\":\"%s\",\"value\":%d,\"equipped\":%d",k?",":"",items[k].type,items[k].name,items[k].value,int(items[k].equipped));
            if(items[k].type==8){auto& c=items[k].cook;float e,l;memcpy(&e,&c[3],4);memcpy(&l,&c[4],4);fprintf(f,",\"cook\":[%d,%d,%d,%.6g,%.6g]",c[0],c[1],c[2],e,l);}
            fputc('}',f);
        }
        fputs("]}\n",f);fclose(f);
    }
    event("{\"event\":\"pouch\",\"head\":%u,\"items\":%zu,\"hash\":%u}",h,items.size(),hash);
}
}
