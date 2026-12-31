/****************************************************************************
**
** Copyright (C) 2016-2026 Mike Pogue, Dan Lyke
** Contact: mpogue @ zenstarstudio.com
**
** This file is part of the SquareDesk application.
**
** $SQUAREDESK_BEGIN_LICENSE$
**
** Commercial License Usage
** For commercial licensing terms and conditions, contact the authors via the
** email address above.
**
** GNU General Public License Usage
** This file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appear in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file.
**
** $SQUAREDESK_END_LICENSE$
**
****************************************************************************/
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QVariant>
#include <QDebug>
#include <QDateTime>
#include <QTimeZone>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <vector>
#include <map>
#include <utility>

#include "songsettings.h"
#include "sessioninfo.h"
#include "clubinfo.h"
#include "default_colors.h"

// The songs.filename prefix that marks a row as keyed by Apple Music's persistentID rather
//   than by a path relative to the music root.  See setAppleMusicPersistentIDs() below for why
//   an Apple Music track cannot be keyed by its path (issue #1747).
static const QString kAppleMusicKeyPrefix = "applemusic:";

using namespace std;




void SongSettings::exec(const char *where, QSqlQuery &q)
{
    q.exec();
    debugErrors(where, q);
}

void SongSettings::exec(const char *where, QSqlQuery &q, const QString &str)
{
    q.exec(str);
    if (debugErrors(where, q))
    {
        qInfo() << str;
    }
}


bool SongSettings::debugErrors(const char *where, QSqlQuery & q)
{
    bool hadError = false;
    if (m_db.lastError().type() != QSqlError::NoError)
    {
        hadError = true;
        qDebug() << where << ":" << m_db.lastError();
        qInfo() << where << ":" << m_db.lastError();
    }
    if (q.lastError().type() != QSqlError::NoError)
    {
        hadError = true;
        qDebug() << where << ":" << q.lastError();
        qInfo() << where << ":" << q.lastError();
    }
    return hadError;
}


class RowDefinition {
public:
    RowDefinition(const char *name, const char *definition)
        :
        name(name), definition(definition),
        found(false)
    {}
    const char *name;
    const char *definition;
    bool found;
};

class TableDefinition {
public:
    TableDefinition(const char *name, RowDefinition *rows)
        :
        name(name), rows(rows)
    {}
    const char *name;
    RowDefinition *rows;
};

class IndexDefinition {
public:
    IndexDefinition(const char *name, const char *definition, bool unique = false) :
        name(name), definition(definition), unique(unique)
    {}

    const char *name;
    const char *definition;
    bool unique;
};


void SongSettings::ensureIndex(IndexDefinition *index_definition)
{
    QSqlQuery q(m_db);
    exec("ensureIndex", q, "PRAGMA INDEX_INFO(" + QString(index_definition->name) + ")");
    bool found_any_fields = false;
    while (q.next())
    {
        found_any_fields = true;
    }
    if (!found_any_fields)
    {
        QString sql = "CREATE ";
        sql +=(index_definition->unique ? "UNIQUE " : "");
        sql += "INDEX ";
        sql += index_definition->name;
        sql += " ON ";
        sql += index_definition->definition;
        exec("ensureIndex: create", q, sql);
    }
}

void SongSettings::ensureSchema(TableDefinition *table_definition)
{
    QSqlQuery q(m_db);
    exec("ensureSchema", q, "PRAGMA TABLE_INFO(" + QString(table_definition->name) + ")");

    bool found_any_fields = false;
    vector<QString> alter_statements;

    while (q.next())
    {
        found_any_fields = true;
        /* int column_number = q.value(0).toInt(); */
        QString field_name = q.value(1).toString();
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            if (field_name == row->name)
            {
                row->found = true;
            }
        }
    }
    if (found_any_fields)
    {
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            if (!row->found)
            {
                QString alter = "ALTER TABLE ";
                alter +=  table_definition->name;
                alter += " ADD COLUMN ";
                alter += row->name;
                alter += " ";
                alter += row->definition;
                alter_statements.push_back(alter);
            }
        }
    }
    else
    {
        QString alter = "CREATE TABLE ";
        alter +=  table_definition->name;
        alter += " (\n";
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            alter += "  ";
            alter += row->name;
            alter += " ";
            alter += row->definition;
            if (table_definition->rows[i+1].name)
                alter += ",";
            alter += "\n";
        }
        alter += "\n)\n";

        alter_statements.insert(alter_statements.begin(), alter);
    }
    for (const auto& alter : alter_statements)
    {
        exec("ensureSchema", q, alter);
    }
}


RowDefinition song_rows[] =
{
    RowDefinition("filename", "text PRIMARY KEY"),
    RowDefinition("songname", "text"),
    RowDefinition("name", "text"),
    RowDefinition("pitch", "int"),
    RowDefinition("tempo", "int"),
    RowDefinition("tempoIsPercent", "int"),
    RowDefinition("volume", "int"),
    RowDefinition("introPos", "float"),
    RowDefinition("outroPos", "float"),
    RowDefinition("last_cuesheet", "text"),
    RowDefinition("songLength", "float"),
    RowDefinition("introOutroIsTimeBased", "int"),
    RowDefinition("treble", "int"),
    RowDefinition("bass", "int"),
    RowDefinition("midrange", "int"),
    RowDefinition("mix", "int"),
    RowDefinition("loop", "int"),   // 1 = yes, -1 = no, 0 = not set yet
    RowDefinition("tags", "text"),
    RowDefinition("replayGain", "float"),  // NULL = not set yet, else replayGain in dB

    // Adding a new per-song setting?  This is location 2 out of 6 to change.
    RowDefinition("VSTsettings", "text"),  // NULL = not set yet, else "LoudMax:123,456,789,123;OtherPlugin:a,b,c"

    RowDefinition(nullptr, nullptr), // NULL, NULL),
};

TableDefinition song_table("songs", song_rows);

