// Unit tests for SongSettings::playCountsForCurrentClub() (issue #1831).

#include "songsettings.h"
#include "clubinfo.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QTextStream>
#include <QTime>

static QTextStream out(stdout);
static int failures = 0;

static void check(bool condition, const char *label)
{
    if (!condition) {
        out << "FAIL: " << label << "\n";
        ++failures;
    } else {
        out << "PASS: " << label << "\n";
    }
}

static QDateTime localToUtc(int year, int month, int day, int hour, int minute, int second = 0)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute, second)).toUTC();
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    SongSettings settings;
    settings.setSeedClubSchedules(false);
    settings.openDatabase("", "", true);

    // Club 1 ("Jokers"): every Tuesday 7:30 PM - 9:30 PM local, since 2024-01-01
    ClubRule jokersRule;
    jokersRule.kind = ClubRule::Weekly;
    jokersRule.weekday = 2; // Tuesday
    jokersRule.start_minutes = 19 * 60 + 30;
    jokersRule.end_minutes = 21 * 60 + 30;
    jokersRule.since = QDate(2024, 1, 1);

    ClubInfo jokers;
    jokers.name = "Jokers";
    jokers.color = "#cc4444";
    jokers.order_number = 0;
    jokers.rules.append(jokersRule);

    // Club 2 ("Late Owls"): every Friday 10:00 PM - 1:00 AM local (crosses midnight), since 2024-01-01
    ClubRule lateRule;
    lateRule.kind = ClubRule::Weekly;
    lateRule.weekday = 5; // Friday
    lateRule.start_minutes = 22 * 60;
    lateRule.end_minutes = 1 * 60;
    lateRule.since = QDate(2024, 1, 1);

    ClubInfo lateOwls;
    lateOwls.name = "Late Owls";
    lateOwls.color = "#4466cc";
    lateOwls.order_number = 1;
    lateOwls.rules.append(lateRule);

    // Club 3 ("Unscheduled"): a manual club with no schedule rules
    ClubInfo unscheduled;
    unscheduled.name = "Unscheduled";
    unscheduled.color = "#44aa66";
    unscheduled.order_number = 2;

    settings.setClubInfo({ jokers, lateOwls, unscheduled });
    const QList<ClubInfo> saved = settings.getClubInfo();
    check(saved.size() == 3, "three clubs saved to in-memory database");
    if (saved.size() != 3) {
        return 1;
    }
    const int jokersId = saved[0].id;
    const int lateOwlsId = saved[1].id;
    const int unscheduledId = saved[2].id;

    // 2026-03-03 is a Tuesday; 2026-03-04 is Wednesday; 2026-03-06 is Friday; 2026-03-07 is Saturday.
    const QDateTime tueBefore     = localToUtc(2026, 3, 3, 19, 29, 59);
    const QDateTime tueStart      = localToUtc(2026, 3, 3, 19, 30, 0);
    const QDateTime tueDuring     = localToUtc(2026, 3, 3, 20, 15, 0);
    const QDateTime tueEnd        = localToUtc(2026, 3, 3, 21, 30, 59);
    const QDateTime tueAfter      = localToUtc(2026, 3, 3, 21, 31, 0);
    const QDateTime wedAfternoon  = localToUtc(2026, 3, 4, 14, 0, 0);
    const QDateTime friNight      = localToUtc(2026, 3, 6, 23, 0, 0);
    const QDateTime satAfterMid   = localToUtc(2026, 3, 7, 0, 30, 0);
    const QDateTime satPastEnd    = localToUtc(2026, 3, 7, 1, 1, 0);

    // Manually set to Jokers: only plays inside Jokers' Tuesday window count
    settings.setClubForAges(jokersId);
    check(!settings.playCountsForCurrentClub(tueBefore),    "Jokers: before start does not count");
    check( settings.playCountsForCurrentClub(tueStart),     "Jokers: at start boundary counts");
    check( settings.playCountsForCurrentClub(tueDuring),    "Jokers: during event counts");
    check( settings.playCountsForCurrentClub(tueEnd),       "Jokers: at end boundary counts");
    check(!settings.playCountsForCurrentClub(tueAfter),     "Jokers: after end does not count");
    check(!settings.playCountsForCurrentClub(wedAfternoon), "Jokers: outside club day does not count");
    check(!settings.playCountsForCurrentClub(friNight),     "Jokers: during another club does not count");

    // Manually set to Late Owls (cross-midnight event)
    settings.setClubForAges(lateOwlsId);
    check( settings.playCountsForCurrentClub(friNight),     "Late Owls: Friday 23:00 counts");
    check( settings.playCountsForCurrentClub(satAfterMid),  "Late Owls: Saturday 00:30 past midnight counts");
    check(!settings.playCountsForCurrentClub(satPastEnd),   "Late Owls: Saturday 01:01 after end does not count");
    check(!settings.playCountsForCurrentClub(tueDuring),    "Late Owls: during Jokers does not count");

    // Manually set to a club with no schedule rules
    settings.setClubForAges(unscheduledId);
    check(!settings.playCountsForCurrentClub(tueDuring),    "Unscheduled club: never counts");
    check(!settings.playCountsForCurrentClub(wedAfternoon), "Unscheduled club: outside any club still does not count");

    // Built-in Other: only plays outside every club's events count
    settings.setClubForAges(kClubOther);
    check( settings.playCountsForCurrentClub(wedAfternoon), "Other: outside all clubs counts");
    check( settings.playCountsForCurrentClub(tueBefore),    "Other: right before Jokers counts");
    check(!settings.playCountsForCurrentClub(tueDuring),    "Other: during Jokers does not count");
    check(!settings.playCountsForCurrentClub(satAfterMid),  "Other: during Late Owls past midnight does not count");

    // Built-in All: every play counts
    settings.setClubForAges(kClubAll);
    check( settings.playCountsForCurrentClub(tueDuring),    "All: during Jokers counts");
    check( settings.playCountsForCurrentClub(wedAfternoon), "All: outside all clubs counts");
    check( settings.playCountsForCurrentClub(satAfterMid),  "All: during Late Owls counts");

    // Verify markSongPlayed still records plays to the DB even when outside the selected club's window
    settings.setClubForAges(jokersId);
    settings.markSongPlayed("Test Song", "/music/Test Song.mp3");
    QHash<QString, QString> allAges;
    settings.setClubForAges(kClubAll);
    settings.getSongAges(allAges);
    check(allAges.contains("/music/Test Song.mp3"), "markSongPlayed still records play to DB");

    settings.closeDatabase();

    if (failures > 0) {
        out << failures << " test(s) failed\n";
        return 1;
    }
    out << "All clubplay_test checks passed.\n";
    return 0;
}
