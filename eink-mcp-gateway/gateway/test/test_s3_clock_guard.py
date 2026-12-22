"""Run the same transaction implementation as the S3 build on a deterministic transport."""
from pathlib import Path
import subprocess
import tempfile
import unittest
import shutil
import test_clock_protocol as common

SCENARIOS = """
om_profile inspect calendar canvas calendar_clock unknown changed_crc changed_generation changed_style
stale_part wrong_part missing_part wrong_opcode malformed_view busy stale_before_begin
stale_crc_before_begin invalid_target wrong_geometry no_clock bad_ack success success250 lost_commit
wrong_commit_generation wrong_final_style interrupted bad_commit_crc
policy_card policy_stale policy_only no_change bad_policy_on_unknown lost_post_read missing_post_reads
""".split()

SETUP = r'''
unsigned parts = 0, reads = 0;
uint32_t generation = 7;
std::string fault;
uint8_t view = 0;
'''

MOCK = r'''
    if(q[0]==0x54 && fault!="policy_stale") ++generation;
    if (q[0] == 0x40) {
        ++reads;
        if(commitCalls && (fault=="missing_post_reads" || (fault=="lost_post_read" && reads==3)))return false;
        write32(r.bytes+8,generation);
    }
    if (q[0] == 0x4d) {
        assert(n==2 && q[1]<=3);
        ++parts;
        memcpy(r.bytes+4,(fault=="success250"?screen::Style250:m3local::ClassicStyle)+8*q[1],8);
        if(q[1]==3) r.bytes[9]=view;
        if((fault=="changed_style" || (fault=="wrong_final_style" && commitCalls)) && q[1]==0)
            r.bytes[4]^=1;
        write32(r.bytes+12,generation+(fault=="stale_part" && q[1]==2));
        r.bytes[16]=q[1]+(fault=="wrong_part");
        if(fault=="missing_part" && q[1]==1) return false;
        if(fault=="wrong_opcode") r.bytes[0]=0x40;
    }
    if(q[0]==0x40 && fault=="stale_before_begin" && reads>1) write32(r.bytes+8,generation+1);
    if(q[0]==0x55 && fault=="stale_crc_before_begin" && statusQueries>1) write32(r.bytes+11,0x7777);
    if(q[0]==0x43) {
        r.bytes[16]=chunks+(fault=="bad_ack" && chunks==1);
        if(fault=="interrupted" && chunks==23) return false;
    }
    if(q[0]==0x55 && fault=="bad_commit_crc" && commitCalls) write32(r.bytes+11,0xabcdef);
'''

