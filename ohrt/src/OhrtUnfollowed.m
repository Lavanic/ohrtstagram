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
// A reading is made without being asked a little after the app comes to the
// front, or when the calico jack tab is opened: at most once in 20 hours, and
// then only if Instagram's count of your followers has moved or a week has
// passed. When someone is waiting for a second look it comes after 6 hours. What is kept is account ids and usernames, in a file of the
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
        // Each entry is checked, not only the three holding them: a file
        // that has been damaged must not bring the reading down.
        NSMutableDictionary *followers = [NSMutableDictionary dictionary], *waiting = [NSMutableDictionary dictionary];
        NSMutableArray *events = [NSMutableArray array];
        NSDictionary *list = [saved[@"followers"] isKindOfClass:[NSDictionary class]] ? saved[@"followers"] : nil;
        for (id account in list) {
            if ([account isKindOfClass:[NSString class]] && [list[account] isKindOfClass:[NSString class]]) followers[account] = list[account];
        }
        list = [saved[@"waiting"] isKindOfClass:[NSDictionary class]] ? saved[@"waiting"] : nil;
        for (id account in list) {
            NSDictionary *entry = list[account];
            if (![account isKindOfClass:[NSString class]] || ![entry isKindOfClass:[NSDictionary class]]) continue;
            if (![entry[@"first"] isKindOfClass:[NSNumber class]] || ![entry[@"misses"] isKindOfClass:[NSNumber class]]) continue;
            waiting[account] = @{@"username" : [entry[@"username"] isKindOfClass:[NSString class]] ? entry[@"username"] : @"", @"first" : entry[@"first"],
                                 @"seen" : [entry[@"seen"] isKindOfClass:[NSNumber class]] ? entry[@"seen"] : @0, @"misses" : entry[@"misses"],
                                 @"needed" : [entry[@"needed"] isKindOfClass:[NSNumber class]] ? entry[@"needed"] : @2};
        }
        for (NSDictionary *event in [saved[@"events"] isKindOfClass:[NSArray class]] ? saved[@"events"] : @[]) {
            if (![event isKindOfClass:[NSDictionary class]] || ![event[@"pk"] isKindOfClass:[NSString class]] || ![event[@"missed"] isKindOfClass:[NSNumber class]]) continue;
            [events addObject:@{@"pk" : event[@"pk"], @"username" : [event[@"username"] isKindOfClass:[NSString class]] ? event[@"username"] : @"",
                                @"seen" : [event[@"seen"] isKindOfClass:[NSNumber class]] ? event[@"seen"] : @0, @"missed" : event[@"missed"],
                                @"settled" : [event[@"settled"] isKindOfClass:[NSNumber class]] ? event[@"settled"] : event[@"missed"]}];
        }
        if (followers.count) kept[@"followers"] = followers;
        if (waiting.count) kept[@"waiting"] = waiting;
        if (events.count) kept[@"events"] = events;
        if ([saved[@"problem"] isKindOfClass:[NSString class]]) kept[@"problem"] = saved[@"problem"];
        for (NSString *key in @[ @"readAt", @"triedAt", @"brokeAt", @"firstAt", @"expected", @"listed", @"gap", @"shortRuns", @"shortListed" ]) {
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
    // Made into a file here, written off the main thread, one at a time
    // so that a later save cannot land before an earlier one.
    NSData *data = [NSPropertyListSerialization dataWithPropertyList:gOhrtUnfollowedKept format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    NSString *path = OhrtUnfollowedPath(gOhrtUnfollowedAccount);
    if (!data) {
        OhrtLog(@"unfollowed: the list could not be made into a file");
        return;
    }
    static dispatch_queue_t writing;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        writing = dispatch_queue_create("ohrt.unfollowed", DISPATCH_QUEUE_SERIAL);
    });
    dispatch_async(writing, ^{
        if (![data writeToFile:path atomically:YES]) OhrtLog(@"unfollowed: the list could not be saved");
    });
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
    // Whether to use the reading, and how to judge it, is OhrtLogic.h's.
    OhrtReadingPlan plan = OhrtPlanReading(listed, expected, listedBefore, kept[@"gap"] ? [kept[@"gap"] longValue] : -1, [kept[@"shortRuns"] intValue], [kept[@"shortListed"] longValue]);
    long gapBefore = plan.gapBefore;
    kept[@"shortRuns"] = @(plan.shortRuns);
    kept[@"shortListed"] = @(plan.shortListed);
    // Saved before anything else, so that a reading that goes wrong below
    // still counts as one made.
    kept[@"triedAt"] = @(now);
    OhrtUnfollowedSave();

    if (!plan.use) {
        // Not used at all: the last list stays the one to hold the next against.
        gOhrtUnfollowedProblem = expected > 0 ? [NSString stringWithFormat:@"The last reading came back short (%@ of %@), so it wasn't used.", OhrtGrouped(listed), OhrtGrouped(expected)]
                                              : [NSString stringWithFormat:@"The last reading came back short (%@, after %@), so it wasn't used.", OhrtGrouped(listed), OhrtGrouped(listedBefore)];
        OhrtLog(@"unfollowed: a reading of %ld came back short (Instagram counts %ld, the last reading had %ld) and was not used", listed, expected, listedBefore);
        // Kept with the list, so that it is still said after a restart.
        kept[@"problem"] = gOhrtUnfollowedProblem;
        OhrtUnfollowedSave();
        OhrtUnfollowedChanged();
        return;
    }
    gOhrtUnfollowedProblem = nil;
    [kept removeObjectForKey:@"problem"];

    long gap = OhrtFollowersGap(listed, expected);
    NSUInteger named = 0, newlyMissing = 0;
    NSArray *earlier = kept[@"events"] ?: @[];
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
                if (!value) continue;
                OhrtAbsent held = {value, [entry[@"first"] doubleValue], [entry[@"seen"] doubleValue], [entry[@"misses"] intValue], MAX([entry[@"needed"] intValue], 2)};
                absent[absentCount++] = held;
                names[one] = entry[@"username"];
            }
            newlyMissing = OhrtFollowersCompare(beforeIds, beforeCount, nowIds, nowCount, [kept[@"readAt"] doubleValue], now, kOhrtSettleApart, plan.growth, absent, &absentCount, room, settled,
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
            earlier = [events arrayByAddingObjectsFromArray:earlier];
            kept[@"waiting"] = still;
        }
        free(beforeIds);
        free(nowIds);
        free(absent);
        free(settled);
    }
    // Anyone named before who is in this list again is taken off: either
    // they follow again, or they never left and a list had them missing.
    NSMutableArray<NSDictionary *> *standing = [NSMutableArray array];
    for (NSDictionary *event in earlier) {
        if (!followers[event[@"pk"]]) [standing addObject:event];
    }
    NSUInteger back = earlier.count - standing.count;
    kept[@"events"] = standing.count > kOhrtEventsKept ? [standing subarrayWithRange:NSMakeRange(0, kOhrtEventsKept)] : standing;

    if (!kept[@"firstAt"]) kept[@"firstAt"] = @(now);
    kept[@"followers"] = [followers copy];
    kept[@"readAt"] = @(now);
    kept[@"listed"] = @(listed);
    // An unknown count is not kept in place of a known one.
    if (expected > 0) kept[@"expected"] = @(expected);
    long gapKept = OhrtGapKept(gapBefore, gap, newlyMissing + [kept[@"waiting"] count]);
    if (gapKept >= 0) kept[@"gap"] = @(gapKept);
    else [kept removeObjectForKey:@"gap"];
    OhrtLog(@"unfollowed: a reading of %ld (Instagram counts %ld), %lu newly missing, %lu waiting, %lu named, %lu back", listed, expected, (unsigned long)newlyMissing,
            (unsigned long)[kept[@"waiting"] count], (unsigned long)named, (unsigned long)back);
    OhrtUnfollowedSave();
    OhrtUnfollowedChanged();
}

