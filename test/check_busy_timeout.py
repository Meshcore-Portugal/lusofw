from pathlib import Path
import subprocess,tempfile
source=Path('src/Dispatcher.cpp').read_text()
start=source.index('  if (_radio->isReceiving()) {', source.index('void Dispatcher::checkSend()'))
end=source.index('  cad_busy_start = 0;',start)
block=source[start:end]
code='''#include <cassert>
#define ERR_EVENT_CAD_TIMEOUT 2
#define MESH_DEBUG_PRINTLN(...) ((void)0)
struct Radio { bool busy=true; bool isReceiving(){return busy;} };
struct Clock { unsigned long now=1; unsigned long getMillis(){return now;} };
struct Test {
Radio radio; Clock clock; Radio* _radio=&radio; Clock* _ms=&clock;
unsigned long cad_busy_start=0,next_tx_time=0; int _err_flags=0; bool sent=false;
unsigned long getCADFailMaxDuration(){return 4000;}
unsigned long getCADFailRetryDelay(){return 200;}
unsigned long futureMillis(unsigned long delay){return clock.now+delay;}
void check(){
'''+block+'''sent=true;
}
};
int main(){Test t;t.check();assert(!t.sent);t.clock.now=5002;t.check();assert(!t.sent);assert(t._err_flags & ERR_EVENT_CAD_TIMEOUT);assert(t.next_tx_time==5202);t.radio.busy=false;t.check();assert(t.sent);}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 subprocess.run(['g++','-std=c++11',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