RowDefinition session_rows[] =
{
    RowDefinition("name", "text"),
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("deleted", "INTEGER DEFAULT 0"),
    RowDefinition("day_of_week", "INTEGER DEFAULT -1"),
    RowDefinition("start_minutes", "INTEGER DEFAULT 0"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition session_table("sessions", session_rows);

RowDefinition song_play_rows[] =
{
    RowDefinition("song_rowid", "int references songs(rowid)"),
    // NULL == this play belongs to no session.  Every per-session query here says
    //   "session_rowid = :session_rowid", which never matches NULL, so such a play is invisible in
    //   a session's Age column and shows up only under "Show All Song Ages".  That is the right
    //   answer for a play SquareDesk did not make: see importExternalPlays() (issue #1745).
    RowDefinition("session_rowid", "int references session(rowid)"),
    RowDefinition("played_on", "DATETIME DEFAULT CURRENT_TIMESTAMP"),
    // Where the play event came from: 'squaredesk' for one we played ourselves, 'applemusic' for a
    //   lastPlayedDate imported from Music.app.  Existing rows predate Apple Music import, so the
    //   DEFAULT backfills them correctly when ensureSchema() adds the column (issue #1745).
    RowDefinition("origin", "TEXT DEFAULT 'squaredesk'"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition song_plays_table("song_plays", song_play_rows);


RowDefinition call_taught_on_rows[] =
{
    RowDefinition("dance_program", "TEXT"),
    RowDefinition("call_name", "TEXT"),
    RowDefinition("session_rowid", "INT REFERENCES session(rowid)"),
    RowDefinition("taught_on", "DATETIME DEFAULT CURRENT_TIMESTAMP"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition call_taught_on_table("call_taught_on", call_taught_on_rows);

RowDefinition tag_colors_rows[] =
{
    RowDefinition("tag", "TEXT PRIMARY KEY"),
    RowDefinition("background", "TEXT"),
    RowDefinition("foreground", "TEXT"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};

TableDefinition tag_colors_table("tag_colors", tag_colors_rows);

IndexDefinition index_definitions[] = {
    IndexDefinition("songs_songname", "songs(songname)"),
    IndexDefinition("songs_name_idx","songs(name)"),
    IndexDefinition("session_name_idx", "sessions(name)", true),
    IndexDefinition("song_play_song_session_played_idx", "song_plays(song_rowid,session_rowid,played_on)"),
    IndexDefinition("call_taught_on_dance_program_call_name_session","call_taught_on(dance_program, call_name, session_rowid)")
};

// Markers ----------------
//  Any number of markers can be placed in a song, and the user can FF/REW to the next/previous one.
//  This makes playback of tapes, e.g. for C1, much simpler, because frequently we want to re-do the previous sequence, without
//    having to hunt for where that sequence began.
//  Markers can be created or deleted, but not moved or copied.
RowDefinition markers_rows[] =
{
    RowDefinition("song_rowid", "int references songs(rowid)"),
    RowDefinition("markerPos", "float"),  // 0.0 - 1.0 within a song, just like introPos/outroPos
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition markers_table("markers", markers_rows);

// Cuesheets ----------------
//  Per-cuesheet display settings (#1682).  Keyed by the cuesheet's pathname RELATIVE to the music
//    root dir (see removeRootDirs()), NOT by song, because:
//      - one cuesheet is frequently shared by several recordings of the same song, and the font
//          size the user picked should follow the cuesheet, not each individual recording
//      - a cuesheet can be displayed when there is no songs row at all (patter cuesheets, the
//          lyrics template, or a cuesheet chosen from the dropdown for a never-saved song)
//    Relative keying also means these settings survive a move of the musicRoot.
//  Rows only exist for cuesheets the user has actually customized; once EVERY setting in the row
//    is back to its default, the row is dropped (see deleteCuesheetRowIfAllDefault).
RowDefinition cuesheet_rows[] =
{
    RowDefinition("relative_path", "text PRIMARY KEY"),  // e.g. "/lyrics/BS 2623 - Besame Mucho.html"
    RowDefinition("fontSizeOffset", "int"),              // points, on top of the global zoom level; 0 = default
    RowDefinition("autoScroll", "int"),                  // per-cuesheet auto-scroll (#1724); NULL = follow the Preferences default, 0 = never, 1 = always
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition cuesheet_table("cuesheets", cuesheet_rows);

// Song durations ----------------
//  The Duration column (#1753).  Keyed by the song's pathname RELATIVE to the music root dir,
//    like the cuesheets table above, so these survive a move of the musicRoot.
//  This is a CACHE, not a setting: every value here can be recomputed from the audio file. It
//    exists because recomputing is expensive -- an MP3 with no Xing header has to be read in
//    full to have its frames counted -- and doing that once per launch is not acceptable.
//  NOT the songs.songLength column, which looks similar but is not a duration: it is written as
//    seekBar->setMaximum(int(FileLength)-1), so it is 1-2 seconds short of the real length, and
//    exportdialog.cpp multiplies intro/outro fractions by it.
//  mtimeMS and fileSize are what make the cache safe. If either has changed, the file on disk is
//    not the one we measured, and the row is ignored (and then overwritten).
RowDefinition song_duration_rows[] =
{
    RowDefinition("relative_path", "text PRIMARY KEY"),  // e.g. "/patter/RIV 842 - Bluegrass Swing.mp3"
    RowDefinition("durationMS", "int"),                  // the song's real length, in milliseconds
    RowDefinition("mtimeMS", "int"),                     // file's last-modified time, ms since epoch
    RowDefinition("fileSize", "int"),                    // file's size in bytes
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition song_duration_table("song_durations", song_duration_rows);

// Clubs, and the schedule rules that say when each meets (issue #1721) ----------------
//   Edited in Preferences > Clubs.  Nothing reads them yet: Sessions still decide Recent / Age.
RowDefinition club_rows[] =
{
    RowDefinition("name", "TEXT"),
    RowDefinition("color", "TEXT"),                       // "#rrggbb"
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("deleted", "INTEGER DEFAULT 0"),
    RowDefinition("session_rowid", "INTEGER"),            // the session this club was seeded from, or NULL
    RowDefinition(nullptr, nullptr),
};
TableDefinition club_table("clubs", club_rows);

RowDefinition club_rule_rows[] =
{
    RowDefinition("club_rowid", "INTEGER REFERENCES clubs(rowid)"),
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("kind", "INTEGER DEFAULT 0"),           // ClubRule::Kind
    RowDefinition("weekday", "INTEGER"),                  // 1 = Monday ... 7 = Sunday
    RowDefinition("nth", "INTEGER"),                      // Monthly only: 1..5, or -1 = last
    RowDefinition("start_minutes", "INTEGER"),
    RowDefinition("end_minutes", "INTEGER"),
    RowDefinition("since_date", "TEXT"),                  // "yyyy-MM-dd"
    RowDefinition("until_date", "TEXT"),                  // "yyyy-MM-dd", or NULL = no end
    RowDefinition("label", "TEXT"),
    RowDefinition(nullptr, nullptr),
};
TableDefinition club_rule_table("club_rules", club_rule_rows);

/*
"CREATE TABLE play_history (
 id int auto_increment primary key,
 song_rowid int REFERENCES songs(id),
 audience_id INT REFERENCES play_audiences(id)
 played_on TIMESTAMP,
    );
*/

SongSettings::SongSettings() :
    tagsBackgroundColorString(DEFAULTTAGSBACKGROUNDCOLOR),
    tagsForegroundColorString(DEFAULTTAGSFOREGROUNDCOLOR),
    databaseOpened(false),
    current_session_id(0), // NOTE: invalid current_session_id (this is supposed to be a row number in the sessions table)
    club_for_ages_id(kClubOther),
    seed_club_schedules(true),
    tagColorCacheSet(false)
{
}

void SongSettings::setDefaultTagColors( const QString &background, const QString & foreground)
{
    tagsBackgroundColorString = background;
    tagsForegroundColorString = foreground;
}


int SongSettings::currentSessionIDByClubs(const QDateTime &now, int *clubID)
{
    QList<SessionInfo> sessions = getSessionInfo();
    int sessionID = 1;   // wrong, if there are deleted rows in Sessions table
    for (const auto &s : std::as_const(sessions)) {
        if (s.order_number == 0) {   // with no club event on, the first session (Practice): plays for Other are recorded there
            sessionID = s.id;
        }
    }

    // Read-only: this runs once a minute, even while the Preferences dialog is open, so it must
    //   not add sessions (the dialog's OK would delete them again).  ensureSessionsForClubs() does.
    QList<ClubInfo> clubs = getClubInfo();
    int club = currentClubIndex(clubs, now);
    if (clubID != nullptr) {
        *clubID = (club >= 0) ? clubs[club].id : -1;
    }
    if (club >= 0) {
        for (const auto &s : std::as_const(sessions)) {
            if (s.name == clubs[club].name) {
                sessionID = s.id;
                break;
            }
        }
    }
    return sessionID;
}

void SongSettings::ensureSessionsForClubs()
{
    QList<SessionInfo> sessions = getSessionInfo();
    QSet<QString> names;
    int nextOrder = 0;
    for (const auto &s : std::as_const(sessions)) {
        names.insert(s.name);
        nextOrder = std::max(nextOrder, s.order_number + 1);
    }

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO sessions(deleted, name, order_number, day_of_week) "
              " VALUES (0, :name, :order_number, 0)");   // no day, so the day-and-time mode never picks it
    const QList<ClubInfo> clubs = getClubInfo();
    for (const auto &club : clubs) {
        if (!names.contains(club.name)) {
            q.bindValue(":name", club.name);
            q.bindValue(":order_number", nextOrder++);
            exec("ensureSessionsForClubs", q);
            names.insert(club.name);
        }
    }
}

static const char *default_session_names[] =
{
    "Practice",
    "Monday",
    "Tuesday",
    "Wednesday",
    "Thursday",
    "Friday",
    "Saturday",
    "Sunday",
    nullptr
//    NULL
};

static const char database_type_name[] = "QSQLITE";
void SongSettings::openDatabase(const QString& path,
                                const QString& root_dir,
                                bool in_memory)
{
    closeDatabase();
    root_directories.clear();
    if (root_dir.length() > 0)
        root_directories.push_back(root_dir);

    m_db = QSqlDatabase::addDatabase(database_type_name);
    if (in_memory)
    {
        m_db.setDatabaseName(":memory:");
    }
    else
    {
        QDir dir(path);

        if (!dir.exists())
        {
            dir.mkpath(".");
        }
        m_db.setDatabaseName(path + "/SquareDesk.sqlite3");
    }

    if (!m_db.open())
    {
        qDebug() << "Error: database fail: " << path << ":" << m_db.lastError();
    }
    else
    {
        databaseOpened = true;
//        qDebug() << "Database: connection ok";
    }
    ensureSchema(&song_table);
    ensureSchema(&session_table);
    ensureSchema(&song_plays_table);
    ensureSchema(&call_taught_on_table);
    ensureSchema(&tag_colors_table);
    ensureSchema(&markers_table);
    ensureSchema(&cuesheet_table);
    ensureSchema(&song_duration_table);
    ensureSchema(&club_table);
    ensureSchema(&club_rule_table);

    for (size_t i = 0; i < sizeof(index_definitions) / sizeof(*index_definitions); ++i)
    {
        ensureIndex(&index_definitions[i]);
    }
    {
        bool sessions_available = false;
        {
            QSqlQuery q(m_db);
            q.prepare("SELECT rowid FROM sessions WHERE NOT deleted");
            exec("openDatabase", q);
            while (q.next())
            {
                sessions_available = true;
            }
        }
        if (!sessions_available)
        {
            QSqlQuery q(m_db);
            q.prepare("INSERT INTO sessions(name,order_number,day_of_week) "
                      " VALUES(:name, :order_number, :day_of_week)");
            for (int id = 0; default_session_names[id]; ++id)
            {
                q.bindValue(":name",default_session_names[id]);
                q.bindValue(":order_number", id);
                q.bindValue(":day_of_week", id);
                exec("openDatabase", q);
            }
        }
    }
    seedClubsFromSessionsIfNeeded();
    retireEmptyPracticeClub();
}

void SongSettings::setTagColors( const QHash<QString,QPair<QString,QString>> &colors)
{
    QHash<QString, QPair<QString,QString> > existingColors = getTagColors(false);
    
    tagColorCache = colors;
    tagColorCacheSet = true;
    {
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("setTagColors BEGIN", q);
    }
    {
        QSqlQuery q(m_db);
        q.prepare("DELETE FROM tag_colors");
        exec("setTagColors DELETE", q);
    }
    
    {
        QSqlQuery q(m_db);
        q.prepare("INSERT INTO tag_colors(tag,background,foreground) VALUES (:tag,:background,:foreground)");
        for (auto color = colors.cbegin(); color != colors.cend(); ++color)
        {
            existingColors.remove(color.key());
                
            q.bindValue(":tag", color.key());
            q.bindValue(":background", color.value().first);
            q.bindValue(":foreground", color.value().second);
            exec("setTagColors INSERT", q);
        }
    }

    {
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("setTagColors COMMIT", q);
    }

    {
        QHash<int, QString> updates;
        
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid, tags FROM songs");
        exec("Tag cleanup", q);
        while (q.next())
        {
            int rowid = q.value(0).toInt();
            QString tagstr = q.value(1).toString();
            QStringList tags = tagstr.split(" ");
            bool changed(false);
            for (int i = 0; i < tags.size(); ++i)
            {
                QString tag = tags[i];
                if (existingColors.contains(tag))
                {
                    changed = true;
                    tags.removeAt(i);
                    --i;
                }
            }
            if (changed)
                updates[rowid] = tags.join(" ");
        }
        QSqlQuery qupdate(m_db);
        qupdate.prepare("UPDATE songs SET tags=:tags WHERE rowid=:rowid");
        for (auto update = updates.cbegin(); update != updates.cend(); ++update)
        {
            qupdate.bindValue(":tags", update.value());
            qupdate.bindValue(":rowid", update.key());
            exec("Tag cleanup update", qupdate);
        }
    }
}


void SongSettings::addTags(const QString &str)
{
    QStringList tags = str.split(" ");
    for (const auto& tag : tags)
    {
        if (tagCounts.contains(tag))
        {
            tagCounts[tag] = tagCounts[tag] + 1;
        }
        else
        {
            tagCounts[tag] = 1;
        }
          
    }
}
void SongSettings::removeTags(const QString &str)
{
    QStringList tags = str.split(" ");
    for (const auto& tag : tags)
    {
        if (tagCounts.contains(tag))
        {
            tagCounts[tag] = tagCounts[tag] - 1;
            if (tagCounts[tag] == 0)
                tagCounts.remove(tag);
        }
        else
        {
//            qDebug() << "Trying to remove nonexistent tag " << tag;
        }
    }
}


// #1782: bulk tag edits save one song at a time, and SQLite commits each loose UPDATE on its
//   own.  Bracketing them in one transaction takes 500 songs from ~100 ms to ~1 ms locally,
//   and matters more when the database lives in a cloud-synced music folder.
void SongSettings::beginBulkUpdate()
{
    if (databaseOpened)
        m_db.transaction();
}

void SongSettings::endBulkUpdate()
{
    if (databaseOpened)
        m_db.commit();
}

QPair<QString,QString> SongSettings::getColorForTag(const QString &tag)
{
    if (!tagColorCacheSet)
        getTagColors();
    if (tagColorCache.contains(tag))
        return tagColorCache[tag];
    return QPair<QString,QString>(tagsBackgroundColorString, tagsForegroundColorString);
}


QHash<QString,QPair<QString,QString>> SongSettings::getTagColors(bool loadCache)
{
    QHash<QString, QPair<QString,QString>> colors;
    QSqlQuery q(m_db);
    exec("getTagColors", q, "SELECT tag,background, foreground FROM tag_colors");
    while (q.next())
    {
        colors[q.value(0).toString()] = QPair<QString,QString>(q.value(1).toString(),q.value(2).toString());
    }

    for (auto tag = tagCounts.cbegin(); tag != tagCounts.cend(); ++tag)
    {
        if (tag.value() > 0 && !colors.contains(tag.key()))
        {
            if (tag.key().trimmed().length() > 0)
            {
                colors[tag.key()] = QPair<QString,QString>(tagsBackgroundColorString, tagsForegroundColorString);
            }
        }
    }

    // do this even if we aren't caching.
    if (colors.empty())
    {
        colors["irish"] = QPair<QString,QString>("#44dd44", "#004400");
        colors["xmas"]  = QPair<QString,QString>("#008800", "#ffaaaa");
        colors["teach"] = QPair<QString,QString>("#d9a6e3","#000000");
        colors["closer"] = QPair<QString,QString>("#0000ff","#ffffff");
        colors["Latin"] = QPair<QString,QString>("#099f9d","#bebf23");
        colors["HOT"] = QPair<QString,QString>("#ff0000","#000000");
        colors["Swing"] = QPair<QString,QString>("#ffdd00","#0000ff");
        colors["Bollywood"] = QPair<QString,QString>("#ff8b00","#000000");
        colors["halloween"] = QPair<QString,QString>("#ff8b00","#00ff00");
        colors["DUET"] = QPair<QString,QString>("#ae8eff","#781e19");

        colors["NEW"] = QPair<QString,QString>("#ffffff","#c64434"); // added to default set for Import and Organize

        for (const auto& color : colors)
        {
            tagCounts[color.first] = 1;
        }
        setTagColors(colors);
    }

    // NOTE: the NEW tag is now required, since it's used by Import and Organize.
    //    If the NEW tag is NOT there, then Import and Organize will silently fail to set the NEW tag
    //    So, let's make sure it is there...
    if (!colors.contains("NEW")) {
        colors["NEW"] = QPair<QString,QString>("#ffffff","#c64434");
        tagCounts["NEW"] = 1;
        setTagColors(colors);  // and remember them all
    }
    
    if (loadCache)
    {
        tagColorCache = colors;
        tagColorCacheSet = true;
    }
    
    return colors;
}


int SongSettings::getSongIDFromFilenameAlone(const QString &filename)
{
    int id = -1;

    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid FROM songs WHERE filename=:filename");
        q.bindValue(":filename", filename);
        exec("getSongIDFromFilename",q);
        while (q.next())
        {
            id = q.value(0).toInt();
        }
    }
    return id;
}

int SongSettings::getSongIDFromFilename(const QString &filename, const QString &filenameWithPathNormalized)
{
    int id = getSongIDFromFilenameAlone(filenameWithPathNormalized);
    if (-1 == id)
    {
        // The fallback below matches on the bare filename and then RE-KEYS whatever row it finds.
        //   That is right for a song that moved inside the Music Directory, but an Apple Music
        //   track must not do it: Apple Music filenames are things like "01 Track.m4a" and collide
        //   constantly, so this would find some unrelated Music Directory song and drag its row
        //   over to an "applemusic:..." key, losing that song's settings to steal the wrong ones.
        //   An Apple Music track is identified by its persistentID or not at all (issue #1747).
        if (filenameWithPathNormalized.startsWith(kAppleMusicKeyPrefix))
        {
            return -1;
        }

        id = getSongIDFromFilenameAlone(filename);
        if (-1 != id)
        {
            QSqlQuery q(m_db);
            q.prepare("UPDATE songs SET filename=:newfilename, songname=:songname WHERE rowid=:id");
            q.bindValue(":newfilename", filenameWithPathNormalized);
            q.bindValue(":songname", filename);
            q.bindValue(":id", id);
            exec("updatingSongName", q);
        }
    }
    return id;
}

int SongSettings::getSessionIDFromName(const QString &name)
{
    int id = -1;
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid FROM sessions WHERE name=:name");
        q.bindValue(":name", name);
        exec("getSessionIDFromFilename",q);
        while (q.next())
        {
            id = q.value(0).toInt();
        }
    }
    return id;
}


// ---- Apple Music keying (issue #1747) --------------------------------------------------------
//
// A Music Directory song is keyed by its path relative to the music root.  That is stable because
//   the user owns that tree and SquareDesk is told when things move inside it.
//
// An Apple Music track is not.  Music.app renames the FILE when the Title is edited, and moves it
//   when the library is reorganized, so keying on the path means a single metadata edit orphans
//   the song's pitch, tempo, loop, intro/outro, tags and play history.  Music's own persistentID
//   survives all of that.  That is measured rather than assumed: renaming a track in Music.app
//   changed its title and its path and left the persistentID byte-identical.
//
// The key is spelled "applemusic:<16 hex digits>".  It cannot collide with a Music Directory key,
//   because removeRootDirs() always leaves those starting with "/", and no schema change is
//   needed because songs.filename is already a text PRIMARY KEY.
//
// Caveat worth knowing: persistentID is per-library, so rebuilding a Music library from scratch
//   reassigns the ids and orphans these rows.  That is no better and no worse than the path keying
//   it replaces (a rebuild moves the files too), which is why migrateAppleMusicKeys() is written
//   to be re-runnable rather than a one-shot.
//   (kAppleMusicKeyPrefix is defined near the top of this file, because
//    getSongIDFromFilename() above needs it too.)

void SongSettings::setAppleMusicPersistentIDs(const QHash<QString, QString> &idByAbsolutePath)
{
    appleMusicKeyByPath.clear();
    for (auto it = idByAbsolutePath.constBegin(); it != idByAbsolutePath.constEnd(); ++it)
    {
        if (!it.value().isEmpty())
        {
            appleMusicKeyByPath.insert(it.key(), kAppleMusicKeyPrefix + it.value());
        }
    }
}

QString SongSettings::songKeyFor(const QString &filenameWithPath)
{
    auto it = appleMusicKeyByPath.constFind(filenameWithPath);
    if (it != appleMusicKeyByPath.constEnd())
    {
        return it.value();
    }
    return removeRootDirs(filenameWithPath);   // a Music Directory song, or Apple Music sync is off
}

int SongSettings::migrateAppleMusicKeys()
{
    if (!databaseOpened || appleMusicKeyByPath.isEmpty())
    {
        return 0;
    }

    // One transaction: the first run after this ships touches every Apple Music track the user
    //   has ever played, and later runs are all no-ops but still cost one statement each.
    m_db.transaction();

    // The NOT EXISTS is what makes this safe to re-run AND safe against a collision: if a row is
    //   already sitting at the persistentID key, this leaves the path-keyed row alone rather than
    //   violating the primary key.  That can only happen if a row was created under the new key
    //   before the old one was migrated, in which case the new key's row is the current one.
    QSqlQuery q(m_db);
    q.prepare("UPDATE songs SET filename = :newkey"
              " WHERE filename = :oldpath"
              "   AND NOT EXISTS (SELECT 1 FROM songs WHERE filename = :newkey2)");

    int migrated = 0;
    for (auto it = appleMusicKeyByPath.constBegin(); it != appleMusicKeyByPath.constEnd(); ++it)
    {
        q.bindValue(":newkey",  it.value());
        q.bindValue(":oldpath", it.key());
        q.bindValue(":newkey2", it.value());
        exec("migrateAppleMusicKeys", q);
        migrated += qMax(0, q.numRowsAffected());
    }

    m_db.commit();

    return migrated;
}

QString SongSettings::primaryRootDir()
{
    return root_directories[0];
}

QString SongSettings::removeRootDirs(const QString &filenameWithPath)
{
    QString filenameWithPathNormalized(filenameWithPath);
    for (const auto& root_dir : root_directories)
    {
        if (filenameWithPath.startsWith(root_dir))
        {
            filenameWithPathNormalized.remove(0, root_dir.length());
            break;
        }
    }
    return filenameWithPathNormalized;
}

void SongSettings::markSongPlayed(const QString &filename, const QString &filenameWithPath)
{
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    int song_rowid = getSongIDFromFilename(filename, filenameWithPathNormalized);

    // #1684: a song only gets a songs row when saveSettings() runs (Import & Organize, or a
    //   settings change/song switch).  A song that was just dropped into the music directory and
    //   played right away has no row yet, so the lookup above returns -1.  Inserting -1 here would
    //   record the play against a song_rowid that matches nothing, and it would be invisible in
    //   Song Play History forever.  So: create the minimal row now, and use it.
    if (-1 == song_rowid)
    {
        QSqlQuery insertQ(m_db);
        insertQ.prepare("INSERT OR IGNORE INTO songs(filename, songname) VALUES (:filename, :songname)");
        insertQ.bindValue(":filename", filenameWithPathNormalized);
        insertQ.bindValue(":songname", filename);
        exec("markSongPlayed_addSong", insertQ);

        song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);
    }

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO song_plays(song_rowid,session_rowid) VALUES (:song_rowid, :session_rowid)");
    q.bindValue(":song_rowid", song_rowid);
    q.bindValue(":session_rowid", current_session_id);
    exec("markSongPlayed", q);
}

// #1745: fold plays that happened somewhere else -- today, Apple Music's lastPlayedDate -- into
//   song_plays, so the Age and Recent columns can see them.  Those columns need no changes at all
//   for this: getSongAges() already does max(played_on) per song, keyed by the same normalized
//   path that loadMusicList() looks each row up by, and Recent is derived from Age.
//
//   Three things make this safe to run on every resync:
//     - session_rowid is NULL, because an Apple Music play belongs to no session (see the schema
//       comment above).  It is also exactly the shape #1721 wants, where a play event carries no
//       session and gets attributed to a club dynamically.  Recording these as "Practice" instead
//       would be lossy: nothing downstream could ever tell them from real Practice plays again.
//     - played_on is normalized to the same "yyyy-MM-dd HH:mm:ss" UTC spelling CURRENT_TIMESTAMP
//       writes.  The ISO 8601 form Music gives us ("...T14:03:22Z") would parse fine in
//       julianday(), but the de-dupe below compares played_on as a string, so the spellings have
//       to agree or every resync would insert the same play over again.
//     - the insert is a no-op when this song already has a play at this exact instant, which is
//       what makes resyncing idempotent.  Music gives one lastPlayedDate per track, never a
//       history, so a track contributes at most one row until it is played in Music again.
//
//   Returns the number of plays actually inserted.
int SongSettings::importExternalPlays(const QHash<QString, QString> &lastPlayedByPath,
                                      const QString &origin)
{
    if (!databaseOpened || lastPlayedByPath.isEmpty())
    {
        return 0;
    }

    // One transaction: SQLite commits every loose INSERT on its own, and the first sync of a large
    //   Apple Music library can insert thousands of rows.  Later syncs insert nearly none, but the
    //   de-dupe SELECT below still runs once per track, so it wants to be in here too.
    m_db.transaction();

    QSqlQuery insertQ(m_db);
    insertQ.prepare("INSERT INTO song_plays(song_rowid,session_rowid,played_on,origin)"
                    " SELECT :song_rowid, NULL, :played_on, :origin"
                    " WHERE NOT EXISTS (SELECT 1 FROM song_plays"
                    "                    WHERE song_rowid = :song_rowid2 AND played_on = :played_on2)");

    int inserted = 0;

    for (auto it = lastPlayedByPath.constBegin(); it != lastPlayedByPath.constEnd(); ++it)
    {
        const QDateTime lastPlayed = QDateTime::fromString(it.value(), Qt::ISODate);
        if (!lastPlayed.isValid())
        {
            continue;   // never played, or a date we can't read -- nothing to record either way
        }
        const QString playedOn = lastPlayed.toUTC().toString("yyyy-MM-dd HH:mm:ss");

        const QString filenameWithPathNormalized = songKeyFor(it.key());
        const QString songname = QFileInfo(it.key()).fileName();

        // Deliberately getSongIDFromFilenameAlone() and not getSongIDFromFilename(): the latter
        //   falls back to matching on the bare filename and then REWRITES that row's path to the
        //   one we passed in.  That is right when a song moved inside the Music Directory, but
        //   here it would repoint a Music Directory song at an Apple Music path whenever the two
        //   happen to share a base name.
        int song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);

        // Same reasoning as markSongPlayed(): a song only gets a songs row when saveSettings()
        //   runs, and an Apple Music track that has never been played in SquareDesk has none.  The
        //   join in getSongAges() would drop the play silently, so create the minimal row now.
        if (-1 == song_rowid)
        {
            QSqlQuery addQ(m_db);
            addQ.prepare("INSERT OR IGNORE INTO songs(filename, songname) VALUES (:filename, :songname)");
            addQ.bindValue(":filename", filenameWithPathNormalized);
            addQ.bindValue(":songname", songname);
            exec("importExternalPlays_addSong", addQ);

            song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);
            if (-1 == song_rowid)
            {
                continue;   // couldn't make one; don't record a play against a rowid that matches nothing
            }
        }

        insertQ.bindValue(":song_rowid",  song_rowid);
        insertQ.bindValue(":played_on",   playedOn);
        insertQ.bindValue(":origin",      origin);
        insertQ.bindValue(":song_rowid2", song_rowid);
        insertQ.bindValue(":played_on2",  playedOn);
        exec("importExternalPlays", insertQ);

        inserted += qMax(0, insertQ.numRowsAffected());
    }

    m_db.commit();

    return inserted;
}

QString SongSettings::getCallTaughtOn(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT date(taught_on, 'localtime') FROM call_taught_on WHERE dance_program= :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("getCallTaughtOn", q);
    if (q.next())
    {
        return q.value(0).toString();
    }
    return QString("");
}

void SongSettings::setCallTaught(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO call_taught_on(dance_program, call_name, session_rowid) VALUES (:dance_program, :call_name, :session_rowid)");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("setCallTaught", q);
}
// Change the date a call was taught, e.g. when it's checked off after the fact (#1766).
//   taught_on is stored in UTC and shown as date(taught_on, 'localtime'), so store local
//   noon converted to UTC, which displays back as exactly this date in any time zone.
//   Updates every matching row, since older databases can have duplicates.
void SongSettings::setCallTaughtOn(const QString &program, const QString &call_name, const QDate &date)
{
    QSqlQuery q(m_db);
    q.prepare("UPDATE call_taught_on SET taught_on = datetime(:taught_date || ' 12:00:00', 'utc') WHERE dance_program = :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":taught_date", date.toString("yyyy-MM-dd"));
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("setCallTaughtOn", q);
}
void SongSettings::deleteCallTaught(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM call_taught_on WHERE dance_program = :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("deleteCallTaught", q);
}

void SongSettings::clearTaughtCalls(const QString &program)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM call_taught_on WHERE session_rowid = :session_rowid AND dance_program = :dance_program");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    exec("clearTaughtCalls", q);
}


// played_on, "yyyy-MM-dd HH:mm:ss" in UTC, taken apart by hand: QDateTime::fromString() is slow, and
//   this runs on every play there has ever been
static QDateTime playedOnUtc(const QString &text)
{
    if (text.size() < 19) {
        return QDateTime();
    }
    QStringView v(text);
    return QDateTime(QDate(v.mid(0, 4).toInt(), v.mid(5, 2).toInt(), v.mid(8, 2).toInt()),
                     QTime(v.mid(11, 2).toInt(), v.mid(14, 2).toInt(), v.mid(17, 2).toInt()),
                     QTimeZone::UTC);
}

void SongSettings::getSongPlayHistory(SongPlayEvent &event,
                            int clubID,
                            bool omitStartDate,
                            QString startDate,
                            bool omitEndDate,
                            QString endDate)
{
    // #1684: song_plays is the driving table here, and the join to songs is a LEFT JOIN, so that a
    //   play whose song_rowid matches no song (written by older versions, which recorded -1 when the
    //   song was not yet in the songs table) still shows up, rather than silently disappearing.
    //
    // The club filter (issue #1721) counts plays exactly as Age and Recent do; see getSongAgesForClub().
    QString sql("SELECT COALESCE(songs.name,'<song not recorded>'), played_on, datetime(played_on,'localtime'), COALESCE(songs.filename,''), pitch, tempo, last_cuesheet FROM song_plays LEFT JOIN songs ON songs.rowid=song_plays.song_rowid");
    QStringList whereClause;

    const ClubPlayMatcher matcher = clubPlayMatcher(getClubInfo(), clubID, QDate::currentDate());
    if (!matcher.all)
    {
        whereClause.append("COALESCE(song_plays.origin,'squaredesk') = 'squaredesk'");
    }
    if (!omitStartDate)
    {
        whereClause.append("played_on > :start_date");
    }
    if (!omitEndDate)
    {
        whereClause.append("played_on < :end_date");
    }
    if (!whereClause.empty())
    {
        sql += " WHERE " + whereClause.join(" AND ");
    }
    // #1745: this used to have no ORDER BY at all, and came back in rowid order, which was
    //   chronological only because every play was appended as it happened.  Imported Apple Music
    //   plays are back-dated, so rowid order is no longer play order -- say what we actually mean.
    sql += " ORDER BY played_on";
    QSqlQuery q(m_db);
    q.prepare(sql);
    if (!omitStartDate)
    {
        q.bindValue(":start_date", startDate);
    }
    if (!omitEndDate)
    {
        q.bindValue(":end_date", endDate);
    }
    exec("songplayhistory", q);
    while (q.next())
    {
        if (!matcher.all && !matcher.matches(playedOnUtc(q.value(1).toString())))
        {
            continue;
        }
        event(q.value(0).toString(), // name
              q.value(1).toString(), // UTC time
              q.value(2).toString(), // local time
              q.value(3).toString(), // filename
              q.value(4).toString(), // pitch (NOTE: current pitch, not necessarily the pitch at playback time - FIX)
              q.value(5).toString(), // tempo (NOTE: current tempo, not necessarily the tempo at playback time - FIX)
              removeRootDirs(q.value(6).toString())  // last_cuesheet (NOTE: current last_cuesheet, not necessarily the last_cuesheet at playback time - FIX)
              );
    }
}

// lastPlayed (issue #1783) comes from the same max(played_on) as the age, so the Age and Date Last
//   Played columns can never disagree.  played_on is UTC for every origin -- CURRENT_TIMESTAMP for
//   SquareDesk's own plays, and importExternalPlays() normalizes Apple Music's to the same spelling
//   -- so it is an absolute instant, and is converted to whatever time zone the computer is in now.
//
// All (issue #1721) is every play, of every origin, as Show All Song Ages used to be.  Any other
//   club, and Other, go through getSongAgesForClub().
void SongSettings::getSongAges(QHash<QString,QString> &ages, QHash<QString,QDateTime> *lastPlayed)
{
    if (club_for_ages_id != kClubAll) {
        getSongAgesForClub(ages, lastPlayed);
        return;
    }

    QString sql("SELECT filename, julianday('now') - julianday(max(played_on)), max(played_on) FROM songs JOIN song_plays ON song_plays.song_rowid=songs.rowid");
    sql += " GROUP BY songs.rowid";
    QSqlQuery q(m_db);
    q.prepare(sql);

    exec("songAges", q);
    while (q.next())
    {
//        int age = q.value(1).toInt();
//        QString str(QString("%1").arg(age, 3));
        QString str = q.value(1).toString();  // leave it as a float string
        ages[q.value(0).toString()] = str;

        if (lastPlayed != nullptr)
        {
            QDateTime when = QDateTime::fromString(q.value(2).toString(), "yyyy-MM-dd HH:mm:ss");
            if (when.isValid())
            {
                when.setTimeZone(QTimeZone::UTC);
                lastPlayed->insert(q.value(0).toString(), when.toLocalTime());
            }
        }
    }
}

// Whether a play at `utc` counts toward Age, Recent and Date Last Played for the club currently
//   selected by setClubForAges() (issue #1831).
bool SongSettings::playCountsForCurrentClub(const QDateTime &utc)
{
    if (club_for_ages_id == kClubAll) {
        return true;
    }
    const ClubPlayMatcher matcher = clubPlayMatcher(getClubInfo(), club_for_ages_id, utc.toLocalTime().date());
    return matcher.matches(utc);
}

// A play counts for a club when it happened during one of the club's events, and for Other when it
//   happened during none (issue #1721), whatever session it was recorded under.  So editing a rule,
//   or adding a one-off, changes Age and Recent for past plays too.  played_on is written about a
//   second after playback starts.
//
// There's no index on played_on, so rather than join the plays against hundreds of events in SQL,
//   read every play once and look each one up in the (sorted) event windows.
//
// Only SquareDesk's own plays count, for now: imported Apple Music plays are left out.  They still
//   show under All.
void SongSettings::getSongAgesForClub(QHash<QString,QString> &ages, QHash<QString,QDateTime> *lastPlayed)
{
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const ClubPlayMatcher matcher = clubPlayMatcher(getClubInfo(), club_for_ages_id, QDate::currentDate());
    if (matcher.inside && matcher.windows.isEmpty()) {
        return;   // a club with no events: nothing can count
    }

    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    QString sql("SELECT songs.filename, song_plays.played_on FROM songs JOIN song_plays ON song_plays.song_rowid=songs.rowid"
                " WHERE COALESCE(song_plays.origin,'squaredesk') = 'squaredesk'");
    if (matcher.inside) {
        sql += " AND song_plays.played_on >= :since";   // nothing before the first event can count
    }
    q.prepare(sql);
    if (matcher.inside) {
        q.bindValue(":since", matcher.windows.first().start.toString("yyyy-MM-dd HH:mm:ss"));
    }
    exec("songAgesForClub", q);

    QHash<QString, QDateTime> latest;   // filename -> its latest play that counts (UTC)
    while (q.next())
    {
        const QDateTime when = playedOnUtc(q.value(1).toString());
        if (!when.isValid() || !matcher.matches(when)) {
            continue;
        }
        const QString filename = q.value(0).toString();
        auto it = latest.find(filename);
        if (it == latest.end()) {
            latest.insert(filename, when);
        } else if (when > it.value()) {
            it.value() = when;
        }
    }

    for (auto it = latest.cbegin(); it != latest.cend(); ++it) {
        // fractional days, as julianday('now') - julianday(played_on) gives it in getSongAges()
        ages[it.key()] = QString::number(double(it.value().secsTo(nowUtc)) / 86400.0, 'f', 10);
        if (lastPlayed != nullptr) {
            lastPlayed->insert(it.key(), it.value().toLocalTime());
        }
    }
}

// When every song was played, oldest first: SquareDesk's own plays, as Age and Recent count them
//   (Apple Music's imported plays are left out).  For Clubs > Suggest Clubs from Play History
//   (issue #1814), which works out clubs from the times alone.
QList<QDateTime> SongSettings::getPlayTimesUtc()
{
    QList<QDateTime> plays;
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    q.prepare("SELECT played_on FROM song_plays WHERE COALESCE(origin,'squaredesk') = 'squaredesk' ORDER BY played_on");
    exec("playTimesUtc", q);
    while (q.next()) {
        const QDateTime when = playedOnUtc(q.value(0).toString());
        if (when.isValid()) {
            plays.append(when);
        }
    }
    return plays;
}

QString SongSettings::getSongAge(const QString &filename, const QString &filenameWithPath, bool show_all_sessions)
{
    Q_UNUSED(filename)
    Q_UNUSED(filenameWithPath)
    Q_UNUSED(show_all_sessions)

    // return(QString("999")); // I don't think the return value is actually used anywhere nowadays, so let's avoid making 2 sqlite queries per songTable entry
    //                         // Using "999" in case this shows up somewhere.  (So far, I don't see any...)
#if 1
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    // qDebug() << "getSongAge" << filename << filenameWithPath << show_all_sessions << filenameWithPathNormalized;
    QString sql = "SELECT julianday('now') - julianday(played_on) FROM song_plays JOIN songs ON songs.rowid = song_plays.song_rowid WHERE ";
    if (!show_all_sessions)
    {
        sql += "session_rowid = :session_rowid AND ";
    }

    sql += "songs.filename = :filename ORDER BY played_on DESC LIMIT 1";

    {
        QSqlQuery q(m_db);
        q.prepare(sql);
        q.bindValue(":filename", filenameWithPathNormalized);
        q.bindValue(":session_rowid", current_session_id);
        exec("getSongAge", q);

        if (q.next())
        {
//            int age = q.value(0).toInt();
//            QString str(QString("%1").arg(age, 3));
            QString str = q.value(0).toString();  // leave it as a float string
            return str;
        }
    }

    {
        QSqlQuery q(m_db);
        q.prepare(sql);
        q.bindValue(":filename", filename);
        q.bindValue(":session_rowid", current_session_id);
        exec("getSongAge", q);

        if (q.next())
        {
//            int age = q.value(0).toInt();
//            QString str(QString("%1").arg(age, 3));
            QString str = q.value(0).toString();  // leave it as a float string
            // qDebug() << "found it 2" << str;
            return str;
        }
    }
    // qDebug() << "    nope. did not find it 3";
    return QString("");
#endif
}


SongSetting::SongSetting()
    :
#define SONGSETTING_ELEMENT(type,name) m_##name(), set_##name(false),
#include "songsetting_attributes.h"
#undef SONGSETTING_ELEMENT
    // handle the trailing comma problem.
    dummy(false)
{
    dummy = false;  // remove Mac OS X compiler warning (it doesn't realize that the initializer above DOES use dummy)
}

QDebug operator<<(QDebug dbg, const SongSetting &setting)
{
    QDebugStateSaver stateSaver(dbg);
    dbg.nospace() << "SongSetting(" <<
#define SONGSETTING_ELEMENT(type, name) "\n    " #name ": " << setting.m_##name << "," << setting.set_##name << ";" <<
#include "songsetting_attributes.h"
#undef SONGSETTING_ELEMENT
                     ")";
    return dbg;
}


void SongSettings::saveSettings(const QString &filenameWithPath,
                                const SongSetting &settings)
{
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    int id = getSongIDFromFilename(settings.getFilename(), filenameWithPathNormalized);

//    qDebug() << "saveSettings: id = " << id;

    QStringList fields;
    if (settings.isSetFilename()) { fields.append("songname" ); }
    if (settings.isSetPitch()) { fields.append("pitch" ); }
    if (settings.isSetTempo()) { fields.append("tempo" ); }
    if (settings.isSetTempoIsPercent()) { fields.append("tempoIsPercent" ); }
    if (settings.isSetIntroPos()) { fields.append("introPos" ); }
    if (settings.isSetOutroPos()) { fields.append("outroPos" ); }
    if (settings.isSetVolume()) { fields.append("volume" ); }
    if (settings.isSetSongname()) { fields.append("name" ); }
    if (settings.isSetCuesheetName()) { fields.append("last_cuesheet" ); }  // ADDED ********
    if (settings.isSetSongLength()) { fields.append("songLength" ); }
    if (settings.isSetIntroOutroIsTimeBased()) { fields.append("introOutroIsTimeBased" ); }
    if (settings.isSetTreble()) { fields.append("treble"); }
    if (settings.isSetBass()) { fields.append("bass"); }
    if (settings.isSetMidrange()) { fields.append("midrange"); }
    if (settings.isSetMix()) { fields.append("mix"); }
    if (settings.isSetLoop()) { fields.append("loop"); }
    if (settings.isSetTags()) { fields.append("tags"); }
//    if (settings.isSetReplayGain()) { fields.append("replayGain"); }

    // Adding a new per-song setting?  This is location 3 out of 6 to change.
    if (settings.isSetVSTsettings()) { fields.append("vstSettings"); }

//    qDebug() << "saveSettings: " << fields;

    QSqlQuery q(m_db);
    if (id == -1)
    {
        fields.append("filename");
        QString sql("INSERT INTO songs(");
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += s;
            }
        }
        sql += ") VALUES (";
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += ":" + s;
            }
        }
        sql += ")";
        q.prepare(sql);
    }
    else
    {
        QString sql("UPDATE songs SET ");
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += s + " = :" + s;
            }
        }
        sql += " WHERE rowid = :rowid";
        q.prepare(sql);
        q.bindValue(":rowid", id);
    }

    q.bindValue(":filename", filenameWithPathNormalized);
    q.bindValue(":songname", settings.getFilename() );
    q.bindValue(":pitch", settings.getPitch() );
    q.bindValue(":tempo", settings.getTempo() );
    q.bindValue(":tempoIsPercent", settings.getTempoIsPercent() );
    q.bindValue(":introPos", settings.getIntroPos() );
    q.bindValue(":outroPos", settings.getOutroPos() );
    q.bindValue(":volume", settings.getVolume() );

    QString revisedSongName = settings.getSongname();
    revisedSongName = revisedSongName.replace(QRegularExpression(" \\[L:.*\\]$"), ""); // for safety, remove the " [L: level]"
    // q.bindValue(":name", settings.getSongname() );
    q.bindValue(":name", revisedSongName ); // I don't think the :name is used anymore, but just being safe here.

    q.bindValue(":last_cuesheet", settings.getCuesheetName() );
    q.bindValue(":songLength", settings.getSongLength() );
    q.bindValue(":introOutroIsTimeBased", settings.getIntroOutroIsTimeBased() );
    q.bindValue(":treble", settings.getTreble());
    q.bindValue(":bass", settings.getBass());
    q.bindValue(":midrange", settings.getMidrange());
    q.bindValue(":mix", settings.getMix());
    q.bindValue(":loop", settings.getLoop());
    q.bindValue(":tags", settings.getTags());
