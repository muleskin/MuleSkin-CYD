// SenseMonster -- include/sense_monster.h -- the Monster C5's lines on the
// Tab5's M5-Bus (upstream SquachWatch v1.50.0).
//
// The lines are the sensing radio's (sense_proto.h); a field read one place
// off is a screen that says 5 GHz on 2.4, or a room that never goes CLEAR.
#include "sense_monster.h"
#include "test_util.h"
#include <cstring>
#include <string>
#include <vector>

using namespace SenseMonster;

int main() {
    suite("Lines off the link");
    {
        LineBuf<16> lb;
        std::vector<std::string> got;
        auto take = [&](char* l) { got.push_back(l); };
        for (const char* p = "$S,1\r\n\n#hi\n"; *p; p++) lb.feed(*p, take);
        ck("CR LF ends a line, empty lines skipped", got.size() == 2 && got[0] == "$S,1" && got[1] == "#hi");
        got.clear();
        for (const char* p = "this line is far too long for it\nok\n"; *p; p++) lb.feed(*p, take);
        ck("an overlong line is dropped whole", got.size() == 1 && got[0] == "ok");
        got.clear();
        for (const char* p = "half"; *p; p++) lb.feed(*p, take);
        ck("an unfinished line waits", got.empty());
        lb.reset();
        for (const char* p = "new\n"; *p; p++) lb.feed(*p, take);
        ck("reset forgets the half line", got.size() == 1 && got[0] == "new");
    }

    suite("Which lines say a Monster is there");
    ck("$S is", isMonsterLine("$S,1,2"));
    ck("$I is", isMonsterLine("$I,1.4.2,58:E6:C5:00:12:34"));
    ck("$T is not (it follows $S)", !isMonsterLine("$T,0,ABCD"));
    ck("a note is not", !isMonsterLine("# booting"));
    ck("other firmware's chatter is not", !isMonsterLine("JanOS> $S"));
    ck("$Sx is not", !isMonsterLine("$SX,1"));
    ck("null is not", !isMonsterLine(nullptr));

    suite("A status line");
    {
        // up,score,state,rate,chan,band,rssi,rel,cal,targets,mode,amp,phase,corr,live,dropped,presence
        char l[] = "$S,12345,47,4,52,36,5,-61,88,100,1,1,12,34,56,123,7,1";
        SenseReport r;
        ck("parses", parseStatus(l + 3, r, 999));
        ck("score, state, rate", r.score == 47 && r.state == SENSE_STATE_MOTION && r.rate == 52);
        ck("channel 36 on 5 GHz", r.chan == 36 && r.band == 5);
        ck("rssi signed", r.rssi == -61);
        ck("rel, cal", r.rel == 88 && r.cal == 100);
        ck("mode 1 is PARK (listening)", r.mode == SENSE_MODE_PARK && senseModeLive(r.mode));
        ck("live, dropped, presence", r.live == 123 && r.drop == 7 && r.presence);
        ck("the time is the Tab5's", r.upMs == 999);
        char j[] = "$S,1,3,0,0,6,2,-70,10,40,0,2,0,0,0,0,0,0";
        ck("mode 2 is STA", parseStatus(j + 3, r, 0) && r.mode == SENSE_MODE_STA && r.band == 2 && !r.presence);
        char k[] = "$S,1,3,0,0,6,2,-70,10,40,0,0,0,0,0,0,0,0";
        ck("mode 0 is still starting", parseStatus(k + 3, r, 0) && r.mode == SENSE_MODE_JOINING && !senseModeLive(r.mode));
        char s[] = "$S,1,2,3";
        ck("a short line is refused", !parseStatus(s + 3, r, 0));
    }

    suite("Paths and VITALS");
    {
        char t[] = "$T,2,BEEF,-55,40,30,100,77";
        Path p;
        ck("a path parses", parsePath(t + 3, p, 4));
        ck("its fields", p.idx == 2 && p.tag == 0xBEEF && p.rssi == -55 && p.rate == 40 && p.score == 30 && p.cal == 100 && p.rel == 77);
        char u[] = "$T,4,BEEF,-55,40,30,100,77";
        ck("a path past the store's four is refused", !parsePath(u + 3, p, 4));
        char v[] = "$V,1000,-2500,300,20,88";
        float c1; uint8_t q;
        ck("a VITALS sample parses", parseVitals(v + 3, c1, q));
        ckf("c1 is x 1e4", c1, -0.25f, 1e-6f);
        ck("its quality", q == 88);
    }

    suite("The radio's firmware and band");
    {
        char fw[24];
        firmwareOf("1.4.2,58:E6:C5:00:12:34,1,6,park,0", fw, sizeof fw);
        ck("the firmware is before the first comma", !strcmp(fw, "1.4.2"));
        firmwareOf("", fw, sizeof fw);
        ck("none is --", !strcmp(fw, "--"));
        firmwareOf("averyveryverylongversionstring,x", fw, 8);
        ck("cut to the buffer", !strcmp(fw, "averyve"));
        ck("5 GHz shows as 5", !strcmp(ghz(5), "5"));
        ck("2 GHz shows as 2.4", !strcmp(ghz(2), "2.4"));
        ck("unsaid (the board's own radio) is 2.4", !strcmp(ghz(0), "2.4"));
    }
    return report();
}
