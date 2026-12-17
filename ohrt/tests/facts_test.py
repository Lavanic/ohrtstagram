#!/usr/bin/env python3
"""Checks what our features assume about how Instagram behaves.

  facts_test.py            (uses the version in ohrt/instagram-version)

hookaudit.py checks that the classes and methods we hook exist. This checks
the next thing down: that those methods still do what our code was written
around, read out of the machine code with ohrt/tools/calls.py. Each fact
names the feature that rests on it, so on a newer Instagram a failure here
says which feature to look at before trusting it.

Needs the IPA in packages/ and its index (classdump.py build).
"""
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import calls  # noqa: E402
from classdump import db_path, pinned_version  # noqa: E402

# (feature, method, what its code must mention)
FACTS = [
    ("following feed", "-[IGUserSession selectedMainFeedViewModel]",
     ["[... mainFeedViewModel]", "[... _followingMainFeedViewModel]", "[... feedStickyContentLaneSelection]"]),
    ("following feed", "-[IGMainFeedNetworkSource updatePaginationSource:nextMaxID:]",
     ["[... setPaginationSource:]", "[... setNextMaxID:]"]),
    ("following feed",
     "-[IGMainFeedNetworkSource initWithPosts:nextMaxID:initialPaginationSource:fetchPath:fetcher:responseParser:"
     "mainFeedNetworkSourceSessionDeps:sessionId:analyticsModule:timeSinceLastHeadLoadFetchKeySuffix:useNewUIGraph:]",
     ["[... updatePaginationSource:nextMaxID:]"]),
    ("following feed", "-[IGMainFeedViewModel updatePaginationSource:nextMaxID:]",
     ["[... updatePaginationSource:nextMaxID:]"]),
    ("DM mode", "-[IGTabBarController _tabBarHasDirectInbox]",
     ["ivar _tabBarSurfaces", "[... directInbox]", "[... containsObject:]"]),
    ("DM mode", "-[IGTabBarController _directInboxButtonPressed]",
     ["[... directInbox]", "[... _setSelectedTabBarSurface:isTabBarAction:animated:navigationAction:skipMainFeedFetch:]"]),
    ("DM mode", "-[IGTabBarController viewWillAppear:]",
     ["[... forceInitializeViewControllersIfNeeded]"]),
    ("hiding tabs (upstream)", "-[IGMainAppSurfaceIntent tabStringFromSurfaceIntent]",
     ['@"FEED"', '@"CLIPS"', '@"SEARCH"', '@"DIRECT"']),
    ("caught up wall", "-[IGMainFeedListAdapterDataSource objectsForListAdapter:]",
     ["[... viewModel]", "[... viewablePosts]", "class IGEndOfFeedDemarcatorModel"]),
    ("caught up wall", "-[IGMainFeedViewController _fetchNextPage]",
     ["[... fetchMoreItemsWithPrefetchType:]"]),
    ("caught up wall", "-[IGListAdapter objects]",
     ["[... sectionMap]", "[... objects]"]),
    ("caught up wall", "-[IGMainFeedViewModel paginationSource]",
     ["[... paginationSource]"]),
    ("wordmark", "-[IGHomeFeedHeaderView setTitle:animated:]",
     ["ivar _logoButton", "[... setImage:forState:]", "[... ig_templateImage]"]),
    ("wordmark", "-[IGHomeFeedHeaderView layoutSubviews]",
     ["ivar _logoButton", "[... _titleMidX]", "[... ig_setFrameUsingPosition:anchorPoint:]"]),
    ("profile facts", "-[IGProfileHeaderView listAdapter:sectionControllerForObject:]",
     ["ivar _dataSource", "[... sectionControllerForProfileHeaderObject:listAdapter:]"]),
    ("keeping count", "-[IGMedia performLike:userInfo:navState:analyticsModule:requestSourceParams:userSession:sponsoredSupportConfiguration:completion:]",
     ["[... isLike]", '@"_unlike"']),
    ("keeping count", "-[IGStoryViewerViewController fullscreenSectionController:didMarkItemAsSeen:]",
     ["[... mediaID]", "[... addSeenDateForStoryItem:reelPK:]"]),
    ("keeping count", "-[IGStoryLikesInteractionControllingImpl _sendStoryLikeWithLikeButton:]",
     ["[... _isLikeableStory]", "[... isSelected]", "[... setSelected:]", "[... storyItem]", "class IGPendingStoryLike"]),
    ("keeping count", "-[IGRankingPrefetchPredictService initWithUserSession:]",
     ["[... friendStatusChangedAnnouncer]", "[... addListener:]"]),
    ("keeping count", "-[IGRankingPrefetchPredictService friendStatusChangedForUser:withUserAction:]",
     ["class IGRankingNewFollowingEvent"]),
    ("keeping count", "-[IGSignalsUserActionsTracker commentPosted:media:]", []),
    ("message counts", "-[IGDirectRealtimeIrisDeltaApplicator _logAddItemMutationForThreadId:inCachedThread:message:sequenceId:]",
     ["[... publishedMessageSet]", "[... metadata]", "[... serverId]", "[... senderPk]"]),
    ("message counts", "-[IGDirectPublishedThread initWithCoder:]",
     ["@selector(metadata)", "@selector(publishedMessageSet)"]),
    ("message counts", "-[IGDirectPublishedThread displayName]",
     ["[... users]"]),
    ("hidden like counts", "-[IGFollowListViewController dataSourceDidFinishLoading:]",
     ["[... _updateTitle]", "ivar _networkDataSource"]),
    ("facts on a post", "-[IGFeedSectionControllerOld numberOfItems]",
     ["ivar _itemViewModel", "[... rowItems]", "[... count]"]),
    ("facts on a post", "-[IGFeedSectionControllerOld rowForCellAtIndex:]",
     ["ivar _itemViewModel", "[... rowItems]", "[... objectAtIndex:]"]),
    ("facts on a post", "-[IGFeedSectionControllerOld cellForItemAtIndex:]",
     ["[... rowForCellAtIndex:]", "[... type]"]),
    ("facts on a post", "-[IGFeedSectionControllerOld analyticsItemTypeAtIndex:]",
     ["[... rowItems]", "[... objectAtIndexedSubscript:]"]),
    ("facts on a post", "-[IGFeedItemTimelineViewModelImpl indexForCellType:textType:]",
     ["[... indexOfObjectPassingTest:]"]),
    ("facts on a post", "-[IGFeedItemTimelineViewModelImpl indexForFeedItemRow:]",
     ["[... indexOfObject:]"]),
    ("facts on a post", "-[IGFeedItemTimelineViewModelImpl textRowIndexes]",
     ["[... objectAtIndex:]", "[... type]"]),
    ("facts on a post", "-[IGFeedItemTextCell layoutSubviews]",
     ["ivar _leftPadding"]),
    ("profile facts", "-[IGBaseUser followerCount]", ['@"follower_count"']),
    ("close friends", "-[IGBaseMedia audience]", ['@"audience"']),
    ("hidden like counts", "-[IGBaseMedia likeAndViewCountsDisabled]", ['@"like_and_view_counts_disabled"']),
    ("why a post is in the feed", "-[IGBaseMedia inventorySource]", ['@"inventory_source"', "[... stringForPandoKey:cppKey:]"]),
    ("why a post is in the feed", "-[IGBaseMedia mainFeedRequestReason]", ['@"main_feed_request_reason"', "[... stringForPandoKey:cppKey:]"]),
    ("why a post is in the feed", "-[IGBaseMedia rankingWeight]", ['@"ranking_weight"', "[... floatForPandoKey:cppKey:]"]),
    ("why a post is in the feed", "-[IGBaseMedia rankedAt]", ['@"ranked_at"', "[... longForPandoKey:cppKey:]"]),
    ("why a post is in the feed", "-[IGBaseMedia feedRankingSourceDebugLabel]",
     ['@"feed_ranking_source_debug_label"', "[... stringForPandoKey:cppKey:]"]),
    ("dm ranking", "-[IGUserSession rankingService]", ["[... valueWithInitializer:]"]),
    ("dm ranking", "-[IGRankingService _getRankedEntitiesForView:rankings:]",
     ["[... rankingTypesToScores]", "[... entityIdsToEntities]", "[... entityIdsToScores]", "[... numberWithInteger:]"]),
    ("dm ranking", "-[IGRankingService updateScoreForRecipients:]",
     ["[... initWithRankingTypesToScores:entityIdsToEntities:userIdsToAdditionalInfoDict:pageMaxId:hasMorePages:isFirstPage:]", "[... isGroupThread]"]),
    ("story tap chance", "-[IGBaseReel rankerScores]", ['@"ranker_scores"', '"IGAPIReelRankerScores"']),
    ("closeness", "-[IGUserBootstrapService scoreForUser:surface:]",
     ["[... coeffWeight]", "[... graphQLID]", "[... objectForKeyedSubscript:]"]),
    ("scores and flags", "-[IGBaseUser accountWarning]",
     ['@"account_warning"', '"IGAPIProactiveWarningHarmInfo"', "[... valueForPandoKey:cppKey:typeName:]"]),
    ("scores and flags", "-[IGBaseUser profilePicGenaiToolInfo]",
     ['@"profile_pic_genai_tool_info"', '"IGAPIGenAIToolInfoDict"', "[... valueListForPandoKey:cppKey:typeName:]"]),
    ("story stats", "-[IGStoryOverviewViewController mediaWasUpdated:withChange:]",
     ["[... totalViewerCount]", "[... reshareCount]", "[... totalRewatcherCount]"]),
    ("story stats", "-[IGStoryViewersListViewController objectsForListAdapter:]", []),
    ("about tab", "-[IGTabBarController _updateTabBarButtonsAndUpdateViewControllersIfNeeded]",
     ["ivar _tabBar", "[... clearTabButtons]", "[... _initializeAndConfigureBarButtonsIfNeeded]"]),
    ("about tab", "-[IGTabBar setSelectedTabBarItemIndex:animateIndicator:]", ["ivar _tabButtons"]),
    ("no gap for suggested accounts", "-[IGProfileHeaderView objectsForListAdapter:]",
     ["ivar _dataSource", "[... objectsForProfileHeader]"]),
    ("follow back", "-[IGTaggingViewController viewDidLoad]",
     ['@"/friendships/%@/followers/"', "[... initWithUserSession:fetchPath:endpointLoggingIdentifier:]"]),
    ("follow back", "-[IGUserListNetworkDataSource initWithUserSession:fetchPath:endpointLoggingIdentifier:]",
     ['@"users"', "[... initWithUserSession:requestConfig:]"]),
    ("follow back", "-[IGUserListNetworkDataSource allResults]",
     ["[... filteredResults]"]),
    ("unfollow", "-[IGFollowController _performUnfollow]",
     ["[... userActions]", "[... user]"]),
    ("unfollow", "-[IGFollowController _createFollowButtonIfNeeded]",
     ["class IGFollowButton", "[... initWithViewConfiguration:]"]),
    ("opening a profile", "-[IGAppDelegate application:openURL:options:]",
     ["[... application:openURL:options:]"]),
]


