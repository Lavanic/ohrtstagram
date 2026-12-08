// The decisions our features make, as plain C with nothing of UIKit or
// Instagram in it, so ohrt/tests/logic_test.c can run them on the build
// machine. The files that use them only fetch the inputs and act on the
// answer.
#ifndef OHRT_LOGIC_H
#define OHRT_LOGIC_H

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// Time budget

// "47m" or "1h 05m".
static inline void OhrtDurationText(double seconds, char *text, size_t size) {
    long minutes = seconds > 0 ? lround(seconds / 60.0) : 0;
    if (minutes < 60) snprintf(text, size, "%ldm", minutes);
    else snprintf(text, size, "%ldh %02ldm", minutes / 60, minutes % 60);
}

// How much of the time since the last tick counts as time in the app. A gap
// longer than two ticks means the app was suspended in between.
static inline double OhrtCountedTime(double elapsed, double tick) {
    if (!(elapsed > 0)) return 0;
    return elapsed > tick * 2 ? tick * 2 : elapsed;
}

// Whether the lock screen should be up. A budget of zero is no budget.
// `allowedUntil` is what "five more minutes" leaves behind: the point in
// today's count, in seconds, up to which the lock stays down. It is a point
// in the count and not an amount on top of the budget, so changing the
// budget afterwards does not stretch it.
static inline int OhrtOverBudget(double spentSeconds, long budgetMinutes, double allowedUntil) {
    if (budgetMinutes <= 0) return 0;
    if (spentSeconds < (double)budgetMinutes * 60.0) return 0;
    return !(spentSeconds < allowedUntil);
}

// What "five more minutes" sets that point to: `step` minutes past the time
// already spent, however far past the budget that is.
static inline double OhrtAllowedAfterMore(double spentSeconds, long step) {
    return (spentSeconds > 0 ? spentSeconds : 0) + (double)step * 60.0;
}

// Facts on a profile

// "now", "45m ago", "3h ago", "2d ago".
static inline void OhrtAgoText(double seconds, char *text, size_t size) {
    if (!(seconds >= 60)) snprintf(text, size, "now");
    else if (seconds < 3600) snprintf(text, size, "%ldm ago", (long)(seconds / 60));
    else if (seconds < 86400) snprintf(text, size, "%ldh ago", (long)(seconds / 3600));
    else snprintf(text, size, "%ldd ago", (long)(seconds / 86400));
}

// How many of the times noted for something fall after `after`, which is
// when the export that already counts the earlier ones was made (0 when
// there is no export). `latest` is set to the last of those, or 0.
static inline size_t OhrtCountAfter(const double *times, size_t count, double after, double *latest) {
    size_t counted = 0;
    *latest = 0;
    for (size_t index = 0; index < count; index++) {
        if (!(times[index] > after)) continue;
        counted++;
        if (times[index] > *latest) *latest = times[index];
    }
    return counted;
}

// 12347 as "12,347", the way a count is written out in full.
static inline void OhrtGroupDigits(long long count, char *text, size_t size) {
    char digits[24];
    unsigned long long magnitude = count < 0 ? 0ULL - (unsigned long long)count : (unsigned long long)count;
    snprintf(digits, sizeof(digits), "%llu", magnitude);
    size_t length = strlen(digits), at = 0;
    if (count < 0 && at + 1 < size) text[at++] = '-';
    for (size_t index = 0; index < length && at + 1 < size; index++) {
        if (index && (length - index) % 3 == 0) {
            text[at++] = ',';
            if (at + 1 >= size) break;
        }
        text[at++] = digits[index];
    }
    if (size) text[at < size ? at : size - 1] = 0;
}

// Messages
//
// A message is kept as two numbers: its time in milliseconds since 1970,
// and its id boiled down to one number. It has been noted before if either
// is on file. The id alone would do, but for a conversation that is moved
// to other servers and has its messages renumbered. The time alone would
// do, but for a message whose time is corrected after it is sent. The same
// time can also be read rounded either way, hence the slack.
static inline int OhrtNoted(const long long *noted, size_t count, long long value, long long slack) {
    for (size_t index = 0; index < count; index++) {
        long long apart = noted[index] - value;
        if (apart >= -slack && apart <= slack) return 1;
    }
    return 0;
}

