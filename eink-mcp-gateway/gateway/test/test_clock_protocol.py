"""Compile the production M3C transaction functions against a deterministic BLE transport.

Run with python -m unittest discover -s gateway/test -v from the repository directory.
Requires a host C++ compiler available as g++.
"""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


GATEWAY = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "panel.h"

struct Reply { uint8_t size; uint8_t bytes[20]; };
struct BLERemoteCharacteristic {};
struct BLEClient { bool isConnected() { return true; } };
uint32_t tick = 30000;
uint32_t millis() { return tick; }
void delay(unsigned ms) { tick += ms; }
uint16_t read16(const uint8_t *p) { return p[0] | uint16_t(p[1]) << 8; }
uint32_t read32(const uint8_t *p) { return read16(p) | uint32_t(read16(p+2)) << 16; }
void write16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
void write32(uint8_t *p, uint32_t v) { write16(p,v); write16(p+2,v>>16); }
uint32_t frameCrc(const uint8_t *p, size_t n) {
    uint32_t v = 0xffffffffu;
    while (n--) {
        v ^= *p++;
        for (unsigned bit=0; bit<8; ++bit) v = (v>>1) ^ (0xedb88320u & (0u-(v&1u)));
    }
    return ~v;
}
uint32_t localSample() { return 100000u + millis()/1000u; }

uint32_t activeCrc = 12, wantedCrc = 0, count = 10;
uint8_t flags = 1, geometry = 0x10, profileCaps=0;
bool isOm=false;
std::array<uint8_t,12> policy{1,5,1,60,0,59,0,23,7,60,10,45};
bool pendingPaint = false, applyPaint = true, loseCommitAck = false;
bool syncRepaint = false, invalidSignature = false, invalidVersion = false;
bool invalidStatus = false, invalidLength = false, invalidPolicyVersion = false;
bool knownWithoutCount = false, failedWithCount = false;
unsigned beginCalls = 0, chunks = 0, commitCalls = 0, syncCalls = 0, policyCalls = 0;
unsigned paintQueries = 0, statusQueries = 0;
uint32_t reportedSeconds = 123456;
std::vector<uint8_t> uploaded;

bool exchange(BLERemoteCharacteristic &, const uint8_t *q, size_t n, Reply &r, unsigned) {
    tick += 10;
    r = {};
    r.size = invalidLength ? 19 : 20;
    r.bytes[0] = q[0]; r.bytes[1] = invalidStatus ? 1 : 0;
    r.bytes[2] = invalidVersion ? 2 : 1;
    memcpy(r.bytes+17, invalidSignature ? "BAD" : "M3C", 3);
    if (q[0] == 0x41) {
        assert(n == 5 && read32(q+1) >= 100030);
        ++syncCalls;
        reportedSeconds = read32(q+1);
        if (syncRepaint || !(flags&1)) { flags = 0; pendingPaint = true; }
    }
    if (q[0] == 0x42) {
        assert(n == 5);
        wantedCrc = read32(q+1); chunks = 0; uploaded.clear(); ++beginCalls;
    }
    if (q[0] == 0x43) {
        assert(n == 18 && q[1] == chunks);
        uploaded.insert(uploaded.end(),q+2,q+18); ++chunks;
    }
    if (q[0] == 0x44) {
        assert(n == 5 && read32(q+1) >= 100030);
        assert(uploaded.size() == (geometry == 0x10 ? 1264u : 1728u));
        assert(frameCrc(uploaded.data(),uploaded.size()) == wantedCrc);
        activeCrc = wantedCrc; flags = 0; pendingPaint = true; ++commitCalls;
        reportedSeconds = read32(q+1);
        if (loseCommitAck) return false;
    }
    if (q[0] == 0x54) {
        assert(n == 17 && frameCrc(q+1,12) == read32(q+13));
        memcpy(policy.data(),q+1,12); ++policyCalls;
    }
    if (q[0] == 0x55) {
        ++statusQueries;
        if (pendingPaint && ++paintQueries >= 3) {
            if (applyPaint) { flags = 1; ++count; pendingPaint = false; }
            if (knownWithoutCount) flags = 1;
            if (failedWithCount) { flags = 2; count = 11; }
        }
        r.bytes[4] = count > 10 ? 1 : 2;
        write16(r.bytes+5,3); write32(r.bytes+7,count);
        write32(r.bytes+11,activeCrc); write16(r.bytes+15,policyCalls+1);
    }
    if (q[0] == 0x40) {
        write32(r.bytes+4,reportedSeconds); write32(r.bytes+8,7); write32(r.bytes+12,2057);
    }
    if (q[0] == 0x53 || q[0] == 0x54) {
        memcpy(r.bytes+4,policy.data(),12); r.bytes[16] = invalidPolicyVersion ? 2 : 1;
    }
    if (q[0] == 0x4c) {
        write16(r.bytes+4,2987); r.bytes[6] = 0x80; r.bytes[7] = 2;
        write32(r.bytes+8,1001);
    }
    r.bytes[3] = flags | (q[0] == 0x40 ? geometry : 0);
    if(q[0]==0x53)r.bytes[3]|=profileCaps;
    if(q[0]==0x46 && isOm)memcpy(r.bytes+5,"OM26",4);
    return true;
}