def next_page_routine(db, images):
    """The next page of a list is asked for by jumping to a routine with no
    name, found by its distance from -fetchData and recognised by its first
    instructions (OhrtNextPageRoutine in OhrtFollowBack.m). This holds the
    numbers written there against the binary, and checks that Instagram's own
    followers screen still jumps to the same place."""
    source = open(os.path.join(HERE, "..", "src", "OhrtFollowBack.m")).read()
    words = re.search(r"expected\[\] = \{([^}]*)\}", source)
    distance = re.search(r"start \+ (0x[0-9a-f]+), expected", source)
    if not words or not distance:
        print("FAIL follow back: the next-page routine's numbers are not where facts_test.py looks for them in OhrtFollowBack.m")
        return 1
    expected = [int(word, 16) for word in re.findall(r"0x[0-9a-f]+", words.group(1))]
    offset = int(distance.group(1), 16)

    def code_of(cls, selector):
        row = db.execute("""select m.code, m.image from methods m join classes c on c.name = m.class
                            where (c.name = ? or c.alias = ?) and m.kind = '-' and m.sel = ? limit 1""", (cls, cls, selector)).fetchone()
        if row and row[1] not in images:
            images[row[1]] = calls.load(row[1])
        return row

    first = code_of("IGUserListNetworkDataSource", "fetchData")
    if not first:
        print(f"FAIL follow back: -[IGUserListNetworkDataSource fetchData] is not in Instagram {pinned_version()}")
        return 1
    code, routine = images[first[1]], first[0] + offset
    if [code.word(routine + 4 * index) for index in range(len(expected))] != expected:
        print(f"FAIL follow back: the code {offset:#x} past -fetchData is not the next-page routine OhrtFollowBack.m expects, so lists would stop at their first page")
        return 1
    screen = code_of("IGFollowListViewController", "_maybePaginateList")
    jumps = False
    if screen:
        for address in range(screen[0], screen[0] + 0x400, 4):
            word = images[screen[1]].word(address)
            if word is not None and word & 0x7C000000 == 0x14000000 and address + calls.sign(word & 0x3FFFFFF, 26) * 4 == routine:
                jumps = True
    if not jumps:
        print("FAIL follow back: Instagram's own followers screen no longer jumps to the next-page routine")
        return 1
    return 0


