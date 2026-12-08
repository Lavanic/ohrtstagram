// Who stopped following you.
//
// Instagram never says. It is worked out by reading your followers list
// about once a day (the reader and its spacing rules are OhrtFollowBack.m's)
// and holding each reading against the last. A list can come back with
// people left out, and anyone left out would be named, so the rules in
// OhrtLogic.h apply: a reading is used only when it was read to its end and
// is not short of Instagram's own count, and an account is named only after
// it has been missing from two readings hours apart. One that turns up
// again in between is never named.
//
// A reading is made without being asked only when the calico jack tab is
// opened, at most once in 20 hours, and then only if Instagram's count of
// your followers has moved, someone is waiting for a second look, or a week
// has passed. What is kept is account ids and usernames, in a file of the
// app's own on this phone.
#import "Ohrt.h"
#import "OhrtLogic.h"

NSString *const kOhrtUnfollowedKey = @"ohrt_unfollowed";
NSString *const kOhrtUnfollowedChangedNotification = @"OhrtUnfollowedChanged";

static const NSTimeInterval kOhrtSettleApart = 6 * 60 * 60;
static const NSTimeInterval kOhrtReadLeast = 20 * 60 * 60;
static const NSTimeInterval kOhrtReadMost = 7 * 24 * 60 * 60;
static const NSTimeInterval kOhrtReadWhenAsked = 3 * 60 * 60;
static const NSUInteger kOhrtEventsKept = 300;

// Main thread only.
static NSString *gOhrtUnfollowedAccount;
static NSMutableDictionary *gOhrtUnfollowedKept;
static NSUInteger gOhrtUnfollowedReading;
static BOOL gOhrtUnfollowedBusy;
static NSString *gOhrtUnfollowedProblem;

static NSString *OhrtUnfollowedAccount(void) {
    return [OhrtCall(OhrtCall(OhrtCurrentSession(), @"user"), @"pk") description];
}

static long OhrtUnfollowedCountNow(void) {
    id count = OhrtCall(OhrtCall(OhrtCurrentSession(), @"user"), @"followerCount");
    return [count respondsToSelector:@selector(integerValue)] ? (long)[count integerValue] : 0;
}

static NSString *OhrtUnfollowedPath(NSString *account) {
    NSString *folder = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject stringByAppendingPathComponent:@"ohrt"];
    [[NSFileManager defaultManager] createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
    return [folder stringByAppendingPathComponent:[NSString stringWithFormat:@"followers-%@.plist", account]];
}

// What is kept for the account: the last list, who is waiting, who has been
// named. A file that cannot be read as that is treated as no file.
static NSMutableDictionary *OhrtUnfollowedLoad(NSString *account) {
    if (!account.length) return nil;
    if (gOhrtUnfollowedKept && [account isEqualToString:gOhrtUnfollowedAccount]) return gOhrtUnfollowedKept;
    NSDictionary *saved = [NSDictionary dictionaryWithContentsOfFile:OhrtUnfollowedPath(account)];
    NSMutableDictionary *kept = [NSMutableDictionary dictionary];
    if ([saved isKindOfClass:[NSDictionary class]]) {
        if ([saved[@"followers"] isKindOfClass:[NSDictionary class]]) kept[@"followers"] = saved[@"followers"];
        if ([saved[@"waiting"] isKindOfClass:[NSDictionary class]]) kept[@"waiting"] = saved[@"waiting"];
        if ([saved[@"events"] isKindOfClass:[NSArray class]]) kept[@"events"] = saved[@"events"];
        for (NSString *key in @[ @"readAt", @"triedAt", @"brokeAt", @"firstAt", @"expected", @"listed" ]) {
            if ([saved[key] isKindOfClass:[NSNumber class]]) kept[key] = saved[key];
        }
    }
    gOhrtUnfollowedAccount = [account copy];
    gOhrtUnfollowedKept = kept;
    gOhrtUnfollowedProblem = nil;
    return kept;
}

static void OhrtUnfollowedSave(void) {
    if (!gOhrtUnfollowedKept || !gOhrtUnfollowedAccount.length) return;
    if (![gOhrtUnfollowedKept writeToFile:OhrtUnfollowedPath(gOhrtUnfollowedAccount) atomically:YES]) OhrtLog(@"unfollowed: the list could not be saved");
}

static void OhrtUnfollowedChanged(void) {
    [[NSNotificationCenter defaultCenter] postNotificationName:kOhrtUnfollowedChangedNotification object:nil];
}

static int OhrtCompareAccounts(const void *one, const void *other) {
    unsigned long long a = *(const unsigned long long *)one, b = *(const unsigned long long *)other;
    return a < b ? -1 : a > b;
}