//    q.bindValue(":replayGain", settings.getReplayGain());

    // Adding a new per-song setting?  This is location 4 out of 6 to change.
    q.bindValue(":vstSettings", settings.getVSTsettings());

    exec("saveSettings", q);
}


void setSongSettingFromSQLQuery(QSqlQuery &q, SongSetting &settings)
{
    if (!q.value(1).isNull()) { settings.setPitch(q.value(1).toInt()); };
    if (!q.value(2).isNull()) { settings.setTempo(q.value(2).toInt()); };
    if (!q.value(3).isNull()) { settings.setIntroPos(q.value(3).toFloat()); };
    if (!q.value(4).isNull()) { settings.setOutroPos(q.value(4).toFloat()); };
    if (!q.value(5).isNull()) { settings.setVolume(q.value(5).toInt()); };
    if (!q.value(6).isNull()) { settings.setCuesheetName(q.value(6).toString()); };
    if (!q.value(7).isNull()) { settings.setTempoIsPercent(q.value(7).toBool()); };
    if (!q.value(8).isNull()) { settings.setSongLength(q.value(8).toFloat()); };
    if (!q.value(9).isNull()) { settings.setIntroOutroIsTimeBased(q.value(9).toBool()); };

    if (!q.value(10).isNull()) { settings.setTreble(q.value(10).toInt()); }
    if (!q.value(11).isNull()) { settings.setBass(q.value(11).toInt()); }
    if (!q.value(12).isNull()) { settings.setMidrange(q.value(12).toInt()); }
    if (!q.value(13).isNull()) { settings.setMix(q.value(13).toInt()); }
    if (!q.value(14).isNull()) { settings.setLoop(q.value(14).toInt()); }
    if (!q.value(15).isNull()) { settings.setTags(q.value(15).toString()); }
//    if (!q.value(16).isNull()) { settings.setReplayGain(q.value(16).toFloat()); }

    // Adding a new per-song setting?  This is location 5 out of 6 to change.
    if (!q.value(16).isNull()) { settings.setVSTsettings(q.value(16).toString()); }
}

