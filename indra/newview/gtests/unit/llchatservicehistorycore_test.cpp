/**
 * @file llchatservicehistorycore_test.cpp
 * @brief Strict ChatService wire, TimeUUID, archive, and history-merge tests.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
 * $/LicenseInfo$
 */

#include "linden_common.h"
#include "llgtest.h"

#include "../../../test/namedtempfile.h"
#include "llchatservicehistorycore.h"
#include "llsingleton.h" // llmutelist.h uses LLSingleton without including it
#include "llmutelist.h"
#include "llsdutil.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <sstream>

// LLMuteList declares this struct a friend so tests can reach its private
// load-source classification. It has to keep this name and stay at global
// scope, and the enum is private, so each source gets its own accessor.
struct LLMuteListTestAccess
{
    static bool server() { return authoritative(LLMuteList::MLS_SERVER); }
    static bool serverEmpty() { return authoritative(LLMuteList::MLS_SERVER_EMPTY); }
    static bool serverCache() { return authoritative(LLMuteList::MLS_SERVER_CACHE); }
    static bool fallbackCache() { return authoritative(LLMuteList::MLS_FALLBACK_CACHE); }

private:
    static bool authoritative(LLMuteList::EMuteListSource source)
    {
        return LLMuteList::isServerAuthoritativeSource(source);
    }
};

namespace
{
using namespace LLChatServiceHistoryCore;

const LLUUID AGENT("00000000-0000-0000-0000-000000000001");
const LLUUID RESIDENT("00000000-0000-0000-0000-000000000002");
const char* const FIRST = "00000001-0000-1000-8000-000000000000";
const char* const SECOND = "00000002-0000-1000-8000-000000000000";

// Compare LLSD rows and print both when they differ.
::testing::AssertionResult llsdEquals(const LLSD& actual, const LLSD& expected)
{
    if (llsd_equals(actual, expected))
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << "\n  actual:   " << ll_pretty_print_sd(actual)
                                         << "\n  expected: " << ll_pretty_print_sd(expected);
}

// Compare whole message lists row by row, including order.
::testing::AssertionResult sameRows(const Messages& actual, const Messages& expected)
{
    if (actual.size() != expected.size())
    {
        return ::testing::AssertionFailure() << actual.size() << " rows, expected " << expected.size();
    }
    size_t index = 0;
    for (auto a = actual.begin(), e = expected.begin(); a != actual.end(); ++a, ++e, ++index)
    {
        if (!llsd_equals(*a, *e))
        {
            return ::testing::AssertionFailure() << "row " << index << " differs:"
                                                 << "\n  actual:   " << ll_pretty_print_sd(*a)
                                                 << "\n  expected: " << ll_pretty_print_sd(*e);
        }
    }
    return ::testing::AssertionSuccess();
}

LLSD wireRow(const std::string& id, const LLUUID& from = RESIDENT)
{
    LLSD row;
    row["conversation_id"] = directConversationId(AGENT, RESIDENT);
    row["msg_id"] = id;
    row["from_id"] = from.asString();
    row["from_name"] = "Resident";
    row["message"] = "hello";
    row["dialog"] = 0;
    row["created_at"] = "2026-08-12T12:34:56.123Z";
    return row;
}

LLSD wirePage(const LLSD& rows, const std::string& cursor = std::string())
{
    LLSD page;
    page["conversation_id"] = directConversationId(AGENT, RESIDENT);
    page["limit"] = 100;
    page["messages"] = rows;
    if (!cursor.empty())
    {
        page["before_msg_id"] = cursor;
    }
    return page;
}

// ---------------------------------------------------------------------------
// Conversation and message identifiers
// ---------------------------------------------------------------------------

TEST(LLChatServiceHistoryCoreTest, DirectConversationIdIsOrderIndependent)
{
    // Both participants must derive the same id, whichever side asks.
    const std::string expected = AGENT.asString() + "_" + RESIDENT.asString();
    EXPECT_EQ(directConversationId(RESIDENT, AGENT), expected);
    EXPECT_EQ(directConversationId(AGENT, RESIDENT), expected);
}

TEST(LLChatServiceHistoryCoreTest, ParseTimeUuidOrdersVersion1ByTimestamp)
{
    TimeUuidKey first;
    TimeUuidKey second;
    ASSERT_TRUE(parseTimeUuid(FIRST, first));
    ASSERT_TRUE(parseTimeUuid(SECOND, second));
    EXPECT_TRUE(first < second) << "a later UUIDv1 timestamp sorts later";
}

TEST(LLChatServiceHistoryCoreTest, ParseTimeUuidRejectsOtherVersionsAndNoncanonicalText)
{
    struct Case { const char* text; const char* why; };
    const Case cases[] = {
        {"00000001-0000-4000-8000-000000000000", "UUIDv4 has no timestamp"},
        {"00000001-0000-1000-8000-00000000000A", "uppercase hex is not canonical"},
    };
    for (const Case& c : cases)
    {
        TimeUuidKey key;
        EXPECT_FALSE(parseTimeUuid(c.text, key)) << c.text << ": " << c.why;
    }
}

TEST(LLChatServiceHistoryCoreTest, TimeUuidTailsCompareAsSignedBytes)
{
    // With equal timestamps, Cassandra orders the tail as signed bytes, so
    // 0xbf... sorts after 0x80...; the viewer must page the same way.
    TimeUuidKey low;
    TimeUuidKey high;
    ASSERT_TRUE(parseTimeUuid(FIRST, low));
    ASSERT_TRUE(parseTimeUuid("00000001-0000-1000-bfff-000000000000", high));
    EXPECT_TRUE(low < high);
}

// ---------------------------------------------------------------------------
// Wire validation
// ---------------------------------------------------------------------------

TEST(LLChatServiceHistoryCoreTest, ValidHistoryPageExposesCursorAndHonoursCutoff)
{
    // A valid page is strictly descending and exposes its oldest row as the cursor.
    LLSD rows = LLSD::emptyArray();
    rows.append(wireRow(SECOND));
    rows.append(wireRow(FIRST, AGENT));

    Page page;
    ASSERT_TRUE(validateHistoryPage(wirePage(rows), AGENT, RESIDENT, "", 0, page));
    EXPECT_EQ(page.rows.size(), size_t(2)) << "all rows retained";
    EXPECT_EQ(page.next_cursor, std::string(FIRST)) << "the oldest row is the next cursor";

    // The deletion boundary is inclusive and ends paging, but not validation.
    ASSERT_TRUE(validateHistoryPage(wirePage(rows), AGENT, RESIDENT, "", 1, page)) << "cutoff page accepted";
    ASSERT_EQ(page.rows.size(), size_t(1)) << "only rows newer than the cutoff are retained";
    EXPECT_EQ(page.rows.front().msg_id, std::string(SECOND));
    EXPECT_TRUE(page.terminal) << "the cutoff ends paging";
    EXPECT_TRUE(page.next_cursor.empty()) << "a terminal page has no cursor";

    rows.append(wireRow("00000000-0000-1000-8000-000000000000"));
    rows[2]["dialog"] = 99;
    EXPECT_FALSE(validateHistoryPage(wirePage(rows), AGENT, RESIDENT, "", 1, page))
        << "an invalid row below the cutoff still rejects the page";
}

TEST(LLChatServiceHistoryCoreTest, HistoryPageRejectsMisorderedForeignOrMistypedPages)
{
    LLSD rows = LLSD::emptyArray();
    rows.append(wireRow(FIRST));
    rows.append(wireRow(SECOND));

    Page page;
    EXPECT_FALSE(validateHistoryPage(wirePage(rows), AGENT, RESIDENT, "", 0, page)) << "ascending page";

    // Ordering alone rejects duplicates, including replay of the preceding page's cursor.
    rows[1] = rows[0];
    EXPECT_FALSE(validateHistoryPage(wirePage(rows), AGENT, RESIDENT, "", 0, page)) << "duplicate row";
    rows.erase(1);
    EXPECT_FALSE(validateHistoryPage(wirePage(rows, FIRST), AGENT, RESIDENT, FIRST, 0, page))
        << "the cursor row cannot repeat on the next page";

    LLSD wrong = wirePage(LLSD::emptyArray());
    wrong["conversation_id"] = directConversationId(AGENT, LLUUID::null);
    EXPECT_FALSE(validateHistoryPage(wrong, AGENT, RESIDENT, "", 0, page)) << "another conversation";

    // LLSD would happily coerce "100" to 100; the wire contract is exact types.
    wrong = wirePage(LLSD::emptyArray());
    wrong["limit"] = "100";
    EXPECT_FALSE(validateHistoryPage(wrong, AGENT, RESIDENT, "", 0, page)) << "coercible limit type";
}

TEST(LLChatServiceHistoryCoreTest, ConversationListRejectsDuplicatesAndSkipsSystemPeer)
{
    LLSD list = LLSD::emptyArray();
    LLSD entry;
    entry["conversation_type"] = "direct";
    entry["conversation_id"] = directConversationId(AGENT, RESIDENT);
    entry["other_participant_id"] = RESIDENT.asString();
    entry["last_msg_id"] = SECOND;
    list.append(entry);

    std::vector<ListEntry> entries;
    EXPECT_TRUE(validateConversationList(list, AGENT, entries)) << "strict list accepted";

    list.append(entry);
    EXPECT_FALSE(validateConversationList(list, AGENT, entries)) << "duplicate resident rejected";

    // The null participant carries system traffic, which has no resident history.
    LLSD null_list = LLSD::emptyArray();
    entry["other_participant_id"] = LLUUID::null.asString();
    entry["conversation_id"] = directConversationId(AGENT, LLUUID::null);
    null_list.append(entry);
    EXPECT_TRUE(validateConversationList(null_list, AGENT, entries)) << "null system participant ignored";
    EXPECT_TRUE(entries.empty()) << "system conversation is not scheduled";
}

TEST(LLChatServiceHistoryCoreTest, ParseCreatedAtAcceptsOnlyWellFormedTimestamps)
{
    struct Case { const char* text; bool accepted; const char* why; };
    const Case cases[] = {
        // The supported UTC, explicit-offset, offset-less, and fractional forms.
        {"2026-08-12T12:34:56Z", true, "UTC"},
        {"2026-08-12T12:34:56+02:30", true, "explicit offset"},
        {"2026-08-12T12:34:56", true, "no offset"},
        {"2026-08-12T12:34:56.123Z", true, "fractional seconds"},
        {"2024-02-29T12:34:56Z", true, "leap day"},
        // Malformed suffixes and noncanonical field shapes.
        {"2026-08-12T12:34:56Z123", false, "trailing data"},
        {"2026-08-12T12:34:56+99:99", false, "offset out of range"},
        {"2026-+1-12T12:34:56Z", false, "signed date field"},
        {"2026-08-12T12:34:56.Z", false, "empty fraction"},
        {"2026-8-12T12:34:56Z", false, "short field width"},
        // Calendar and clock ranges, checked after the shape validates.
        {"2026-13-12T12:34:56Z", false, "month"},
        {"2026-08-35T12:34:56Z", false, "day"},
        {"2026-02-29T12:34:56Z", false, "leap day in a non-leap year"},
        {"2026-08-12T24:34:56Z", false, "hour"},
        {"2026-08-12T12:60:56Z", false, "minute"},
        {"2026-08-12T12:34:60Z", false, "second"},
    };
    for (const Case& c : cases)
    {
        std::string normalized;
        EXPECT_EQ(parseCreatedAt(c.text, normalized), c.accepted) << c.text << " (" << c.why << ")";
    }
}

TEST(LLChatServiceHistoryCoreTest, PersistedDirectDialogUsesAllowlist)
{
    // Persisted history uses an explicit IM-dialog allowlist, not a denylist.
    EXPECT_TRUE(persistedDirectDialog(38));
    EXPECT_FALSE(persistedDirectDialog(99));
}

TEST(LLChatServiceHistoryCoreTest, QuoteCsvFollowsRfc4180)
{
    EXPECT_EQ(quoteCsv("comma, quote \" and\nnewline"), "\"comma, quote \"\" and\nnewline\"");
}

// ---------------------------------------------------------------------------
// Archive scanning
// ---------------------------------------------------------------------------

// A minimal ascending archive used by the valid, torn, and corrupt scan cases.
std::string validArchive()
{
    Row first;
    Row second;
    first.conversation_id = directConversationId(AGENT, RESIDENT);
    second.conversation_id = first.conversation_id;
    first.msg_id = FIRST;
    second.msg_id = SECOND;
    first.from_id = AGENT;
    second.from_id = RESIDENT;
    first.from_name = "Resident";
    second.from_name = first.from_name;
    first.message = "first";
    second.message = "second, quoted";
    first.created_at = "2026-08-12T12:34:56Z";
    second.created_at = first.created_at;
    EXPECT_TRUE(parseTimeUuid(first.msg_id, first.key));
    EXPECT_TRUE(parseTimeUuid(second.msg_id, second.key));

    std::ostringstream output;
    output << CSV_HEADER;
    writeCsvRow(output, first);
    writeCsvRow(output, second);
    return output.str();
}

TEST(LLChatServiceHistoryCoreTest, ScanArchiveCapsDisplayButKeepsDurableOldest)
{
    NamedTempFile file("chatservice", validArchive());
    TimeUuidKey oldest;
    ASSERT_TRUE(parseTimeUuid(FIRST, oldest));

    ArchiveScan scan;
    ASSERT_TRUE(scanArchive(file.getPath().string(), AGENT, RESIDENT, 0, 1, scan));
    EXPECT_EQ(scan.row_count, U32(2)) << "every row is summarized";
    EXPECT_TRUE(scan.oldest == oldest) << "the display cap does not hide the durable oldest row";
    ASSERT_EQ(scan.display_rows.size(), size_t(1)) << "display is capped";
    EXPECT_EQ(scan.display_rows.front().msg_id, std::string(SECOND)) << "the newest row is displayed";
}

TEST(LLChatServiceHistoryCoreTest, ScanArchiveReportsTornTail)
{
    // An incomplete final quoted record is repairable torn-tail state.
    NamedTempFile file("chatservice", validArchive() + "\"unterminated");
    ArchiveScan scan;
    EXPECT_FALSE(scanArchive(file.getPath().string(), AGENT, RESIDENT, 0, 0, scan));
    EXPECT_EQ(scan.state, ARCHIVE_TORN);
}

TEST(LLChatServiceHistoryCoreTest, ScanArchiveReportsCompleteBadRowAsCorrupt)
{
    // A newline-terminated row with an unsupported dialog is complete corruption,
    // not a repairable EOF fragment.
    std::string content = validArchive();
    const std::string needle = ",0,2026-08-12T12:34:56Z\n";
    const size_t last = content.rfind(needle);
    ASSERT_NE(last, std::string::npos) << "the fixture's CSV layout changed";
    content.replace(last, needle.size(), ",99,2026-08-12T12:34:56Z\n");

    NamedTempFile file("chatservice", content);
    ArchiveScan scan;
    EXPECT_FALSE(scanArchive(file.getPath().string(), AGENT, RESIDENT, 0, 0, scan));
    EXPECT_EQ(scan.state, ARCHIVE_CORRUPT);
}

// ---------------------------------------------------------------------------
// Mute list prerequisite
// ---------------------------------------------------------------------------

TEST(LLChatServiceHistoryCoreTest, OnlyServerValidatedMuteListsAreAuthoritative)
{
    // A full server response on first login and a server-validated cache on the
    // next login satisfy the same ChatService prerequisite. A timeout fallback
    // was never validated by the server and stays closed.
    struct Case { bool (*source)(); bool authoritative; const char* what; };
    const Case cases[] = {
        {&LLMuteListTestAccess::server, true, "full server response"},
        {&LLMuteListTestAccess::serverEmpty, true, "empty server response"},
        {&LLMuteListTestAccess::serverCache, true, "warm-cache relog"},
        {&LLMuteListTestAccess::fallbackCache, false, "fallback cache"},
    };
    for (const Case& c : cases)
    {
        EXPECT_EQ(c.source(), c.authoritative) << c.what;
    }
}

// ---------------------------------------------------------------------------
// Occurrence matching
// ---------------------------------------------------------------------------

TEST(LLChatServiceHistoryCoreTest, SameDirectSenderNameComparesResidentIdentity)
{
    // ChatService uses legacy names, the viewer uses resident names, and complete
    // transcript names carry the resident name in parentheses. Display names
    // change and collide, so they never decide identity.
    struct Case { const char* left; const char* right; bool same; const char* why; };
    const Case cases[] = {
        {"Bridie Linden", "bridie.linden", true, "legacy and resident names"},
        {"Bridie (bridie.linden)", "Bridie Linden", true, "complete and legacy names"},
        {"Bridie (bridie.linden)", "bridie.linden", true, "complete and resident names"},
        {"beanie lin alt (danyanka)", "danyanka Resident", true, "single name and Resident suffix"},
        {"BRIDIE.LINDEN", "Bridie Linden", true, "case-insensitive"},
        {"Old Name (bridie.linden)", "New Name (bridie.linden)", true, "display name changed"},
        {"bridie.linden", "beanie.tester", false, "different residents"},
        {"Bridie (bridie.linden)", "Bridie (danyanka)", false, "same display name, different residents"},
        {"Bridie", "Bridie (bridie.linden)", false, "display name alone"},
        {"", "", false, "missing names"},
    };
    for (const Case& c : cases)
    {
        EXPECT_EQ(sameDirectSenderName(c.left, c.right), c.same)
            << '"' << c.left << "\" vs \"" << c.right << "\" (" << c.why << ")";
    }
}

TEST(LLChatServiceHistoryCoreTest, LegacyWallMayPrecedeServiceUsesEarlierOffset)
{
    // Plaintext logs record SLT wall time, which is UTC-7 or UTC-8. The earlier
    // UTC-7 reading decides admission, so a row between the two stays ambiguous.
    const F64 wall = 1000.0;
    const F64 daylight_utc = wall + 7.0 * 3600.0;
    struct Case { F64 service; bool may_precede; const char* why; };
    const Case cases[] = {
        {daylight_utc + 1.0, true, "possible pre-boundary row"},
        {daylight_utc, false, "row at the boundary"},
        {daylight_utc - 1.0, false, "post-boundary row"},
        {daylight_utc + 30.0 * 60.0, true, "between the UTC-7 and UTC-8 readings"},
    };
    for (const Case& c : cases)
    {
        EXPECT_EQ(legacyWallMayPrecedeService(wall, c.service), c.may_precede) << c.why;
    }
}

TEST(LLChatServiceHistoryCoreTest, OfflineDeliveryMatchesByOriginalText)
{
    LLSD history;
    history["from_id"] = RESIDENT;
    history["message"] = "hello 1";
    history["timestamp"] = 1789005928;
    history["chat_service_msg_id"] = FIRST;

    // Offline delivery carries its original body independently of the localized notice.
    LLSD delivered = history;
    delivered.erase("chat_service_msg_id");
    delivered["message"] = "(Saved Wed Sep 09 22:05:28 2026)hello 1";
    delivered["chat_service_original_text"] = "hello 1";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered))
        << "offline service copy matches delivered original";
    delivered["message"] = "(Enregistre le mercredi)hello 1";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered))
        << "offline notice localization does not affect identity";
    delivered["message"] = "hello 1 (bonjour 1)";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered)) << "translation does not affect identity";

    // Never infer original text by stripping something the sender may have typed.
    delivered["message"] = "(Saved Wed Sep 09 22:05:28 2026)hello 1";
    delivered["chat_service_original_text"] = delivered["message"];
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "literal saved prefix remains message content";
    delivered.erase("chat_service_original_text");
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "unidentified decorated text is not guessed";
    delivered["message"] = "hello 1";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered)) << "plain live delivery still matches";
    delivered["from_id"] = AGENT;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered)) << "another sender stays distinct";
    delivered["from_id"] = RESIDENT;
    delivered["timestamp"] = 1789005988;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered)) << "another send minute stays distinct";
}

