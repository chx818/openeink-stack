"""Exercise the firmware's TLS allocation policy with simulated memory pools."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_m3_lines import GATEWAY

MOCK = r'''
#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#define MBEDTLS_PLATFORM_MEMORY
constexpr int MALLOC_CAP_SPIRAM=1, MALLOC_CAP_INTERNAL=2, MALLOC_CAP_8BIT=4;
bool available=false, full=false;
int calls=0, pool=0;
size_t limit=4096;
bool psramFound() { return available; }
void heap_caps_malloc_extmem_enable(size_t n) { limit=n; }
void *heap_caps_calloc(size_t n, size_t size, int caps) {
    ++calls;
    pool=caps;
    return (full && (caps & MALLOC_CAP_SPIRAM)) ? nullptr : calloc(n,size);
}
void heap_caps_free(void *p) { free(p); }
void *(*allocate)(size_t,size_t)=nullptr;
int mbedtls_platform_set_calloc_free(decltype(allocate) cb, void (*release)(void*)) {
    assert(release==heap_caps_free);
    allocate=cb;
    return 0;
}
struct { void println(const char*) { assert(false); } } Serial;
'''

CHECK = r'''
int main() {
    configureMemory();
    assert(!allocate && limit==4096);
    available=true;
    configureMemory();
    assert(allocate && limit==256);
    assert(!allocate(SIZE_MAX,2) && !calls);
    heap_caps_free(allocate(16,16));
    assert(pool==(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT) && calls==1);
    auto *p=static_cast<uint8_t*>(allocate(17,16));
    assert(p && pool==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT) && calls==2);
    for (int i=0;i<272;i++) assert(!p[i]);
    heap_caps_free(p);
    full=true;
    p=static_cast<uint8_t*>(allocate(1,16384));
    assert(p && pool==(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT) && calls==4);
    heap_caps_free(p);
    assert(tlsPsramAllocs.load()==1);
}
'''


class S3MemoryTests(unittest.TestCase):
    def test_tls_memory(self):
        app = (GATEWAY / 'src/main.cpp').read_text(encoding='utf8')
        policy = app[app.index('constexpr size_t InternalLimit'):app.index('PsramJsonAllocator assetMemory')]
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / 'memory.cpp'
            binary = source.with_suffix('.exe')
            source.write_text(MOCK + policy + CHECK, encoding='utf8')
            subprocess.run([shutil.which('g++'), '-std=c++17', source, '-o', binary], check=True)
            subprocess.run([binary], check=True, timeout=10)
