// Checks the decisions in ohrt/src/OhrtLogic.h.
//   cc -o /tmp/logic_test ohrt/tests/logic_test.c -lm && /tmp/logic_test
#include <stdlib.h>
#include <string.h>

#include "../src/OhrtLogic.h"

static int failures;

#define CHECK(what, condition) \
    do { \
        if (!(condition)) { \
            failures++; \
            printf("FAIL %s (%s:%d)\n", what, __FILE__, __LINE__); \
        } \
    } while (0)

static int duration_is(double seconds, const char *expected) {
    char text[32];
    OhrtDurationText(seconds, text, sizeof(text));
    return strcmp(text, expected) == 0;
}

static void time_budget(void) {
    CHECK("no time is 0m", duration_is(0, "0m"));
    CHECK("negative time is 0m", duration_is(-30, "0m"));
    CHECK("47 minutes", duration_is(47 * 60, "47m"));
    CHECK("just under an hour rounds to it", duration_is(59 * 60 + 40, "1h 00m"));
    CHECK("an hour and five", duration_is(65 * 60, "1h 05m"));

    CHECK("a normal tick counts whole", OhrtCountedTime(5, 5) == 5);
    CHECK("a late tick still counts", OhrtCountedTime(9, 5) == 9);
    CHECK("a suspended stretch is capped", OhrtCountedTime(3600, 5) == 10);
    CHECK("a clock that went backwards counts nothing", OhrtCountedTime(-4, 5) == 0);
    CHECK("not a number counts nothing", OhrtCountedTime(NAN, 5) == 0);

    char ago[24];
    OhrtAgoText(20, ago, sizeof(ago));
    CHECK("a moment ago is now", strcmp(ago, "now") == 0);
    OhrtAgoText(45 * 60 + 30, ago, sizeof(ago));
    CHECK("minutes", strcmp(ago, "45m ago") == 0);
    OhrtAgoText(3 * 3600 + 59 * 60, ago, sizeof(ago));
    CHECK("hours are not rounded up", strcmp(ago, "3h ago") == 0);
    OhrtAgoText(2 * 86400 + 5, ago, sizeof(ago));
    CHECK("days", strcmp(ago, "2d ago") == 0);
    OhrtAgoText(NAN, ago, sizeof(ago));
    CHECK("not a number is now", strcmp(ago, "now") == 0);

    double noted[] = {100, 250, 300, 900};
    double latest = -1;
    CHECK("with no export every note counts", OhrtCountAfter(noted, 4, 0, &latest) == 4 && latest == 900);
    CHECK("an export counts what came before it", OhrtCountAfter(noted, 4, 250, &latest) == 2 && latest == 900);
    CHECK("a later export leaves nothing to add", OhrtCountAfter(noted, 4, 900, &latest) == 0 && latest == 0);
    CHECK("no notes", OhrtCountAfter(noted, 0, 0, &latest) == 0 && latest == 0);

    long long stamps[] = {1763300000123, 1763300004500, 1763300009999};
    CHECK("a message already noted", OhrtNoted(stamps, 3, 1763300004500, 1));
    CHECK("the same message with its time rounded the other way", OhrtNoted(stamps, 3, 1763300000124, 1) && OhrtNoted(stamps, 3, 1763300009998, 1));
    CHECK("a message two milliseconds on is another", !OhrtNoted(stamps, 3, 1763300000125, 1));
    CHECK("a new message", !OhrtNoted(stamps, 3, 1763300020000, 1) && !OhrtNoted(stamps, 0, 1763300000123, 1));
    CHECK("an id has no slack", OhrtNoted(stamps, 3, 1763300004500, 0) && !OhrtNoted(stamps, 3, 1763300004501, 0));
    CHECK("an id boils down to the same number each time", OhrtIdNumber("30076214123456789012345678901234567") == OhrtIdNumber("30076214123456789012345678901234567"));
    CHECK("two ids to two numbers", OhrtIdNumber("30076214123456789012345678901234567") != OhrtIdNumber("30076214123456789012345678901234568"));
    CHECK("the number can be filed", OhrtIdNumber("mid.$cAAA") > 0 && OhrtIdNumber("") > 0 && OhrtIdNumber(NULL) > 0);

    char grouped[32];
    OhrtGroupDigits(12347, grouped, sizeof(grouped));
    CHECK("a count in full", strcmp(grouped, "12,347") == 0);
    OhrtGroupDigits(1234567, grouped, sizeof(grouped));
    CHECK("a count in the millions", strcmp(grouped, "1,234,567") == 0);
    OhrtGroupDigits(999, grouped, sizeof(grouped));
    CHECK("a count under a thousand", strcmp(grouped, "999") == 0);
    OhrtGroupDigits(0, grouped, sizeof(grouped));
    CHECK("no count", strcmp(grouped, "0") == 0);
    OhrtGroupDigits(-1000, grouped, sizeof(grouped));
    CHECK("a count that went down", strcmp(grouped, "-1,000") == 0);
    OhrtGroupDigits(-9223372036854775807LL - 1, grouped, sizeof(grouped));
    CHECK("the lowest count there is", strcmp(grouped, "-9,223,372,036,854,775,808") == 0);
    char small[6];
    OhrtGroupDigits(1234567, small, sizeof(small));
    CHECK("a count cut short to fit", strlen(small) == 5);

    CHECK("the name on its own", OhrtNameStandsAlone(' ', ' ', 'i'));
    CHECK("the name at the start and the end of a text", OhrtNameStandsAlone(' ', ' ', ' '));
    CHECK("the name before a full stop", OhrtNameStandsAlone(' ', '.', ' '));
    CHECK("the name with a possessive", OhrtNameStandsAlone(' ', '\'', 's'));
    CHECK("the name in quotes", OhrtNameStandsAlone('"', '"', ' '));
    CHECK("an address is not the name", !OhrtNameStandsAlone(' ', '.', 'c'));
    CHECK("a handle is not the name", !OhrtNameStandsAlone('@', ' ', ' '));
    CHECK("a path is not the name", !OhrtNameStandsAlone('/', '/', 'p'));
    CHECK("the end of an address is not the name", !OhrtNameStandsAlone('.', ' ', ' '));
    CHECK("a longer word is not the name", !OhrtNameStandsAlone(' ', 'm', 'e'));
    CHECK("the end of a longer word is not the name", !OhrtNameStandsAlone('y', ' ', ' '));
    CHECK("another of their apps keeps their name", OhrtNameIsTheirProduct(" for iPad"));
    CHECK("and so does one cut short", OhrtNameIsTheirProduct(" for iPa"));
    CHECK("ordinary words after the name do not", !OhrtNameIsTheirProduct(" is great") && !OhrtNameIsTheirProduct("") && !OhrtNameIsTheirProduct(" form"));

    CHECK("no budget never locks", !OhrtOverBudget(999999, 0, 0));
    CHECK("under budget", !OhrtOverBudget(29 * 60, 30, 0));
    CHECK("at budget", OhrtOverBudget(30 * 60, 30, 0));
    CHECK("an allowance that is behind lifts nothing", OhrtOverBudget(40 * 60, 30, 36 * 60));
    CHECK("a negative allowance is ignored", OhrtOverBudget(30 * 60, 30, -600));
    CHECK("an allowance that is not a number is ignored", OhrtOverBudget(30 * 60, 30, NAN));

    // "Five more minutes" has to lift the lock from wherever the count is.
    double allowed = OhrtAllowedAfterMore(30 * 60, 5);
    CHECK("at the budget, five more lifts it", allowed == 35 * 60 && !OhrtOverBudget(30 * 60, 30, allowed));
    CHECK("and it comes back", !OhrtOverBudget(35 * 60 - 1, 30, allowed) && OhrtOverBudget(35 * 60, 30, allowed));
    allowed = OhrtAllowedAfterMore(120 * 60, 5);
    CHECK("two hours in on a half hour budget, one tap lifts it", !OhrtOverBudget(120 * 60, 30, allowed));
    CHECK("and it holds for five minutes, no longer", !OhrtOverBudget(124 * 60, 30, allowed) && OhrtOverBudget(125 * 60, 30, allowed));
    CHECK("a budget raised afterwards does not stretch it", !OhrtOverBudget(124 * 60, 60, allowed) && OhrtOverBudget(125 * 60, 60, allowed));
    CHECK("a budget lowered afterwards does not cut it short", !OhrtOverBudget(124 * 60, 10, allowed));
    CHECK("a budget raised past the count lifts the lock by itself", !OhrtOverBudget(126 * 60, 180, allowed));
    allowed = OhrtAllowedAfterMore(31 * 60 + 20, 5);
    CHECK("part minutes are kept", allowed == 36 * 60 + 20);
    CHECK("a count below zero is taken as zero", OhrtAllowedAfterMore(-50, 5) == 5 * 60);
}