TEST(LLChatServiceHistoryCoreTest, PlaintextMatchesOfflineDeliveryByLogMinute)
{
    LLSD delivered;
    delivered["from_id"] = RESIDENT;
    delivered["from"] = "peppertest Resident";
    delivered["message"] = "(Saved Wed Sep 09 22:05:28 2026)hello 1";
    delivered["chat_service_original_text"] = "hello 1";
    delivered["timestamp"] = 1789005928;
    delivered["chat_service_log_timestamp"] = 1789092365;

    // An offline message delivered the next day has a plaintext receipt minute
    // that differs from its service send minute; both copies identify the same delivery.
    LLSD legacy;
    legacy["from"] = "peppertest";
    legacy["message"] = delivered["message"];
    const F64 logged_minute = (1789092365 / 60) * 60;
    legacy["chat_service_legacy_wall_time"] = logged_minute - 7.0 * 3600.0;
    EXPECT_TRUE(sameDirectHistoryOccurrence(legacy, delivered)) << "plaintext matches the delivery minute";
    legacy["chat_service_legacy_wall_time"] = logged_minute - 8.0 * 3600.0;
    EXPECT_TRUE(sameDirectHistoryOccurrence(legacy, delivered))
        << "plaintext accepts the standard-time SLT offset";
    legacy["message"] = "hello 1";
    EXPECT_FALSE(sameDirectHistoryOccurrence(legacy, delivered))
        << "plaintext matches its logged body exactly";
    legacy["message"] = delivered["message"];
    legacy.erase("chat_service_legacy_wall_time");
    EXPECT_FALSE(sameDirectHistoryOccurrence(legacy, delivered)) << "undated plaintext is not guessed";
}

TEST(LLChatServiceHistoryCoreTest, InterleaveKeepsLiveOrderAndPlacesHistoryByTime)
{
    auto row = [](const std::string& text, S32 timestamp)
    {
        return LLSD().with("message", text).with("timestamp", timestamp);
    };
    const std::list<LLSD> live{
        row("hello 3", 1789005932), row("hello 2", 1789005930), row("hello 1", 1789005928)
    };
    const std::list<LLSD> history{row("hello", 1789005955), row("older", 1789005800)};
    // Lists are newest first. Comparing the whole sequence (rather than walking
    // an iterator) reports every misplaced row and can't run off the end.
    auto bodies = [](const std::list<LLSD>& rows)
    {
        std::vector<std::string> result;
        for (const LLSD& r : rows) result.push_back(r["message"].asString());
        return result;
    };
    // The fourth message follows the offline deliveries, each delivery keeps its
    // place, and older history precedes the live conversation.
    EXPECT_EQ(bodies(interleaveDirectHistory(history, live)),
              (std::vector<std::string>{"hello", "hello 3", "hello 2", "hello 1", "older"}));

    // Timestamp ties keep the existing live row later; undated history stays at the start.
    EXPECT_EQ(bodies(interleaveDirectHistory({row("tie", 1789005930), row("undated", 0)}, live)),
              (std::vector<std::string>{"hello 3", "hello 2", "tie", "hello 1", "undated"}));
    EXPECT_TRUE(live.size() == 3 && history.size() == 2) << "interleaving leaves source lists unchanged";
}

TEST(LLChatServiceHistoryCoreTest, IncomingRepeatInSameMinuteStaysDistinct)
{
    // A retained service row at :05 is a different occurrence from a new send at
    // :35, even when its sender, text, and minute are identical.
    LLSD history;
    history["from_id"] = RESIDENT;
    history["message"] = "ok";
    history["timestamp"] = 1789005905;
    history["chat_service_msg_id"] = FIRST;

    LLSD delivered = history;
    delivered.erase("chat_service_msg_id");
    delivered["timestamp"] = 1789005935;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "a later repeat in the same minute stays distinct";
    delivered["timestamp"] = 1789005904;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "a preceding send in the same minute stays distinct";
    delivered["timestamp"] = 1789005905;
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered)) << "the matching service second reconciles";

    // Missing precision provides no evidence for consuming a service occurrence.
    delivered["timestamp"] = 0;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered)) << "an untimed delivery stays distinct";
}

TEST(LLChatServiceHistoryCoreTest, LocalEchoToleratesSkewButNotSenderOrBody)
{
    LLSD history;
    history["from_id"] = AGENT;
    history["message"] = "hello";
    history["timestamp"] = 1789005905;
    history["chat_service_msg_id"] = FIRST;

    // Outgoing echoes use a local clock; server persistence may occur in another second.
    LLSD echo = history;
    echo.erase("chat_service_msg_id");
    echo["chat_service_time_source"] = "local";
    echo["timestamp"] = 1789005904;
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, echo)) << "local send before persistence reconciles";
    echo["timestamp"] = 1789005906;
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, echo)) << "local clock ahead of the server reconciles";

    // Timestamp tolerance keeps sender/body identity and rejects a full minute of skew.
    echo["message"] = "hello (bonjour)";
    echo["chat_service_original_text"] = "hello";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, echo))
        << "translated local echo reconciles its original body";
    echo["chat_service_original_text"] = "another message";
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, echo)) << "different local body stays distinct";
    echo["chat_service_original_text"] = "hello";
    echo["from_id"] = RESIDENT;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, echo))
        << "another sender stays distinct for local time";
    echo["from_id"] = AGENT;
    echo["timestamp"] = 1789005965;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, echo))
        << "local time a full minute away stays distinct";

    // Supplied timestamps use exact seconds even for the current agent's messages.
    echo["timestamp"] = 1789005906;
    echo["chat_service_time_source"] = "sent";
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, echo))
        << "supplied outgoing timestamp requires exact seconds";
    echo["timestamp"] = 1789005905;
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, echo))
        << "supplied outgoing timestamp matches its service second";
    echo["chat_service_time_source"] = "local";
    history["timestamp"] = 0;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, echo))
        << "local provenance does not make an untimed service row match";
}

// Repeated incoming bodies share a plaintext minute but have distinct supplied seconds.
LLSD repeatedDelivery(S32 second)
{
    LLSD message;
    message["from_id"] = RESIDENT;
    message["from"] = "Example Resident";
    message["message"] = "ok";
    message["timestamp"] = 1789005900 + second;
    message["chat_service_log_timestamp"] = message["timestamp"];
    return message;
}

LLSD serviceCopy(const LLSD& delivery, const std::string& id)
{
    LLSD message = delivery;
    message["chat_service_msg_id"] = id;
    return message;
}

LLSD plaintextCopy(const LLSD& delivery)
{
    LLSD message;
    message["from"] = delivery["from"];
    message["message"] = delivery["message"];
    message["chat_service_legacy_wall_time"] =
        F64(delivery["timestamp"].asInteger() / 60 * 60) - 7.0 * 3600.0;
    return message;
}

TEST(LLChatServiceHistoryCoreTest, PartialServiceCoverageReconcilesBothDeliveries)
{
    const LLSD earlier = repeatedDelivery(5);
    const LLSD later = repeatedDelivery(35);
    const LLSD legacy = plaintextCopy(earlier);
    const LLSD service = serviceCopy(later, FIRST);

    // Partial coverage leaves plaintext before the only service row, which must
    // reserve the :35 delivery before the plaintext minute can consume it.
    for (bool history_reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
        for (bool live_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
            std::list<LLSD> history{legacy, service};
            std::list<LLSD> live{later, earlier};
            if (history_reversed) history.reverse();
            if (live_reversed) live.reverse();
            EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                << "partial service coverage reconciles both deliveries in either order";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, EachLiveOccurrenceConsumesOneHistoryRow)
{
    const LLSD earlier = repeatedDelivery(5);
    const LLSD later = repeatedDelivery(35);
    const LLSD legacy = plaintextCopy(earlier);
    LLSD keep_before = legacy;
    keep_before["message"] = "before";
    LLSD keep_after = legacy;
    keep_after["message"] = "after";
    const std::list<LLSD> history{legacy, keep_before, serviceCopy(later, FIRST), legacy, keep_after};
    const std::list<LLSD> live{later, earlier};

    // One exact reservation leaves only one occurrence for plaintext. Extra
    // identical history and unrelated rows remain in their original positions.
    const auto filtered = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(filtered.size(), size_t(3)) << "each live occurrence is consumed once";
    auto row = filtered.begin();
    EXPECT_EQ((*row++)["message"].asString(), "before") << "first unmatched row keeps its position";
    EXPECT_FALSE(row->has("chat_service_msg_id")) << "extra repeated occurrence retains its plaintext source";
    EXPECT_EQ((*row++)["message"].asString(), "ok") << "extra repeated occurrence remains";
    EXPECT_EQ((*row++)["message"].asString(), "after") << "last unmatched row keeps its position";
    EXPECT_EQ(history.size(), size_t(5)) << "history input is unchanged";
    EXPECT_EQ(live.size(), size_t(2)) << "live input is unchanged";
    EXPECT_EQ(filterDirectHistoryDuplicates(history, {}).size(), history.size())
        << "no live rows leaves history intact";
    EXPECT_TRUE(filterDirectHistoryDuplicates({}, live).empty()) << "no history leaves an empty result";
}

TEST(LLChatServiceHistoryCoreTest, ExactServiceMatchPrecedesLocalClockFallback)
{
    const LLSD supplied = repeatedDelivery(5);
    LLSD local = repeatedDelivery(34);
    local["chat_service_time_source"] = "local";
    const LLSD service_earlier = serviceCopy(supplied, FIRST);
    const LLSD service_later = serviceCopy(repeatedDelivery(35), SECOND);

    // A local-clock fallback must not take an exact supplied match's place,
    // regardless of the order of the service rows or live deliveries.
    for (bool history_reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
        for (bool live_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
            std::list<LLSD> history{service_earlier, service_later};
            std::list<LLSD> live{local, supplied};
            if (history_reversed) history.reverse();
            if (live_reversed) live.reverse();
            EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                << "exact service matches precede local-clock fallback";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, DecoratedPlaintextAndServiceCopiesBothReconcile)
{
    LLSD earlier = repeatedDelivery(5);
    LLSD later = repeatedDelivery(35);
    const LLSD service_earlier = serviceCopy(earlier, FIRST);
    const LLSD service_later = serviceCopy(later, SECOND);
    for (LLSD* delivery : {&earlier, &later})
    {
        (*delivery)["chat_service_original_text"] = "ok";
        (*delivery)["message"] = "ok (d'accord)";
    }
    const LLSD legacy = plaintextCopy(earlier);
    std::list<LLSD> history{legacy, service_later, legacy, service_earlier};
    const std::list<LLSD> live{later, earlier};

    // Translated or saved delivery can cover both its decorated plaintext and
    // raw service representation, with separate one-for-one consumption.
    EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
        << "decorated plaintext and raw service copies both reconcile";
    history.push_front(legacy);
    history.push_back(service_earlier);
    const auto filtered = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(filtered.size(), size_t(2)) << "extra occurrences in each representation remain";
    EXPECT_FALSE(filtered.front().has("chat_service_msg_id"))
        << "extra decorated plaintext retains its source";
    EXPECT_EQ(filtered.back()["chat_service_msg_id"].asString(), std::string(FIRST))
        << "extra service retains its source";
}

TEST(LLChatServiceHistoryCoreTest, OnlineReceiptToleratesServiceRecordingDelay)
{
    // Service creation can precede online delivery across a second boundary.
    LLSD history = serviceCopy(repeatedDelivery(0), FIRST);
    history["message"] = "123";
    history["datetime"] = "2026-09-10T17:17:00.904000Z";
    history["timestamp"] = S32(LLDate(history["datetime"].asString()).secondsSinceEpoch());
    LLSD delivered = history;
    delivered.erase("chat_service_msg_id");
    delivered["timestamp"] = 1789060621;
    delivered["chat_service_time_source"] = "receipt";
    EXPECT_TRUE(filterDirectHistoryDuplicates({history}, {delivered}).empty())
        << "online delivery reconciles the preceding service second";

    // Only online delivery admits this delay; offline send times retain their precision.
    delivered["chat_service_time_source"] = "sent";
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered)) << "offline send time stays exact";
    delivered["timestamp"] = 1789060619;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "offline send time rejects later service recording";
    delivered["chat_service_time_source"] = "receipt";
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered))
        << "online receipt can precede service recording";
    delivered["timestamp"] = 1789060681;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "delivery outside the rolling window stays distinct";

    // Elapsed delay crosses minute boundaries, with exact sender and body checks.
    history["timestamp"] = 1789060619;
    delivered["timestamp"] = 1789060620;
    EXPECT_TRUE(sameDirectHistoryOccurrence(history, delivered))
        << "delivery delay crosses a minute boundary";
    delivered["from_id"] = AGENT;
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "delivery tolerance retains sender identity";
    delivered["from_id"] = RESIDENT;
    delivered["message"] = "1234";
    EXPECT_FALSE(sameDirectHistoryOccurrence(history, delivered))
        << "delivery tolerance retains body identity";
}