bool SongSettings::loadSettings(const QString &filenameWithPath,
                                SongSetting &settings)
{
//    QString baseSql = "SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, replayGain FROM songs WHERE ";
    // Adding a new per-song setting?  This is location 6 out of 6 to change.
    QString baseSql = "SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, VSTsettings FROM songs WHERE ";
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);

//    qDebug() << "********* DEBUG get/setSongMarkers **********";

//    QMap<float,int> markers;
//    qDebug() << "0. No Markers for: " << filenameWithPathNormalized << " are " << markers;

//    getSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "1. Markers found for: " << filenameWithPathNormalized << " are " << markers;

//    markers.insert(0.6, 1);
//    markers.insert(0.26, 1); // note out of order
//    markers.insert(0.16, 1); // note out of order
//    qDebug() << "2. Markers after insertion for: " << filenameWithPathNormalized << " are " << markers;

//    setSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "3. Markers after set for: " << filenameWithPathNormalized << " are " << markers;

//    getSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "4. Updated Markers after get for: " << filenameWithPathNormalized << " are " << markers;

//    addMarker(0.4, markers);
//    addMarker(0.2, markers);
//    addMarker(0.3, markers);
//    qDebug() << "5. Markers after addMarkers: " << markers;

//    deleteNearbyMarker(0.4, markers);
//    qDebug() << "6. Markers after deleteNearbyMarker: " << markers;