static void wall(void) {
    double newest;
    OhrtFeedItem feed[] = {
        {OhrtFeedOther, 0},   // stories tray
        {OhrtFeedPost, 500},
        {OhrtFeedPost, 400},
        {OhrtFeedTrailer, 0}, // a header for what follows
        {OhrtFeedPost, 300},
        {OhrtFeedPost, 200},
        {OhrtFeedTrailer, 0}, // spinner
    };
    size_t count = sizeof(feed) / sizeof(feed[0]);

    CHECK("nothing old keeps everything", OhrtWallKeep(feed, count, 100, &newest) == count && newest == 500);
    CHECK("cut before the first old post, with its header", OhrtWallKeep(feed, count, 300, &newest) == 3 && newest == 500);
    CHECK("a post taken exactly at the mark is old", OhrtWallKeep(feed, count, 400, &newest) == 2 && newest == 500);
    CHECK("everything old leaves the tray", OhrtWallKeep(feed, count, 500, &newest) == 1 && newest == 0);
    CHECK("an empty feed", OhrtWallKeep(feed, 0, 300, &newest) == 0 && newest == 0);

    OhrtFeedItem only_old[] = {{OhrtFeedTrailer, 0}, {OhrtFeedPost, 10}};
    CHECK("trailers before the only post go too", OhrtWallKeep(only_old, 2, 50, &newest) == 0 && newest == 0);

    // Not in time order: the cut is still at the first old post, and what
    // is newer but further down goes with it.
    OhrtFeedItem unordered[] = {{OhrtFeedPost, 500}, {OhrtFeedPost, 100}, {OhrtFeedPost, 450}};
    CHECK("out of order cuts at the first old post", OhrtWallKeep(unordered, 3, 300, &newest) == 1 && newest == 500);

    CHECK("the following feed is in time order", OhrtFeedInTimeOrder(feed, count));
    CHECK("an empty feed is in time order", OhrtFeedInTimeOrder(feed, 0));
    OhrtFeedItem ranked[] = {{OhrtFeedPost, 300}, {OhrtFeedPost, 900}, {OhrtFeedPost, 100}, {OhrtFeedPost, 700}, {OhrtFeedPost, 500},
                             {OhrtFeedPost, 800}, {OhrtFeedPost, 200}, {OhrtFeedPost, 600}};
    CHECK("a ranked feed is not", !OhrtFeedInTimeOrder(ranked, 8));
    OhrtFeedItem pinned[12];
    for (int index = 0; index < 12; index++) pinned[index] = (OhrtFeedItem){OhrtFeedPost, 1000 - index * 10};
    pinned[0].taken = 5;  // an old post pinned to the top
    CHECK("one pinned post in a dozen is put up with", OhrtFeedInTimeOrder(pinned, 12));
    pinned[4].taken = 2000;
    pinned[8].taken = 3000;
    CHECK("three out of order in a dozen are not", !OhrtFeedInTimeOrder(pinned, 12));
    OhrtFeedItem same[] = {{OhrtFeedPost, 500}, {OhrtFeedPost, 500}, {OhrtFeedPost, 400}};
    CHECK("two posts of the same second are in order", OhrtFeedInTimeOrder(same, 3));

    CHECK("a saved mark is used", OhrtWallMark(1234, 99999, 1000) == 1234);
    CHECK("no saved mark looks back from now", OhrtWallMark(0, 99999, 1000) == 98999);
}