TEST(LLChatServiceHistoryCoreTest, ReceiptConsumesNewestEligibleOccurrence)
{
    const LLSD earlier = serviceCopy(repeatedDelivery(0), FIRST);
    const LLSD later = serviceCopy(repeatedDelivery(1), SECOND);
    LLSD delivered = repeatedDelivery(1);
    delivered["chat_service_time_source"] = "receipt";

    // Prefer the most recent eligible occurrence when a receipt can match repeated
    // sends, preserving the earlier occurrence in history.
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        std::list<LLSD> history{earlier, later};
        if (reversed) history.reverse();
        const auto filtered = filterDirectHistoryDuplicates(history, {delivered});
        ASSERT_EQ(filtered.size(), size_t(1)) << "one live delivery consumes one service occurrence";
        EXPECT_EQ(filtered.front()["chat_service_msg_id"].asString(), std::string(FIRST))
            << "the earlier repeated send survives";
    }
}

TEST(LLChatServiceHistoryCoreTest, ReceiptMatchesPrecedeLocalAndPlaintextMatches)
{
    const LLSD earlier = serviceCopy(repeatedDelivery(0), FIRST);
    const LLSD later = serviceCopy(repeatedDelivery(1), SECOND);
    LLSD first_delivery = repeatedDelivery(1);
    first_delivery["chat_service_time_source"] = "receipt";
    LLSD second_delivery = first_delivery;

    // Two deliveries in one second remain separate occurrences even when one
    // service creation crossed the boundary.
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        std::list<LLSD> history{earlier, later};
        if (reversed) history.reverse();
        EXPECT_TRUE(filterDirectHistoryDuplicates(history, {first_delivery, second_delivery}).empty())
            << "both adjacent service occurrences reconcile one-for-one";
    }

    // Delivery matches reserve their occurrence before local clocks and plaintext minutes.
    LLSD local = repeatedDelivery(0);
    local["chat_service_time_source"] = "local";
    const LLSD much_later = serviceCopy(repeatedDelivery(35), SECOND);
    EXPECT_TRUE(filterDirectHistoryDuplicates({earlier, much_later}, {local, first_delivery}).empty())
        << "delivery matching precedes local-clock matching";
    const LLSD legacy = plaintextCopy(first_delivery);
    EXPECT_TRUE(filterDirectHistoryDuplicates({legacy, earlier}, {first_delivery, repeatedDelivery(35)}).empty())
        << "delivery matching precedes plaintext matching";
}

TEST(LLChatServiceHistoryCoreTest, ReceiptWindowUsesElapsedSecondsAcrossBoundaries)
{
    // Service lead and delivery delay use elapsed seconds across minute, hour,
    // and day boundaries instead of comparing calendar minutes.
    for (const char* created : {"2026-09-10T12:34:01Z", "2026-09-10T12:59:59Z",
                               "2026-09-10T13:00:01Z", "2026-09-10T23:59:59Z",
                               "2026-09-11T00:00:01Z"})
    {
        SCOPED_TRACE(created);
        LLSD history = serviceCopy(repeatedDelivery(0), FIRST);
        const S32 timestamp = S32(LLDate(created).secondsSinceEpoch());
        history["timestamp"] = timestamp;
        LLSD delivered = repeatedDelivery(0);
        delivered["chat_service_time_source"] = "receipt";
        for (S32 delay : {-5, -4, -2, -1, 0, 2, 5, 30, 60})
        {
            SCOPED_TRACE(::testing::Message() << "delay=" << delay);
            delivered["timestamp"] = timestamp + delay;
            EXPECT_TRUE(filterDirectHistoryDuplicates({history}, {delivered}).empty())
                << "receipt inside the rolling window reconciles";
        }
        for (S32 delay : {-6, 61})
        {
            SCOPED_TRACE(::testing::Message() << "delay=" << delay);
            delivered["timestamp"] = timestamp + delay;
            EXPECT_EQ(filterDirectHistoryDuplicates({history}, {delivered}).size(), size_t(1))
                << "receipt outside the rolling window remains";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, DelayedRepeatsReconcileInAnySourceOrder)
{
    // Both sides can contain repeated bodies with different delays or service
    // lead. Newest-first pairing keeps a newer receipt from consuming an older
    // receipt's only candidate, even when their timestamps match exactly.
    for (const auto times : {std::array<S32, 4>{0, 15, 5, 30}, {0, 15, 30, 75},
                            {0, 10, 10, 65}, {65, 70, 60, 65}, {0, 6, -4, 2}})
    {
        const LLSD first = serviceCopy(repeatedDelivery(times[0]), FIRST);
        const LLSD second = serviceCopy(repeatedDelivery(times[1]), SECOND);
        LLSD first_delivery = repeatedDelivery(times[2]);
        LLSD second_delivery = repeatedDelivery(times[3]);
        first_delivery["chat_service_time_source"] = "receipt";
        second_delivery["chat_service_time_source"] = "receipt";
        for (bool history_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
            for (bool live_reversed : {false, true})
            {
                SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
                std::list<LLSD> history{first, second};
                std::list<LLSD> live{first_delivery, second_delivery};
                if (history_reversed) history.reverse();
                if (live_reversed) live.reverse();
                EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                    << "delayed repeats reconcile independently of source order";
            }
        }
    }
}

// Stable service IDs let the view retain context without guessing plaintext identity.
LLSD contextRow(U8 ordinal)
{
    LLUUID id(FIRST);
    id.mData[3] = ordinal;
    LLSD row = serviceCopy(repeatedDelivery(ordinal * 10), id.asString().c_str());
    row["message"] = std::to_string(ordinal);
    return row;
}

LLSD liveCopy(LLSD row)
{
    row.erase("chat_service_msg_id");
    row["is_history"] = false;
    return row;
}

TEST(LLChatServiceHistoryCoreTest, ComposePreviewIsIdempotentAndCanonical)
{
    const LLSD first = serviceCopy(repeatedDelivery(5), FIRST);
    const LLSD second = serviceCopy(repeatedDelivery(35), SECOND);
    const LLSD legacy = plaintextCopy(first);
    History history;
    history.setLoaded(mergeDirectHistory({legacy, legacy, legacy}, {first}));

    // Reapplying a preview must not consume the next identical plaintext occurrence.
    const Messages expected{legacy, first, second};
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({second, first}, {}, 10);
        EXPECT_TRUE(sameRows(result, expected)) << "preview keeps all three occurrences, chronologically";
    }

    // Canonical ID identity wins over a stale preview, and limits follow reconciliation.
    LLSD stale = first;
    stale["message"] = "stale preview";
    const auto limited = history.compose({second, stale, second}, {}, 2);
    ASSERT_EQ(limited.size(), size_t(2)) << "duplicate IDs do not evict other history";
    EXPECT_EQ(limited.front()["message"].asString(), std::string("ok")) << "canonical value wins";
    EXPECT_EQ(limited.back()["chat_service_msg_id"].asString(), std::string(SECOND))
        << "service tail stays in TimeUUID order";
}

TEST(LLChatServiceHistoryCoreTest, ComposeRetainsVisibleContextAcrossRollover)
{
    const Messages initial{contextRow(1), contextRow(2), contextRow(3)};
    const Messages bounded{contextRow(2), contextRow(3), contextRow(4)};
    const LLSD delivered = liveCopy(contextRow(4));
    History history;
    history.setLoaded(initial);
    history.compose({}, {}, 3, true);
    history.setLoaded(bounded);
    auto result = history.compose({}, {delivered}, 3, true);
    ASSERT_EQ(result.size(), size_t(3)) << "live copy does not evict older visible context";
    EXPECT_EQ(result.front()["message"].asString(), std::string("1")) << "oldest context survives rollover";

    // A late delivery may replace any retained row, including the newest one.
    for (U8 ordinal : {2, 3})
    {
        SCOPED_TRACE(::testing::Message() << "ordinal=" << S32(ordinal));
        history.clear();
        history.setLoaded(initial);
        history.compose({}, {}, 3, true);
        history.setLoaded(bounded);
        history.compose({}, {delivered}, 3, true);
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            result = history.compose({}, {liveCopy(contextRow(ordinal)), delivered}, 3, true);
            ASSERT_EQ(result.size(), size_t(2)) << "late live delivery replaces one retained occurrence";
            EXPECT_EQ(result.front()["message"].asString(), std::string("1")) << "unrelated context remains";
        }
    }

    history.clear();
    history.setLoaded(initial);
    history.compose({}, {}, 3, true);
    history.setLoaded({contextRow(4), contextRow(5), contextRow(6)});
    const Messages live{liveCopy(contextRow(6)), liveCopy(contextRow(5)), delivered};
    EXPECT_EQ(history.compose({}, live, 3, true).size(), size_t(3))
        << "an all-live source retains open history";
    EXPECT_EQ(history.compose({}, live, 3, true).size(), size_t(3))
        << "repeated all-live publication is stable";
    EXPECT_TRUE(history.compose({}, live, 3).empty()) << "hidden view releases old context";
    history.setLoaded(initial);
    history.compose({}, {}, 3, true);
    history.setLoaded({});
    EXPECT_TRUE(history.compose({}, {}, 3, true).empty()) << "empty load clears retained context";

    // Revoking service consent leaves plaintext, while deletion clears both sources.
    const LLSD legacy = plaintextCopy(repeatedDelivery(5));
    history.setLoaded({legacy, contextRow(1)});
    history.compose({}, {}, 3, true);
    history.clearService();
    EXPECT_EQ(history.compose({}, {}, 3, true).size(), size_t(1)) << "service revocation keeps legacy";
    history.clear();
    EXPECT_TRUE(history.compose({}, {}, 3, true).empty()) << "clear removes every historical source";
}

TEST(LLChatServiceHistoryCoreTest, ReplaceHistoryKeepsLiveRowsAndOffers)
{
    LLSD offer;
    offer["notification_id"] = AGENT;
    offer["timestamp"] = 0;
    offer["is_history"] = false;
    LLSD first = liveCopy(contextRow(4));
    LLSD second = first;
    first["message"] = "test";
    second["message"] = "test";
    second["timestamp"] = first["timestamp"].asInteger() + 1;
    Messages current{second, first, offer};
    EXPECT_TRUE(replaceHistory(current, {contextRow(1)}, true)) << "initial history changes the model";
    ASSERT_EQ(current.size(), size_t(4)) << "two live tests and the offer survive";
    auto row = current.begin();
    EXPECT_EQ((*row++)["message"].asString(), std::string("test")) << "latest test stays live";
    EXPECT_EQ((*row++)["message"].asString(), std::string("test")) << "first test stays live";
    EXPECT_EQ((*row)["notification_id"].asUUID(), AGENT) << "inline offer identity survives";
    EXPECT_FALSE(replaceHistory(current, {contextRow(1)}, true)) << "identical publication avoids replay";
    EXPECT_TRUE(replaceHistory(current, {}, true)) << "clearing history changes the model";
    EXPECT_EQ(current.size(), size_t(3)) << "clearing history retains both live sends and offer";
    S32 index = 3;
    for (const LLSD& message : current)
    {
        EXPECT_EQ(message["index"].asInteger(), --index) << "indexes remain contiguous";
    }
}

TEST(LLChatServiceHistoryCoreTest, CaptureLiveMessagePreservesTimeProvenance)
{
    constexpr U32 received = 1789060621;
    for (bool supplied : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "supplied=" << supplied);
        U32 timestamp = supplied ? received : 0;
        LLSD captured = captureLiveMessage("123", timestamp, incomingContext("123", true), received);
        EXPECT_EQ(timestamp, received) << "supplied and synthesized receipt times agree";
        captured = captureLiveMessage("123 (translated)", timestamp, captured, received + 90);
        LLSD row = repeatedDelivery(0);
        row["timestamp"] = static_cast<S32>(timestamp);
        row["message"] = "123 (translated)";
        recordLiveMessage(row, captured, received + 90);
        EXPECT_EQ(row["chat_service_original_text"].asString(), std::string("123"))
            << "translation preserves original body";
        EXPECT_EQ(row["chat_service_time_source"].asString(), std::string("receipt"))
            << "translation preserves receipt provenance";
        EXPECT_EQ(row["chat_service_log_timestamp"].asInteger(), S32(received + 90))
            << "logging time follows translation completion";
        LLSD service = serviceCopy(repeatedDelivery(0), FIRST);
        service["message"] = "123";
        service["timestamp"] = S32(received - 1);
        EXPECT_TRUE(sameDirectHistoryOccurrence(service, row))
            << "translation delay does not affect service matching";
        service["timestamp"] = S32(received + 1);
        EXPECT_TRUE(sameDirectHistoryOccurrence(service, row))
            << "later service recording matches the captured receipt";
    }

    U32 timestamp = received - 86400;
    LLSD offline = captureLiveMessage("(Saved yesterday)123", timestamp, incomingContext("123", false), received);
    EXPECT_EQ(timestamp, received - 86400) << "offline delivery keeps the send time";
    EXPECT_EQ(offline["chat_service_time_source"].asString(), std::string("sent"))
        << "offline time is authoritative";
    timestamp = 0;
    offline = captureLiveMessage("(Saved)123", timestamp, incomingContext("123", false), received);
    EXPECT_EQ(offline["chat_service_time_source"].asString(), std::string("local"))
        << "missing send time cannot become authoritative";
    timestamp = 0;
    LLSD echo = captureLiveMessage("123", timestamp, LLSD(), received);
    EXPECT_EQ(echo["chat_service_time_source"].asString(), std::string("local"))
        << "outgoing echo captures its local clock";
    EXPECT_EQ(timestamp, received) << "outgoing echo captures before translation";
}

TEST(LLChatServiceHistoryCoreTest, ComposeRetainsPlaintextAcrossServiceRollover)
{
    const LLSD old = contextRow(1);
    const LLSD legacy = plaintextCopy(old);
    const LLSD live = liveCopy(contextRow(4));
    History history;
    history.setLoaded({legacy, contextRow(2), contextRow(3)});
    history.compose({}, {}, 3, true);
    history.setLoaded({contextRow(2), contextRow(3), contextRow(4)});
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({}, {live}, 3, true);
        ASSERT_EQ(result.size(), size_t(3)) << "capped service rollover retains older plaintext";
        EXPECT_FALSE(result.front().has("chat_service_msg_id")) << "retained plaintext keeps its source";
    }
    history.setLoaded({old, contextRow(2), contextRow(3)});
    auto result = history.compose({}, {live}, 3, true);
    ASSERT_EQ(result.size(), size_t(3)) << "new archive row replaces retained plaintext";
    EXPECT_EQ(result.front()["chat_service_msg_id"].asString(), old["chat_service_msg_id"].asString())
        << "replaced plaintext acquires the canonical ID";

    // Each window may already have consumed a different member of repeated plaintext.
    const LLSD first = serviceCopy(repeatedDelivery(5), FIRST);
    const LLSD second = serviceCopy(repeatedDelivery(35), SECOND);
    const LLSD repeat = plaintextCopy(first);
    const Messages left = mergeDirectHistory({repeat, repeat, repeat}, {first});
    const Messages right = mergeDirectHistory({repeat, repeat, repeat}, {second});
    result = mergeDirectHistory(left, right);
    EXPECT_EQ(result.size(), size_t(3)) << "overlapping windows preserve three original occurrences";
    EXPECT_EQ(mergeDirectHistory(result, right).size(), size_t(3)) << "repeated seam publication is stable";
    EXPECT_EQ(mergeDirectHistory(right, left).size(), size_t(3)) << "source window order preserves counts";
}