// The ids of a list in rising order. An id that is not a number is left
// out; Instagram's are.
static unsigned long long *OhrtSortedAccounts(NSDictionary<NSString *, NSString *> *list, size_t *count) {
    unsigned long long *ids = calloc(MAX(list.count, (NSUInteger)1), sizeof(unsigned long long));
    size_t filled = 0;
    if (ids) {
        for (NSString *account in list) {
            unsigned long long value = strtoull(account.UTF8String, NULL, 10);
            if (value) ids[filled++] = value;
        }
        qsort(ids, filled, sizeof(unsigned long long), OhrtCompareAccounts);
    }
    *count = filled;
    return ids;
}

void OhrtUnfollowedTake(NSString *account, NSDictionary<NSString *, NSString *> *followers, long expected) {
    NSMutableDictionary *kept = OhrtUnfollowedLoad(account);
    if (!kept || ![followers isKindOfClass:[NSDictionary class]]) return;
    NSTimeInterval now = [NSDate date].timeIntervalSince1970;
    NSDictionary<NSString *, NSString *> *before = kept[@"followers"];
    long listed = (long)followers.count, listedBefore = (long)before.count;
    kept[@"triedAt"] = @(now);

    if (OhrtFollowersShort(listed, expected, listedBefore, [kept[@"expected"] longValue])) {
        // Not used at all: the last list stays the one to hold the next against.
        gOhrtUnfollowedProblem = [NSString stringWithFormat:@"The last reading came back short (%@ of %@), so it wasn't used.", OhrtGrouped(listed), OhrtGrouped(expected)];
        OhrtLog(@"unfollowed: a reading of %ld came back short of %ld and was not used", listed, expected);
        OhrtUnfollowedSave();
        OhrtUnfollowedChanged();
        return;
    }
    gOhrtUnfollowedProblem = nil;

    NSUInteger named = 0, newlyMissing = 0;
    if (before.count) {
        NSDictionary<NSString *, NSDictionary *> *waiting = kept[@"waiting"] ?: @{};
        size_t beforeCount = 0, nowCount = 0, absentCount = 0, settledCount = 0;
        size_t room = before.count + waiting.count + 1;
        unsigned long long *beforeIds = OhrtSortedAccounts(before, &beforeCount), *nowIds = OhrtSortedAccounts(followers, &nowCount);
        OhrtAbsent *absent = calloc(room, sizeof(OhrtAbsent)), *settled = calloc(room, sizeof(OhrtAbsent));
        if (beforeIds && nowIds && absent && settled) {
            NSMutableDictionary<NSString *, NSString *> *names = [NSMutableDictionary dictionary];
            for (NSString *one in waiting) {
                NSDictionary *entry = waiting[one];
                unsigned long long value = strtoull(one.UTF8String, NULL, 10);
                if (!value || ![entry isKindOfClass:[NSDictionary class]]) continue;
                OhrtAbsent held = {value, [entry[@"first"] doubleValue], [entry[@"seen"] doubleValue], [entry[@"misses"] intValue], MAX([entry[@"needed"] intValue], 2)};
                absent[absentCount++] = held;
                if ([entry[@"username"] isKindOfClass:[NSString class]]) names[one] = entry[@"username"];
            }
            newlyMissing = OhrtFollowersCompare(beforeIds, beforeCount, nowIds, nowCount, [kept[@"readAt"] doubleValue], now, kOhrtSettleApart, absent, &absentCount, room, settled,
                                                &settledCount, room);
            NSMutableDictionary<NSString *, NSDictionary *> *still = [NSMutableDictionary dictionary];
            for (size_t index = 0; index < absentCount; index++) {
                NSString *one = [NSString stringWithFormat:@"%llu", absent[index].account];
                still[one] = @{@"username" : names[one] ?: before[one] ?: @"", @"first" : @(absent[index].firstMissed), @"seen" : @(absent[index].lastSeen), @"misses" : @(absent[index].misses),
                               @"needed" : @(absent[index].needed)};
            }
            NSMutableArray<NSDictionary *> *events = [NSMutableArray array];
            for (size_t index = 0; index < settledCount; index++) {
                NSString *one = [NSString stringWithFormat:@"%llu", settled[index].account];
                [events addObject:@{@"pk" : one, @"username" : names[one] ?: before[one] ?: @"", @"seen" : @(settled[index].lastSeen), @"missed" : @(settled[index].firstMissed), @"settled" : @(now)}];
            }
            // Newest first, and those of one reading by name.
            [events sortUsingComparator:^NSComparisonResult(NSDictionary *a, NSDictionary *b) {
                NSComparisonResult when = [b[@"missed"] compare:a[@"missed"]];
                return when != NSOrderedSame ? when : [a[@"username"] caseInsensitiveCompare:b[@"username"]];
            }];
            named = events.count;
            NSArray *earlier = kept[@"events"] ?: @[];
            NSArray *all = [events arrayByAddingObjectsFromArray:earlier];
            kept[@"events"] = all.count > kOhrtEventsKept ? [all subarrayWithRange:NSMakeRange(0, kOhrtEventsKept)] : all;
            kept[@"waiting"] = still;
        }
        free(beforeIds);
        free(nowIds);
        free(absent);
        free(settled);
    } else {
        kept[@"firstAt"] = @(now);
    }
    kept[@"followers"] = [followers copy];
    kept[@"readAt"] = @(now);
    kept[@"expected"] = @(expected);
    kept[@"listed"] = @(listed);
    OhrtLog(@"unfollowed: a reading of %ld (Instagram counts %ld), %lu newly missing, %lu waiting, %lu named", listed, expected, (unsigned long)newlyMissing, (unsigned long)[kept[@"waiting"] count],
            (unsigned long)named);
    OhrtUnfollowedSave();
    OhrtUnfollowedChanged();
}