// FNV-1a, kept positive so that it can be filed as a whole number.
static inline long long OhrtIdNumber(const char *id) {
    unsigned long long hash = 14695981039346656037ULL;
    for (const unsigned char *at = (const unsigned char *)id; at && *at; at++) hash = (hash ^ *at) * 1099511628211ULL;
    return (long long)(hash & 0x7fffffffffffffffULL);
}

// The app's name in its text
//
// Whether "Instagram", found in a piece of text, stands there as the app's
// name, given the character before it and the two after it (a space where
// there is none). It does not when it is part of a longer word, of an
// address ("Instagram.com") or of a handle or path ("@Instagram").
static inline int OhrtIsLetterOrDigit(unsigned c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static inline int OhrtNameStandsAlone(unsigned before, unsigned after, unsigned next) {
    if (OhrtIsLetterOrDigit(before) || before == '@' || before == '/' || before == '.') return 0;
    if (OhrtIsLetterOrDigit(after)) return 0;
    if (after == '.' && OhrtIsLetterOrDigit(next)) return 0;
    return 1;
}

// Whether the words after "Instagram" make it the name of something of
// Instagram's own, which is not ours to rename: "Instagram for iPad" is
// another app, and calling it ours would mislead.
static inline int OhrtNameIsTheirProduct(const char *after) {
    return strncmp(after, " for ", 5) == 0;
}

// Caught up wall

typedef enum {
    OhrtFeedOther,    // the stories tray and anything else that is not a post
    OhrtFeedPost,     // a post, with the time it was taken
    OhrtFeedTrailer,  // a spinner, a group header, Instagram's own end marker
} OhrtFeedKind;

typedef struct {
    OhrtFeedKind kind;
    double taken;
} OhrtFeedItem;

// How many items of the feed to keep: everything before the first post taken
// at or before `mark`, less any trailers left dangling at the end. Equal to
// `count` when no post is that old. `newest` is set to the time of the
// newest post kept, or 0 when none is.
static inline size_t OhrtWallKeep(const OhrtFeedItem *items, size_t count, double mark, double *newest) {
    size_t end = count;
    *newest = 0;
    for (size_t index = 0; index < count; index++) {
        if (items[index].kind != OhrtFeedPost) continue;
        if (items[index].taken <= mark) {
            end = index;
            break;
        }
        if (items[index].taken > *newest) *newest = items[index].taken;
    }
    if (end == count) return count;
    while (end > 0 && items[end - 1].kind == OhrtFeedTrailer) end--;
    return end;
}

// Whether the posts are newest first, give or take: a post that is newer
// than the one before it is out of order, and one in ten of those is put up
// with (a pinned post, two posted in the same second). The wall only makes
// sense for a feed in time order, and a ranked feed fails this at once.
static inline int OhrtFeedInTimeOrder(const OhrtFeedItem *items, size_t count) {
    size_t posts = 0, outOfOrder = 0;
    double previous = 0;
    for (size_t index = 0; index < count; index++) {
        if (items[index].kind != OhrtFeedPost) continue;
        if (posts > 0 && items[index].taken > previous) outOfOrder++;
        previous = items[index].taken;
        posts++;
    }
    return outOfOrder * 10 <= posts;
}

// The mark a visit starts with: where the wall was last reached, or, with no
// history, a fixed stretch back from now.
static inline double OhrtWallMark(double saved, double now, double firstWindow) {
    return saved > 0 ? saved : now - firstWindow;
}

// Follow back

typedef enum {
    OhrtScanGoOn,      // ask for the next page
    OhrtScanWhole,     // the list is complete
    OhrtScanGiveUp,    // the list cannot be trusted to be complete
} OhrtScanStep;

// What to do after a page of a list has arrived. `emptyPages` counts pages
// in a row that brought nothing new and is updated here. One or two of
// those are forgiven: the fetcher can report the same page more than once.
static inline OhrtScanStep OhrtAfterPage(int moreAvailable, size_t usersBefore, size_t usersAfter, unsigned *emptyPages,
                                         unsigned pages, unsigned maxPages) {
    if (!moreAvailable) return OhrtScanWhole;
    *emptyPages = usersAfter == usersBefore ? *emptyPages + 1 : 0;
    if (*emptyPages >= 3 || pages >= maxPages) return OhrtScanGiveUp;
    return OhrtScanGoOn;
}

typedef enum {
    OhrtFailRetry,        // ask for the same page again
    OhrtFailInterrupted,  // give up, and blame nobody
    OhrtFailRefused,      // Instagram would not answer
} OhrtFailure;

// What a page that failed, or never came, means. `interrupted` says the app
// left the screen or the connection dropped while it was awaited; that is
// worth a few more tries and is not held against the account.
static inline OhrtFailure OhrtAfterFailure(int interrupted, unsigned retries, unsigned maxRetries) {
    if (!interrupted) return OhrtFailRefused;
    return retries < maxRetries ? OhrtFailRetry : OhrtFailInterrupted;
}

// Whether a list that was read is short of what Instagram says it holds by
// more than deleted and deactivated accounts would explain.
static inline int OhrtListLooksShort(long read, long expected) {
    return expected > 0 && read < expected - expected / 10 - 5;
}

// Hours to wait after Instagram has refused a check `failures` times running.
static inline double OhrtRefusalWaitHours(long failures) {
    if (failures <= 1) return 12;
    if (failures == 2) return 24;
    if (failures == 3) return 48;
    return 72;
}

// When the next check may start, or 0 if it may start now. A check that
// finished is spaced from the next by `betweenChecks`. One that was started
// and never finished (interrupted, or the app was closed) has still read
// part of the lists, so it is spaced too, by the shorter `betweenStarts`.
static inline double OhrtNextCheckAt(double now, double checkedAt, double startedAt, double cooldownUntil,
                                     double betweenChecks, double betweenStarts) {
    double at = cooldownUntil;
    if (checkedAt > 0 && checkedAt + betweenChecks > at) at = checkedAt + betweenChecks;
    if (startedAt > 0 && startedAt + betweenStarts > at) at = startedAt + betweenStarts;
    return at > now ? at : 0;
}

// Unfollowers
//
// Who stopped following you is worked out by holding one reading of your
// followers list against the last. A list can come back with people left
// out, and anyone left out would be named as having unfollowed, so a
// reading is only used when it holds up, and a missing account is only
// named once it is settled.

// Whether a followers list that was read to its end still came back short.
// Instagram's own count runs a little ahead of what the list holds
// (accounts it counts and does not list). `gapBefore` is the smallest that
// gap has been at a reading nobody was missing from, or -1 when there has
// been none. A reading may fall behind the count by 1 in 100, or 10, more
// than that; the first reading is held to the loose rule above. With no
// count to go by, the list is held against the last one instead. An empty
// list where there was one is always short.
static inline int OhrtFollowersShort(long listed, long expected, long listedBefore, long gapBefore) {
    if (listedBefore > 0 && listed <= 0) return 1;
    if (expected <= 0) {
        if (listedBefore <= 0) return 0;
        long room = listedBefore / 100 > 10 ? listedBefore / 100 : 10;
        return listed < listedBefore - room;
    }
    if (listedBefore <= 0 || gapBefore < 0) return OhrtListLooksShort(listed, expected);
    long slack = expected / 100 > 10 ? expected / 100 : 10;
    return expected - listed > gapBefore + slack;
}

// Whether so many are missing at once that the reading is doubted, not the
// people: more than 1 in 25 of the last list, or 20, or more than a
// quarter of a small one.
static inline int OhrtTooManyMissing(long missing, long listedBefore) {
    long most = listedBefore / 25 > 20 ? listedBefore / 25 : 20;
    return missing > most || (missing > 3 && missing * 4 > listedBefore);
}

// Whether an account missing from the list is settled as gone from it: it
// was missing from two whole readings at least `apart` seconds apart. One
// reading alone is not enough, and an account that turns up again in
// between starts over.
static inline int OhrtMissingIsSettled(int misses, double firstMissedAt, double now, double apart) {
    return misses >= 2 && firstMissedAt > 0 && now - firstMissedAt >= apart;
}

// An account that was in the last list and is missing from this one, kept
// until it is settled or turns up again.
typedef struct {
    unsigned long long account;
    double firstMissed;  // the reading it was first missing from
    double lastSeen;     // the reading it was last in
    int misses;          // whole readings it has been missing from
    int needed;          // how many it takes to settle it
} OhrtAbsent;

static inline int OhrtAccountIn(const unsigned long long *sorted, size_t count, unsigned long long account) {
    size_t low = 0, high = count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (sorted[middle] == account) return 1;
        if (sorted[middle] < account) low = middle + 1;
        else high = middle;
    }
    return 0;
}