TEST(LLChatServiceHistoryCoreTest, RecreatedSessionKeepsOfflineRepeatInPlace)
{
    // Recreating a session leaves only the latest delivery live. An offline repeat
    // within its receipt window must retain its earlier place in the transcript.
    LLSD earlier = contextRow(1);
    earlier["message"] = "hello";
    earlier["timestamp"] = 1789092403;
    LLSD between = contextRow(2);
    between["message"] = "6";
    between["timestamp"] = 1789092414;
    LLSD later = contextRow(3);
    later["message"] = "hello";
    later["timestamp"] = 1789092446;
    const Messages archive{earlier, between, later};

    for (S32 delay : {-5, -1, 0, 2, 15})
    {
        SCOPED_TRACE(::testing::Message() << "delay=" << delay);
        History history;
        history.setLoaded({earlier, between});
        LLSD delivery = liveCopy(later);
        delivery["chat_service_time_source"] = "receipt";
        delivery["timestamp"] = later["timestamp"].asInteger() + delay;
        Messages current{delivery};

        // The archive read can complete before the latest service head arrives.
        replaceHistory(current, history.compose({}, {delivery}, 10, true), true);
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose(archive, {delivery}, 10, true);
            ASSERT_EQ(composed.size(), size_t(2)) << "one delivery replaces only one historical occurrence";
            EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(),
                      earlier["chat_service_msg_id"].asString())
                << "the earlier hello retains its identity and position";
            const bool changed = replaceHistory(current, composed, true);
            EXPECT_EQ(changed, publication == 0) << "unchanged publications do not replay the transcript";
            ASSERT_EQ(current.size(), size_t(3)) << "both hellos and the intervening message remain";
        }

        // Reopening with all rows historical preserves the same message order.
        Messages reopened;
        replaceHistory(reopened, archive, true);
        auto expected = reopened.begin();
        for (const LLSD& row : current)
        {
            EXPECT_EQ(row["message"].asString(), (*expected++)["message"].asString())
                << "reopening preserves message order";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, ConversationListSystemEntryDoesNotBlockPeer)
{
    // System traffic may share a discovery response with ordinary resident history.
    LLSD peer;
    peer["conversation_type"] = "direct";
    peer["conversation_id"] = directConversationId(AGENT, RESIDENT);
    peer["other_participant_id"] = RESIDENT.asString();
    peer["last_msg_id"] = SECOND;
    LLSD system = peer;
    system["conversation_id"] = directConversationId(AGENT, LLUUID::null);
    system["other_participant_id"] = LLUUID::null.asString();

    for (bool system_first : {true, false})
    {
        SCOPED_TRACE(::testing::Message() << "system_first=" << system_first);
        LLSD list = LLSD::emptyArray();
        list.append(system_first ? system : peer);
        list.append(system_first ? peer : system);
        std::vector<ListEntry> entries;
        EXPECT_TRUE(validateConversationList(list, AGENT, entries))
            << "system entry does not block resident discovery";
        ASSERT_EQ(entries.size(), size_t(1)) << "only the resident is scheduled";
        EXPECT_EQ(entries.front().resident_id, RESIDENT) << "resident identity preserved";
        EXPECT_EQ(entries.front().last_msg_id, std::string(SECOND)) << "history token preserved";
    }
}

TEST(LLChatServiceHistoryCoreTest, ReceiptsCapturedBeforeRecordingAreNotDuplicated)
{
    // Missing online wire timestamps are captured before the corresponding
    // service rows are recorded. The two representations describe one reply.
    Messages archive;
    Messages live;
    U8 ordinal = 0;
    for (const char* body : {"30", "thnk you"})
    {
        const U32 received = ordinal ? 1789489070 : 1789489012;
        LLSD service = contextRow(++ordinal);
        service["message"] = body;
        service["timestamp"] = static_cast<S32>(received + 1);
        archive.push_back(service);

        U32 timestamp = 0;
        const LLSD context = captureLiveMessage(body, timestamp, incomingContext(body, true), received);
        LLSD delivery = liveCopy(service);
        delivery["timestamp"] = static_cast<S32>(timestamp);
        recordLiveMessage(delivery, context, received);
        live.push_front(delivery);
    }

    // Preview and durable reads can arrive in either order. Repeated publication
    // must keep both live replies without adding historical copies or replaying them.
    for (bool loaded_first : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "loaded_first=" << loaded_first);
        History history;
        if (loaded_first) history.setLoaded(archive);
        Messages current = live;
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose(archive, live, 200, true);
            EXPECT_TRUE(composed.empty()) << "recording after receipt does not add history copies";
            EXPECT_FALSE(replaceHistory(current, composed, true))
                << "unchanged live replies do not need replay";
            ASSERT_EQ(current.size(), size_t(2)) << "both replies remain visible once";
            history.setLoaded(archive);
        }

        const auto durable = history.compose({}, live, 200, true);
        EXPECT_TRUE(durable.empty()) << "durable read reconciles after preview expires";
        EXPECT_FALSE(replaceHistory(current, durable, true)) << "durable publication does not replay replies";
        EXPECT_EQ(current.front()["message"].asString(), std::string("thnk you"))
            << "newest reply retains delivery order";
        EXPECT_EQ(current.back()["message"].asString(), std::string("30"))
            << "earliest reply retains delivery order";
        EXPECT_FALSE(current.front()["is_history"].asBoolean()) << "newest reply stays live";
        EXPECT_FALSE(current.back()["is_history"].asBoolean()) << "earliest reply stays live";
    }
}

TEST(LLChatServiceHistoryCoreTest, LaterServiceRepeatKeepsItsIdAndPosition)
{
    // With only the first delivery live, a later identical service message is a
    // separate occurrence. Preserve its ID and the intervening message's position.
    LLSD earlier = contextRow(1);
    earlier["message"] = "hello";
    LLSD between = contextRow(2);
    between["message"] = "6";
    between["timestamp"] = earlier["timestamp"].asInteger() + 15;
    LLSD later = contextRow(3);
    later["message"] = "hello";
    later["timestamp"] = earlier["timestamp"].asInteger() + 30;
    LLSD delivery = liveCopy(earlier);
    delivery["chat_service_time_source"] = "receipt";
    History history;
    history.setLoaded({earlier, between, later});

    const auto composed = history.compose({}, {delivery}, 200, true);
    ASSERT_EQ(composed.size(), size_t(2)) << "one receipt consumes one occurrence";
    EXPECT_EQ(composed.back()["chat_service_msg_id"].asString(), later["chat_service_msg_id"].asString())
        << "later repeat keeps its service ID";
    Messages current{delivery};
    EXPECT_TRUE(replaceHistory(current, composed, true)) << "unseen service messages enter the transcript";
    ASSERT_EQ(current.size(), size_t(3)) << "three real occurrences remain";
    auto row = current.begin();
    EXPECT_EQ((*row++)["chat_service_msg_id"].asString(), later["chat_service_msg_id"].asString())
        << "later repeat follows intervening message";
    EXPECT_EQ((*row++)["message"].asString(), std::string("6")) << "intervening message keeps its position";
    EXPECT_FALSE((*row)["is_history"].asBoolean()) << "earliest occurrence keeps its live delivery";
}

// These regressions repeat one outgoing body under distinct service IDs.
LLSD outgoingRepeat(U8 ordinal, S32 timestamp)
{
    LLSD row = contextRow(ordinal);
    row["from_id"] = AGENT;
    row["message"] = "linden bear castle";
    row["timestamp"] = timestamp;
    row.erase("chat_service_log_timestamp");
    return row;
}

// Exercise the real outgoing capture path, including original text and log time.
LLSD localEcho(const LLSD& service, S32 skew = 0)
{
    U32 timestamp = 0;
    const U32 now = U32(service["timestamp"].asInteger() + skew);
    const LLSD context = captureLiveMessage(service["message"].asString(), timestamp, LLSD(), now);
    LLSD echo = liveCopy(service);
    echo["timestamp"] = S32(timestamp);
    recordLiveMessage(echo, context, now);
    return echo;
}

TEST(LLChatServiceHistoryCoreTest, LocalEchoWindowSpansMinuteHourAndDayBoundaries)
{
    // Local echoes and service records may straddle a minute, hour, or day in
    // either direction while still describing the same outgoing message.
    for (const char* created : {"2026-10-30T17:28:59Z", "2026-10-30T17:29:00Z",
                               "2026-10-30T17:59:59Z", "2026-10-30T18:00:00Z",
                               "2026-10-30T23:59:59Z", "2026-10-31T00:00:00Z"})
    {
        SCOPED_TRACE(created);
        const S32 timestamp = S32(LLDate(created).secondsSinceEpoch());
        const LLSD service = outgoingRepeat(1, timestamp);

        // Preserve the previous maximum clock difference without requiring
        // both clocks to show the same calendar minute.
        for (S32 skew : {-59, -1, 0, 1, 59})
        {
            SCOPED_TRACE(::testing::Message() << "skew=" << skew);
            EXPECT_TRUE(filterDirectHistoryDuplicates({service}, {localEcho(service, skew)}).empty())
                << "local echo inside the rolling window reconciles";
        }

        // A full minute of separation remains outside the local-clock tolerance.
        for (S32 skew : {-61, -60, 60, 61})
        {
            SCOPED_TRACE(::testing::Message() << "skew=" << skew);
            EXPECT_EQ(filterDirectHistoryDuplicates({service}, {localEcho(service, skew)}).size(), size_t(1))
                << "local echo outside the rolling window stays distinct";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, RepeatsAcrossMinuteBoundaryKeepEarlierRepeat)
{
    // Two outgoing repeats cross 10:28/10:29 SLT with their service clock one
    // second behind. An earlier identical message must remain in history.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD earlier = outgoingRepeat(1, boundary - 30);
    LLSD between = contextRow(2);
    between["timestamp"] = S32(boundary - 15);
    Messages archive{earlier, between};
    Messages live;
    for (U8 ordinal : {3, 4})
    {
        const LLSD service = outgoingRepeat(ordinal, boundary - 5 + ordinal);
        archive.push_back(service);
        live.push_front(localEcho(service, 1));
    }

    // Preview and archive publications may arrive in either order. Each live
    // echo replaces one service occurrence without replaying unchanged messages.
    for (bool loaded_first : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "loaded_first=" << loaded_first);
        History history;
        if (loaded_first) history.setLoaded(archive);
        Messages current = live;
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose(archive, live, 200, true);
            ASSERT_EQ(composed.size(), size_t(2)) << "each outgoing echo consumes one history copy";
            EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(),
                      earlier["chat_service_msg_id"].asString())
                << "earlier repeat retains its service ID";
            EXPECT_EQ(composed.back()["chat_service_msg_id"].asString(),
                      between["chat_service_msg_id"].asString())
                << "intervening message retains its position";
            EXPECT_EQ(replaceHistory(current, composed, true), publication == 0)
                << "unchanged publications do not replay the transcript";
            ASSERT_EQ(current.size(), size_t(4)) << "all four original messages remain";
            history.setLoaded(archive);
        }

        // Expiring the preview must not reintroduce copies from the durable read.
        const auto durable = history.compose({}, live, 200, true);
        EXPECT_FALSE(replaceHistory(current, durable, true))
            << "durable publication does not replay the transcript";
        EXPECT_FALSE(current.front()["is_history"].asBoolean()) << "outgoing message remains live";
    }
}

TEST(LLChatServiceHistoryCoreTest, PlaintextReadBeforeServicePreviewReconciles)
{
    // A plaintext-only initial read can precede a service preview across a minute.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD service = outgoingRepeat(1, boundary - 1);
    const LLSD echo = localEcho(service, 1);

    // Both stored representations belong to the one live echo.
    History history;
    history.setLoaded({plaintextCopy(echo)});
    const auto composed = history.compose({service}, {echo}, 200, true);
    EXPECT_EQ(composed.size(), size_t(0)) << "cross-minute service and plaintext copies both reconcile";
}

TEST(LLChatServiceHistoryCoreTest, LaterRepeatInPreviewKeepsItsPosition)
{
    // A later repeat can arrive in the service preview before its translation
    // completes, leaving only the earlier outgoing echo in the live set.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD earlier = outgoingRepeat(1, boundary - 1);
    LLSD between = contextRow(2);
    between["timestamp"] = boundary + 5;
    const LLSD later = outgoingRepeat(3, boundary + 20);
    const LLSD echo = localEcho(earlier);

    // The later repeat should keep its own position after the intervening row.
    History history;
    history.setLoaded({earlier, between, later});
    const auto composed = history.compose({}, {echo}, 200, true);
    ASSERT_EQ(composed.size(), size_t(2)) << "one local echo consumes one service occurrence";
    EXPECT_EQ(composed.back()["chat_service_msg_id"].asString(), later["chat_service_msg_id"].asString())
        << "later repeat keeps its service ID and position";
}

TEST(LLChatServiceHistoryCoreTest, ArchiveRolloverKeepsEarlierDistinctRepeat)
{
    // A retained earlier repeat is distinct from the newer live occurrence.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD earlier = outgoingRepeat(1, boundary + 5);
    const LLSD later = outgoingRepeat(2, boundary + 35);
    const LLSD echo = localEcho(later);
    History history;
    history.setLoaded({earlier, later});
    ASSERT_EQ(history.compose({}, {echo}, 2, true).size(), size_t(1))
        << "earlier occurrence is initially retained";

    // New live traffic rolls the matched service ID out of the capped archive.
    // The old live echo must not consume the earlier repeat a second time.
    LLSD third = contextRow(3);
    third["timestamp"] = boundary + 3600;
    LLSD fourth = contextRow(4);
    fourth["timestamp"] = boundary + 3601;
    history.setLoaded({third, fourth});
    const auto composed = history.compose({}, {liveCopy(fourth), liveCopy(third), echo}, 2, true);
    ASSERT_EQ(composed.size(), size_t(1)) << "archive rollover preserves the earlier distinct repeat";
    EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(), earlier["chat_service_msg_id"].asString())
        << "retained repeat keeps its service ID";
}

TEST(LLChatServiceHistoryCoreTest, ExactLocalTimestampDoesNotStrandAnotherEcho)
{
    // An exact local timestamp is still a separate clock: reserving it first
    // can strand another echo whose only candidate is that service occurrence.
    for (const auto times : {std::array<S32, 4>{0, 59, 59, 118}, {59, 118, 0, 59},
                            {0, 60, 59, 60}, {0, 30, 29, 59}})
    {
        const LLSD first = serviceCopy(repeatedDelivery(times[0]), FIRST);
        const LLSD second = serviceCopy(repeatedDelivery(times[1]), SECOND);
        const LLSD first_echo = localEcho(repeatedDelivery(times[2]));
        const LLSD second_echo = localEcho(repeatedDelivery(times[3]));

        // Pair both occurrences regardless of the input list ordering.
        for (bool history_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
            for (bool live_reversed : {false, true})
            {
                SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
                Messages history{first, second};
                Messages live{first_echo, second_echo};
                if (history_reversed) history.reverse();
                if (live_reversed) live.reverse();
                EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                    << "clock skew does not strand a repeated local echo";
            }
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, RolloverAnchorDoesNotConsumePlaintextTwice)
{
    // This seam already replaced one of two identical plaintext occurrences
    // with service B. The remaining plaintext A is a distinct earlier message.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD legacy = plaintextCopy(outgoingRepeat(1, boundary + 5));
    const LLSD later = outgoingRepeat(2, boundary + 35);
    const LLSD echo = localEcho(later);
    History history;
    history.setLoaded({legacy, later});
    ASSERT_EQ(history.compose({}, {echo}, 2, true).size(), size_t(1))
        << "distinct plaintext is initially retained";

    // Keeping B as a rollover anchor must not make the seam consume plaintext
    // A again. Further publications retain the same original occurrence.
    LLSD third = contextRow(3);
    third["timestamp"] = later["timestamp"].asInteger() + 3600;
    LLSD fourth = contextRow(4);
    fourth["timestamp"] = third["timestamp"].asInteger() + 1;
    history.setLoaded({third, fourth});
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto composed = history.compose({}, {liveCopy(fourth), liveCopy(third), echo}, 2, true);
        ASSERT_EQ(composed.size(), size_t(1)) << "rollover keeps the extra plaintext occurrence";
        EXPECT_TRUE(llsdEquals(composed.front(), legacy)) << "the retained plaintext is unchanged";
    }
}

TEST(LLChatServiceHistoryCoreTest, ClosestCompletePairingKeepsUndeliveredRepeat)
{
    // The third repeat is still awaiting live delivery. Choose the closest
    // complete pairing instead of displacing the second echo's exact match.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    const LLSD first = outgoingRepeat(1, boundary);
    const LLSD second = outgoingRepeat(2, boundary + 2);
    const LLSD third = outgoingRepeat(3, boundary + 3);
    const LLSD first_echo = localEcho(first, 1);
    const LLSD second_echo = localEcho(second);

    // Retain the later occurrence and its place after the two existing echoes.
    const auto composed = filterDirectHistoryDuplicates({first, second, third}, {second_echo, first_echo});
    ASSERT_EQ(composed.size(), size_t(1)) << "two local echoes consume two service occurrences";
    EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(), third["chat_service_msg_id"].asString())
        << "closest pairing retains the undelivered later repeat";
}

