// Human-demand BG backfill policy tests.
// Ported donor behaviour: mod-playerbots BGJoinAction::shouldJoinBg
// (src/Ai/Base/Actions/BattleGroundJoinAction.cpp:290-305) fills both teams.

#include "../runtime/policy/pvp/HumanBgDemandPolicy.h"

#include <cstdlib>
#include <iostream>

#define CHECK(x) do { \
    if (!(x)) { \
        std::cerr << "Assertion failed at line " << __LINE__ << ": " #x "\n"; \
        std::exit(1); \
    } \
} while (0)

using TortoiseBots::HumanBgDesiredBots;
using TortoiseBots::HumanBgEvictionsNeeded;
using TortoiseBots::HumanBgFormationBots;
using TortoiseBots::HumanBgSideNeed;
using TortoiseBots::HumanBgSideWantsBot;
using TortoiseBots::HumanBgSpareSlots;
using TortoiseBots::kHumanBgDemandIntervalMs;
using TortoiseBots::kHumanBgDemandMaxPerCheck;
using TortoiseBots::kHumanBgDemandPerSidePerCheck;

int main()
{
    std::cout << "Starting TortoiseBots human BG demand policy tests...\n";

    // Reserve slots never drop the target below the match minimum: a reserve
    // larger than the gap would leave a solo human unable to form a match.
    CHECK(HumanBgSpareSlots(15, 40, 1) == 1);   // AV
    CHECK(HumanBgSpareSlots(4, 10, 1) == 1);    // WSG
    CHECK(HumanBgSpareSlots(3, 3, 1) == 0);     // BR 3v3 has no gap
    CHECK(HumanBgSpareSlots(15, 40, 100) == 25); // clamped to max - min
    CHECK(HumanBgSpareSlots(5, 4, 1) == 0);     // broken template

    // Before a match exists, queue only enough bots to reach the minimum plus
    // a reserve smaller than the minimum; the rest would be a second match.
    CHECK(HumanBgFormationBots(15, 40, 0, 1) == 16);  // AV
    CHECK(HumanBgFormationBots(4, 10, 0, 1) == 5);    // WSG
    CHECK(HumanBgFormationBots(5, 15, 0, 1) == 6);    // AB
    CHECK(HumanBgFormationBots(7, 20, 0, 1) == 8);    // SV
    CHECK(HumanBgFormationBots(3, 3, 0, 1) == 3);     // BR stays 3v3
    CHECK(HumanBgFormationBots(4, 10, 1, 1) == 4);    // one human already waits
    CHECK(HumanBgFormationBots(4, 10, 2, 1) == 3);
    CHECK(HumanBgFormationBots(4, 10, 0, 6) == 7);    // reserve capped below min
    CHECK(HumanBgFormationBots(15, 40, 0, 100) == 29); // capped below the match min
    CHECK(HumanBgFormationBots(15, 40, 0, 1, 20) == 21); // AV queue floor
    CHECK(HumanBgFormationBots(15, 40, 20, 1) == 0);  // humans already fill it
    CHECK(HumanBgFormationBots(0, 0, 0, 1) == 0);

    // With no humans, the running-match bot target is the team size minus the
    // reserve.
    CHECK(HumanBgDesiredBots(40, 0, HumanBgSpareSlots(15, 40, 1)) == 39);  // AV
    CHECK(HumanBgDesiredBots(10, 0, HumanBgSpareSlots(4, 10, 1)) == 9);    // WSG
    CHECK(HumanBgDesiredBots(15, 0, HumanBgSpareSlots(5, 15, 1)) == 14);   // AB
    CHECK(HumanBgDesiredBots(20, 0, HumanBgSpareSlots(7, 20, 1)) == 19);   // SV
    CHECK(HumanBgDesiredBots(3, 0, HumanBgSpareSlots(3, 3, 1)) == 3);      // BR stays 3v3
    CHECK(HumanBgDesiredBots(40, 0, HumanBgSpareSlots(15, 40, 0)) == 40);  // no reserve
    CHECK(HumanBgDesiredBots(40, 0, HumanBgSpareSlots(15, 40, 100)) == 15);
    CHECK(HumanBgDesiredBots(0, 0, HumanBgSpareSlots(4, 0, 1)) == 0);      // broken max

    // One human takes the first spare slot without evicting a bot; a second
    // human makes room by leaving the team size unchanged.
    CHECK(HumanBgDesiredBots(40, 0, 1) == 39);  // AV, empty of humans
    CHECK(HumanBgDesiredBots(40, 1, 1) == 39);  // 39 bots + 1 human = 40
    CHECK(HumanBgDesiredBots(40, 2, 1) == 38);  // 38 bots + 2 humans = 40
    CHECK(HumanBgDesiredBots(40, 40, 1) == 0);
    CHECK(HumanBgDesiredBots(10, 0, 1) == 9);   // WSG
    CHECK(HumanBgDesiredBots(10, 1, 1) == 9);
    CHECK(HumanBgDesiredBots(10, 2, 1) == 8);
    CHECK(HumanBgDesiredBots(40, 0, 0) == 40);  // no reserve
    CHECK(HumanBgDesiredBots(40, 5, 3) == 35);  // 5 humans, reserve 3 (5 bots leave)
    CHECK(HumanBgDesiredBots(40, 0, 100) == 0); // reserve never exceeds max
    CHECK(HumanBgDesiredBots(0, 0, 1) == 0);

    // Eviction only pulls bots over the desired count, so a match stays full
    // after waiting humans enter.
    CHECK(HumanBgEvictionsNeeded(39, 39) == 0);
    CHECK(HumanBgEvictionsNeeded(39, 38) == 1);
    CHECK(HumanBgEvictionsNeeded(10, 9) == 1);
    CHECK(HumanBgEvictionsNeeded(10, 8) == 2);
    CHECK(HumanBgEvictionsNeeded(5, 9) == 0);

    // Solo Alliance human in WSG: BOTH sides want bots (the old rule filled
    // only Horde). With one human the target is still 9 bots a side.
    std::uint32_t target = HumanBgDesiredBots(10, 1, HumanBgSpareSlots(4, 10, 1));
    CHECK(target == 9);
    CHECK(HumanBgSideNeed(target, 1) == 8);
    CHECK(HumanBgSideNeed(target, 0) == 9);
    // Waiting bots count toward the side; a full side needs nothing.
    CHECK(HumanBgSideNeed(target, 9) == 0);
    CHECK(HumanBgSideNeed(target, 12) == 0);

    // Every human over the reserve costs one bot, keeping the match at max.
    for (std::uint32_t humans = 0; humans <= 40; ++humans)
    {
        std::uint32_t spare = HumanBgSpareSlots(15, 40, 1);
        std::uint32_t bots = HumanBgDesiredBots(40, humans, spare);
        CHECK(bots + humans <= 40);
        if (humans >= spare)
            CHECK(bots + humans == 40);
        else
            CHECK(bots + humans == 40 - (spare - humans));
        CHECK(HumanBgEvictionsNeeded(39, bots) == (humans > spare ? humans - spare : 0));
    }

    // With no humans the bot target stays inside the real match bounds: a
    // solo human always has enough bots to reach the minimum, and never a
    // slot above the team size.
    for (std::uint32_t min = 1; min <= 40; ++min)
    {
        for (std::uint32_t max = min; max <= 40; ++max)
        {
            for (std::uint32_t spare = 0; spare <= 10; ++spare)
            {
                std::uint32_t sp = HumanBgSpareSlots(min, max, spare);
                std::uint32_t bots = HumanBgDesiredBots(max, 0, sp);
                CHECK(bots >= min);
                CHECK(bots <= max);
            }
        }
    }

    // Before the match exists, the queue never reaches two match minimums, so
    // the leftovers cannot start a bot-only second match, and a solo human
    // always has enough bots to reach the minimum.
    for (std::uint32_t min = 1; min <= 40; ++min)
    {
        for (std::uint32_t max = min; max <= 40; ++max)
        {
            for (std::uint32_t spare = 0; spare <= 10; ++spare)
            {
                std::uint32_t bots = HumanBgFormationBots(min, max, 0, spare);
                CHECK(bots >= min);
                CHECK(bots <= max);
                CHECK(bots - min < min);
            }
        }
    }

    // Per-check share per side keeps both sides growing together.
    CHECK(HumanBgSideWantsBot(9, 0));
    CHECK(HumanBgSideWantsBot(9, kHumanBgDemandPerSidePerCheck - 1));
    CHECK(!HumanBgSideWantsBot(9, kHumanBgDemandPerSidePerCheck));
    CHECK(!HumanBgSideWantsBot(0, 0));
    // A bot group leader queues its whole group: only when it fits.
    CHECK(HumanBgSideWantsBot(5, 0, 5));
    CHECK(!HumanBgSideWantsBot(4, 0, 5));
    CHECK(HumanBgSideWantsBot(1, 0, 0));  // size 0 treated as solo

    // Pace: one check lifts a solo WSG queue past the core minimum on both
    // sides (1 human + enough bots on each side).
    CHECK(HumanBgSideNeed(target, 1) <= 2 * kHumanBgDemandPerSidePerCheck);
    CHECK(HumanBgSideNeed(target, 0) <= 2 * kHumanBgDemandPerSidePerCheck);
    CHECK(kHumanBgDemandMaxPerCheck >= 2 * kHumanBgDemandPerSidePerCheck);
    // AV minimum (15 a side) within a few checks, well under two minutes.
    std::uint32_t checksForAv = (15 + kHumanBgDemandPerSidePerCheck - 1) / kHumanBgDemandPerSidePerCheck;
    CHECK(checksForAv * kHumanBgDemandIntervalMs <= 30000);

    std::cout << "All human BG demand policy tests passed.\n";
    return 0;
}
