#pragma once

// Pure rules for the human-demand battleground backfill.
// Ported donor behaviour (mod-playerbots @ 79bd4281):
//   BGJoinAction::shouldJoinBg
//   (src/Ai/Base/Actions/BattleGroundJoinAction.cpp:290-305): for EACH team,
//   bots join while bots + players of that team are below a target. Both
//   sides are filled.
// Adapted: the old backfill queued bots only for the faction with fewer
// waiting humans, so a solo human's own side never reached the core minimum
// (WSG 4, AB 5, AV 15) and no match formed. Here each side is filled, counting
// everyone already in the match or waiting on that side (humans and bots), on
// a fast fixed cadence while a human waits or plays. The target is the
// template team size minus the slots kept for real players, not the match
// minimum: the core fills a running match from the queue anyway, so stopping
// at the minimum left the remaining 20+ AV slots empty for the whole match.
// Real players always win the reserved slots: bots leave a running match when
// more people queue than there is room, so a human never waits behind a bot.
// No core includes: callers translate game state into plain inputs so the
// rules stay testable in tools/test_human_bg_demand_policy.cpp.

#include <cstdint>

namespace TortoiseBots
{
    // Human-demand check cadence, independent of RandomBotBgQueueInterval
    // (which keeps pacing the autonomous bot-only seeder). It only does work
    // while a real player waits in, or plays, a WSG/AB/AV/SV/BR match.
    constexpr std::uint32_t kHumanBgDemandIntervalMs = 5000;

    // Bots queued per check over all demand buckets, and per side of one
    // bucket. Five per side per 5 s check: a solo WSG queue forms on the
    // first check, AV reaches its 15v15 launch in about 15 s and then keeps
    // topping up to the team size.
    constexpr std::uint32_t kHumanBgDemandMaxPerCheck = 10;
    constexpr std::uint32_t kHumanBgDemandPerSidePerCheck = 5;

    // Slots per side kept free of bots for real players. A bot leaves a
    // running match when more people queue than the match can take.

    // Reserve at most the gap between the match minimum and the team size:
    // a larger reserve would leave a queue with a single human unable to form
    // a match at all.
    inline std::uint32_t HumanBgSpareSlots(std::uint32_t minPerTeam,
        std::uint32_t maxPerTeam, std::uint32_t spareSlots)
    {
        if (maxPerTeam <= minPerTeam)
            return 0;
        std::uint32_t limit = maxPerTeam - minPerTeam;
        return spareSlots > limit ? limit : spareSlots;
    }

    // Bots wanted for one side: the team size minus whoever occupies it,
    // while never taking a reserved slot from a real player. withHumans is
    // everyone already in the match plus humans still waiting to enter.
    // Zero humans reserves spareSlots; up to spareSlots humans fit without
    // changing the bot count; each human beyond that replaces a bot
    // (HumanBgEvictionsNeeded), so the match stays full at the team size.
    inline std::uint32_t HumanBgDesiredBots(std::uint32_t maxPerTeam,
        std::uint32_t withHumans, std::uint32_t spareSlots)
    {
        std::uint32_t reserved = withHumans > spareSlots ? withHumans : spareSlots;
        return maxPerTeam > reserved ? maxPerTeam - reserved : 0;
    }

    // Bots wanted for one side before a match exists. Reaching the team size
    // here would leave a second full team in the queue, and the core can start
    // it as a bot-only match; keep the total within the match minimum plus a
    // reserve smaller than the minimum, then fill the running match.
    inline std::uint32_t HumanBgFormationBots(std::uint32_t minPerTeam,
        std::uint32_t maxPerTeam, std::uint32_t humansWaiting,
        std::uint32_t spareSlots, std::uint32_t queueFloor = 0)
    {
        std::uint32_t base = queueFloor > minPerTeam ? queueFloor : minPerTeam;
        std::uint32_t spare = HumanBgSpareSlots(minPerTeam, maxPerTeam, spareSlots);
        std::uint32_t limit = base ? base - 1 : 0;
        if (spare > limit)
            spare = limit;
        std::uint32_t target = base + spare;
        if (maxPerTeam && target > maxPerTeam)
            target = maxPerTeam;
        return target > humansWaiting ? target - humansWaiting : 0;
    }

    // Bots still wanted on one side: target minus everyone already waiting on
    // that side (humans and bots, not yet invited).
    inline std::uint32_t HumanBgSideNeed(std::uint32_t target,
        std::uint32_t waitingOnSide)
    {
        return waitingOnSide >= target ? 0 : target - waitingOnSide;
    }

    // Bots to evict from a running match so waiting humans can enter: every
    // waiting human is a seat, and bots over the desired count give theirs up.
    inline std::uint32_t HumanBgEvictionsNeeded(std::uint32_t botsInMatch,
        std::uint32_t desiredBots)
    {
        return botsInMatch > desiredBots ? botsInMatch - desiredBots : 0;
    }

    // Queue one more queue entry of entrySize players (1 solo, the group size
    // for a bot group leader) for this side in this check: it fits in what
    // the side still needs, so a group never pushes the side past its target,
    // and the side's per-check share is not used up (both sides grow
    // together).
    inline bool HumanBgSideWantsBot(std::uint32_t need,
        std::uint32_t queuedThisCheck, std::uint32_t entrySize = 1)
    {
        if (!entrySize)
            entrySize = 1;
        return need >= entrySize && queuedThisCheck < kHumanBgDemandPerSidePerCheck;
    }
}