BOOL OhrtUnfollowedMayAsk(void) {
    if (!OhrtFeature(kOhrtUnfollowedKey) || OhrtSafeLaunch() || gOhrtUnfollowedBusy || OhrtFollowersBusy()) return NO;
    NSMutableDictionary *kept = OhrtUnfollowedLoad(OhrtUnfollowedAccount());
    if (!kept) return NO;
    NSTimeInterval now = [NSDate date].timeIntervalSince1970, last = MAX([kept[@"readAt"] doubleValue], [kept[@"triedAt"] doubleValue]);
    if (last > 0 && now >= last && now - last < kOhrtReadWhenAsked) return NO;
    return OhrtFollowersReadAvailableAt() <= now;
}

void OhrtUnfollowedLook(BOOL asked) {
    if (!OhrtFeature(kOhrtUnfollowedKey) || OhrtSafeLaunch() || gOhrtUnfollowedBusy || OhrtFollowersBusy()) return;
    if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) return;
    NSString *account = OhrtUnfollowedAccount();
    NSMutableDictionary *kept = OhrtUnfollowedLoad(account);
    if (!kept) return;
    NSTimeInterval now = [NSDate date].timeIntervalSince1970, last = MAX([kept[@"readAt"] doubleValue], [kept[@"triedAt"] doubleValue]);
    NSTimeInterval broke = [kept[@"brokeAt"] doubleValue];
    if (!asked && broke > 0 && now >= broke && now - broke < kOhrtReadWhenAsked) return;
    if (asked ? !OhrtUnfollowedMayAsk() : !OhrtFollowersDue(now, last, [kept[@"expected"] longValue], OhrtUnfollowedCountNow(), [kept[@"waiting"] count] > 0, kOhrtReadLeast, kOhrtReadMost)) return;
    if (OhrtFollowersReadAvailableAt() > now) return;

    BOOL started = OhrtFollowersRead(^(NSUInteger read) {
        gOhrtUnfollowedReading = read;
        OhrtUnfollowedChanged();
    }, ^(NSDictionary<NSString *, NSString *> *followers, NSString *problem) {
        gOhrtUnfollowedBusy = NO;
        gOhrtUnfollowedReading = 0;
        // Only for the account it was started for.
        if (![account isEqualToString:OhrtUnfollowedAccount()]) return;
        if (followers) {
            OhrtTry(@"unfollowed", ^{
                OhrtUnfollowedTake(account, followers, OhrtUnfollowedCountNow());
            });
            return;
        }
        // Cut short, not refused (a refusal sets its own long wait in
        // OhrtFollowBack.m): tried again after a few hours, not a day.
        NSMutableDictionary *held = OhrtUnfollowedLoad(account);
        held[@"brokeAt"] = @([NSDate date].timeIntervalSince1970);
        gOhrtUnfollowedProblem = problem;
        OhrtUnfollowedSave();
        OhrtUnfollowedChanged();
    });
    if (!started) return;
    gOhrtUnfollowedBusy = YES;
    gOhrtUnfollowedReading = 0;
    gOhrtUnfollowedProblem = nil;
    OhrtUnfollowedChanged();
}

NSDictionary *OhrtUnfollowedState(void) {
    if (!OhrtFeature(kOhrtUnfollowedKey) || OhrtSafeLaunch()) return nil;
    NSMutableDictionary *kept = OhrtUnfollowedLoad(OhrtUnfollowedAccount());
    if (!kept) return nil;
    NSMutableDictionary *state = [NSMutableDictionary dictionary];
    state[@"events"] = kept[@"events"] ?: @[];
    state[@"waiting"] = @([kept[@"waiting"] count]);
    for (NSString *key in @[ @"readAt", @"firstAt", @"listed" ]) {
        if (kept[key]) state[key] = kept[key];
    }
    if (gOhrtUnfollowedBusy) state[@"reading"] = @(gOhrtUnfollowedReading);
    if (gOhrtUnfollowedProblem) state[@"problem"] = gOhrtUnfollowedProblem;
    NSTimeInterval available = OhrtFollowersReadAvailableAt();
    if (available > 0) state[@"availableAt"] = @(available);
    state[@"mayAsk"] = @(OhrtUnfollowedMayAsk());
    return state;
}