// PRODUCTION_PROTOCOL

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string scenario = argv[1];
    BLERemoteCharacteristic chr;
    BLEClient client;
    TagClockStatus status;
    TagClockTransfer transfer;
    transfer.localSeconds = localSample;
    std::array<uint8_t,1728> card{};
    for (unsigned i=0; i<card.size(); ++i) card[i] = uint8_t(i*17);
    size_t size = 1264;
    if(scenario=="vendor_profiles"){
        auto desired=policy;
        desired[1]|=32;
        transfer.policy=desired.data();
        for(auto g:{0x10,0x20})for(auto cap:{0,0x80,0x88})for(bool om:{false,true}){
            geometry=g; profileCaps=cap; isOm=om;
            const bool accepted=g==0x20 && om && cap;
            assert(clockReadSnapshot(chr,status));
            assert(status.omProfiles==accepted && status.omInvPass==(accepted && cap==0x88));
            if(!status.omInvPass)assert(!clockTransfer(client,chr,transfer,status) && !policyCalls);
        }
        return 0;
    }
    if (scenario == "upload250") { geometry=0x20; size=1728; }
    if (scenario == "bad_geometry") geometry=0;
    if (scenario == "bad_signature") invalidSignature=true;
    if (scenario == "bad_version") invalidVersion=true;
    if (scenario == "bad_status") invalidStatus=true;
    if (scenario == "bad_length") invalidLength=true;
    if (scenario == "bad_policy_version") invalidPolicyVersion=true;
    if (scenario.rfind("bad_",0)==0) {
        assert(!clockTransfer(client,chr,transfer,status));
        assert(!beginCalls && !syncCalls && !policyCalls);
        return 0;
    }
    if (scenario == "read_only") {
        reportedSeconds = 0xffffffffu;
        assert(clockTransfer(client,chr,transfer,status));
        assert(status.valid && !status.timeKnown && status.width==212 && status.height==104);
        assert(status.batteryMv==2987 && status.temperature==-128 && status.retrySeconds==2);
        assert(!beginCalls && !syncCalls && !policyCalls);
        return 0;
    }
    if (scenario == "policy") {
        auto next=policy; next[2]=5; transfer.policy=next.data();
        assert(clockTransfer(client,chr,transfer,status));
        assert(policyCalls==1);
        assert(clockTransfer(client,chr,transfer,status));
        assert(policyCalls==1 && !beginCalls && !syncCalls);
        return 0;
    }
    transfer.card=card.data(); transfer.cardSize=size;
    transfer.cardCrc=frameCrc(card.data(),size); transfer.sync=true;
    if (scenario == "same_card" || scenario == "recover_same" || scenario == "sync_new_minute")
        activeCrc=transfer.cardCrc;
    if (scenario == "recover_same") flags=2;
    if (scenario == "sync_new_minute") syncRepaint=true;
    if (scenario == "lost_commit_ack") loseCommitAck=true;
    if (scenario == "commit_ack_only") applyPaint=false;
    if (scenario == "known_same_counter") { applyPaint=false; knownWithoutCount=true; }
    if (scenario == "failed_with_counter") { applyPaint=false; failedWithCount=true; }
    const bool success=clockTransfer(client,chr,transfer,status);
    const bool expected=scenario!="commit_ack_only" && scenario!="known_same_counter" && scenario!="failed_with_counter";
    assert(success==expected && status.cardApplied==expected);
    if (expected) {
        assert(status.synced && status.timeKnown);
        if (scenario=="same_card" || scenario=="recover_same" || scenario=="sync_new_minute") {
            assert(syncCalls==1 && !beginCalls && !commitCalls);
            if (scenario!="same_card") assert(count==11 && paintQueries>=3);
        } else assert(!syncCalls && beginCalls==1 && commitCalls==1 && chunks==size/16);
        assert(clockReadSnapshot(chr,status));
        assert(status.localSeconds==reportedSeconds && status.activeCardCrc==transfer.cardCrc);
    } else assert(tick>=105000 && !syncCalls && commitCalls==1);
    return 0;
}
'''


class ClockProtocolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which('g++')
        if not compiler:
            raise RuntimeError('g++ is required for the production C++ transaction tests')
        cls.scratch = tempfile.TemporaryDirectory(prefix='eink-clock-tests-')
        path = Path(cls.scratch.name)
        (path / 'Arduino.h').write_text('#include <cstdint>\n#include <cstddef>\n#include <ctime>\n')
        (path / 'FS.h').write_text('namespace fs { class File {}; }\n')
        source = (GATEWAY / 'src/panel.cpp').read_text(encoding='utf-8')
        begin = source.index('namespace {\nbool clockCommand')
        end = source.index('\nbool exchangeTagClock', begin)
        production = source[begin:end]
        cpp = path / 'test.cpp'
        cpp.write_text(HARNESS.replace('// PRODUCTION_PROTOCOL', production), encoding='utf-8')
        cls.binary = path / 'clock-tests.exe'
        subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', str(path),
                        '-I', str(GATEWAY / 'include'), str(cpp), '-o', str(cls.binary)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.scratch.cleanup()

    def test_production_transactions(self):
        for scenario in ('vendor_profiles','upload212', 'upload250', 'read_only', 'policy', 'same_card', 'recover_same',
                         'sync_new_minute', 'lost_commit_ack', 'commit_ack_only', 'known_same_counter',
                         'failed_with_counter', 'bad_geometry', 'bad_signature', 'bad_version',
                         'bad_status', 'bad_length', 'bad_policy_version'):
            with self.subTest(scenario=scenario):
                subprocess.run([str(self.binary), scenario], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