static void follow_back(void) {
    unsigned empty = 0;
    CHECK("no more pages: whole", OhrtAfterPage(0, 0, 0, &empty, 1, 600) == OhrtScanWhole);
    CHECK("an empty list is whole", OhrtAfterPage(0, 0, 0, &empty, 1, 600) == OhrtScanWhole && empty == 0);
    CHECK("new users and more to come: go on", OhrtAfterPage(1, 0, 50, &empty, 1, 600) == OhrtScanGoOn && empty == 0);
    CHECK("one page with nothing new is forgiven", OhrtAfterPage(1, 50, 50, &empty, 2, 600) == OhrtScanGoOn && empty == 1);
    CHECK("and a second", OhrtAfterPage(1, 50, 50, &empty, 3, 600) == OhrtScanGoOn && empty == 2);
    CHECK("a third is not", OhrtAfterPage(1, 50, 50, &empty, 4, 600) == OhrtScanGiveUp);
    empty = 1;
    CHECK("new users forgive the earlier empty page", OhrtAfterPage(1, 50, 80, &empty, 3, 600) == OhrtScanGoOn && empty == 0);
    CHECK("too many pages", OhrtAfterPage(1, 50, 80, &empty, 600, 600) == OhrtScanGiveUp);
    empty = 1;
    CHECK("the last page may be empty", OhrtAfterPage(0, 50, 50, &empty, 4, 600) == OhrtScanWhole);

    CHECK("a failure out of the blue is a refusal", OhrtAfterFailure(0, 0, 3) == OhrtFailRefused);
    CHECK("a failure while away is retried", OhrtAfterFailure(1, 0, 3) == OhrtFailRetry);
    CHECK("and again", OhrtAfterFailure(1, 2, 3) == OhrtFailRetry);
    CHECK("but not for ever", OhrtAfterFailure(1, 3, 3) == OhrtFailInterrupted);

    CHECK("a full list is not short", !OhrtListLooksShort(2497, 2497));
    CHECK("a few missing are deactivated accounts", !OhrtListLooksShort(2480, 2497));
    CHECK("a tenth missing is still let through", !OhrtListLooksShort(2250, 2497));
    CHECK("half missing is short", OhrtListLooksShort(1200, 2497));
    CHECK("an unknown count says nothing", !OhrtListLooksShort(10, 0));
    CHECK("a small list missing a couple is not short", !OhrtListLooksShort(8, 12));
    CHECK("a small list mostly missing is short", OhrtListLooksShort(2, 30));

    CHECK("first refusal", OhrtRefusalWaitHours(1) == 12);
    CHECK("second refusal", OhrtRefusalWaitHours(2) == 24);
    CHECK("third refusal", OhrtRefusalWaitHours(3) == 48);
    CHECK("later refusals", OhrtRefusalWaitHours(4) == 72 && OhrtRefusalWaitHours(40) == 72);

    double three_hours = 3 * 3600, one_hour = 3600;
    CHECK("never checked: now", OhrtNextCheckAt(1000000, 0, 0, 0, three_hours, one_hour) == 0);
    CHECK("just checked: in three hours", OhrtNextCheckAt(1000000, 999000, 0, 0, three_hours, one_hour) == 999000 + three_hours);
    CHECK("checked long ago: now", OhrtNextCheckAt(1000000, 900000, 0, 0, three_hours, one_hour) == 0);
    CHECK("a cooldown outlasts the spacing", OhrtNextCheckAt(1000000, 999000, 0, 1050000, three_hours, one_hour) == 1050000);
    CHECK("a cooldown that has passed", OhrtNextCheckAt(1000000, 0, 0, 999999, three_hours, one_hour) == 0);
    CHECK("started and never finished: in an hour", OhrtNextCheckAt(1000000, 0, 999500, 0, three_hours, one_hour) == 999500 + one_hour);
    CHECK("an unfinished start long ago: now", OhrtNextCheckAt(1000000, 0, 990000, 0, three_hours, one_hour) == 0);
    CHECK("finished after it started: the longer wait", OhrtNextCheckAt(1000000, 999800, 999500, 0, three_hours, one_hour) == 999800 + three_hours);
}

// One process: what it does before it dies, and what it leaves stored.
typedef enum {
    DIES_LAUNCHING, DROPPED_IN_BACKGROUND, DIES_AT_THE_FRONT, FRONT_AFTER_BACKGROUND_DIES, SETTLES, FRONT_AFTER_BACKGROUND_SETTLES,
    LEFT_QUICKLY, PREWARMED_AND_DROPPED, PREWARMED_DIES_LAUNCHING, PREWARMED_SETTLES, LEFT_BEFORE_ACTIVE, BACKGROUND_THEN_LEFT,
} Life;