// The last time the list was read or tried.
static NSTimeInterval OhrtUnfollowedLast(NSDictionary *kept) {
    return MAX([kept[@"readAt"] doubleValue], [kept[@"triedAt"] doubleValue]);
}

BOOL OhrtUnfollowedMayAsk(void) {
    if (!OhrtFeature(kOhrtUnfollowedKey) || OhrtSafeLaunch() || gOhrtUnfollowedBusy || OhrtFollowersBusy()) return NO;
    NSMutableDictionary *kept = OhrtUnfollowedLoad(OhrtUnfollowedAccount());
    if (!kept || OhrtMissing(@"followback")) return NO;
    // A reading that was cut short does not hold back one asked for by
    // hand: the reader's own hour between starts already spaces those.
    NSTimeInterval now = [NSDate date].timeIntervalSince1970, last = OhrtUnfollowedLast(kept);
    if (last > 0 && now - last < kOhrtReadWhenAsked) return NO;
    return OhrtFollowersReadAvailableAt() <= now;
}

void OhrtUnfollowedLook(BOOL asked) {
    // Why a reading does not start is said once per reason, so the log can
    // answer "why hasn't it read" without a build made to ask.
    void (^skip)(NSString *) = ^(NSString *why) {
        static NSString *said;
        if (![why isEqualToString:said]) OhrtLog(@"unfollowed: not reading (%@)", why);
        said = why;
    };
    if (!OhrtFeature(kOhrtUnfollowedKey)) return skip(@"switched off");
    if (OhrtSafeLaunch()) return skip(@"safe launch");
    if (gOhrtUnfollowedBusy || OhrtFollowersBusy()) return skip(@"a list is being read already");
    if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) return skip(@"the app is not in front");
    NSString *account = OhrtUnfollowedAccount();
    NSMutableDictionary *kept = OhrtUnfollowedLoad(account);
    if (!kept) return skip(account.length ? @"nothing could be loaded for the account" : @"no account");
    NSTimeInterval now = [NSDate date].timeIntervalSince1970, last = MAX([kept[@"readAt"] doubleValue], [kept[@"triedAt"] doubleValue]);
    NSTimeInterval broke = [kept[@"brokeAt"] doubleValue];
    if (!asked && broke > 0 && now - broke < kOhrtReadWhenAsked) return skip([NSString stringWithFormat:@"a reading was cut short %.0f minutes ago", (now - broke) / 60]);
    if (asked ? !OhrtUnfollowedMayAsk() : !OhrtFollowersDue(now, last, [kept[@"expected"] longValue], OhrtUnfollowedCountNow(), [kept[@"waiting"] count] > 0,
                                                                [kept[@"waiting"] count] > 0 ? kOhrtSettleApart : kOhrtReadLeast, kOhrtReadMost)) {
        return skip([NSString stringWithFormat:@"not due: last %.1f hours ago, count then %ld and now %ld, %lu waiting", last > 0 ? (now - last) / 3600 : -1, [kept[@"expected"] longValue],
                                               OhrtUnfollowedCountNow(), (unsigned long)[kept[@"waiting"] count]]);
    }
    NSTimeInterval freeAt = OhrtFollowersReadAvailableAt();
    if (freeAt > now) return skip([NSString stringWithFormat:@"the reader is resting for %.0f more minutes", (freeAt - now) / 60]);

    BOOL started = OhrtFollowersRead(^(NSUInteger read) {
        gOhrtUnfollowedReading = read;
        OhrtUnfollowedChanged();
    }, ^(NSDictionary<NSString *, NSString *> *followers, NSString *problem) {
        gOhrtUnfollowedBusy = NO;
        gOhrtUnfollowedReading = 0;
        // Only for the account it was started for. Its file is still told
        // that a reading was spent.
        if (![account isEqualToString:OhrtUnfollowedAccount()]) {
            NSMutableDictionary *other = [[NSDictionary dictionaryWithContentsOfFile:OhrtUnfollowedPath(account)] mutableCopy] ?: [NSMutableDictionary dictionary];
            other[@"brokeAt"] = @([NSDate date].timeIntervalSince1970);
            [other writeToFile:OhrtUnfollowedPath(account) atomically:YES];
            // What is held in memory for that account is now behind its file.
            if ([account isEqualToString:gOhrtUnfollowedAccount]) gOhrtUnfollowedKept = nil;
            OhrtUnfollowedChanged();
            return;
        }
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
    if (!started) return skip(@"the reader would not start");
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
    // Missing from the last reading and not yet named, newest first.
    NSMutableArray<NSDictionary *> *unconfirmed = [NSMutableArray array];
    NSDictionary<NSString *, NSDictionary *> *waiting = kept[@"waiting"];
    for (NSString *account in waiting) {
        NSDictionary *entry = waiting[account];
        [unconfirmed addObject:@{@"pk" : account, @"username" : entry[@"username"] ?: @"", @"missed" : entry[@"first"] ?: @0}];
    }
    [unconfirmed sortUsingComparator:^NSComparisonResult(NSDictionary *one, NSDictionary *other) {
        NSComparisonResult order = [other[@"missed"] compare:one[@"missed"]];
        return order != NSOrderedSame ? order : [one[@"pk"] compare:other[@"pk"]];
    }];
    state[@"unconfirmed"] = unconfirmed;
    for (NSString *key in @[ @"readAt", @"firstAt", @"listed" ]) {
        if (kept[key]) state[key] = kept[key];
    }
    if (gOhrtUnfollowedBusy) state[@"reading"] = @(gOhrtUnfollowedReading);
    NSString *problem = gOhrtUnfollowedProblem ?: kept[@"problem"];
    if (problem) state[@"problem"] = problem;
    // When a reading may next be asked for.
    NSTimeInterval askAt = MAX(OhrtFollowersReadAvailableAt(), OhrtUnfollowedLast(kept) > 0 ? OhrtUnfollowedLast(kept) + kOhrtReadWhenAsked : 0);
    if (askAt > 0) state[@"askAt"] = @(askAt);
    state[@"mayAsk"] = @(OhrtUnfollowedMayAsk());
    return state;
}

void OhrtInstallUnfollowed(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        // A reading that is due starts by itself once the app has been in
        // front for a while, whichever screen is open.
        [[NSNotificationCenter defaultCenter] addObserverForName:UIApplicationDidBecomeActiveNotification object:nil queue:[NSOperationQueue mainQueue] usingBlock:^(NSNotification *note) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) return;
                OhrtTry(@"unfollowed", ^{
                    OhrtUnfollowedLook(NO);
                });
            });
        }];
    });
}