//    deleteNearbyMarker(0.2005, markers);
//    qDebug() << "7. Markers after deleteNearbyMarker: " << markers;

//    qDebug() << "********* END DEBUG get/setSongMarkers **********";

    bool foundResults = false;
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + "filename=:filename");
        q.bindValue(":filename", filenameWithPathNormalized);
        exec("loadSettings", q);

        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (!foundResults && settings.isSetFilename())
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + " filename=:filename");
        q.bindValue(":filename", settings.getFilename());
        exec("loadSettings", q);

        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (!foundResults && settings.isSetSongname())
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + " name=:name");

        QString revisedSongName = settings.getSongname();
        revisedSongName = revisedSongName.replace(QRegularExpression(" \\[L:.*\\]$"), ""); // for safety, remove the " [L: level]"
        // q.bindValue(":name", settings.getSongname());
        q.bindValue(":name", revisedSongName);  // I don't think the :name is used anymore, but just being safe here.

        exec("loadSettings", q);
        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (foundResults && settings.isSetTags() && !settings.getTags().isNull())
    {
        addTags(settings.getTags());
    }
    return foundResults;
}

// Batch version of loadSettings(): loads the settings rows for ALL songs in one
// query, keyed by the songs.filename column (normally the path relative to the
// music root dir -- see removeRootDirs()). Used at startup by loadMusicList(),
// where one big SELECT is much faster than one SELECT per song (Issue #1669).
// Unlike loadSettings(), this does NOT call addTags() -- the caller already does.
void SongSettings::loadSettingsForAllSongs(QHash<QString, SongSetting> &settingsByFilename)
{
    // Adding a new per-song setting?  Update this SELECT along with the one in loadSettings()
    // (the column order here must stay in sync, for setSongSettingFromSQLQuery()).
    QSqlQuery q(m_db);
    q.prepare("SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, VSTsettings FROM songs");
    exec("loadSettingsForAllSongs", q);
    while (q.next())
    {
        SongSetting settings;
        setSongSettingFromSQLQuery(q, settings);
        settingsByFilename.insert(q.value(0).toString(), settings);
    }
}