static long run(long stored, Life life, int *safe) {
    OhrtGuard guard;
    OhrtGuardStart(&guard, stored);
    if (safe) *safe = guard.safe;
    switch (life) {
        case DIES_LAUNCHING:
            break;
        case DROPPED_IN_BACKGROUND:
            OhrtGuardFinishedLaunching(&guard, 1);
            break;
        case DIES_AT_THE_FRONT:
            OhrtGuardFinishedLaunching(&guard, 0);
            OhrtGuardBecameActive(&guard);
            break;
        case FRONT_AFTER_BACKGROUND_DIES:
            OhrtGuardFinishedLaunching(&guard, 1);
            OhrtGuardBecameActive(&guard);
            break;
        case SETTLES:
            OhrtGuardFinishedLaunching(&guard, 0);
            OhrtGuardBecameActive(&guard);
            OhrtGuardSettle(&guard);
            break;
        case FRONT_AFTER_BACKGROUND_SETTLES:
            OhrtGuardFinishedLaunching(&guard, 1);
            OhrtGuardBecameActive(&guard);
            OhrtGuardSettle(&guard);
            break;
        case LEFT_QUICKLY:
            OhrtGuardFinishedLaunching(&guard, 0);
            OhrtGuardBecameActive(&guard);
            OhrtGuardLeft(&guard);
            break;
        case PREWARMED_AND_DROPPED:
            OhrtGuardNotAskedFor(&guard);
            break;
        case PREWARMED_DIES_LAUNCHING:
            OhrtGuardNotAskedFor(&guard);
            OhrtGuardLaunchingAtFront(&guard);
            break;
        case PREWARMED_SETTLES:
            OhrtGuardNotAskedFor(&guard);
            OhrtGuardLaunchingAtFront(&guard);
            OhrtGuardFinishedLaunching(&guard, 0);
            OhrtGuardBecameActive(&guard);
            OhrtGuardSettle(&guard);
            break;
        case LEFT_BEFORE_ACTIVE:
            OhrtGuardFinishedLaunching(&guard, 0);
            OhrtGuardLeft(&guard);
            break;
        case BACKGROUND_THEN_LEFT:
            OhrtGuardFinishedLaunching(&guard, 1);
            OhrtGuardLeft(&guard);
            break;
    }
    return guard.stored;
}

static void guard(void) {
    int safe;
    long stored;

    stored = run(0, SETTLES, &safe);
    CHECK("an ordinary start is not safe mode and leaves nothing", !safe && stored == 0);

    stored = run(0, DIES_LAUNCHING, &safe);
    CHECK("one death while launching is remembered", !safe && stored == 1);
    stored = run(stored, DIES_LAUNCHING, &safe);
    CHECK("a second one too, still not safe mode", !safe && stored == 2);
    stored = run(stored, SETTLES, &safe);
    CHECK("the third start is safe mode, and settling clears it", safe && stored == 0);
    run(stored, SETTLES, &safe);
    CHECK("the start after that is ordinary again", !safe);

    stored = run(run(0, DIES_AT_THE_FRONT, NULL), DIES_AT_THE_FRONT, NULL);
    run(stored, SETTLES, &safe);
    CHECK("two deaths at the front trip it", safe);

    stored = 0;
    for (int index = 0; index < 20; index++) stored = run(stored, DROPPED_IN_BACKGROUND, NULL);
    run(stored, SETTLES, &safe);
    CHECK("any number of background starts never trip it", !safe && stored == 0);

    stored = run(0, DIES_AT_THE_FRONT, NULL);
    stored = run(stored, DROPPED_IN_BACKGROUND, NULL);
    CHECK("a background start between two failures forgets neither", stored == 1);
    stored = run(stored, DIES_AT_THE_FRONT, NULL);
    run(stored, SETTLES, &safe);
    CHECK("so the second failure still trips it", safe);

    stored = run(run(0, FRONT_AFTER_BACKGROUND_DIES, NULL), FRONT_AFTER_BACKGROUND_DIES, NULL);
    run(stored, SETTLES, &safe);
    CHECK("dying at the front after a background start counts", stored == 2 && safe);
    CHECK("settling at the front after a background start clears", run(1, FRONT_AFTER_BACKGROUND_SETTLES, NULL) == 0);

    CHECK("leaving within the wait is not a failure", run(1, LEFT_QUICKLY, NULL) == 0);
    CHECK("nor is leaving before the app was ever at the front", run(1, LEFT_BEFORE_ACTIVE, NULL) == 0);
    CHECK("a background start that is told it left wipes nothing", run(1, BACKGROUND_THEN_LEFT, NULL) == 1);

    stored = 0;
    for (int index = 0; index < 20; index++) stored = run(stored, PREWARMED_AND_DROPPED, NULL);
    run(stored, SETTLES, &safe);
    CHECK("any number of prewarmed starts thrown away never trip it", !safe && stored == 0);
    CHECK("a prewarmed start between two failures forgets neither", run(1, PREWARMED_AND_DROPPED, NULL) == 1);
    stored = run(run(0, PREWARMED_DIES_LAUNCHING, NULL), PREWARMED_DIES_LAUNCHING, NULL);
    run(stored, SETTLES, &safe);
    CHECK("a prewarmed start that dies once it is launched counts", stored == 2 && safe);
    CHECK("a prewarmed start that settles clears", run(1, PREWARMED_SETTLES, NULL) == 0);
    CHECK("a death in safe mode keeps it tripped", run(2, DIES_LAUNCHING, &safe) == 3 && safe);
    CHECK("a nonsense stored value is treated as none", run(-5, DIES_LAUNCHING, &safe) == 1 && !safe);

    OhrtGuard twice;
    OhrtGuardStart(&twice, 0);
    CHECK("the wait starts on the first time at the front", OhrtGuardBecameActive(&twice) == 1);
    CHECK("and not again", OhrtGuardBecameActive(&twice) == 0);
    OhrtGuardSettle(&twice);
    OhrtGuardFinishedLaunching(&twice, 1);
    CHECK("a late launch notice does not unsettle", twice.stored == 0 && twice.settled);
}

