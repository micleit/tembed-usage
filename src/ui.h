#pragma once
#include <cmath>
#include <cstdio>
#include "canvas.h"
#include "model.h"

namespace ui {
constexpr uint16_t rgb(unsigned hex) {
    return ((hex >> 8) & 0xf800) | ((hex >> 5) & 0x7e0) | ((hex >> 3) & 31);
}
constexpr auto bg = rgb(0x091017), ink = rgb(0xf1f7ff), muted = rgb(0xafbfce);
constexpr auto track = rgb(0x263544), warn = rgb(0xffbf61), low = rgb(0xff816d);
constexpr uint16_t accent[] = {rgb(0x54ebc2), rgb(0xb3a2ff)};
enum class Link { Joining, Clock, Loading, Live, Offline, Denied, Error };
constexpr const char* status[] = {"Joining Wi-Fi", "Syncing time", "Syncing", "Online",
                                  "No Wi-Fi", "Check key", "Retrying"};
inline void center(Canvas& c, int x, int y, const char* s, uint16_t color,
                   const fonts::Face& f = fonts::small) {
    c.text(x - c.textWidth(s, f) / 2, y, s, color, f);
}
inline void right(Canvas& c, int x, int y, const char* s, uint16_t color,
                  const fonts::Face& f = fonts::small) {
    c.text(x - c.textWidth(s, f), y, s, color, f);
}
inline void duration(char* out, int64_t seconds) {
    int minutes = int((seconds + 59) / 60);
    if (minutes >= 1440) snprintf(out, 22, "%dd %dh", minutes/1440, minutes/60%24);
    else if (minutes >= 60) snprintf(out, 22, "%dh %02dm", minutes/60, minutes%60);
    else if (seconds < 60) strcpy(out, "<1m");
    else snprintf(out, 22, "%dm", minutes);
}

// Signed distance to a circular arc with round ends and a gap under the number.
inline void arc(Canvas& c, int cx, int cy, int left, uint16_t color) {
    constexpr float start = 0.90f, sweep = 2 * (3.14159265f - start), r = 43;
    float stop = start + sweep * left / 100;
    float sx = -r * sinf(start), sy = r * cosf(start);
    float ex = -r * sinf(stop), ey = r * cosf(stop);
    for (int y = -48; y <= 48; ++y) for (int x = -48; x <= 48; ++x) {
        int square = x*x + y*y;
        if (square < 38*38 || square > 48*48) continue;
        float a = atan2f(-x, y);
        if (a < 0) a += 6.2831853f;
        float radial = fabsf(sqrtf(square) - r);
        auto dist = [&](float px, float py) {
            return sqrtf((x-px)*(x-px) + (y-py)*(y-py));
        };
        float base = (a < start || a > start+sweep) ? dist(x <= 0 ? sx : -sx, sy) : radial;
        auto paint = [&](float d, uint16_t col) {
            if (d < 4.5f) c.plot(cx+x, cy+y, col, uint8_t(std::min(15.f, (4.5f-d)*15+0.5f)));
        };
        paint(base, track);
        if (left > 0) paint((a >= start && a <= stop) ? radial :
                           std::min(dist(sx,sy), dist(ex,ey)), color);
    }
}

inline void gauge(Canvas& c, const Snapshot& s, int i, bool active, int64_t now) {
    int x = 81 + 158*i;
    auto& w = s.groups[i].shortTerm;
    bool available = i < s.count && s.stamps[i] && w.valid(now);
    bool stale = s.stamps[i] && now - s.stamps[i] > 300;
    auto col = stale ? warn : (available && w.left <= 10 ? low : accent[i]);
    arc(c, x, 79, available ? w.left : 0, col);
    char value[24] = "--";
    if (available) {
        snprintf(value, sizeof(value), "%d", w.left);
        int l = x - (c.textWidth(value, fonts::gauge) + c.textWidth("%", fonts::label)) / 2;
        c.text(l, 59, value, ink, fonts::gauge);
        c.text(l+c.textWidth(value, fonts::gauge), 70, "%", col, fonts::label);
    } else center(c, x, 59, value, muted, fonts::gauge);
    if (stale && available) strcpy(value, "Stale");
    else if (!s.now) strcpy(value, "Waiting");
    else if (!s.stamps[i]) strcpy(value, "No data");
    else if (!available) strcpy(value, w.left >= 0 ? "Due" : "No 5h");
    else if (!w.reset) strcpy(value, "No reset");
    else duration(value, w.reset-now);
    center(c, x, 102, value, stale ? warn : muted);
    const char* title = i ? "Antigravity" : "Codex";
    int width = c.textWidth(title, fonts::label) + 34;
    if (active) {
        c.roundRect(x-width/2, 132, width, 29, 14, accent[i]);
        int tx = x+width/2-15;
        c.line(tx,142,tx+4,146,bg);
        c.line(tx+4,146,tx,150,bg);
    }
    center(c, x-(active ? 5 : 0), 137, title, active ? bg : accent[i], fonts::label);
}
inline void limits(Canvas& c, const Group& group, int64_t now, uint16_t col) {
    for (int i=0; i<2; ++i) {
        const auto& w = i ? group.weekly : group.shortTerm;
        int y = 38 + i*53;
        char label[48], delta[22];
        c.text(12, y, i ? "Weekly" : "5 hours", ink, fonts::label);
        if (w.valid(now)) {
            snprintf(label, sizeof(label), "%d%% left", w.left);
            right(c, 307, y, label, w.left <= 10 ? low : col, fonts::label);
            snprintf(label, sizeof(label), "%d%% used", 100-w.left);
            c.text(12, y+22, label, muted, fonts::small);
            if (w.reset) {
                duration(delta, w.reset-now);
                snprintf(label, sizeof(label), "Resets in %s", delta);
                right(c,307,y+22,label,muted);
            }
        } else right(c,307,y,w.left < 0 ? "Unavailable" : "Awaiting reset",warn,fonts::body);
        c.roundRect(12,y+40,295,5,2,track);
        if (w.valid(now) && w.left)
            c.roundRect(12,y+40,(295*w.left+50)/100,5,2,w.left <= 10 ? low : col);
    }
}
inline void trend(Canvas& c, const Group& group, uint16_t col) {
    c.text(12,37,"5h remaining",ink,fonts::label);
    right(c,307,40,"10 min / bar",muted);
    for (int y : {62,94,126}) c.rect(12,y,296,1,track);
    for (int i=0; i<30; ++i) {
        auto point = group.history[i];
        if (point == 255) continue;
        int height = std::max(2, point*64/100);
        c.roundRect(12+10*i,127-height,6,height,2,point <= 10 ? low : col);
    }
    c.text(12,128,"5h ago",muted,fonts::small);
    right(c,307,128,"Now",muted);
}
inline void credits(Canvas& c, const Snapshot& s) {
    if (s.balance < 0) {
        center(c,160,70,s.balance == -2 ? "Unlimited credits" : "Credits unavailable",ink,fonts::label);
        return;
    }
    char value[32];
    auto amount = [&](int64_t cents) {
        if (cents < 0) return "Learning";
        snprintf(value,sizeof(value),"%lld.%02lld",(long long)cents/100,(long long)cents%100);
        return static_cast<const char*>(value);
    };
    c.text(12,34,"Credits left",muted,fonts::label);
    right(c,307,30,amount(s.balance),accent[0],fonts::heading);
    c.text(12,59,s.partial ? "Today so far*" : "Used today",muted,fonts::small);
    c.text(168,59,"Daily average",muted,fonts::small);
    c.text(12,74,amount(s.spent),ink,fonts::label);
    c.text(168,74,amount(s.average),ink,fonts::label);
    int64_t peak = 1;
    for (auto n : s.daily) peak = std::max(peak,n);
    for (int i=0;i<7;++i) {
        int x=12+i*43;
        c.rect(x,124,37,2,track);
        if (s.daily[i] < 0) continue;
        int h=2+int(26*s.daily[i]/peak);
        c.roundRect(x,126-h,37,h,2,i==6 ? accent[0] : muted);
    }
    c.text(12,128,"7 days of usage",muted,fonts::small);
    right(c,307,128,s.partial ? "*Partial day" : "Today",muted);
}
inline void render(Canvas& c, const Snapshot& s, const View& v, int64_t now, Link link) {
    c.rect(0,0,320,170,bg);
    c.rect(12,28,296,1,track);
    if (!v.details) {
        c.text(12,4,"5h remaining",ink,fonts::label);
        const char* state = status[int(link)];
        right(c,307,6,state,muted);
        c.roundRect(292-c.textWidth(state,fonts::small),10,7,7,3,link == Link::Live ? accent[0] : warn);
        c.rect(159,47,1,71,track);
        for (int i=0; i<2; ++i) gauge(c,s,i,v.provider == i,now);
        return;
    }
    char text[48];
    int index = v.provider ? 1+v.page/2 : 0;
    bool ready = index < s.count && s.stamps[v.provider];
    auto col = accent[v.provider];
    const char* name = ready ? s.groups[index].name : (v.provider ? "Antigravity" : "Codex");
    c.text(12,4,name,col,fonts::label);
    snprintf(text,sizeof(text),"%d / %d",v.page+1,v.pages(s));
    right(c,307,6,text,muted);
    if (!ready) {
        center(c,160,62,s.now ? "Quota unavailable" : "Waiting for server",ink,fonts::label);
        center(c,160,90,s.now ? "Check sign-in on new-optiplex" : status[int(link)],muted,fonts::body);
    } else if (!v.provider && v.page == 2) credits(c,s);
    else if (v.page%2) trend(c,s.groups[index],col);
    else limits(c,s.groups[index],now,col);
    c.rect(12,146,296,1,track);
    c.text(12,150,"Press to return",muted,fonts::small);
    auto age = std::max<int64_t>(0,now - s.stamps[v.provider]);
    if (ready && link == Link::Live) {
        char delta[22];
        duration(delta,age);
        snprintf(text,sizeof(text),"%s %s ago",age>300 ? "Stale" : "Updated", delta);
        right(c,307,150,text,age>300 ? warn : muted);
    } else right(c,307,150,status[int(link)],warn);
}
} // namespace ui