// Every song duration we have already worked out (issue #1753), in one query.
//   The caller checks each row's mtimeMS/fileSize against the file on disk before trusting it.
void SongSettings::loadSongDurations(QHash<QString, SongDuration> &durationsByFilename)
{
    if (!databaseOpened) {
        return;
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT relative_path, durationMS, mtimeMS, fileSize FROM song_durations");
    exec("loadSongDurations", q);
    while (q.next())
    {
        SongDuration duration;
        duration.durationMS = q.value(1).toLongLong();
        duration.mtimeMS    = q.value(2).toLongLong();
        duration.fileSize   = q.value(3).toLongLong();
        durationsByFilename.insert(q.value(0).toString(), duration);
    }
}

// Write back the durations we just measured.  One transaction, because SQLite commits every
//   loose INSERT on its own, and the first run of a big Music Directory writes ~1800 rows.
void SongSettings::saveSongDurations(const QHash<QString, SongDuration> &durationsByFilename)
{
    if (!databaseOpened || durationsByFilename.isEmpty()) {
        return;
    }

    m_db.transaction();

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO song_durations(relative_path, durationMS, mtimeMS, fileSize)"
              " VALUES (:relative_path,:durationMS,:mtimeMS,:fileSize)"
              " ON CONFLICT(relative_path) DO UPDATE SET"
              " durationMS=:durationMS2, mtimeMS=:mtimeMS2, fileSize=:fileSize2");

    for (auto it = durationsByFilename.constBegin(); it != durationsByFilename.constEnd(); ++it)
    {
        q.bindValue(":relative_path", it.key());
        q.bindValue(":durationMS",  it.value().durationMS);
        q.bindValue(":mtimeMS",     it.value().mtimeMS);
        q.bindValue(":fileSize",    it.value().fileSize);
        q.bindValue(":durationMS2", it.value().durationMS);
        q.bindValue(":mtimeMS2",    it.value().mtimeMS);
        q.bindValue(":fileSize2",   it.value().fileSize);
        exec("saveSongDurations", q);
    }

    m_db.commit();
}