TEST(LLChatServiceHistoryCoreTest, IndependentIdentitiesPairIndependently)
{
    // Different senders or bodies can have opposite clock offsets. Their pairs
    // must remain independent even when their timestamp order crosses.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    for (bool different_sender : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "different_sender=" << different_sender);
        const LLSD first = outgoingRepeat(1, boundary);
        LLSD second = outgoingRepeat(2, boundary + 59);
        if (different_sender) second["from_id"] = RESIDENT;
        else second["message"] = "another place";
        const LLSD first_echo = localEcho(first, 59);
        LLSD second_echo = localEcho(second, -59);
        second_echo["message"] = second["message"].asString() + " (translation)";

        // Matching uses the original body and works in either input order.
        for (bool history_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
            for (bool live_reversed : {false, true})
            {
                SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
                Messages history{first, second};
                Messages live{first_echo, second_echo};
                if (history_reversed) history.reverse();
                if (live_reversed) live.reverse();
                EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                    << "independent identities do not compete for chronological order";
            }
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, LocalEchoMatchingAgreesWithExhaustiveOracle)
{
    // Randomized: checks ASSERT so a regression reports its first failing
    // trial (see the trace) instead of thousands of repeats.
    // Exhaustive matching on small randomized groups permits every assignment,
    // including crossing ones, independently of the production ordered DP.
    std::mt19937 random(0x51e7c4u);
    for (U32 trial = 0; trial < 4000; ++trial)
    {
        SCOPED_TRACE(::testing::Message() << "trial=" << trial);
        const size_t service_count = random() % 7;
        const size_t local_count = random() % 7;
        std::vector<S32> service_times;
        std::vector<S32> local_times;
        std::vector<LLSD> service_rows;
        std::vector<LLSD> local_rows;
        std::map<std::string, U32> service_bits;
        for (size_t i = 0; i < service_count; ++i)
        {
            LLSD row = contextRow(U8(i + 1));
            row["from_id"] = AGENT;
            row["message"] = "oracle repeat";
            const S32 timestamp = 1789005900 + S32(random() % 181) - 90;
            row["timestamp"] = timestamp;
            service_times.push_back(timestamp);
            service_bits[row["chat_service_msg_id"].asString()] = U32(1) << i;
            service_rows.push_back(row);
        }
        for (size_t i = 0; i < local_count; ++i)
        {
            LLSD row = repeatedDelivery(0);
            row["from_id"] = AGENT;
            row["message"] = "oracle repeat";
            row["chat_service_time_source"] = "local";
            const S32 timestamp = 1789005900 + S32(random() % 181) - 90;
            row["timestamp"] = timestamp;
            local_times.push_back(timestamp);
            if (random() % 2)
            {
                row["chat_service_original_text"] = row["message"];
                row["message"] = "oracle repeat (translated)";
            }
            local_rows.push_back(row);
        }

        // Record every retained subset achieving maximum cardinality and then
        // minimum total clock difference, so equally good tie choices are valid.
        S32 best_count = -1;
        S64 best_distance = 0;
        std::set<U32> optimal_retained;
        auto explore = [&](auto&& self, size_t index, U32 used, U32 retained,
                           S32 count, S64 distance) -> void
        {
            if (index == service_count)
            {
                if (count > best_count || (count == best_count && distance < best_distance))
                {
                    best_count = count;
                    best_distance = distance;
                    optimal_retained.clear();
                }
                if (count == best_count && distance == best_distance)
                {
                    optimal_retained.insert(retained);
                }
                return;
            }

            // Leave this service occurrence historical, or consume it with each
            // unused eligible live occurrence; no production matching is reused.
            self(self, index + 1, used, retained | (U32(1) << index), count, distance);
            for (size_t local = 0; local < local_count; ++local)
            {
                const S64 delta = std::abs(S64(service_times[index]) - local_times[local]);
                if (!(used & (U32(1) << local)) && delta <= 59)
                {
                    self(self, index + 1, used | (U32(1) << local), retained, count + 1, distance + delta);
                }
            }
        };
        explore(explore, 0, 0, 0, 0, 0);

        // The public filter sorts input itself; varying source order also checks
        // that it preserves an optimal identity subset regardless of input order.
        std::shuffle(service_rows.begin(), service_rows.end(), random);
        std::shuffle(local_rows.begin(), local_rows.end(), random);
        const Messages history(service_rows.begin(), service_rows.end());
        const Messages live(local_rows.begin(), local_rows.end());
        const Messages retained = filterDirectHistoryDuplicates(history, live);
        U32 retained_mask = 0;
        for (const LLSD& row : retained)
        {
            retained_mask |= service_bits.at(row["chat_service_msg_id"].asString());
        }
        ASSERT_EQ(retained.size(), service_count - size_t(best_count))
            << "oracle maximum matched count";
        ASSERT_TRUE(optimal_retained.count(retained_mask) != 0)
            << "oracle optimal retained identities";
    }
}

TEST(LLChatServiceHistoryCoreTest, SparseCaptureAnchorsSurviveRolloverOf10000Rows)
{
    // A 10,000-message history has sparsely spaced repeats and distinct send
    // boundaries. The oldest message has no live copy and must remain historical.
    const S32 base = 1789005900;
    constexpr U32 count = 10000;
    auto service = [&](U32 ordinal, S32 timestamp)
    {
        LLSD row = outgoingRepeat(1, timestamp);
        LLUUID id(FIRST);
        id.mData[0] = U8(ordinal >> 24);
        id.mData[1] = U8(ordinal >> 16);
        id.mData[2] = U8(ordinal >> 8);
        id.mData[3] = U8(ordinal);
        row["chat_service_msg_id"] = id.asString();
        return row;
    };
    const LLSD earliest = service(1, base);
    Messages archive{earliest}, live;
    std::string previous_id = earliest["chat_service_msg_id"].asString();
    for (U32 ordinal = 2; ordinal <= count; ++ordinal)
    {
        const LLSD row = service(ordinal, base + S32(ordinal - 1) * 59);
        LLSD echo = localEcho(row);
        echo["chat_service_after_msg_id"] = ordinal == 2 ? std::string() : previous_id;
        archive.push_back(row);
        live.push_front(echo);
        previous_id = row["chat_service_msg_id"].asString();
    }

    // The initial publication consumes one service occurrence per live echo.
    History history;
    history.setLoaded(archive);
    const auto initial = history.compose({}, live, 200, true);
    ASSERT_EQ(initial.size(), size_t(1)) << "sparse captures leave one historical occurrence";
    EXPECT_TRUE(llsdEquals(initial.front(), earliest)) << "the oldest service ID remains historical";

    // The first unbounded echo still needs its consumed service anchor after
    // archive rollover. Later explicit publications must keep the original row.
    LLSD unrelated = service(count + 1, base + S32(count) * 59 + 3600);
    unrelated["message"] = "later unrelated traffic";
    history.setLoaded({unrelated});
    live.push_front(liveCopy(unrelated));
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({}, live, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "sparse capture anchors survive archive rollover";
        EXPECT_TRUE(llsdEquals(result.front(), earliest))
            << "explicit publication preserves the oldest service ID";
    }
}

TEST(LLChatServiceHistoryCoreTest, LateEchoCanReassignEarlierEcho)
{
    // These unmarked echoes were captured before history arrived. A publication
    // after the second delivery can reassign the first and replace the earlier row.
    const S32 timestamp = 1789005900;
    const LLSD earlier = outgoingRepeat(1, timestamp);
    const LLSD later = outgoingRepeat(2, timestamp + 59);
    const LLSD old_echo = localEcho(later);
    const LLSD new_echo = localEcho(later, 59);
    for (bool visible : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "visible=" << visible);
        History history;
        history.setLoaded({earlier, later});
        const auto initial = history.compose({}, {old_echo}, 200, visible);
        ASSERT_EQ(initial.size(), size_t(1)) << "one earlier historical occurrence remains";
        EXPECT_FALSE(sameDirectHistoryOccurrence(initial.front(), new_echo))
            << "new echo cannot directly match that visible occurrence";
        EXPECT_TRUE(history.compose({}, {new_echo, old_echo}, 200, visible).empty())
            << "both occurrences become live after reassignment";
    }
}

TEST(LLChatServiceHistoryCoreTest, LateReceiptExposesDistinctPlaintext)
{
    // On the next history publication, a late receipt reserves a service occurrence
    // before local-clock matching and can expose an extra plaintext repeat.
    const S32 timestamp = 1789005900;
    const LLSD first = outgoingRepeat(1, timestamp + 119);
    const LLSD second = outgoingRepeat(2, timestamp + 178);
    const LLSD legacy = plaintextCopy(second);
    const LLSD old_echo = localEcho(second);
    const LLSD later_echo = localEcho(second, 59);
    LLSD receipt = localEcho(first);
    receipt["chat_service_time_source"] = "receipt";
    receipt["chat_service_log_timestamp"] = timestamp + 237;
    for (bool visible : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "visible=" << visible);
        History history;
        history.setLoaded({legacy, first, second});
        EXPECT_TRUE(history.compose({}, {later_echo, old_echo}, 200, visible).empty())
            << "initial live echoes represent the entire source seam";
        const auto result = history.compose({}, {receipt, later_echo, old_echo}, 200, visible);
        ASSERT_EQ(result.size(), size_t(1)) << "receipt reassignment exposes distinct plaintext";
        EXPECT_TRUE(llsdEquals(result.front(), legacy))
            << "the remaining occurrence is the original plaintext";
    }
}

TEST(LLChatServiceHistoryCoreTest, RolloverPreservesOldestRepeatThroughAnchorChain)
{
    // Each old echo can shift to the previous service occurrence. Protecting
    // the oldest visible repeat therefore requires the entire chain of anchors.
    const S32 timestamp = 1789005900;
    for (U8 count : {2, 8})
    {
        SCOPED_TRACE(::testing::Message() << "count=" << S32(count));
        const LLSD earlier = outgoingRepeat(1, timestamp);
        Messages archive{earlier};
        Messages live;
        for (U8 ordinal = 1; ordinal <= count; ++ordinal)
        {
            const LLSD row = outgoingRepeat(ordinal + 1, timestamp + ordinal * 59);
            archive.push_back(row);
            live.push_front(localEcho(row));
        }
        History history;
        history.setLoaded(archive);
        ASSERT_EQ(history.compose({}, live, 2, true).size(), size_t(1))
            << "all but the oldest occurrence are live";

        // The archive advances past every repeat while the conversation stays
        // open. Republishing must preserve the same historical service identity.
        LLSD later = contextRow(100);
        later["timestamp"] = timestamp + 3600;
        history.setLoaded({later});
        live.push_front(liveCopy(later));
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto result = history.compose({}, live, 2, true);
            ASSERT_EQ(result.size(), size_t(1)) << "rollover preserves the oldest repeat through the chain";
            EXPECT_TRUE(llsdEquals(result.front(), earlier)) << "the original occurrence remains";
        }

        // This unmarked fixture represents an earlier-captured echo delivered late.
        // The next publication can consume the last occurrence through the far-end anchor.
        const LLSD next = localEcho(archive.back(), 59);
        live.push_front(next);
        EXPECT_TRUE(history.compose({}, live, 2, true).empty())
            << "new echo consumes the final historical occurrence";
    }
}

TEST(LLChatServiceHistoryCoreTest, ReplaceHistoryIgnoresOnlyTopLevelIndex)
{
    // Interleaving must preserve inline offers that have no timestamp field.
    LLSD stored = contextRow(1);
    stored["timestamp"] = 100;
    LLSD delivery = liveCopy(contextRow(2));
    delivery["timestamp"] = 90;
    LLSD offer;
    offer["notification_id"] = AGENT;
    Messages current{offer, delivery};
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "initial interleaved history changes the model";
    EXPECT_FALSE(current.front().has("timestamp"))
        << "interleaving does not add a timestamp to an untimed offer";

    // Index-only differences never replay notification widgets or rewrite indices.
    current.front()["index"] = 1234;
    stored["index"] = -9;
    const LLSD* offer_node = &current.front();
    EXPECT_FALSE(replaceHistory(current, {stored}, true)) << "identical overlay leaves the model in place";
    EXPECT_TRUE(&current.front() == offer_node) << "notification keeps its existing list node";
    EXPECT_EQ(current.front()["index"].asInteger(), 1234) << "notification index remains untouched";

    // Editing a live timestamp can move unchanged history relative to live rows.
    current.back()["timestamp"] = 110;
    current.back()["notification_log_id"] = RESIDENT;
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "live timestamp edits recheck interleaving";
    auto row = current.begin();
    EXPECT_EQ((*row++)["notification_id"].asUUID(), AGENT) << "untimed offer remains first";
    EXPECT_EQ((*row++)["notification_log_id"].asUUID(), RESIDENT) << "edited live row precedes older history";
    EXPECT_TRUE((*row)["is_history"].asBoolean()) << "historical row now follows the edited live row";

    // Only the top-level presentation index is ignored; nested data and key
    // presence remain meaningful even when a new value is undefined.
    stored["details"]["index"] = 7;
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "nested history values are compared";
    stored["details"]["index"] = 8;
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "nested index changes are not ignored";
    stored["extra"] = LLSD();
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "an undefined-valued key is still a change";
    stored.erase("extra");
    EXPECT_TRUE(replaceHistory(current, {stored}, true)) << "removing an undefined-valued key is a change";
    EXPECT_TRUE(replaceHistory(current, {}, true)) << "clearing history keeps live and notification rows";
    EXPECT_EQ(current.size(), size_t(2)) << "two live rows remain";
    EXPECT_FALSE(replaceHistory(current, {}, true)) << "empty overlay is stable";
}

TEST(LLChatServiceHistoryCoreTest, DelayedEchoDoesNotResurrectPlaintextAfterRollover)
{
    // A visible service row covers a later plaintext load. Its delayed live
    // copy has a different logging minute, so only the service anchor covers it.
    const S32 timestamp = 1789005900;
    const LLSD service = outgoingRepeat(1, timestamp + 125);
    const LLSD legacy = plaintextCopy(service);
    LLSD echo = localEcho(service, 3);
    echo["chat_service_log_timestamp"] = timestamp + 296;
    History history;
    history.setLoaded({service});
    history.compose({}, {}, 200, true);
    history.setLoaded({legacy});
    history.compose({}, {}, 200, true);
    EXPECT_TRUE(history.compose({}, {echo}, 200, true).empty())
        << "delayed live copy replaces the service representation";

    // Repeated history publications must not resurrect the loaded plaintext after the
    // visible overlay becomes empty and its service row leaves the archive.
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        EXPECT_TRUE(history.compose({}, {echo}, 200, true).empty())
            << "empty overlay preserves the service-to-plaintext seam";
    }
}

TEST(LLChatServiceHistoryCoreTest, RandomizedPublicationsAreIdempotent)
{
    // Randomized: checks ASSERT so a regression reports its first failing
    // trial (see the trace) instead of thousands of repeats.
    // Repeated explicit history publications stay stable between mixed-source
    // deliveries. Keep the source seam fixed to isolate publication idempotence.
    std::mt19937 random(0x59A17F);
    const S32 timestamp = 1789005900;
    const char* sources[] = {"local", "receipt", "sent", ""};
    for (bool visible : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "visible=" << visible);
        for (int trial = 0; trial < 250; ++trial)
        {
            SCOPED_TRACE(::testing::Message() << "trial=" << trial);
            Messages archive, legacy;
            std::vector<LLSD> service;
            for (U8 ordinal = 1; ordinal <= 6; ++ordinal)
            {
                LLSD row = outgoingRepeat(ordinal, timestamp + ordinal * 30);
                row["from_id"] = ordinal % 2 ? AGENT : RESIDENT;
                row["from"] = ordinal % 2 ? "Alpha Resident" : "Beta Resident";
                row["message"] = "repeat" + std::to_string(random() % 3);
                service.push_back(row);
                archive.push_back(row);
                if (random() % 2)
                {
                    LLSD logged = plaintextCopy(row);
                    if (random() % 2)
                    {
                        logged["message"] = logged["message"].asString() + " translated";
                        logged["chat_service_legacy_wall_time"] = F64(timestamp + 240) - 7.0 * 3600.0;
                    }
                    legacy.push_back(logged);
                }
            }
            archive = mergeDirectHistory(legacy, archive);
            History history;
            history.setLoaded(archive);
            Messages live, model;
            replaceHistory(model, history.compose({}, live, 5, visible), true);

            // Include delayed/translated bodies, missing identities, and unrelated
            // traffic before each explicit history publication.
            for (int step = 0; step < 12; ++step)
            {
                SCOPED_TRACE(::testing::Message() << "step=" << step);
                LLSD arrival = localEcho(service[random() % service.size()], S32(random() % 151) - 75);
                arrival["chat_service_time_source"] = sources[random() % 4];
                arrival["chat_service_log_timestamp"] = timestamp + 240 + step;
                if (random() % 4 == 0) arrival["message"] = arrival["message"].asString() + " translated";
                if (random() % 5 == 0) arrival.erase("from_id");
                if (random() % 10 == 0) arrival.erase("from");
                if (random() % 4 == 0)
                {
                    arrival["timestamp"] = timestamp + 600 + step;
                    arrival["message"] = "unrelated";
                    arrival["chat_service_original_text"] = "unrelated";
                }

                // An identical publication before the append must be stable;
                // the new row is then the only possible cause of a changed view.
                History repeated = history;
                Messages before = model;
                ASSERT_FALSE(replaceHistory(before, repeated.compose({}, live, 5, visible), true))
                    << "fixed-source publication is stable";
                live.push_front(arrival);
                model.push_front(arrival);

                // A subsequent history publication composes all current deliveries.
                replaceHistory(model, history.compose({}, live, 5, visible), true);
            }
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, ShiftedAnchorChainKeepsOneOlderRepeat)
{
    // A long shifted anchor chain has only one unpaired historical occurrence.
    // Its alignment should therefore need a two-column band, regardless of age.
    Messages history, live;
    for (U32 index = 0; index <= 10000; ++index)
    {
        LLSD row = outgoingRepeat(1, 1789005900 + S32(index) * 10);
        LLUUID id(FIRST);
        id.mData[0] = U8((index + 1) >> 24);
        id.mData[1] = U8((index + 1) >> 16);
        id.mData[2] = U8((index + 1) >> 8);
        id.mData[3] = U8(index + 1);
        row["chat_service_msg_id"] = id.asString();
        history.push_back(row);
        if (index) live.push_front(localEcho(row, 1));
    }
    const auto retained = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(retained.size(), size_t(1)) << "a shifted anchor chain keeps one older repeat";
    EXPECT_EQ(retained.front()["chat_service_msg_id"].asString(), std::string(FIRST))
        << "the oldest repeat retains its identity";
}

TEST(LLChatServiceHistoryCoreTest, DenseSkewedGroupsUseOptimalMatching)
{
    // Dense unequal groups with no exact timestamps must still use the optimal
    // DP, rather than a count cap or a greedy fallback after a fast-path miss.
    Messages history, live;
    for (U32 index = 0; index < 10000; ++index)
    {
        LLSD row = outgoingRepeat(1, 1789005900);
        live.push_front(localEcho(row, 1));
        if (index < 200)
        {
            LLUUID id(FIRST);
            id.mData[3] = U8(index + 1);
            row["chat_service_msg_id"] = id.asString();
            history.push_back(row);
        }
    }
    EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty()) << "dense skewed rows all reconcile";
}