// Holds a whole reading of the followers list against the last one. Both
// are account ids in rising order. `absent` holds the accounts waiting to
// be settled and is brought up to date in place: one that is back in the
// list is let go, one still missing is counted again, and one newly
// missing is added. Those now settled are moved to `settled`. The newly
// missing need a third reading when there are more of them than is
// believable, or when the list fell any further behind Instagram's count
// (`gapGrowth` above 0): people who unfollow take the count down with
// them, people left out of a list do not, and one left out among several
// who did leave must not be settled with them.
// Returns how many were newly missing.
static inline size_t OhrtFollowersCompare(const unsigned long long *before, size_t beforeCount, const unsigned long long *now, size_t nowCount,
                                          double readBefore, double readNow, double apart, long gapGrowth, OhrtAbsent *absent, size_t *absentCount,
                                          size_t absentRoom, OhrtAbsent *settled, size_t *settledCount, size_t settledRoom) {
    size_t kept = 0;
    *settledCount = 0;
    for (size_t index = 0; index < *absentCount; index++) {
        OhrtAbsent one = absent[index];
        if (OhrtAccountIn(now, nowCount, one.account)) continue;
        one.misses++;
        if (one.misses >= one.needed && OhrtMissingIsSettled(one.misses, one.firstMissed, readNow, apart)) {
            if (*settledCount < settledRoom) settled[(*settledCount)++] = one;
            continue;
        }
        absent[kept++] = one;
    }
    size_t missing = 0;
    for (size_t index = 0; index < beforeCount; index++) missing += !OhrtAccountIn(now, nowCount, before[index]);
    int needed = OhrtTooManyMissing((long)missing, (long)beforeCount) || (missing > 0 && gapGrowth > 0) ? 3 : 2;
    // Only those that were waiting before this reading can already be
    // there; the ones added below are each in `before` once.
    size_t waitingBefore = kept;
    for (size_t index = 0; index < beforeCount && kept < absentRoom; index++) {
        if (OhrtAccountIn(now, nowCount, before[index])) continue;
        int waiting = 0;
        for (size_t other = 0; other < waitingBefore && !waiting; other++) waiting = absent[other].account == before[index];
        if (waiting) continue;
        OhrtAbsent one = {before[index], readNow, readBefore, 1, needed};
        absent[kept++] = one;
    }
    *absentCount = kept;
    return missing;
}