MAIN = r'''
int main(int argc, char** argv) {
    assert(argc==2);
    fault=argv[1];
    BLEClient client;
    BLERemoteCharacteristic chr;
    TagClockStatus status;
    TagClockTransfer tx;
    if(fault=="om_profile"){
        geometry=0x20; isOm=true; profileCaps=0x88;
        for(view=0;view<4;++view){
            assert(clockReadSnapshot(chr,status));
            auto baseline=status.identity();
            auto wanted=policy;
            wanted[1]^=32;
            tx.expected=&baseline;
            tx.policy=wanted.data();
            tx.omProfileOnly=true;
            wanted[2]++;
            assert(!clockTransfer(client,chr,tx,status));
            wanted[2]--;
            assert(clockTransfer(client,chr,tx,status));
            ++baseline.generation;
            assert(status.identity()==baseline && status.view==view && policy==wanted);
        }
        assert(policyCalls==4 && !commitCalls && !beginCalls && !syncCalls);
        return 0;
    }
    activeCrc=0x497e1d4du;
    auto expected=ClockIdentity{212,7,activeCrc,frameCrc(m3local::ClassicStyle,32)};
    if(fault=="calendar") view=1;
    if(fault=="canvas") view=2;
    if(fault=="calendar_clock") view=3;
    if(fault=="malformed_view") view=4;
    if(fault=="busy") flags|=4;
    if(fault=="changed_crc") activeCrc++;
    if(fault=="changed_generation") generation++;
    if(fault=="wrong_geometry") geometry=0x20;
    const bool high=fault=="success250";
    uint8_t card[1728]{};
    const size_t size=high?1728:1264;
    if(high) {
        geometry=0x20;
        activeCrc=frameCrc(screen::Initial250,size);
        expected=ClockIdentity{250,7,activeCrc,frameCrc(screen::Style250,32)};
        memcpy(card,screen::Initial250,size);
        card[0]^=0x40;
    }else
    assert(m3local::compose(m3local::Example::Warning,card));
    if(fault!="inspect") {
        tx.card=card; tx.cardSize=size; tx.cardCrc=frameCrc(card,size);
        tx.localSeconds=fault=="no_clock"?nullptr:localSample;
        if(fault!="unknown" && fault!="bad_policy_on_unknown") tx.expected=&expected;
        if(fault=="invalid_target") tx.cardCrc++;
    }
    if(fault=="lost_commit") loseCommitAck=true;
    auto changed=policy;
    changed[2]=5;
    if(fault.rfind("policy_",0)==0 || fault=="bad_policy_on_unknown") tx.policy=changed.data();
    if(fault=="policy_only") tx.card=nullptr;
    if(fault=="no_change") activeCrc=expected.crc=tx.cardCrc;
    bool sent=false;
    tx.commitSent=&sent;
    uint32_t start=0,previousCount=0;
    tx.commitAtMs=&start;
    tx.countBeforeCommit=&previousCount;
    const bool ok=clockTransfer(client,chr,tx,status);
    assert(sent==(commitCalls>0));
    if(sent)assert(start && previousCount==10);
    if(fault=="lost_post_read"||fault=="missing_post_reads")assert(reads==4);
    if(fault=="no_change") {
        assert(ok && status.cardApplied && !beginCalls && !syncCalls && !policyCalls);
    } else if(fault=="policy_stale" || fault=="policy_only") {
        assert(ok==(fault=="policy_only") && !beginCalls && !syncCalls && policyCalls==1);
    } else if(high || fault=="success" || fault=="lost_commit" || fault=="policy_card" || fault=="lost_post_read") {
        assert(ok && status.cardApplied && status.generation==8+policyCalls && status.successfulCount==11);
        assert(policyCalls==(fault=="policy_card"));
        assert(chunks==size/16 && commitCalls==1 && uploaded.size()==size);
        assert(!memcmp(uploaded.data(),card,size));
        if(!high)assert(!memcmp(uploaded.data()+360,m3local::Initial+360,904));
        assert(parts>=8);
    } else if(fault=="bad_ack" || fault=="interrupted") {
        assert(!ok && !commitCalls && beginCalls==1);
    } else if(fault=="wrong_final_style" || fault=="wrong_commit_generation" || fault=="bad_commit_crc" || fault=="missing_post_reads") {
        assert(!ok && !status.cardApplied && commitCalls==1);
    } else {
        if(fault=="inspect") assert(ok && status.valid && status.view==0 && parts==4);
        else assert(!ok && !status.cardApplied);
        assert(!beginCalls && !chunks && !commitCalls && !policyCalls && !syncCalls);
    }
}
'''

def harness():
    code = common.HARNESS.split("int main(")[0]
    code = code.replace('#include "panel.h"', '#include "panel.h"\n#include "screen_layout.h"')
    code = code.replace('bool exchange(', SETUP + '\nbool exchange(')
    code = code.replace('if (loseCommitAck)', 'generation += fault=="wrong_commit_generation"?2:1; if (loseCommitAck)')
    code = code.replace('    r.bytes[3] = flags', MOCK + '\n    r.bytes[3] = flags')
    return code + MAIN

class GuardTests(unittest.TestCase):
    def test_guard(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            (p/'Arduino.h').write_text('#include <cstdint>\n#include <cstddef>\n#include <ctime>\n')
            (p/'FS.h').write_text('namespace fs { class File {}; }\n')

            production=(common.GATEWAY/'src/panel.cpp').read_text(encoding='utf8')
            start=production.index('namespace {\nbool clockCommand')
            end=production.index('\nbool exchangeTagClock',start)
            (p/'test.cpp').write_text(harness().replace('// PRODUCTION_PROTOCOL',production[start:end]),encoding='utf8')
            binary=p/'test.exe'
            subprocess.run([shutil.which('g++'),'-DEINK_S3_WEB=1','-std=c++17','-Wall','-Wextra','-Werror',
                            '-I',p,'-I',common.GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src','-I',common.GATEWAY/'include',p/'test.cpp','-o',binary],check=True)
            for scenario in SCENARIOS:
                with self.subTest(scenario=scenario):
                    subprocess.run([binary,scenario],check=True,timeout=10)

if __name__=='__main__':
    unittest.main()

