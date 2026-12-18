// End to end: GDFU frames of a real (compressed) package -> GdfuTarget -> GdfuImageStream.
// g++ -DGDFU_HOST_TEST -I../../src/helpers/gdfu -I<esptool>/flasher_stub/include test_e2e_compressed.cpp ../../src/helpers/gdfu/{GdfuTargetCore,GdfuImageStream}.cpp -x c ../../src/helpers/gdfu/gdfu_frame.c -x none miniz.o
// ./a.out fw.dat fw.bin plain_firmware.bin
#define GDFU_HOST_TEST 1
#include "GdfuTargetCore.h"
#include "GdfuImageStream.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <fstream>
#include <iterator>
static std::vector<uint8_t> rd(const char* p){ std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static GdfuImageStream st;
struct W : GdfuImageWriter { std::vector<uint8_t> out; bool write(const uint8_t*d,size_t n) override {out.insert(out.end(),d,d+n);return true;} };
struct IO : GdfuTargetIO { uint32_t t=0; W w; gdfu_frame_t last; bool act=false;
 uint32_t nowMs() override {return t;} bool radioSend(const uint8_t*b,size_t n) override {gdfu_frame_decode(b,n,&last);return true;}
 bool radioRecv(uint8_t*,size_t,size_t*,uint32_t to) override {t+=to;return false;} bool radioSetTxPower(uint8_t) override {return true;}
 uint32_t imageCapacity() override {return 0x330000;} bool imageBegin(uint32_t) override {st.begin(0x330000,9); w.out.clear(); return true;}
 bool imageHeaderOk(const uint8_t*d,size_t n) override {return st.header(d,n);}
 bool imageWrite(const uint8_t*d,size_t n) override {return st.write(d,n,w);}
 bool imageEnd() override {return st.finish();} bool imageActivate() override {act=true;return true;} void imageAbort() override {} };
int main(int c, char** v){ auto dat=rd(v[1]), bin=rd(v[2]), plain=rd(v[3]); IO io; GdfuTarget t(io,{0x11223344,2,128,10,300000}); t.begin();
 gdfu_frame_t f; memset(&f,0,sizeof f); f.target_id=0x11223344; f.profile=(gdfu_profile_id_t)2; f.session_id=42;
 f.type=GDFU_PKT_START; f.length=16; memset(f.payload,0,16); f.payload[0]=4; uint32_t n=bin.size(); memcpy(f.payload+12,&n,4); t.handleFrame(f);
 uint32_t off, seq=1; f.type=GDFU_PKT_DATA; f.sequence=seq++; f.offset=0; f.length=dat.size(); memcpy(f.payload,dat.data(),dat.size()); t.handleFrame(f); off=dat.size();
 for(size_t i=0;i<bin.size();i+=192){ size_t cc=std::min<size_t>(192,bin.size()-i), p=(cc+3)&~3u; memset(f.payload,0xFF,192); memcpy(f.payload,&bin[i],cc);
  f.sequence=seq++; f.offset=off; f.length=p; t.handleFrame(f); if(io.last.type!=GDFU_PKT_ACK){printf("nack at %zu code %u\n",i,io.last.offset);return 1;} off+=p; }
 f.type=GDFU_PKT_FINISH; f.length=0; f.sequence=seq; t.handleFrame(f);
 printf("frames=%u finish=%s activated=%d plain_match=%d\n",seq,io.last.type==GDFU_PKT_ACK?"ACK":"NACK",io.act,io.w.out==plain); return !(io.act&&io.w.out==plain); }
