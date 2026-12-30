"""Run the actual PIO FIFO decoder against every 18-bit input, without hardware."""
from pathlib import Path
import tempfile,subprocess
src = Path('pico_shared/nespad.cpp').read_text()
src = src[src.index('#if defined(RIGA8_BOARD)\nbool r8InspectPad'):src.index('void nespad_read_finish(void)\n{')]
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d)/'pad.cpp'
    cpp.write_text('''
#include <cstdint>
#include <cassert>
#define RIGA8_BOARD
#define NESPAD_READ_BITS 18
enum {NESPAD_TYPE_UNKNOWN,NESPAD_TYPE_NES,NESPAD_TYPE_SNES};
int sm[2],pio[2],nespad_padtype[2];
uint16_t nespad_raw_ext[2];
uint32_t raw_full[2],word;
uint32_t pio_sm_get_blocking(int,int){return (~word)<<14;}
''' + src + '''
int main(){
    for(word=0;word<262144;word++){
        auto v=nespad_decode(1);
        assert(nespad_raw_ext[1]==(word&65535));
        assert(v==((word>>8)==1023 && (word&255)!=255 ? word&255 : 0));
    }
    word=0x2aaaa;
    assert(nespad_decode(0)==0xaaa);
    r8InspectPad=true;
    assert(nespad_decode(1)==0xaaa && nespad_padtype[1]==NESPAD_TYPE_SNES);
    word=0x3ffff;
    assert(!nespad_decode(1) && nespad_raw_ext[1]==65535);
}
''')
    subprocess.run(['g++','-std=c++17',cpp,'-o',d+'/pad'],check=True)
    subprocess.run([d+'/pad'],check=True)
# Hypothesis: each low-to-high DATA transition reloads the parallel inputs.
for buttons, expected in [(1,0xffff),(2,0xaaaa),(0,0xff00)]:
    shift=buttons
    raw=0
    for i in range(16):
        raw |= (shift&1)<<i
        nxt=(shift>>1)|128
        shift=buttons if shift&1 and not nxt&1 else nxt
    assert raw==expected
    print(buttons,hex(raw))