// What to do with a reading that was read to its end, before it is held
// against the last one.
typedef struct {
    int use;          // 0: thrown away, the last list stays
    long gapBefore;   // the gap it was judged by, -1 when there was none
    long growth;      // what OhrtFollowersCompare is given as gapGrowth
    int shortRuns;    // short readings in a row, to be kept
    long shortListed; // the size of the last short one, to be kept
} OhrtReadingPlan;

// The gap between Instagram's count and the list, or -1 with no count.
static inline long OhrtFollowersGap(long listed, long expected) {
    if (expected <= 0) return -1;
    return expected > listed ? expected - listed : 0;
}

// A short reading is thrown away. But the count it is held to is only as
// fresh as the app's last look at your own profile, and if that has gone
// stale every reading would be short for good. So when three short
// readings in a row agree with each other (to within 1 in 100, or 10), it
// is the count that is taken to be off: the third is used, with everyone
// newly missing made to wait for a third reading. The gap later readings
// are held to is left where it was, so a list that keeps coming back cut
// is used one time in three at most. An empty list is never used this
// way, nor one far under the count.
static inline OhrtReadingPlan OhrtPlanReading(long listed, long expected, long listedBefore, long gapBefore, int shortRuns, long shortListed) {
    OhrtReadingPlan plan = {1, gapBefore, 0, 0, 0};
    long gap = OhrtFollowersGap(listed, expected);
    if (!OhrtFollowersShort(listed, expected, listedBefore, gapBefore)) {
        // With no count to go by, nothing says the list is whole, so
        // everyone newly missing waits for a third reading.
        plan.growth = gap >= 0 && gapBefore >= 0 ? gap - gapBefore : listedBefore + 1;
        return plan;
    }
    long room = listed / 100 > 10 ? listed / 100 : 10;
    long apart = listed > shortListed ? listed - shortListed : shortListed - listed;
    plan.shortRuns = shortRuns > 0 && shortListed > 0 && apart <= room ? shortRuns + 1 : 1;
    plan.shortListed = listed;
    // Only a list that is still most of what Instagram counts: one cut to
    // a fraction (Instagram caps some accounts' lists) is never used.
    if (plan.shortRuns < 3 || listed <= 0 || OhrtListLooksShort(listed, expected)) {
        plan.use = 0;
        return plan;
    }
    plan.shortRuns = 0;
    plan.shortListed = 0;
    plan.growth = listedBefore + 1;
    return plan;
}