static void unfollowers(void) {
    CHECK("a first reading close to the count is used", !OhrtFollowersShort(2480, 2498, 0, -1));
    CHECK("a first reading far under the count is short", OhrtFollowersShort(1200, 2498, 0, -1));
    CHECK("the same gap as last time is not short", !OhrtFollowersShort(2478, 2496, 2480, 18));
    CHECK("a few more behind the count is let through", !OhrtFollowersShort(2470, 2498, 2480, 18));
    CHECK("a page's worth behind the count is short", OhrtFollowersShort(2440, 2498, 2480, 18));
    CHECK("a list ahead of the count is not short", !OhrtFollowersShort(2500, 2498, 2480, 18));
    CHECK("a small account losing three is not short", !OhrtFollowersShort(37, 40, 40, 0));
    CHECK("a small account losing most is short", OhrtFollowersShort(12, 40, 40, 0));
    CHECK("no gap known yet falls back to the loose rule", !OhrtFollowersShort(2300, 2498, 2480, -1) && OhrtFollowersShort(2000, 2498, 2480, -1));
    CHECK("an empty list where there was one is short", OhrtFollowersShort(0, 2498, 2480, 18) && OhrtFollowersShort(0, 0, 2480, 18));
    CHECK("with no count, a list about as long as the last is used", !OhrtFollowersShort(2470, 0, 2480, 18));
    CHECK("with no count, a list well under the last is short", OhrtFollowersShort(1240, 0, 2480, 18) && OhrtFollowersShort(2450, 0, 2480, -1));
    CHECK("with no count and no list before, nothing can be said", !OhrtFollowersShort(10, 0, 0, -1));
    // A list cut a little shorter each time, against a count that stays put.
    CHECK("the first cut is within the slack", !OhrtFollowersShort(2456, 2498, 2480, 18));
    CHECK("the gap it is held to does not grow, so the second cut is short", OhrtFollowersShort(2432, 2498, 2456, 18));

    CHECK("three missing is believable", !OhrtTooManyMissing(3, 2480));
    CHECK("twenty missing is still believable", !OhrtTooManyMissing(20, 2480));
    CHECK("a hundred missing of 2,480 is doubted", !OhrtTooManyMissing(99, 2480) && OhrtTooManyMissing(100, 2480));
    CHECK("thirty missing of 300 is doubted", OhrtTooManyMissing(30, 300));
    CHECK("nobody missing is fine", !OhrtTooManyMissing(0, 0));
    CHECK("seven of eight missing is doubted", OhrtTooManyMissing(7, 8));
    CHECK("three of eight missing is believable", !OhrtTooManyMissing(3, 8));
    CHECK("four of forty missing is believable", !OhrtTooManyMissing(4, 40));

    double hour = 3600;
    CHECK("missing once is not settled", !OhrtMissingIsSettled(1, 1000, 1000 + 48 * hour, 6 * hour));
    CHECK("missing twice in quick succession is not settled", !OhrtMissingIsSettled(2, 1000, 1000 + hour, 6 * hour));
    CHECK("missing twice, hours apart, is settled", OhrtMissingIsSettled(2, 1000, 1000 + 7 * hour, 6 * hour));
    CHECK("no first time is not settled", !OhrtMissingIsSettled(3, 0, 1000 + 7 * hour, 6 * hour));

    // Readings of a small list, a day apart unless said.
    unsigned long long first[] = {10, 20, 30, 40, 50};
    unsigned long long without30[] = {10, 20, 40, 50};
    unsigned long long with60[] = {10, 20, 40, 50, 60};
    OhrtAbsent absent[16], settled[16];
    size_t absentCount = 0, settledCount = 0;
    double d = 24 * hour;

    size_t missing = OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("one account is newly missing", missing == 1 && absentCount == 1 && absent[0].account == 30);
    CHECK("missing from one reading names nobody", settledCount == 0);
    CHECK("it is remembered when it was last there", absent[0].lastSeen == 1 * d && absent[0].firstMissed == 2 * d && absent[0].needed == 2);

    missing = OhrtFollowersCompare(without30, 4, with60, 5, 2 * d, 3 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("a second reading without it settles it", settledCount == 1 && settled[0].account == 30 && absentCount == 0);
    CHECK("a new follower is nobody missing", missing == 0);
    CHECK("it is dated from when it was first missed", settled[0].firstMissed == 2 * d && settled[0].lastSeen == 1 * d);

    // A list that left someone out once.
    absentCount = 0;
    OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    OhrtFollowersCompare(without30, 4, first, 5, 2 * d, 3 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("an account that is back is let go and never named", absentCount == 0 && settledCount == 0);

    // Two readings close together.
    absentCount = 0;
    OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    OhrtFollowersCompare(without30, 4, without30, 4, 2 * d, 2 * d + hour, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("a second reading an hour later does not settle it", settledCount == 0 && absentCount == 1 && absent[0].misses == 2);
    OhrtFollowersCompare(without30, 4, without30, 4, 2 * d + hour, 3 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("a later one does", settledCount == 1 && absentCount == 0);

    // Many missing at once: the reading is doubted.
    unsigned long long big[60], thinned[30];
    for (int index = 0; index < 60; index++) big[index] = 100 + index;
    for (int index = 0; index < 30; index++) thinned[index] = 100 + index;
    OhrtAbsent many[64], gone[64];
    size_t manyCount = 0, goneCount = 0;
    missing = OhrtFollowersCompare(big, 60, thinned, 30, 1 * d, 2 * d, 6 * hour, 0, many, &manyCount, 64, gone, &goneCount, 64);
    CHECK("thirty of sixty missing at once need a third reading", missing == 30 && manyCount == 30 && many[0].needed == 3);
    OhrtFollowersCompare(thinned, 30, thinned, 30, 2 * d, 3 * d, 6 * hour, 0, many, &manyCount, 64, gone, &goneCount, 64);
    CHECK("the second reading does not settle them", goneCount == 0 && manyCount == 30);
    OhrtFollowersCompare(thinned, 30, thinned, 30, 3 * d, 4 * d, 6 * hour, 0, many, &manyCount, 64, gone, &goneCount, 64);
    CHECK("the third does", goneCount == 30 && manyCount == 0);

    // An account that needs three readings and is back at the third.
    OhrtAbsent slow[4] = {{30, 2 * d, 1 * d, 2, 3}};
    size_t slowCount = 1;
    OhrtFollowersCompare(without30, 4, first, 5, 3 * d, 4 * d, 6 * hour, 0, slow, &slowCount, 4, settled, &settledCount, 16);
    CHECK("one that needs three and comes back at the third is let go", slowCount == 0 && settledCount == 0);

    // Missing, with the list fallen behind the count by as many.
    absentCount = 0;
    OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 1, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("missing while the count stayed put needs a third reading", absentCount == 1 && absent[0].needed == 3);
    absentCount = 0;
    unsigned long long three_gone[] = {10, 20};
    OhrtFollowersCompare(first, 5, three_gone, 2, 1 * d, 2 * d, 6 * hour, 1, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("one left out among two who left makes all three wait", absentCount == 3 && absent[0].needed == 3 && absent[2].needed == 3);
    absentCount = 0;
    unsigned long long two_gone[] = {10, 20, 50};
    OhrtFollowersCompare(first, 5, two_gone, 3, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("missing while the count fell with them needs two", absentCount == 2 && absent[0].needed == 2 && absent[1].needed == 2);

    // The gap that later readings are held to.
    CHECK("the first gap is kept", OhrtGapKept(-1, 18, 0) == 18);
    CHECK("a wider gap with nobody missing or waiting is kept", OhrtGapKept(18, 25, 0) == 25);
    CHECK("a wider gap with someone missing is not", OhrtGapKept(18, 25, 3) == 18);
    CHECK("a narrower gap always is", OhrtGapKept(18, 7, 3) == 7);
    CHECK("a gap far wider than those missing explain is the count running ahead", OhrtGapKept(0, 30, 1) == 30);
    CHECK("no count leaves the gap as it was", OhrtGapKept(18, -1, 0) == 18);

    // Plans for a reading.
    OhrtReadingPlan plan = OhrtPlanReading(2478, 2496, 2480, 18, 0, 0);
    CHECK("a whole reading is used with no growth", plan.use && plan.growth == 0 && plan.shortRuns == 0);
    plan = OhrtPlanReading(2470, 2498, 2480, 18, 0, 0);
    CHECK("a reading a little behind is used and its growth passed on", plan.use && plan.growth == 10);
    plan = OhrtPlanReading(2470, 0, 2480, 18, 0, 0);
    CHECK("with no count the newly missing must wait for a third reading", plan.use && plan.growth > 0);
    plan = OhrtPlanReading(2440, 2498, 2480, 18, 0, 0);
    CHECK("a short reading is thrown away and counted", !plan.use && plan.shortRuns == 1 && plan.shortListed == 2440);
    plan = OhrtPlanReading(2441, 2498, 2480, 18, 1, 2440);
    CHECK("a second like it is thrown away too", !plan.use && plan.shortRuns == 2);
    plan = OhrtPlanReading(2439, 2498, 2480, 18, 2, 2441);
    CHECK("a third like it is used, doubted, and the gap left alone", plan.use && plan.growth > 0 && plan.gapBefore == 18 && plan.shortRuns == 0);
    plan = OhrtPlanReading(2300, 2498, 2480, 18, 2, 2441);
    CHECK("a third unlike them starts the count over", !plan.use && plan.shortRuns == 1);
    plan = OhrtPlanReading(50, 2498, 0, -1, 2, 50);
    CHECK("a list cut to a fraction is never used", !plan.use);
    plan = OhrtPlanReading(0, 2498, 2480, 18, 2, 0);
    CHECK("an empty list is never used", !plan.use);

    // One settling, one coming back and one newly missing, all at once.
    OhrtAbsent mixed[8] = {{30, 1 * d, 0.5 * d, 1, 2}, {40, 1 * d, 0.5 * d, 1, 2}};
    size_t mixedCount = 2;
    unsigned long long was[] = {10, 20, 50}, is[] = {10, 40, 50};
    missing = OhrtFollowersCompare(was, 3, is, 3, 1 * d, 2 * d, 6 * hour, 0, mixed, &mixedCount, 8, settled, &settledCount, 16);
    CHECK("one settles, one is back, one is new", settledCount == 1 && settled[0].account == 30 && mixedCount == 1 && mixed[0].account == 20 && mixed[0].misses == 1 && missing == 1);

    // A clock set back between readings.
    OhrtAbsent later[2] = {{30, 5 * d, 4 * d, 1, 2}};
    size_t laterCount = 1;
    OhrtFollowersCompare(without30, 4, without30, 4, 5 * d, 3 * d, 6 * hour, 0, later, &laterCount, 2, settled, &settledCount, 16);
    CHECK("a reading dated before the first miss does not settle it", settledCount == 0 && laterCount == 1);

    // The same reading put in twice changes nothing new.
    absentCount = 0;
    OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    missing = OhrtFollowersCompare(first, 5, without30, 4, 1 * d, 2 * d, 6 * hour, 0, absent, &absentCount, 16, settled, &settledCount, 16);
    CHECK("an account already waiting is not added twice", absentCount == 1 && settledCount == 0);

    // No room left to wait in.
    OhrtAbsent tight[1];
    size_t tightCount = 0;
    unsigned long long two[] = {10, 20};
    OhrtFollowersCompare(first, 5, two, 2, 1 * d, 2 * d, 6 * hour, 0, tight, &tightCount, 1, settled, &settledCount, 16);
    CHECK("more missing than there is room for does not overrun", tightCount == 1);

    CHECK("an id is found in a sorted list", OhrtAccountIn(first, 5, 10) && OhrtAccountIn(first, 5, 50) && OhrtAccountIn(first, 5, 30));
    CHECK("an id not in it is not", !OhrtAccountIn(first, 5, 35) && !OhrtAccountIn(first, 0, 10));

    double day = 24 * hour, now = 100 * day;
    CHECK("never read is due", OhrtFollowersDue(now, 0, 0, 2498, 0, 20 * hour, 7 * day));
    CHECK("read an hour ago is not due, whatever moved", !OhrtFollowersDue(now, now - hour, 2498, 2490, 1, 20 * hour, 7 * day));
    CHECK("a day on with the count moved is due", OhrtFollowersDue(now, now - day, 2498, 2497, 0, 20 * hour, 7 * day));
    CHECK("a day on with the count the same is not due", !OhrtFollowersDue(now, now - day, 2498, 2498, 0, 20 * hour, 7 * day));
    CHECK("a day on with someone waiting is due", OhrtFollowersDue(now, now - day, 2498, 2498, 1, 20 * hour, 7 * day));
    CHECK("a week on is due anyway", OhrtFollowersDue(now, now - 7 * day, 2498, 2498, 0, 20 * hour, 7 * day));
    CHECK("an unknown count does not make it due", !OhrtFollowersDue(now, now - day, 2498, 0, 0, 20 * hour, 7 * day));
    CHECK("a clock set back is not due", !OhrtFollowersDue(now, now + day, 2498, 2400, 1, 20 * hour, 7 * day));
    CHECK("no count from last time does not make it due", !OhrtFollowersDue(now, now - day, 0, 2498, 0, 20 * hour, 7 * day));
}

// Months of followers coming and going, read once a day through the same
// steps OhrtUnfollowed.m takes, with lists that come back wrong in the ways
// Instagram's are known to. What is checked is what matters: nobody who
// still follows stays named, and everybody who left gets named.
#define SIM_ROOM 2048

typedef struct {
    unsigned long long ids[SIM_ROOM];
    size_t count;
} SimSet;

static unsigned simSeed;

static unsigned sim_random(unsigned below) {
    simSeed = simSeed * 1664525u + 1013904223u;
    return below ? (simSeed >> 8) % below : 0;
}

static void sim_add(SimSet *set, unsigned long long id) {
    if (set->count >= SIM_ROOM || OhrtAccountIn(set->ids, set->count, id)) return;
    size_t at = set->count++;
    while (at > 0 && set->ids[at - 1] > id) {
        set->ids[at] = set->ids[at - 1];
        at--;
    }
    set->ids[at] = id;
}

static void sim_remove(SimSet *set, unsigned long long id) {
    size_t kept = 0;
    for (size_t index = 0; index < set->count; index++) {
        if (set->ids[index] != id) set->ids[kept++] = set->ids[index];
    }
    set->count = kept;
}

typedef struct {
    SimSet snapshot, events;
    int has;
    OhrtAbsent absent[SIM_ROOM];
    size_t absentCount;
    double readAt;
    long gap;
    int shortRuns;
    long shortListed;
} SimEngine;

// OhrtUnfollowedTake, step for step. Returns how many were named, and
// whether the reading was used.
static size_t sim_take(SimEngine *engine, const SimSet *list, long expected, double now, unsigned long long *named, int *used) {
    static OhrtAbsent settled[SIM_ROOM];
    long listed = (long)list->count, before = engine->has ? (long)engine->snapshot.count : 0;
    OhrtReadingPlan plan = OhrtPlanReading(listed, expected, before, engine->has ? engine->gap : -1, engine->shortRuns, engine->shortListed);
    engine->shortRuns = plan.shortRuns;
    engine->shortListed = plan.shortListed;
    *used = plan.use;
    if (!plan.use) return 0;
    size_t missing = 0, settledCount = 0;
    if (before > 0) {
        missing = OhrtFollowersCompare(engine->snapshot.ids, engine->snapshot.count, list->ids, list->count, engine->readAt, now, 6 * 3600, plan.growth, engine->absent,
                                       &engine->absentCount, SIM_ROOM, settled, &settledCount, SIM_ROOM);
        for (size_t index = 0; index < settledCount; index++) {
            named[index] = settled[index].account;
            sim_add(&engine->events, settled[index].account);
        }
    }
    for (size_t index = 0; index < list->count; index++) sim_remove(&engine->events, list->ids[index]);
    engine->snapshot = *list;
    engine->has = 1;
    engine->readAt = now;
    engine->gap = OhrtGapKept(plan.gapBefore, OhrtFollowersGap(listed, expected), missing + engine->absentCount);
    return settledCount;
}

typedef enum {
    SimClean,          // every list whole, the count fresh
    SimStaleCount,     // lists whole, the count only refreshed every 5 days
    SimNoCount,        // lists whole, no count to be had
    SimBigCut,         // 3 days in 10 the list loses its last 45 (of about 300)
    SimSmallCut,       // 3 days in 10 the list loses its last 12
    SimDrops,          // every day each follower has 1 chance in 200 of being left out
    SimCapped,         // the list is only ever its first 50
    SimTiny,           // five followers, lists whole
} SimMode;

typedef struct {
    long named, wrong, standingWrong, unnamed, usedReadings, namedTooSoon, overlap;
} SimTally;

static void sim_run(SimMode mode, unsigned seed, SimTally *tally) {
    static SimEngine engine;
    static SimSet truth, list;
    static int absentRuns[SIM_ROOM * 4];
    static int leftOn[SIM_ROOM * 4];
    // The last day each account was in a list that was used.
    static int seenOn[SIM_ROOM * 4];
    memset(seenOn, 0, sizeof(seenOn));
    memset(&engine, 0, sizeof(engine));
    memset(&truth, 0, sizeof(truth));
    memset(absentRuns, 0, sizeof(absentRuns));
    memset(leftOn, 0, sizeof(leftOn));
    simSeed = seed * 2654435761u + 12345u;
    unsigned long long next = 1;
    long start = mode == SimTiny ? 5 : 300, ghosts = mode == SimTiny ? 0 : 7, shownCount = 0;
    for (long index = 0; index < start; index++) sim_add(&truth, next++);
    const int days = 120;
    for (int day = 1; day <= days; day++) {
        // People leave, come, and now and then come back.
        unsigned leaving = sim_random(10) == 0 ? 0 : sim_random(3);
        if (mode != SimTiny && sim_random(60) == 0) leaving = (unsigned)truth.count / 8;
        if (mode == SimTiny) leaving = sim_random(6) == 0;
        for (unsigned index = 0; index < leaving && truth.count > 2; index++) {
            unsigned long long id = truth.ids[sim_random((unsigned)truth.count)];
            sim_remove(&truth, id);
            leftOn[id] = day;
        }
        unsigned coming = mode == SimTiny ? sim_random(5) == 0 : sim_random(4);
        for (unsigned index = 0; index < coming && next < SIM_ROOM * 4 - 1; index++) sim_add(&truth, next++);
        if (sim_random(15) == 0 && next > 20) {
            unsigned long long id = 1 + sim_random((unsigned)next - 1);
            if (leftOn[id]) {
                sim_add(&truth, id);
                leftOn[id] = 0;
            }
        }

        // What Instagram hands over.
        list = truth;
        int whole = 1;
        if ((mode == SimBigCut || mode == SimSmallCut) && sim_random(10) < 3) {
            size_t cut = mode == SimBigCut ? 45 : 12;
            list.count = list.count > cut ? list.count - cut : 0;
            whole = 0;
        } else if (mode == SimDrops) {
            for (size_t index = 0; index < truth.count; index++) {
                if (sim_random(200) == 0) {
                    sim_remove(&list, truth.ids[index]);
                    whole = 0;
                }
            }
        } else if (mode == SimCapped) {
            list.count = list.count > 50 ? 50 : list.count;
            whole = 0;
        }
        long count = (long)truth.count + ghosts;
        if (mode == SimStaleCount) {
            if (day % 5 == 1) shownCount = count;
            count = shownCount;
        } else if (mode == SimNoCount) {
            count = 0;
        }

        static unsigned long long named[SIM_ROOM];
        int used = 0;
        size_t settled = sim_take(&engine, &list, count, day * 86400.0, named, &used);
        if (!used) continue;
        tally->usedReadings++;
        // How many used readings in a row each account has been missing from.
        for (unsigned long long id = 1; id < next; id++) {
            int listedNow = OhrtAccountIn(list.ids, list.count, id);
            absentRuns[id] = listedNow ? 0 : absentRuns[id] + 1;
            if (listedNow) seenOn[id] = day;
        }
        for (size_t index = 0; index < settled; index++) {
            tally->named++;
            if (absentRuns[named[index]] < 2) tally->namedTooSoon++;
            if (OhrtAccountIn(truth.ids, truth.count, named[index])) tally->wrong++;
        }
        // Nobody in the list just used is left named or waiting.
        for (size_t index = 0; index < engine.events.count; index++) tally->overlap += OhrtAccountIn(list.ids, list.count, engine.events.ids[index]);
        for (size_t index = 0; index < engine.absentCount; index++) tally->overlap += OhrtAccountIn(list.ids, list.count, engine.absent[index].account);
        // After a whole list, nobody who still follows is named.
        if (whole) {
            for (size_t index = 0; index < engine.events.count; index++) tally->standingWrong += OhrtAccountIn(truth.ids, truth.count, engine.events.ids[index]);
        }
    }
    // Everyone who left a good while ago and stayed away has been named.
    for (unsigned long long id = 1; id < next; id++) {
        // (Not those who came and went between two readings that were used:
        // they were never seen.)
        if (leftOn[id] && seenOn[id] && leftOn[id] <= days - 25 && !OhrtAccountIn(engine.events.ids, engine.events.count, id)) tally->unnamed++;
    }
}

static void unfollowers_simulated(void) {
    const char *names[] = {"clean", "stale count", "no count", "big cuts", "small cuts", "drops", "capped", "tiny"};
    for (int mode = SimClean; mode <= SimTiny; mode++) {
        SimTally tally = {0, 0, 0, 0, 0, 0, 0};
        for (unsigned seed = 1; seed <= 60; seed++) sim_run((SimMode)mode, seed, &tally);
        if (getenv("OHRT_SIM_SHOW")) {
            printf("  %-12s used %ld readings, named %ld, wrong %ld, wrong after a whole list %ld, never named %ld\n", names[mode], tally.usedReadings, tally.named, tally.wrong,
                   tally.standingWrong, tally.unnamed);
        }
        CHECK("nobody is named before missing two used readings", tally.namedTooSoon == 0);
        CHECK("nobody in a list that was used stays named or waiting", tally.overlap == 0);
        CHECK("nobody who still follows is named once a whole list is in", tally.standingWrong == 0);
        // Small cuts can still name someone when the very same cut comes
        // back reading after reading; the rest never do.
        if (mode != SimSmallCut) CHECK("nobody who still follows is ever named", tally.wrong == 0);
        if (mode == SimCapped) {
            CHECK("a capped list is never used and names nobody", tally.usedReadings == 0 && tally.named == 0);
        } else {
            CHECK("everyone who left and stayed away is named", tally.unnamed == 0);
            CHECK("readings are used", tally.usedReadings > 60 * 30);
        }
    }
}

int main(void) {
    time_budget();
    wall();
    follow_back();
    unfollowers();
    unfollowers_simulated();
    guard();
    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("logic: all passed\n");
    return 0;
}