void SongSettings::closeDatabase()
{
    if (databaseOpened)
    {
        QString connection;
        connection = m_db.connectionName();
        m_db.close();
        m_db = QSqlDatabase();
        m_db.removeDatabase(connection);
    }
}


QList<SessionInfo> SongSettings::getSessionInfo()
{
    QList<SessionInfo> sessions;
    
    QString sql = "SELECT name, order_number, rowid, day_of_week, start_minutes FROM sessions WHERE NOT deleted ORDER BY order_number, rowid";
    QSqlQuery q(m_db);
    q.prepare(sql);
    exec("getSessionInfo", q);
    
    while (q.next())
    {
        SessionInfo session;
        session.name = q.value(0).toString();
        session.order_number = q.value(1).toInt();
        session.id = q.value(2).toInt();
        session.day_of_week = q.value(3).toInt();
        if (session.day_of_week < 0)
            session.day_of_week = session.id - 1;
        session.start_minutes = q.value(4).toInt();
        sessions.append(session);
    }
    return sessions;
}

void SongSettings::setSessionInfo(const QList<SessionInfo> &sessions)
{
    QList<SessionInfo> currentSessions(getSessionInfo());
    QHash<int, SessionInfo> sessionsById;
    QHash<QString, SessionInfo> sessionsByName;

    for (auto session : currentSessions)
    {
        sessionsById[session.id] = session;
        sessionsByName[session.name] = session;
    }
    
    {
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("SessionInfo BEGIN", q);
    }

    {
        QSqlQuery q(m_db);
        exec("SessionInfo DELETE", q, "UPDATE sessions SET deleted = 1,name = 'GarbageValueForUniquifier' || rowid");
    }

    {
        QSqlQuery q_insert(m_db);
        QSqlQuery q_update(m_db);
        q_insert.prepare("INSERT INTO sessions(deleted,name,order_number,day_of_week,start_minutes) "
                         " VALUES (0, :name, :order_number, :day_of_week, :start_minutes)");
        q_update.prepare("UPDATE sessions SET deleted=0,name=:name,order_number=:order_number, "
                         " day_of_week=:day_of_week,start_minutes=:start_minutes"
                         " WHERE rowid=:id");
        for (const auto& session : sessions)
        {
            QSqlQuery *pq;
            if (session.id > 0)
            {
                pq = &q_update; 
                pq->bindValue(":id", session.id);
            }
            else
            {
                pq = &q_insert;
            }
            pq->bindValue(":name", session.name);
            pq->bindValue(":order_number", session.order_number);
            pq->bindValue(":day_of_week", session.day_of_week);
            pq->bindValue(":start_minutes", session.start_minutes);
            exec("SessionInfo UPDATE/INSERT", *pq);
        }
    }


    {
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("SessionInfo COMMIT", q);
    }
}

// CLUBS (issue #1721) ---------------

// The very first time (the clubs table has never had a row in it), the clubs are made from the
//   sessions (see clubsSeededFromSessions()).
// After that, Clubs and Sessions are independent: a user who deletes every club is not re-seeded.
void SongSettings::seedClubsFromSessionsIfNeeded()
{
    {
        QSqlQuery q(m_db);
        exec("seedClubs COUNT", q, "SELECT COUNT(*) FROM clubs");
        if (!q.next() || q.value(0).toInt() > 0) {
            return;
        }
    }

    QList<ClubInfo> clubs = clubsSeededFromSessions(getSessionInfo(), seed_club_schedules);
    setClubInfo(clubs);
}

// The club that was seeded from the Practice session (the first one, with no day), as long as it
//   still has no rules, has no events and so could only ever show an empty Age column.  Other does
//   its job now (issue #1721), so it goes.  Clubs seeded from now on leave Practice out anyway.
void SongSettings::retireEmptyPracticeClub()
{
    QSqlQuery q(m_db);
    q.prepare("UPDATE clubs SET deleted = 1 WHERE NOT deleted"
              " AND session_rowid IN (SELECT rowid FROM sessions WHERE NOT deleted AND order_number = 0 AND day_of_week = 0)"
              " AND NOT EXISTS (SELECT 1 FROM club_rules WHERE club_rules.club_rowid = clubs.rowid)");
    exec("retireEmptyPracticeClub", q);
}

QList<ClubInfo> SongSettings::getClubInfo()
{
    seedClubsFromSessionsIfNeeded();

    QList<ClubInfo> clubs;
    QHash<int, int> indexById;
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid, name, color, order_number, session_rowid FROM clubs WHERE NOT deleted ORDER BY order_number, rowid");
        exec("getClubInfo", q);
        while (q.next()) {
            ClubInfo club;
            club.id = q.value(0).toInt();
            club.name = q.value(1).toString();
            club.color = q.value(2).toString();
            club.order_number = q.value(3).toInt();
            club.session_rowid = q.value(4).isNull() ? -1 : q.value(4).toInt();
            indexById[club.id] = clubs.size();
            clubs.append(club);
        }
    }
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT club_rowid, kind, weekday, nth, start_minutes, end_minutes, since_date, until_date, label "
                  " FROM club_rules ORDER BY club_rowid, order_number, rowid");
        exec("getClubInfo rules", q);
        while (q.next()) {
            auto it = indexById.constFind(q.value(0).toInt());
            if (it == indexById.constEnd()) {
                continue;   // a rule of a deleted club
            }
            ClubRule rule;
            rule.kind = q.value(1).toInt();
            rule.weekday = q.value(2).toInt();
            rule.nth = q.value(3).toInt();
            rule.start_minutes = q.value(4).toInt();
            rule.end_minutes = q.value(5).toInt();
            rule.since = QDate::fromString(q.value(6).toString(), Qt::ISODate);
            rule.until = q.value(7).isNull() ? QDate() : QDate::fromString(q.value(7).toString(), Qt::ISODate);
            rule.label = q.value(8).toString();
            clubs[it.value()].rules.append(rule);
        }
    }
    return clubs;
}

// Same shape as setSessionInfo(): every club is marked deleted, then the ones still in the list
//   are brought back (by rowid) or inserted.  Clubs keep their rowids because later work will
//   point at them.  Rules have nothing pointing at them, so they are simply rewritten.
void SongSettings::setClubInfo(const QList<ClubInfo> &clubs)
{
    {
        QSqlQuery q(m_db);
        exec("ClubInfo BEGIN", q, "BEGIN");
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo DELETE", q, "UPDATE clubs SET deleted = 1");
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo DELETE rules", q, "DELETE FROM club_rules");
    }
    {
        QSqlQuery q_insert(m_db);
        QSqlQuery q_update(m_db);
        QSqlQuery q_rule(m_db);
        q_insert.prepare("INSERT INTO clubs(deleted, name, color, order_number, session_rowid) "
                         " VALUES (0, :name, :color, :order_number, :session_rowid)");
        q_update.prepare("UPDATE clubs SET deleted=0, name=:name, color=:color, order_number=:order_number, "
                         " session_rowid=:session_rowid WHERE rowid=:id");
        q_rule.prepare("INSERT INTO club_rules(club_rowid, order_number, kind, weekday, nth, start_minutes, end_minutes, since_date, until_date, label) "
                       " VALUES (:club_rowid, :order_number, :kind, :weekday, :nth, :start_minutes, :end_minutes, :since_date, :until_date, :label)");

        for (int i = 0; i < clubs.size(); ++i) {
            const ClubInfo &club = clubs[i];
            QSqlQuery *pq = (club.id > 0) ? &q_update : &q_insert;
            if (club.id > 0) {
                pq->bindValue(":id", club.id);
            }
            pq->bindValue(":name", club.name);
            pq->bindValue(":color", club.color);
            pq->bindValue(":order_number", i);
            pq->bindValue(":session_rowid", club.session_rowid > 0 ? QVariant(club.session_rowid) : QVariant(QMetaType(QMetaType::Int)));
            exec("ClubInfo UPDATE/INSERT", *pq);

            int clubId = (club.id > 0) ? club.id : pq->lastInsertId().toInt();
            for (int r = 0; r < club.rules.size(); ++r) {
                const ClubRule &rule = club.rules[r];
                q_rule.bindValue(":club_rowid", clubId);
                q_rule.bindValue(":order_number", r);
                q_rule.bindValue(":kind", rule.kind);
                q_rule.bindValue(":weekday", rule.weekday);
                q_rule.bindValue(":nth", rule.nth);
                q_rule.bindValue(":start_minutes", rule.start_minutes);
                q_rule.bindValue(":end_minutes", rule.end_minutes);
                q_rule.bindValue(":since_date", rule.since.toString(Qt::ISODate));
                q_rule.bindValue(":until_date", rule.until.isValid() ? QVariant(rule.until.toString(Qt::ISODate)) : QVariant(QMetaType(QMetaType::QString)));
                q_rule.bindValue(":label", rule.label);
                exec("ClubInfo rule INSERT", q_rule);
            }
        }
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo COMMIT", q, "COMMIT");
    }
}

