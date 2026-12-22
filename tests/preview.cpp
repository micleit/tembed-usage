#include <cassert>
#include <iostream>
#include <string>
#include "ui.h"

int main(int argc, char** argv) {
    Snapshot s;
    std::string line;
    std::getline(std::cin,line);
    assert(Reader{line.data()}.parse(s));
    Snapshot preserved = s;
    for (std::string bad : {"Q0", "Q1|0|||", "Q1|9|0|0|Codex|101|0|0|0", "Q1|0|0|0|foo"}) {
        assert(!Reader{bad.data()}.parse(s));
        assert(s.now == preserved.now);
    }
    View v;
    v.input(s,1,false,false);
    assert(v.provider == 1);
    v.input(s,0,true,false);
    assert(v.details);
    v.input(s,-1,false,false);
    assert(v.page == v.pages(s)-1);
    v.input(s,0,false,true);
    assert(!v.details && !v.page);
    v.input(s,-1,false,false);
    assert(!v.provider);
    if (argc > 1) v.provider = atoi(argv[1]);
    if (argc > 2) { v.details = true; v.page = atoi(argv[2]); }
    Canvas lcd;
    uint16_t pixels[320*170];
    lcd.pixels = pixels;
    ui::render(lcd,s,v,s.now,ui::Link::Live);
    std::cout << "P6\n320 170\n255\n";
    for (auto pixel : pixels) {
        uint16_t color = __builtin_bswap16(pixel);
        std::cout.put((color >> 11)*255/31);
        std::cout.put(((color >> 5)&63)*255/63);
        std::cout.put((color&31)*255/31);
    }
}