TEST(LLChatServiceHistoryCoreTest, DisconnectedComponentDoesNotChangeTiedIdentity)
{
    // Unmatched locals in an unrelated earlier component must not change which
    // tied service occurrence this independent component keeps.
    Messages history{outgoingRepeat(1, 1789005900), outgoingRepeat(2, 1789005900),
                     outgoingRepeat(3, 1789005900)};
    Messages live{localEcho(outgoingRepeat(20, 1789005920)), localEcho(history.front())};
    const auto original = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(original.size(), size_t(1)) << "the isolated component retains one occurrence";
    history.push_front(outgoingRepeat(4, 1789005980));
    history.push_front(outgoingRepeat(5, 1789006020));
    for (S32 timestamp : {1789005980, 1789005980, 1789006019, 1789006040})
        live.push_front(localEcho(outgoingRepeat(20, timestamp)));
    const auto extended = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(extended.size(), size_t(1)) << "the disconnected component adds no retained service";
    EXPECT_EQ(extended.front()["chat_service_msg_id"].asString(),
              original.front()["chat_service_msg_id"].asString())
        << "unrelated traffic cannot change the tied identity";
}

TEST(LLChatServiceHistoryCoreTest, DisconnectedComponentKeepsProtectedPlaintext)
{
    // Equal-skew live echoes can have different log minutes. A disconnected
    // source component must not change which echo protects extra plaintext.
    const S32 base = 1789005900;
    const LLSD service = outgoingRepeat(1, base + 120);
    const LLSD legacy = plaintextCopy(service);
    Messages history{legacy, service};
    Messages live{localEcho(service, 20), localEcho(service, -20)};
    const auto isolated = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(isolated.size(), size_t(1)) << "isolated extra same-minute plaintext remains";
    EXPECT_FALSE(isolated.front().has("chat_service_msg_id")) << "the remaining occurrence is plaintext";

    // The newer component leaves one service row unmatched. Without separation,
    // a skip-local tie can assign the target service to the other log minute.
    const LLSD prefix = outgoingRepeat(2, base + 1100);
    history.push_back(prefix);
    history.push_back(outgoingRepeat(3, base + 1100));
    live.push_front(localEcho(prefix));
    const auto extended = filterDirectHistoryDuplicates(history, live);
    ASSERT_EQ(extended.size(), size_t(2)) << "only the independent extra service row is added";
    EXPECT_TRUE(std::any_of(extended.begin(), extended.end(),
                            [&](const LLSD& row) { return llsd_equals(row, legacy); }))
        << "unrelated history leaves the protected plaintext intact";
}

TEST(LLChatServiceHistoryCoreTest, OneEchoConsumesOnePlaintextOccurrenceAcrossReloads)
{
    // One live occurrence covers its service row and a next-minute log copy.
    // Other identical log lines are distinct messages, including translated ones.
    const S32 base = 1789005900;
    for (bool translated : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "translated=" << translated);
        const LLSD service = outgoingRepeat(1, base + 59);
        LLSD echo = localEcho(service);
        echo["chat_service_log_timestamp"] = base + 60;
        if (translated) echo["message"] = "translated castle";
        LLSD logged = echo;
        logged["timestamp"] = base + 60;
        const LLSD legacy = plaintextCopy(logged);
        for (size_t remaining : {size_t(1), size_t(3)})
        {
            SCOPED_TRACE(::testing::Message() << "remaining=" << remaining);
            Messages loaded(remaining + 1, legacy);
            loaded.front()["time"] = "12:01";
            loaded.push_back(service);
            History history;
            history.setLoaded(loaded);
            const auto initial = history.compose({}, {echo}, 200, true);
            ASSERT_EQ(initial.size(), remaining) << "one live echo consumes one plaintext occurrence";
            Messages model{echo};
            replaceHistory(model, initial, true);

            // Reloading only the service row must not let the same echo consume
            // another retained plaintext occurrence on each publication.
            history.setLoaded({service});
            for (int publication = 0; publication < 3; ++publication)
            {
                SCOPED_TRACE(::testing::Message() << "publication=" << publication);
                const auto result = history.compose({}, {echo}, 200, true);
                ASSERT_EQ(result.size(), remaining) << "reload preserves distinct plaintext repeats";
                EXPECT_TRUE(std::all_of(result.begin(), result.end(),
                                        [&](const LLSD& row) { return llsd_equals(row, legacy); }))
                    << "retained plaintext stays unchanged";
                EXPECT_FALSE(replaceHistory(model, result, true))
                    << "unchanged reload does not replay the model";
            }

            // Counts also survive loss of the service row from the archive.
            // An earlier-captured repeat delivered late can still consume one occurrence.
            LLSD later = contextRow(3);
            later["timestamp"] = base + 600;
            const LLSD later_live = liveCopy(later);
            history.setLoaded({later});
            EXPECT_EQ(history.compose({}, {later_live, echo}, 200, true).size(), remaining)
                << "complete archive rollover preserves plaintext counts";
            LLSD next = echo;
            next["timestamp"] = base + 61;
            next["chat_service_log_timestamp"] = base + 61;
            EXPECT_EQ(history.compose({}, {next, later_live, echo}, 200, true).size(), remaining - 1)
                << "a new live repeat consumes one more occurrence";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, PlaintextMatchingChainsSurviveRollover)
{
    // Legacy minutes admit UTC-7 and UTC-8. X can consume P or Q, and Y can
    // consume Q or R; retaining Q therefore also requires the earlier match P.
    const S32 base = 1789005900;
    LLSD first_live = localEcho(outgoingRepeat(1, base + 8 * 3600));
    first_live["chat_service_time_source"] = "sent";
    const LLSD second_live = localEcho(outgoingRepeat(2, base + 9 * 3600));
    LLSD first = plaintextCopy(first_live);
    first["chat_service_legacy_wall_time"] = F64(base);
    LLSD second = first;
    second["chat_service_legacy_wall_time"] = F64(base + 3600);
    LLSD third = first;
    third["chat_service_legacy_wall_time"] = F64(base + 2 * 3600);
    History history;
    history.setLoaded({first, second, third});
    ASSERT_EQ(history.compose({}, {second_live, first_live}, 200, true).size(), size_t(1))
        << "two live messages leave one plaintext occurrence";

    // Both consumed plaintext occurrences protect the retained third one after
    // the loaded window advances; repeated publications must remain stable.
    LLSD later = contextRow(4);
    later["timestamp"] = base + 10 * 3600;
    history.setLoaded({later});
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({}, {liveCopy(later), second_live, first_live}, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "plaintext matching chains survive rollover";
        EXPECT_TRUE(llsdEquals(result.front(), third)) << "the third occurrence is still historical";
    }

    // An earlier exact service match must keep protecting the restored plaintext
    // anchors, even though its live row cannot consume the visible third line.
    history.clear();
    first_live["chat_service_time_source"] = "receipt";
    const LLSD service = outgoingRepeat(5, base + 8 * 3600);
    LLSD service_live = localEcho(service);
    service_live["chat_service_time_source"] = "sent";
    history.setLoaded({first, second, third, service});
    ASSERT_EQ(history.compose({}, {second_live, first_live, service_live}, 200, true).size(), size_t(1))
        << "service matching preserves the extra plaintext counts";
    history.setLoaded({later});
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({}, {liveCopy(later), second_live, first_live, service_live}, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "service anchors still protect retained plaintext anchors";
        EXPECT_TRUE(llsdEquals(result.front(), third)) << "the protected occurrence remains unchanged";
    }
}

TEST(LLChatServiceHistoryCoreTest, ReceiptsRevisitRowsSkippedByExactSends)
{
    // An exact send skips newer service rows that a later receipt can still
    // consume. Local echoes use the occurrences left by both stronger sources.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base);
    const LLSD second = outgoingRepeat(2, base + 30);
    const LLSD third = outgoingRepeat(3, base + 60);
    for (const char* source : {"sent", ""})
    {
        SCOPED_TRACE(::testing::Message() << "source=" << source);
        LLSD sent = localEcho(first);
        sent["chat_service_time_source"] = source;
        LLSD receipt = localEcho(second, -5);
        receipt["chat_service_time_source"] = "receipt";
        receipt["message"] = "translated castle";
        for (bool reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
            Messages history{first, second, third};
            Messages live{localEcho(third), receipt, sent};
            if (reversed)
            {
                history.reverse();
                live.reverse();
            }
            EXPECT_TRUE(filterDirectHistoryDuplicates(history, live).empty())
                << "receipts revisit rows skipped by exact sends before local matching";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, ReceiptAndNameFallbackShareClockWindow)
{
    // Indexed receipts and the name fallback admit the same service lead and
    // delivery delay, including exact boundaries and translated display text.
    const S32 base = 1789005900;
    const LLSD service = outgoingRepeat(1, base);
    for (bool named_only : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "named_only=" << named_only);
        for (S32 delay : {-6, -5, 0, 60, 61})
        {
            SCOPED_TRACE(::testing::Message() << "delay=" << delay);
            LLSD receipt = localEcho(service, delay);
            receipt["chat_service_time_source"] = "receipt";
            receipt["message"] = "translated castle";
            if (named_only) receipt.erase("from_id");
            EXPECT_EQ(filterDirectHistoryDuplicates({service}, {receipt}).empty(), delay >= -5 && delay <= 60)
                << "receipt window includes only the permitted clock difference";
        }
    }

    // Unrelated newer history keeps both receipts inside the broad clock filter.
    // A row too old for the newest receipt must remain available to the next one.
    LLSD unrelated = outgoingRepeat(2, base + 120);
    unrelated["message"] = "another place";
    LLSD newer = localEcho(service, 61);
    newer["chat_service_time_source"] = "receipt";
    LLSD older = localEcho(service, 60);
    older["chat_service_time_source"] = "receipt";
    const auto result = filterDirectHistoryDuplicates({service, unrelated}, {newer, older});
    ASSERT_EQ(result.size(), size_t(1)) << "the older receipt still consumes its occurrence";
    EXPECT_TRUE(llsdEquals(result.front(), unrelated)) << "unrelated history retains its identity";
}

TEST(LLChatServiceHistoryCoreTest, NameAndUuidLookupShareReservations)
{
    // Name fallback and UUID lookup share the same occurrence reservations.
    // Equal timestamps preserve input order across sends, receipts, and locals.
    const S32 base = 1789005900;
    for (bool missing_service_sender : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "missing_service_sender=" << missing_service_sender);
        Messages history;
        for (U8 ordinal : {1, 2, 3, 4}) history.push_back(outgoingRepeat(ordinal, base));
        LLSD named = localEcho(history.front());
        named.erase("from_id");
        named["chat_service_time_source"] = "sent";
        LLSD receipt = localEcho(history.front());
        receipt["chat_service_time_source"] = "receipt";
        receipt["message"] = "translated castle";
        const LLSD local = localEcho(history.front());
        if (missing_service_sender) history.front().erase("from_id");

        const auto result = filterDirectHistoryDuplicates(history, {named, receipt, local});
        ASSERT_EQ(result.size(), size_t(1)) << "three deliveries consume three distinct occurrences";
        EXPECT_TRUE(llsdEquals(result.front(), history.back()))
            << "the fourth tied service occurrence remains";
    }
}

TEST(LLChatServiceHistoryCoreTest, RepeatChainSurvivesRolling200RowWindows)
{
    // Repeated messages retain a chain beyond successive 200-row archive windows.
    // Use distinct service IDs while keeping the body and sender identical.
    const S32 base = 1789005900;
    auto service = [&](U32 ordinal, S32 timestamp)
    {
        LLSD row = outgoingRepeat(1, timestamp);
        LLUUID id(FIRST);
        id.mData[0] = U8(ordinal >> 24);
        id.mData[1] = U8(ordinal >> 16);
        id.mData[2] = U8(ordinal >> 8);
        id.mData[3] = U8(ordinal);
        row["chat_service_msg_id"] = id.asString();
        return row;
    };
    const LLSD earliest = service(1, base);
    History history;
    Messages archive{earliest}, live;
    for (U32 index = 1; index <= 1000; ++index)
    {
        SCOPED_TRACE(::testing::Message() << "index=" << index);
        const LLSD row = service(index + 1, base + S32(index) * 59);
        archive.push_back(row);
        live.push_front(localEcho(row));
        while (archive.size() > 200) archive.pop_front();
        if (index % 199 == 0 || index == 1000)
        {
            history.setLoaded(archive);
            const auto result = history.compose({}, live, 200, true);
            ASSERT_EQ(result.size(), size_t(1)) << "rolling windows preserve the old repeat";
            EXPECT_TRUE(llsdEquals(result.front(), earliest)) << "the old repeat retains its identity";
        }
    }

    // These receipts fall inside the retained time range but have another body.
    // They must not consume any repeat or disturb subsequent publications.
    for (U32 index = 0; index < 5000; ++index)
    {
        LLSD row = service(index + 1002, base + S32(index) * 10);
        row["message"] = "unrelated received traffic";
        LLSD receipt = localEcho(row);
        receipt["chat_service_time_source"] = "receipt";
        live.push_front(receipt);
    }
    for (int publication = 0; publication < 2; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        const auto result = history.compose({}, live, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "received traffic preserves the distinct historical repeat";
        EXPECT_TRUE(llsdEquals(result.front(), earliest)) << "refresh preserves the original occurrence";
    }

    // This unmarked fixture represents an earlier-captured echo delivered late.
    // The next publication can consume the oldest row through the retained chain.
    const LLSD next = localEcho(archive.back(), 59);
    live.push_front(next);
    EXPECT_TRUE(history.compose({}, live, 200, true).empty())
        << "the additional echo consumes the final historical repeat";
}

TEST(LLChatServiceHistoryCoreTest, GroupedSendAndReceiptMatchingAgreesWithFullScan)
{
    // Randomized: checks ASSERT so a regression reports its first failing
    // trial (see the trace) instead of thousands of repeats.
    // Compare grouped lookup with a simple full scan for exact sends and
    // receipts. This oracle has no group cursors or timestamp-window shortcuts.
    std::mt19937 random(0x621a557u);
    const S32 base = 1789005900;
    const char* sources[] = {"sent", "receipt", ""};
    for (int trial = 0; trial < 2000; ++trial)
    {
        SCOPED_TRACE(::testing::Message() << "trial=" << trial);
        std::vector<LLSD> service, deliveries;
        std::vector<size_t> order;
        for (U8 ordinal = 1; ordinal <= 8; ++ordinal)
        {
            LLSD row = outgoingRepeat(ordinal, base + S32(random() % 12) * 10);
            row["from_id"] = ordinal % 2 ? AGENT : RESIDENT;
            row["from"] = ordinal % 2 ? "Alpha Resident" : "Beta Resident";
            row["message"] = "repeat " + std::to_string(random() % 3);
            if (random() % 7 == 0) row.erase("from_id");
            order.push_back(service.size());
            service.push_back(row);
        }
        for (int arrival = 0; arrival < 12; ++arrival)
        {
            LLSD delivery = localEcho(service[random() % service.size()], S32(random() % 81) - 10);
            delivery["chat_service_time_source"] = sources[random() % 3];
            if (random() % 4 == 0) delivery.erase("from_id");
            if (random() % 4 == 0) delivery["message"] = "translated text";
            if (random() % 20 == 0) delivery["timestamp"] = 0;
            deliveries.push_back(delivery);
        }
        const Messages input(service.begin(), service.end());
        const Messages live(deliveries.begin(), deliveries.end());

        // Reserve exact timestamps first, then newest receipts. Stable ordering
        // determines which service ID survives when several timestamps tie.
        std::stable_sort(order.begin(), order.end(), [&](size_t left, size_t right)
        {
            return service[left]["timestamp"].asInteger() > service[right]["timestamp"].asInteger();
        });
        std::stable_sort(deliveries.begin(), deliveries.end(), [](const LLSD& left, const LLSD& right)
        {
            const bool left_receipt = left["chat_service_time_source"].asString() == "receipt";
            const bool right_receipt = right["chat_service_time_source"].asString() == "receipt";
            return left_receipt != right_receipt ? !left_receipt
                : left["timestamp"].asInteger() > right["timestamp"].asInteger();
        });
        std::vector<bool> consumed(service.size(), false);
        for (const LLSD& delivery : deliveries)
        {
            for (size_t row : order)
            {
                if (!consumed[row] && sameDirectHistoryOccurrence(service[row], delivery))
                {
                    consumed[row] = true;
                    break;
                }
            }
        }

        // Compare complete surviving rows in their original historical order.
        Messages expected;
        for (size_t row = 0; row < service.size(); ++row)
        {
            if (!consumed[row]) expected.push_back(service[row]);
        }
        const auto actual = filterDirectHistoryDuplicates(input, live);
        ASSERT_TRUE(sameRows(actual, expected))
            << "grouped matching preserves the reference occurrences, identities, and order";
    }
}

// Capture the known service boundary before an outgoing message can be delayed.
LLSD capturedOutgoing(const LLSD& service, const History& history, S32 skew = 0)
{
    LLSD context;
    context["chat_service_after_msg_id"] = formatTimeUuid(history.latestServiceKey());
    U32 timestamp = 0;
    const U32 now = U32(service["timestamp"].asInteger() + skew);
    context = captureLiveMessage(service["message"].asString(), timestamp, context, now);
    LLSD echo = liveCopy(service);
    echo["timestamp"] = S32(timestamp);
    recordLiveMessage(echo, context, now);
    return echo;
}

TEST(LLChatServiceHistoryCoreTest, MinuteBoundarySendIsNotDuplicated)
{
    // The screenshot shows adjacent 10:28/10:29 SLT minutes, not seconds.
    // These fixture seconds reproduce one send crossing that minute boundary.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    LLSD castle = outgoingRepeat(1, boundary - 1);
    castle["message"] = "one of my fav places if ya'll need ideas for next time, is the linden bear castle";
    LLSD bears = outgoingRepeat(2, boundary + 8);
    bears["message"] = "which has 1000+ linden bears from over the years";
    LLSD reply = contextRow(3);
    reply["timestamp"] = boundary + 14;
    reply["message"] = "Oh, that is a fun spot";
    const Messages archive{castle, bears, reply};

    // Both outgoing messages were captured before their service rows appeared.
    // Preview and durable history must preserve each live message exactly once.
    for (bool loaded_first : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "loaded_first=" << loaded_first);
        History history;
        const LLSD castle_echo = capturedOutgoing(castle, history, 1);
        const LLSD bears_echo = capturedOutgoing(bears, history, 1);
        LLSD received = localEcho(reply);
        received["chat_service_time_source"] = "receipt";
        const Messages live{received, bears_echo, castle_echo};
        Messages current = live;
        if (loaded_first) history.setLoaded(archive);
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose(archive, live, 200, true);
            EXPECT_TRUE(composed.empty()) << "the minute-boundary send has no historical duplicate";
            EXPECT_FALSE(replaceHistory(current, composed, true))
                << "unchanged screenshot messages are not replayed";
            ASSERT_EQ(current.size(), size_t(3)) << "all three screenshot messages remain";
            auto row = current.begin();
            EXPECT_EQ((*row++)["message"].asString(), reply["message"].asString())
                << "the reply remains newest";
            EXPECT_EQ((*row++)["message"].asString(), bears["message"].asString())
                << "the bear description keeps its position";
            EXPECT_EQ((*row)["message"].asString(), castle["message"].asString())
                << "the castle suggestion appears once";
            history.setLoaded(archive);
        }
        EXPECT_TRUE(history.compose({}, live, 200, true).empty())
            << "expiring the preview does not restore the duplicate";
    }
}

