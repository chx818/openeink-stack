#pragma once
#include "m3_local_assets.h"
#include <cstddef>
#include <cstring>

namespace m3local {
// Classic CC2640 style in the M3C release. Match all bytes, including layout mode.
inline constexpr uint8_t ClassicStyle[32] = {
    0,0,0,128,7,19,144,16,6,67,6,62,200,2,6,2,211,1,0,28,67,95,58,10,16,4,24,40,4,0,0,0
};
constexpr size_t RowBytes = 64/8*15;
constexpr size_t WeatherBytes = RowBytes*3;
enum class Example : uint8_t { Unknown, Original, Clear, Warning };

struct Weather {
    const char32_t *condition, *temperature, *range, *wind, *warning;
};
struct Row {
    uint8_t pixels[RowBytes]{};
    unsigned width = 0;
    bool append(const char32_t *text, unsigned gap=0) {
        if (!text || !*text || gap>64-width) return false;
        width+=gap;
        for (; *text; ++text) {
            const Glyph *glyph = nullptr;
            for (const auto &g : Glyphs) if (g.code==*text) { glyph=&g; break; }
            if (!glyph || width+glyph->width>64) return false;
            for (unsigned y=0; y<12; ++y)
                for (unsigned x=0; x<glyph->width; ++x)
                    if (glyph->bits[y] & (0x8000u>>x))
                        pixels[(y+1)*8+(width+x)/8] |= 0x80u>>((width+x)%8);
            width+=glyph->width;
        }
        return true;
    }
};

// Validate every field in scratch space before replacing any of the three rows.
inline bool renderWeather(const Weather &w, uint8_t *card, size_t size) {
    if (!card || size!=sizeof Initial) return false;
    Row top,range,bottom;
    if (!top.append(w.condition) || !top.append(w.temperature,4) || !range.append(w.range) ||
        !bottom.append(w.warning && *w.warning ? w.warning : w.wind)) return false;
    memcpy(card,top.pixels,RowBytes);
    memcpy(card+RowBytes,range.pixels,RowBytes);
    memcpy(card+2*RowBytes,bottom.pixels,RowBytes);
    return true;
}

template<size_t N>
inline bool compose(Example example, uint8_t (&card)[N], const uint8_t *base=Initial) {
    static_assert(N>=sizeof Initial);
    memcpy(card,base,sizeof Initial);
    if (example==Example::Original) return true;
    if (example!=Example::Clear && example!=Example::Warning) return false;
    return renderWeather({U"多云",U"23°C",U"16~23°C",U"东北风3级",
                          example==Example::Warning ? U"测试预警" : U""},card,sizeof Initial);
}

// Bind all three CRCs to the same complete source. A different bottom row or
// even a changed padding byte invalidates a cached weather copy.
struct Baseline {
    uint8_t bytes[1728]{};
    size_t length=sizeof Initial;
    uint32_t original=0, clear=0, warning=0;
    bool index(uint32_t (*crc)(const uint8_t*,size_t)) {
        original=crc(bytes,length);
        if(length==1728)return true;
        uint8_t work[sizeof Initial];
        if (!compose(Example::Clear,work,bytes)) return false;
        clear=crc(work,sizeof work);
        if (!compose(Example::Warning,work,bytes)) return false;
        warning=crc(work,sizeof work);
        return clear!=warning;
    }
    Example identify(uint32_t value) const {
        if (value==original) return Example::Original;
        if (value==clear) return Example::Clear;
        if (value==warning) return Example::Warning;
        return Example::Unknown;
    }
};
}