def main():
    path = db_path()
    if not os.path.exists(path):
        print(f"facts: skipped, no index for Instagram {pinned_version()} (classdump.py build <ipa>)")
        return 0
    db = sqlite3.connect(path)
    images = {}
    failures = 0
    for feature, method, wanted in FACTS:
        kind, rest = method[0], method[2:-1]
        cls, selector = rest.split(" ", 1)
        row = db.execute("""select m.code, m.image from methods m join classes c on c.name = m.class
                            where (c.name = ? or c.alias = ?) and m.kind = ? and m.sel = ? limit 1""",
                         (cls, cls, kind, selector)).fetchone()
        if not row:
            failures += 1
            print(f"FAIL {feature}: {method} is not in Instagram {pinned_version()}")
            continue
        start, image = row
        if image not in images:
            images[image] = calls.load(image)
        lines, _ = calls.trace(images[image], db, image, start)
        text = "\n".join(line for _, line in lines)
        missing = [item for item in wanted if item not in text]
        if missing:
            failures += 1
            print(f"FAIL {feature}: {method} no longer mentions {', '.join(missing)}")
    failures += next_page_routine(db, images)
    if failures:
        print(f"facts: {failures} of {len(FACTS)} no longer hold on Instagram {pinned_version()}")
        return 1
    print(f"facts: all {len(FACTS)} hold on Instagram {pinned_version()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