TEST(LLChatServiceHistoryCoreTest, FreshIdenticalSendKeepsOldOccurrence)
{
    // Unlike the screenshot duplicate, this identical send happens after the old
    // occurrence is visible. Its service row has not reached the cache yet.
    const S32 boundary = S32(LLDate("2026-10-30T17:29:00Z").secondsSinceEpoch());
    LLSD old = outgoingRepeat(1, boundary - 1);
    old["message"] = "one of my fav places if ya'll need ideas for next time, is the linden bear castle";
    for (bool visible : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "visible=" << visible);
        History history;
        history.setLoaded({old});
        Messages current;
        replaceHistory(current, history.compose({}, {}, 200, visible), true);
        const LLSD fresh = capturedOutgoing(old, history, 2);
        current.push_front(fresh);

        // Explicit history publications must retain the earlier identity while
        // the service record for the fresh send is still missing.
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose({}, {fresh}, 200, visible);
            ASSERT_EQ(composed.size(), size_t(1)) << "a fresh repeat keeps the old occurrence";
            EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(),
                      old["chat_service_msg_id"].asString())
                << "the old service ID survives";
            EXPECT_FALSE(replaceHistory(current, composed, true))
                << "stale history does not rewrite the transcript";
            ASSERT_EQ(current.size(), size_t(2)) << "both real messages remain displayed";
        }

        // New history can now supply the fresh send's own service occurrence.
        LLSD own = outgoingRepeat(2, boundary + 1);
        own["message"] = old["message"];
        history.setLoaded({old, own});
        const auto composed = history.compose({own}, {fresh}, 200, visible);
        ASSERT_EQ(composed.size(), size_t(1)) << "the fresh service copy is consumed once";
        EXPECT_EQ(composed.front()["chat_service_msg_id"].asString(), old["chat_service_msg_id"].asString())
            << "new history still preserves the old ID";
        EXPECT_FALSE(replaceHistory(current, composed, true))
            << "the fresh service copy does not replay either message";
    }
}

TEST(LLChatServiceHistoryCoreTest, EmptyCaptureBoundarySurvivesTranslation)
{
    // An explicit empty boundary is still captured evidence. Translation must
    // preserve it just as it preserves a nonempty boundary from an earlier row.
    const S32 base = 1789005900;
    const LLSD before = contextRow(1);
    const LLSD service = outgoingRepeat(2, base + 59);
    for (bool has_before : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "has_before=" << has_before);
        History history;
        if (has_before) history.setLoaded({before});
        history.compose({}, {}, 200, true);
        LLSD context;
        const std::string boundary = formatTimeUuid(history.latestServiceKey());
        context["chat_service_after_msg_id"] = boundary;
        U32 timestamp = 0;
        context = captureLiveMessage(service["message"].asString(), timestamp, context, base + 60);

        // The service row becomes visible while the original echo is translating.
        Messages archive{service};
        if (has_before) archive.push_front(before);
        history.setLoaded(archive);
        history.compose({}, {}, 200, true);
        context = captureLiveMessage("translated castle", timestamp, context, base + 180);
        EXPECT_TRUE(context["chat_service_after_msg_id"].isString())
            << "the captured boundary remains a string";
        EXPECT_EQ(context["chat_service_after_msg_id"].asString(), boundary)
            << "a second capture preserves the original boundary";
        EXPECT_EQ(timestamp, U32(base + 60)) << "translation preserves the original send clock";

        // The next history publication replaces the visible service copy with
        // this delayed echo while preserving its original capture boundary.
        LLSD echo = liveCopy(service);
        echo["message"] = "translated castle";
        echo["timestamp"] = S32(timestamp);
        recordLiveMessage(echo, context, base + 180);
        EXPECT_TRUE(echo["chat_service_after_msg_id"].isString())
            << "the live row retains the captured boundary";
        EXPECT_EQ(echo["chat_service_after_msg_id"].asString(), boundary)
            << "recording preserves the boundary value";
        for (int publication = 0; publication < 3; ++publication)
        {
            SCOPED_TRACE(::testing::Message() << "publication=" << publication);
            const auto composed = history.compose({}, {echo}, 200, true);
            ASSERT_EQ(composed.size(), has_before ? size_t(1) : size_t(0))
                << "only unrelated earlier history remains";
            if (has_before) EXPECT_TRUE(llsdEquals(composed.front(), before)) << "the earlier row keeps its identity";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, FreshEchoCannotConsumeOldChain)
{
    // All old echoes were captured before history arrived. A later publication
    // can include another such delayed echo or a genuinely fresh send.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base);
    const LLSD second = outgoingRepeat(2, base + 59);
    const LLSD third = outgoingRepeat(3, base + 118);
    History history;
    const Messages old_live{capturedOutgoing(third, history), capturedOutgoing(second, history)};
    const LLSD delayed = capturedOutgoing(third, history, 59);
    history.setLoaded({first, second, third});
    ASSERT_EQ(history.compose({}, old_live, 200, true).size(), size_t(1))
        << "the old echoes leave one historical repeat";

    // Reassignment is still valid for a pre-captured echo, but the same timestamp
    // on a fresh send must not shift consumed candidates into the oldest repeat.
    History delayed_history = history;
    Messages delayed_live = old_live;
    delayed_live.push_front(delayed);
    EXPECT_TRUE(delayed_history.compose({}, delayed_live, 200, true).empty())
        << "a delayed echo can complete the old occurrence chain";
    Messages fresh_live = old_live;
    fresh_live.push_front(capturedOutgoing(third, history, 59));
    auto result = history.compose({}, fresh_live, 200, true);
    ASSERT_EQ(result.size(), size_t(1)) << "a fresh echo cannot consume the old chain";
    EXPECT_TRUE(llsdEquals(result.front(), first)) << "the first occurrence keeps its identity";

    // Consumed anchors must preserve that distinction after the archive advances.
    LLSD unrelated = contextRow(4);
    unrelated["timestamp"] = base + 3600;
    history.setLoaded({unrelated});
    fresh_live.push_front(liveCopy(unrelated));
    for (int publication = 0; publication < 3; ++publication)
    {
        SCOPED_TRACE(::testing::Message() << "publication=" << publication);
        result = history.compose({}, fresh_live, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "rollover retains the distinct old occurrence";
        EXPECT_TRUE(llsdEquals(result.front(), first)) << "rollover retains the original ID";
    }
}

TEST(LLChatServiceHistoryCoreTest, SameSecondSendsReconcileWithReversedCallbacks)
{
    // Two sends can share one clock second even though the first service row was
    // already known when the second was dispatched. Deliver callbacks in reverse.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base);
    const LLSD second = outgoingRepeat(2, base);
    History history;
    const LLSD first_echo = capturedOutgoing(first, history);
    history.setLoaded({first});
    history.compose({}, {}, 200, true);
    const LLSD second_echo = capturedOutgoing(second, history);
    history.setLoaded({first, second});
    const auto waiting = history.compose({}, {second_echo}, 200, true);
    ASSERT_EQ(waiting.size(), size_t(1)) << "the later callback consumes only its own row";
    EXPECT_TRUE(llsdEquals(waiting.front(), first)) << "the earlier callback's row remains";
    const Messages live{first_echo, second_echo};
    EXPECT_TRUE(history.compose({}, live, 200, true).empty())
        << "both same-second sends reconcile after reversed callbacks";
    EXPECT_TRUE(history.compose({}, live, 200, true).empty()) << "the completed publication is stable";
}

TEST(LLChatServiceHistoryCoreTest, CausalBoundsAllowCrossedClockAssignments)
{
    // Clock values need not follow dispatch or service-ID order. The later send
    // can consume only ID 2, so the legal complete assignment crosses clock order.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base + 50);
    const LLSD second = outgoingRepeat(2, base + 100);
    History history;
    const LLSD earlier_echo = capturedOutgoing(second, history);
    history.setLoaded({first});
    history.compose({}, {}, 200, true);
    const LLSD later_echo = capturedOutgoing(second, history, -10);
    for (bool history_reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "history_reversed=" << history_reversed);
        for (bool live_reversed : {false, true})
        {
            SCOPED_TRACE(::testing::Message() << "live_reversed=" << live_reversed);
            Messages archive{first, second};
            Messages live{earlier_echo, later_echo};
            if (history_reversed) archive.reverse();
            if (live_reversed) live.reverse();
            EXPECT_TRUE(filterDirectHistoryDuplicates(archive, live).empty())
                << "causal bounds allow crossed clock assignments";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, FreshSendReservesItsOnlyEligibleRow)
{
    // The fresh send has only one eligible service row. Reserving it first
    // leaves the earlier capture free to choose its closest remaining copy.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base);
    const LLSD second = outgoingRepeat(2, base + 1);
    const LLSD third = outgoingRepeat(3, base + 5);
    History history;
    const LLSD older_echo = capturedOutgoing(second, history);
    history.setLoaded({first, second});
    history.compose({}, {}, 200, true);
    const LLSD fresh_echo = capturedOutgoing(second, history, 1);
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        Messages archive{first, second, third};
        Messages live{fresh_echo, older_echo};
        if (reversed)
        {
            archive.reverse();
            live.reverse();
        }
        const auto result = filterDirectHistoryDuplicates(archive, live);
        ASSERT_EQ(result.size(), size_t(1)) << "both eligible echoes consume an occurrence";
        EXPECT_TRUE(llsdEquals(result.front(), first)) << "the closest legal complete pairing retains ID 1";
    }
}

TEST(LLChatServiceHistoryCoreTest, CausalMatchingAgreesWithExhaustiveOracle)
{
    // Randomized: checks ASSERT so a regression reports its first failing
    // trial (see the trace) instead of thousands of repeats.
    // Generate service-ID ranks, clocks, and captured bounds independently. The
    // oracle checks legal, maximal assignments without production match helpers.
    std::mt19937 random(0xc4a57e11u);
    const S32 base = 1789005900;
    for (int trial = 0; trial < 2000; ++trial)
    {
        SCOPED_TRACE(::testing::Message() << "trial=" << trial);
        const size_t service_count = random() % 7;
        const size_t live_count = random() % 7;
        std::array<U8, 6> ranks{1, 2, 3, 4, 5, 6};
        std::shuffle(ranks.begin(), ranks.end(), random);
        std::vector<S32> service_times, live_times;
        std::vector<U8> floors;
        std::vector<LLSD> service_rows, live_rows;
        std::map<std::string, U32> bits;

        // Service identity order deliberately supplies no information about clocks.
        for (size_t index = 0; index < service_count; ++index)
        {
            const S32 timestamp = base + S32(random() % 181) - 90;
            LLSD row = outgoingRepeat(ranks[index], timestamp);
            service_times.push_back(timestamp);
            bits[row["chat_service_msg_id"].asString()] = U32(1) << index;
            service_rows.push_back(row);
        }

        // Each echo has an independent boundary, including empty and past all IDs.
        for (size_t index = 0; index < live_count; ++index)
        {
            const S32 timestamp = base + S32(random() % 181) - 90;
            const U8 floor = U8(random() % 8);
            LLSD row = localEcho(outgoingRepeat(20, timestamp));
            row["chat_service_after_msg_id"] = floor
                ? contextRow(floor)["chat_service_msg_id"].asString() : std::string();
            if (random() % 2) row["message"] = "translated castle";
            live_times.push_back(timestamp);
            floors.push_back(floor);
            live_rows.push_back(row);
        }

        // Every removed row needs its own eligible echo. Keep assignments with
        // no direct pair left unused; improving them by reassigning other captures
        // is deliberately outside the simpler policy's guarantee.
        std::set<U32> retained_sets;
        auto eligible = [&](size_t row, size_t echo)
        {
            return ranks[row] > floors[echo] &&
                std::abs(S64(service_times[row]) - live_times[echo]) <= 59;
        };
        auto explore = [&](auto&& self, size_t row, U32 used, U32 retained) -> void
        {
            if (row == service_count)
            {
                for (size_t remaining = 0; remaining < service_count; ++remaining)
                {
                    if (!(retained & (U32(1) << remaining))) continue;
                    for (size_t echo = 0; echo < live_count; ++echo)
                    {
                        if (!(used & (U32(1) << echo)) && eligible(remaining, echo)) return;
                    }
                }
                retained_sets.insert(retained);
                return;
            }
            self(self, row + 1, used, retained | (U32(1) << row));
            for (size_t echo = 0; echo < live_count; ++echo)
            {
                if (!(used & (U32(1) << echo)) && eligible(row, echo))
                {
                    self(self, row + 1, used | (U32(1) << echo), retained);
                }
            }
        };
        explore(explore, 0, 0, 0);

        // Input permutations must preserve eligibility, one-to-one consumption,
        // and the source order of every historical row left on screen.
        std::shuffle(service_rows.begin(), service_rows.end(), random);
        std::shuffle(live_rows.begin(), live_rows.end(), random);
        const Messages archive(service_rows.begin(), service_rows.end());
        const Messages live(live_rows.begin(), live_rows.end());
        const auto actual = filterDirectHistoryDuplicates(archive, live);
        U32 retained = 0;
        for (const LLSD& row : actual) retained |= bits.at(row["chat_service_msg_id"].asString());
        ASSERT_TRUE(retained_sets.count(retained) != 0) << "causal oracle legal and maximal matching";
        auto previous = archive.begin();
        for (const LLSD& row : actual)
        {
            previous = std::find_if(previous, archive.end(),
                                    [&](const LLSD& source) { return llsd_equals(source, row); });
            ASSERT_TRUE(previous != archive.end()) << "retained rows preserve source order";
            ++previous;
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, FormatTimeUuidRoundTripsEveryBit)
{
    // Boundaries preserve the complete TimeUUID, including signed tail bytes and
    // timestamp fields that roll over before the UUID's textual prefix does.
    EXPECT_EQ(formatTimeUuid(TimeUuidKey()), std::string()) << "the default service key formats as empty";
    for (const char* id : {FIRST, SECOND, "00000000-0000-1000-8000-000000000000",
                          "ffffffff-0000-1000-80ff-7f0080ff7f00",
                          "00000000-0001-1000-80ff-7f0080ff7f00",
                          "ffffffff-ffff-1fff-bfff-ffffffffffff"})
    {
        SCOPED_TRACE(id);
        TimeUuidKey key;
        ASSERT_TRUE(parseTimeUuid(id, key)) << "boundary fixture parses";
        EXPECT_EQ(formatTimeUuid(key), std::string(id)) << "formatting preserves the canonical boundary";
        TimeUuidKey restored;
        ASSERT_TRUE(parseTimeUuid(formatTimeUuid(key), restored)) << "formatted boundary parses again";
        EXPECT_TRUE(restored == key) << "all timestamp and tail bits survive";
    }
    TimeUuidKey before, after;
    ASSERT_TRUE(parseTimeUuid("ffffffff-0000-1000-8000-000000000000", before));
    ASSERT_TRUE(parseTimeUuid("00000000-0001-1000-8000-000000000000", after));
    EXPECT_TRUE(before < after) << "the timestamp rollover keeps UUID ordering";
}

TEST(LLChatServiceHistoryCoreTest, CaptureBoundaryOnlyRestrictsLocalEchoes)
{
    // A dispatch boundary excludes known service rows only for local echoes.
    // Exact sends, receipts, and the name fallback keep their established rules.
    const LLSD first = outgoingRepeat(1, 1789005900);
    const LLSD second = outgoingRepeat(2, 1789005900);
    for (bool named_only : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "named_only=" << named_only);
        LLSD echo = localEcho(first);
        echo["chat_service_after_msg_id"] = first["chat_service_msg_id"];
        if (named_only) echo.erase("from_id");
        EXPECT_FALSE(sameDirectHistoryOccurrence(first, echo))
            << "a local echo cannot consume its captured boundary";
        EXPECT_TRUE(sameDirectHistoryOccurrence(second, echo)) << "a later ID remains eligible";
        const auto local = filterDirectHistoryDuplicates({first, second}, {echo});
        ASSERT_EQ(local.size(), size_t(1)) << "the boundary reserves the earlier occurrence";
        EXPECT_TRUE(llsdEquals(local.front(), first)) << "UUID and name lookup preserve the same old ID";
        for (const char* source : {"sent", "receipt", ""})
        {
            SCOPED_TRACE(::testing::Message() << "source=" << source);
            echo["chat_service_time_source"] = source;
            EXPECT_TRUE(sameDirectHistoryOccurrence(first, echo))
                << "nonlocal provenance ignores an outgoing boundary";
            EXPECT_TRUE(filterDirectHistoryDuplicates({first}, {echo}).empty())
                << "nonlocal matching still consumes its eligible copy";
        }
    }

    // UUID text order differs from time order at rollover and from Cassandra's
    // signed tail order. Both occurrence checks and grouped lookup use that order.
    for (const auto ids : {
        std::array<const char*, 2>{"ffffffff-0000-1000-8000-000000000000", "00000000-0001-1000-8000-000000000000"},
        {"00000001-0000-1000-8080-000000000000", "00000001-0000-1000-8000-000000000000"}})
    {
        LLSD older = first;
        older["chat_service_msg_id"] = ids[0];
        LLSD newer = second;
        newer["chat_service_msg_id"] = ids[1];
        LLSD echo = localEcho(older);
        echo["chat_service_after_msg_id"] = ids[0];
        EXPECT_TRUE(sameDirectHistoryOccurrence(newer, echo))
            << "a later TimeUUID remains eligible despite text order";
        const auto result = filterDirectHistoryDuplicates({older, newer}, {echo});
        ASSERT_EQ(result.size(), size_t(1)) << "a TimeUUID boundary consumes one later occurrence";
        EXPECT_TRUE(llsdEquals(result.front(), older)) << "the earlier TimeUUID stays historical";
    }
}

TEST(LLChatServiceHistoryCoreTest, LatestServiceKeyTracksConsumedAndRetainedIds)
{
    // Outgoing capture must see consumed and retained service IDs as well as the
    // currently loaded window, even when timestamps run in the opposite order.
    const LLSD second = outgoingRepeat(2, 1789005960);
    const LLSD third = outgoingRepeat(3, 1789005930);
    History history;
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), std::string())
        << "empty history has no service boundary";
    history.setLoaded({second});
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), second["chat_service_msg_id"].asString())
        << "loaded history contributes before publication";
    const LLSD echo = localEcho(third);
    const auto initial = history.compose({third}, {echo}, 200, true);
    EXPECT_EQ(initial.size(), size_t(1)) << "the newest ID is already consumed";
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), third["chat_service_msg_id"].asString())
        << "consumed preview candidates contribute their ID";

    // A later plaintext load must not hide service IDs retained as context.
    history.setLoaded({plaintextCopy(second)});
    history.compose({}, {echo}, 200, true);
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), third["chat_service_msg_id"].asString())
        << "retained anchors contribute after source rollover";
    history.clearService();
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), std::string())
        << "service revocation releases the boundary";
    history.setLoaded({second});
    history.clear();
    EXPECT_EQ(formatTimeUuid(history.latestServiceKey()), std::string()) << "deletion releases the boundary";
}