// MARKERS ---------------
// TODO: typedef the QMap to "markerSet"
void SongSettings::getSongMarkers(const QString &filename, QMap<float,int> &markers)
{
    markers.clear(); // clear out whatever was in the QMap before
    int song_rowid = getSongIDFromFilenameAlone(filename);

    QSqlQuery q(m_db);
    q.prepare("SELECT markerPos FROM markers WHERE song_rowid=:song_rowid");
    q.bindValue(":song_rowid", song_rowid);
    exec("getSongMarkers", q);

    while (q.next())
    {
        float markerPos = q.value(0).toFloat();
//        qDebug() << "MARKER for: " << filename << " = " << markerPos;

        if (markerPos >= 0.0 && markerPos <= 1.0) {  // a little bit of error checking, to prevent weird corruption
            // only allow getting of valid markerPositions
            markers[markerPos] = 0; // keys are automatically kept sorted, but values (0) are ignored
        }
    }
}

void SongSettings::setSongMarkers(const QString &filename, const QMap<float,int> &markers)
{
    int song_rowid = getSongIDFromFilenameAlone(filename);

    {
        // start transaction -------
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("setSongMarkers BEGIN", q);
    }

    {
        // delete old markers for this song -------
        QSqlQuery q(m_db);
        q.prepare("DELETE FROM markers WHERE song_rowid=:song_rowid");
        q.bindValue(":song_rowid", song_rowid);
        exec("setSongMarkers DELETE", q);
    }

    {
        // insert new markers for this song --------
        QSqlQuery q(m_db);
        q.prepare("INSERT INTO markers(song_rowid, markerPos) VALUES (:song_rowid,:markerPos)");
        for (QMap<float, int>::const_iterator markerPosition = markers.cbegin(); markerPosition != markers.cend(); ++markerPosition)
        {
            if (markerPosition.key() >= 0.0 && markerPosition.key() <= 1.0) {  // a little bit of error checking, to prevent weird corruption
                // only allow storing of valid markerPositions into DB
                q.bindValue(":song_rowid", song_rowid);             // key is song's rowid
                q.bindValue(":markerPos", markerPosition.key());    // key in QMap is the markerPosition, QMap value is ignored
                exec("setSongMarkers INSERT", q);
            }
        }
    }

    {
        // end transaction --------
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("setSongMarkers COMMIT", q);
    }
}

// add a marker position to a set of markers
void SongSettings::addMarker(const float markerPos, QMap<float,int> &markers)
{
    markers[markerPos] = 1;  // value is ignored
}

const float markerTolerance = 0.001;  // remember: this is a percentage of the song
                                      // typical song = 5 min = 300 sec, so 0.001 * 300 = 0.3sec either side

// what is the exact marker position of the nearest marker to markerPos (within tolerance)
float SongSettings::getNearbyMarker(const float markerPos, QMap<float,int> &markers)
{
    for (QMap<float, int>::iterator markerPosition = markers.begin(); markerPosition != markers.end(); ++markerPosition)
    {
        if (abs(markerPos - markerPosition.key()) <= markerTolerance ) {
            return(markerPosition.key());
        }
    }
    return(-1.0);  // no nearby marker found
}

// delete a marker that is "close enough to" (within tolerance of) a marker in the set
//   This is so we can delete markers via the GUI, later on...
//   It also takes care of the tolerance problem with matching floats exactly.
//   Passing in exact values is fine, too -- it will do the Right Thing.
void SongSettings::deleteNearbyMarker(const float markerPos, QMap<float,int> &markers)
{
    // Idiom: https://stackoverflow.com/questions/11689465/how-to-remove-values-from-a-qmap
    for (QMap<float, int>::iterator markerPosition = markers.begin(); markerPosition != markers.end(); /* no increment here */)
    {
        if (abs(markerPos - markerPosition.key()) <= markerTolerance ) {
            // it's close enough, so get rid of this one.
            markerPosition = markers.erase(markerPosition); // erase this one, and point at next one
        } else {
            // this is not the droid you're looking for...
            ++markerPosition; // normal increment
        }
    }
}

// CUESHEETS ---------------
// Per-cuesheet display settings (#1682).  filenameWithPath is the ABSOLUTE pathname of the
//   cuesheet; it is normalized to a musicRoot-relative pathname here, so that callers don't
//   have to think about it (and so that these settings survive a move of the musicRoot).

// returns the persisted font size offset (in points, on top of the global zoom level) for a
//   cuesheet, or 0 if this cuesheet has never been customized
int SongSettings::getCuesheetFontOffset(const QString &filenameWithPath)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return 0;  // no cuesheet is loaded (or no DB yet), so no offset
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT fontSizeOffset FROM cuesheets WHERE relative_path=:relative_path");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    exec("getCuesheetFontOffset", q);

    if (q.next())
    {
        return q.value(0).toInt();
    }
    return 0;  // no row for this cuesheet yet
}

void SongSettings::setCuesheetFontOffset(const QString &filenameWithPath, int offset)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return;  // no cuesheet is loaded (or no DB yet), so there's nothing to remember it against
    }

    QSqlQuery q(m_db);
    if (offset == 0)
    {
        // back to the default.  NOTE: we can't just delete the row here, because it may still be
        //   carrying this cuesheet's auto-scroll override (#1724); only drop it if EVERYTHING is
        //   back to default.
        q.prepare("UPDATE cuesheets SET fontSizeOffset=0 WHERE relative_path=:relative_path");
        q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
        exec("setCuesheetFontOffset ZERO", q);
        deleteCuesheetRowIfAllDefault(removeRootDirs(filenameWithPath));
        return;
    }

    // NOTE: a real UPSERT here (rather than INSERT OR REPLACE), so that any per-cuesheet columns
    //   added to this table later aren't silently wiped when only the font size is being written.
    q.prepare("INSERT INTO cuesheets(relative_path, fontSizeOffset) VALUES (:relative_path,:fontSizeOffset)"
              " ON CONFLICT(relative_path) DO UPDATE SET fontSizeOffset=:fontSizeOffset2");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    q.bindValue(":fontSizeOffset", offset);
    q.bindValue(":fontSizeOffset2", offset);
    exec("setCuesheetFontOffset UPSERT", q);
}

// returns this cuesheet's auto-scroll override: -1 = follow the global default from Preferences
//   (the common case -- most cuesheets are never overridden), 0 = never, 1 = always
int SongSettings::getCuesheetAutoScroll(const QString &filenameWithPath)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return -1;  // no cuesheet is loaded (or no DB yet), so follow the default
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT autoScroll FROM cuesheets WHERE relative_path=:relative_path");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    exec("getCuesheetAutoScroll", q);

    if (q.next() && !q.value(0).isNull())
    {
        return q.value(0).toInt();
    }
    return -1;  // no row for this cuesheet yet, or the column is NULL: follow the default
}

void SongSettings::setCuesheetAutoScroll(const QString &filenameWithPath, int state)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return;  // no cuesheet is loaded (or no DB yet), so there's nothing to remember it against
    }

    QSqlQuery q(m_db);
    if (state < 0)
    {
        // back to following the default.  As above, the row might still be carrying a font size
        //   offset, so NULL the column out and only then consider dropping the row.
        q.prepare("UPDATE cuesheets SET autoScroll=NULL WHERE relative_path=:relative_path");
        q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
        exec("setCuesheetAutoScroll NULL", q);
        deleteCuesheetRowIfAllDefault(removeRootDirs(filenameWithPath));
        return;
    }

    // NOTE: a real UPSERT here (rather than INSERT OR REPLACE), so that this cuesheet's font size
    //   offset isn't silently wiped when only the auto-scroll state is being written.
    q.prepare("INSERT INTO cuesheets(relative_path, autoScroll) VALUES (:relative_path,:autoScroll)"
              " ON CONFLICT(relative_path) DO UPDATE SET autoScroll=:autoScroll2");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    q.bindValue(":autoScroll", state);
    q.bindValue(":autoScroll2", state);
    exec("setCuesheetAutoScroll UPSERT", q);
}

// A cuesheets row is pure user customization, so it should not linger once the user has put
//   everything back the way it was.  Every per-cuesheet setting has to be checked together --
//   deleting on just the one being written would silently discard the others (#1682, #1724).
void SongSettings::deleteCuesheetRowIfAllDefault(const QString &relativePath)
{
    if (relativePath.isEmpty() || !databaseOpened) {
        return;
    }

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM cuesheets WHERE relative_path=:relative_path"
              " AND IFNULL(fontSizeOffset,0)=0 AND autoScroll IS NULL");
    q.bindValue(":relative_path", relativePath);
    exec("deleteCuesheetRowIfAllDefault", q);
}