// The gap the next reading is held to. It starts with the first reading
// and afterwards moves when nobody is missing or waiting, or downwards: a
// list that lost people must not make the next loss look normal. It also
// moves when it grew by more than those missing could explain (by 10
// more), which is Instagram's count having run ahead, not a cut list.
static inline long OhrtGapKept(long gapBefore, long gap, size_t missingOrWaiting) {
    if (gap < 0) return gapBefore;
    return gapBefore < 0 || missingOrWaiting == 0 || gap < gapBefore || gap - gapBefore > (long)missingOrWaiting + 10 ? gap : gapBefore;
}

// Whether to read the list again without being asked. Never sooner than
// `least` after the last reading. After that: when an account is waiting
// for its second look, when Instagram's count of your followers has moved,
// or when the last reading is older than `most`.
static inline int OhrtFollowersDue(double now, double readAt, long countThen, long countNow, int waiting, double least, double most) {
    if (readAt <= 0) return 1;
    if (now < readAt || now - readAt < least) return 0;
    if (waiting) return 1;
    if (countNow > 0 && countThen > 0 && countNow != countThen) return 1;
    return now - readAt >= most;
}

// Launch guard
//
// Counts starts that did not settle, so that after two in a row the next one
// can run with every switch off. `stored` is the number kept between runs;
// whoever drives this writes it out whenever it changes.
//
// A start that did not settle is a process that died before it finished
// launching, or within a while of first coming to the front. A process
// started in the background and dropped there is neither, and nor is one
// iOS started ahead of time ("prewarmed") and then threw away.
typedef struct {
    long stored;
    long before;    // what was stored when this process started
    int safe;       // this run has every switch off
    int counted;    // this run is in `stored` as one that has not settled
    int settled;
    int wasActive;
} OhrtGuard;

static inline void OhrtGuardStart(OhrtGuard *guard, long stored) {
    if (stored < 0) stored = 0;
    guard->before = stored;
    guard->safe = stored >= 2;
    guard->stored = stored + 1;
    guard->counted = 1;
    guard->settled = 0;
    guard->wasActive = 0;
}

static inline void OhrtGuardSettle(OhrtGuard *guard) {
    if (guard->settled) return;
    guard->settled = 1;
    guard->stored = 0;
}

// The process turns out not to be a start the user asked for: it was
// prewarmed, or it finished launching in the background. It stops counting
// against the app unless it comes to the front after all.
static inline void OhrtGuardNotAskedFor(OhrtGuard *guard) {
    if (guard->wasActive || guard->settled) return;
    guard->stored = guard->before;
    guard->counted = 0;
}

static inline void OhrtGuardFinishedLaunching(OhrtGuard *guard, int inBackground) {
    if (inBackground) OhrtGuardNotAskedFor(guard);
}

// The app is being launched at the front: a prewarmed process that was not
// counting starts to.
static inline void OhrtGuardLaunchingAtFront(OhrtGuard *guard) {
    if (guard->counted || guard->settled) return;
    guard->stored = guard->before + 1;
    guard->counted = 1;
}

// Returns 1 the first time the app comes to the front in this process,
// which is when the wait for it to settle begins.
static inline int OhrtGuardBecameActive(OhrtGuard *guard) {
    if (guard->wasActive) return 0;
    guard->wasActive = 1;
    OhrtGuardLaunchingAtFront(guard);
    return 1;
}

// The app went to the background or was closed the ordinary way, which is
// not a crash, however soon. A process that was not counting (prewarmed, or
// started in the background) has nothing to settle and must not wipe what
// earlier starts left.
static inline void OhrtGuardLeft(OhrtGuard *guard) {
    if (guard->counted) OhrtGuardSettle(guard);
}

#endif
