// The game's time of day, both ways (report 89). The decompilation (ksys::world::TimeMgr): the time is a float, 15 a
// game hour (0 to 360 a day), mTime then mTimeForAocFieldSkyEnv, mNewTime (-1, or a time the next update takes,
// as setTime does), mTimeStep (a game minute a second at 30 frames: 0.25 / 30). Found by that shape on a thread of its
// own, read on the worker: the hour goes to Minecraft (BotwState.gameHour, -1 unknown); Minecraft's /time set comes as
// kEvSetTime and is written into mNewTime, so the game moves its own sky, as its own setTime does.
namespace worldTime {
constexpr uint32_t kNoNewTime=0xBF800000u,kTimeStep=0x3C088889u;
static std::atomic<uint32_t> at{0};static std::atomic<bool> scanning{false};static std::atomic<float> hourNow{-1.f};
static bool plausible(float t){return std::isfinite(t)&&t>=0.f&&t<360.5f;}
// The four words at `p` are a TimeMgr's time: its time, then a time, then no new time or one, then the step.
static bool shaped(const uint8_t* w){
    float t,aoc,next;uint32_t a=nativeDamage::be(w),b=nativeDamage::be(w+4),c=nativeDamage::be(w+8);memcpy(&t,&a,4);memcpy(&aoc,&b,4);memcpy(&next,&c,4);
    return nativeDamage::be(w+12)==kTimeStep&&plausible(t)&&plausible(aoc)&&(c==kNoNewTime||plausible(next));
}
static DWORD WINAPI locate(void*){
    std::vector<uint8_t> chunk((1u<<20)+0x10);uint32_t found=0,count=0,first[4]{},times[4]{};
    for(uint64_t a=0x10000000;a<0x50000000;a+=1u<<20){
        size_t n=size_t(std::min<uint64_t>(chunk.size(),0x50000000-a));
        if(!nativeDamage::read(uint32_t(a),chunk.data(),n))continue;
        for(size_t i=0;i+16<=n&&i<(1u<<20);i+=4){
            // no new time asked (as the game is when nothing sets it), and not an array of the step (route-475: 232 places)
            if(nativeDamage::be(&chunk[i+12])!=kTimeStep||nativeDamage::be(&chunk[i+8])!=kNoNewTime||nativeDamage::be(&chunk[i])==kTimeStep||!shaped(&chunk[i]))continue;
            if(count<4){first[count]=uint32_t(a+i);times[count]=nativeDamage::be(&chunk[i]);}
            if(!found)found=uint32_t(a+i);
            ++count;
        }
    }
    float t[4];memcpy(t,times,16);
    event("{\"event\":\"world_time\",\"state\":\"located\",\"at\":%u,\"count\":%u,\"first\":[%u,%u,%u,%u],\"times\":[%.5g,%.5g,%.5g,%.5g]}",found,count,first[0],first[1],first[2],first[3],t[0],t[1],t[2],t[3]);
    at=count==1?found:0;scanning=false;return 0;
}
// On the worker: the hour now (and a search when it is not known or no longer looks like it).
static void poll(){
    static uint64_t checked=0,nextScan=0;auto now=GetTickCount64();if(now-checked<250)return;checked=now;
    uint32_t p=at.load();uint8_t w[16];
    if(p&&nativeDamage::read(p,w,16)&&shaped(w)){uint32_t a=nativeDamage::be(w);float t;memcpy(&t,&a,4);hourNow=std::fmod(t/15.f,24.f);return;}
    if(p){at=0;event("{\"event\":\"world_time\",\"state\":\"lost\",\"at\":%u}",p);}
    hourNow=-1.f;
    if(!scanning.load()&&now>=nextScan&&body::identityActor.load()){scanning=true;nextScan=now+10000;if(auto thread=CreateThread(nullptr,0,locate,nullptr,0,nullptr))CloseHandle(thread);else scanning=false;}
}
static float hour(){return hourNow.load();}
// Minecraft's /time set (kEvSetTime, a = the hour): the game takes it at its next update.
static void set(float hour){
    uint32_t p=at.load();if(!p||!std::isfinite(hour))return;
    float t=std::fmod(std::fmod(hour,24.f)+24.f,24.f)*15.f;uint32_t v=__builtin_bswap32(*reinterpret_cast<uint32_t*>(&t));
    bool ok=pouch::poke(p+8,&v,4);
    event("{\"event\":\"world_time\",\"state\":\"set\",\"hour\":%.4g,\"was\":%.4g,\"ok\":%d}",hour,hourNow.load(),int(ok));
}
}
