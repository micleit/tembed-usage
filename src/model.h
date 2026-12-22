#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cerrno>

struct Window {
    int left = -1;
    int64_t reset = 0;
    bool valid(int64_t now) const { return left >= 0 && (!reset || reset > now); }
};
struct Group {
    char name[21] = {};
    Window shortTerm, weekly;
    uint8_t history[30];
};
struct Snapshot {
    int64_t now = 0, stamps[2] = {};
    int64_t balance = -1, spent = -1, average = -1, daily[7] = {};
    bool partial = false;
    Group groups[7] = {};
    int count = 1;
};

struct Reader {
    char* next;
    bool ok = true;

    char* field() {
        if (!next || !*next) { ok = false; return nullptr; }
        char* start = next;
        next = strchr(start, '|');
        if (next) *next++ = 0;
        if (!*start) ok = false;
        return start;
    }

    int64_t number(int64_t low = 0, int64_t high = 4102444800LL) {
        char* part = field();
        if (!ok) return 0;
        char* end;
        errno = 0;
        long long n = strtoll(part, &end, 10);
        if (errno || *end || n < low || n > high) ok = false;
        return n;
    }

    Window window() { return {int(number(-1, 100)), number()}; }

    bool parse(Snapshot& output) {
        char* version = field();
        if (!ok || (strcmp(version, "Q1") && strcmp(version, "Q2"))) return false;
        Snapshot s;
        s.now = number(1);
        for (auto& stamp : s.stamps) stamp = number(0, s.now + 60);
        if (!strcmp(version, "Q2")) {
            s.balance = number(-2, 1000000000000LL);
            s.spent = number(-1, 1000000000000LL);
            s.average = number(-1, 1000000000000LL);
            s.partial = number(0,1);
            for (auto& day : s.daily) day = number(-1, 1000000000000LL);
        }
        s.count = 0;
        while (ok && next && s.count < 7) {
            auto& group = s.groups[s.count++];
            char* name = field();
            if (!ok || strlen(name) >= sizeof(group.name)) return false;
            for (char* c = name; *c; ++c) if (*c < ' ' || *c > '~') return false;
            strcpy(group.name, name);
            group.shortTerm = window();
            group.weekly = window();
            char* trend = field();
            if (!ok || strlen(trend) != 60 || strspn(trend, "0123456789abcdef") != 60) return false;
            for (auto& point : group.history) {
                char byte[] = {trend[0], trend[1], 0};
                point = strtol(byte, nullptr, 16);
                if (point > 100 && point != 255) return false;
                trend += 2;
            }
        }
        if (!ok || next || !s.count || strcmp(s.groups[0].name, "Codex")) return false;
        output = s;
        return true;
    }
};

struct View {
    int provider = 0, page = 0;
    bool details = false;
    int pages(const Snapshot& data) const {
        return provider ? (data.count > 1 ? 2 * (data.count - 1) : 1) : 3;
    }
    void input(const Snapshot& data, int steps, bool click, bool back) {
        if (back) { details = false; page = 0; return; }
        if (details) {
            int n = pages(data);
            page = ((page + steps) % n + n) % n;
        } else if (steps) {
            provider = steps > 0 ? 1 : 0;
        }
        if (click) { details = !details; page = 0; }
    }
};