TEST(LLChatServiceHistoryCoreTest, IneligibleFreshSendsPreserveOlderTie)
{
    // One older echo lies equally close to two service rows. Fresh sends in the
    // same local second have already observed both IDs and cannot consume either.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base + 59);
    const LLSD second = outgoingRepeat(2, base + 61);
    History history;
    Messages live{capturedOutgoing(first, history, 1)};
    history.setLoaded({first, second});
    const auto initial = history.compose({}, live, 200, true);
    ASSERT_EQ(initial.size(), size_t(1)) << "one tied historical occurrence remains";
    EXPECT_TRUE(llsdEquals(initial.front(), first)) << "the initial pairing retains the first ID";
    Messages current = live;
    replaceHistory(current, initial, true);

    // Explicit history publications after fresh sends with no eligible service
    // copy must preserve the older tie and leave the displayed history unchanged.
    for (int send = 0; send < 2; ++send)
    {
        SCOPED_TRACE(::testing::Message() << "send=" << send);
        const LLSD fresh = capturedOutgoing(first, history, 1);
        live.push_front(fresh);
        current.push_front(fresh);
        const auto result = history.compose({}, live, 200, true);
        ASSERT_EQ(result.size(), size_t(1)) << "ineligible fresh sends retain one old occurrence";
        EXPECT_TRUE(llsdEquals(result.front(), first)) << "ineligible fresh sends preserve its original ID";
        EXPECT_FALSE(replaceHistory(current, result, true))
            << "the history publication leaves the model unchanged";
    }
}

TEST(LLChatServiceHistoryCoreTest, EchoesConsumeTheirActualLogCopies)
{
    // Two echoes share a capture second, but the first service ID was already
    // known before the second send. Translation logs them in different minutes.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base + 59);
    const LLSD second = outgoingRepeat(2, base + 59);
    History history;
    const LLSD first_echo = capturedOutgoing(first, history, 1);
    history.setLoaded({first});
    history.compose({}, {}, 200, true);
    LLSD second_echo = capturedOutgoing(second, history, 1);
    second_echo["chat_service_log_timestamp"] = base + 120;
    const LLSD first_log = plaintextCopy(first_echo);
    LLSD logged_second = second_echo;
    logged_second["timestamp"] = base + 120;
    const LLSD second_log = plaintextCopy(logged_second);

    // Each live occurrence replaces its service copy and its actual log copy.
    // A second identical line in the first logging minute remains a distinct row.
    const Messages archive{first_log, first_log, second_log, first, second};
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        Messages live{first_echo, second_echo};
        if (reversed) live.reverse();
        const auto result = filterDirectHistoryDuplicates(archive, live);
        ASSERT_EQ(result.size(), size_t(1)) << "each echo consumes exactly one logged occurrence";
        EXPECT_TRUE(llsdEquals(result.front(), first_log)) << "the extra plaintext occurrence remains";
    }
}

TEST(LLChatServiceHistoryCoreTest, LaterIndependentProblemDoesNotChangeOlderTie)
{
    // Nearby timestamps can still form independent matching problems when a
    // later capture excludes every earlier service ID. Adding that problem
    // must not change which historical occurrence an older tied echo replaces.
    const S32 base = 1789005900;
    const LLSD first = outgoingRepeat(1, base + 59);
    const LLSD second = outgoingRepeat(2, base + 61);
    const LLSD later = outgoingRepeat(3, base + 178);
    History history;
    Messages live{capturedOutgoing(first, history, 1)};
    history.setLoaded({first, second});
    const auto initial = history.compose({}, live, 200, true);
    EXPECT_TRUE(llsdEquals(initial.front(), first)) << "the earlier tied occurrence starts historical";

    // Every fresh echo has a legal edge to the later record, so removing nodes
    // without candidates alone cannot preserve independence of the earlier tie.
    for (int repeat = 0; repeat < 3; ++repeat)
    {
        live.push_front(capturedOutgoing(first, history, 60));
    }
    history.setLoaded({first, second, later});
    const auto result = history.compose({}, live, 200, true);
    ASSERT_EQ(result.size(), size_t(1)) << "the later repeats replace only their own service occurrence";
    EXPECT_TRUE(llsdEquals(result.front(), first))
        << "the unrelated occurrence keeps its original service ID";
}


TEST(LLChatServiceHistoryCoreTest, SeparateEligibleComponentPreservesRetainedRows)
{
    // Randomized: checks ASSERT so a regression reports its first failing
    // trial (see the trace) instead of thousands of repeats.
    // Older repeats have competing equally close copies. Fresh sends share
    // nearby timestamps but their boundary excludes every earlier service ID.
    std::mt19937 random(0x51ab1eu);
    const S32 base = 1789005900;
    for (int trial = 0; trial < 250; ++trial)
    {
        SCOPED_TRACE(::testing::Message() << "trial=" << trial);
        Messages archive, live;
        for (U8 id = 1; id <= 3; ++id)
        {
            archive.push_back(outgoingRepeat(id, base + (trial ? 8 + S32(random() % 3) : id == 1 ? 8 : 9)));
        }
        live.push_back(localEcho(outgoingRepeat(1, base + (trial ? S32(random() % 3) : 0))));
        live.push_back(localEcho(outgoingRepeat(2, base + (trial ? S32(random() % 3) : 2))));
        const auto before = filterDirectHistoryDuplicates(archive, live);

        // Old captures cannot reach time 126; new captures exclude IDs 1-3.
        // The 59/58-second timestamp gaps nevertheless join the old time split.
        archive.push_back(outgoingRepeat(4, base + 126));
        for (int repeat = 0; repeat < 3; ++repeat)
        {
            LLSD echo = localEcho(outgoingRepeat(4, base + 67));
            echo["chat_service_after_msg_id"] = contextRow(3)["chat_service_msg_id"];
            live.push_front(echo);
        }
        const auto after = filterDirectHistoryDuplicates(archive, live);
        ASSERT_EQ(after.size(), before.size()) << "a separate eligible component preserves retained count";
        auto original = before.begin();
        for (const LLSD& row : after)
        {
            ASSERT_TRUE(llsdEquals(row, *original++))
                << "a separate eligible component preserves every historical identity";
        }
    }
}

TEST(LLChatServiceHistoryCoreTest, CapturePriorityIsDeterministic)
{
    const S32 base = 1789005900;

    // Newer captures get first claim on their nearest eligible record. Here
    // that leaves the older echo without a copy, even though reassigning both
    // echoes could remove the remaining duplicate at the 59-second skew limit.
    const LLSD first = outgoingRepeat(2, base + 59);
    const LLSD second = outgoingRepeat(3, base + 118);
    History history;
    const LLSD earlier_echo = capturedOutgoing(first, history, -59);
    history.setLoaded({contextRow(1)});
    const LLSD fresh_echo = capturedOutgoing(first, history);
    EXPECT_TRUE(sameDirectHistoryOccurrence(first, earlier_echo))
        << "a wider reassignment could cover the earlier echo";
    EXPECT_TRUE(sameDirectHistoryOccurrence(second, fresh_echo))
        << "a wider reassignment could cover the fresh echo";
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        Messages archive{first, second}, live{fresh_echo, earlier_echo};
        if (reversed)
        {
            archive.reverse();
            live.reverse();
        }
        const auto result = filterDirectHistoryDuplicates(archive, live);
        ASSERT_EQ(result.size(), size_t(1)) << "capture priority deliberately leaves one ambiguous duplicate";
        EXPECT_TRUE(llsdEquals(result.front(), second))
            << "the unmatched service occurrence stays historical";
    }

    // With three nearby repeats, the same priority can retain a different ID
    // from a global minimum-skew assignment. It still consumes each row once,
    // and the fresh send cannot claim the history known before its capture.
    const LLSD oldest = outgoingRepeat(1, base - 4);
    const LLSD middle = outgoingRepeat(2, base);
    const LLSD newest = outgoingRepeat(3, base + 5);
    history.clear();
    const LLSD older = capturedOutgoing(middle, history);
    history.setLoaded({oldest});
    const LLSD fresh = capturedOutgoing(middle, history, 2);
    EXPECT_FALSE(sameDirectHistoryOccurrence(oldest, fresh))
        << "known history stays ineligible for the fresh send";
    for (bool reversed : {false, true})
    {
        SCOPED_TRACE(::testing::Message() << "reversed=" << reversed);
        Messages archive{oldest, middle, newest}, live{fresh, older};
        if (reversed)
        {
            archive.reverse();
            live.reverse();
        }
        const auto result = filterDirectHistoryDuplicates(archive, live);
        ASSERT_EQ(result.size(), size_t(1)) << "capture priority preserves the repeated-message count";
        EXPECT_TRUE(llsdEquals(result.front(), newest))
            << "capture priority keeps its deterministic historical choice";
    }
}

}
