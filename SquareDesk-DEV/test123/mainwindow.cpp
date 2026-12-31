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
#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QActionGroup>
#include <QColorDialog>
#include <QCoreApplication>
#include <QEventLoop>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHostInfo>
#include <QMap>
#include <QMapIterator>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProgressDialog>
#include <QRandomGenerator>
#include <QScreen>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QThread>
#include <QTreeWidgetItemIterator>  // updateTreeWidget() walks the tree to save/restore its state (issue #1774)
#include <QStandardItemModel>
#include <utility>
#include <QStandardItem>
#include <QWidget>
#include <QInputDialog>

#include <QPrinter>
#include <QPrintDialog>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "cuesheetmatchingdebugdialog.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include "perftimer.h"
#include "tablenumberitem.h"
#include "tablelabelitem.h"
#include "importdialog.h"
//#include "embeddedserver.h"
#include "exportdialog.h"
#include "songhistoryexportdialog.h"
#include "calllistcheckbox.h"
#include "sessioninfo.h"
#include "clubinfo.h"
#include "clubsuggester.h"
#include "suggestclubsdialog.h"
#include "clubsai.h"
// #include "songtitlelabel.h"
#include "tablewidgettimingitem.h"
#include "danceprograms.h"
#include "startupwizard.h"
#include "makeflashdrivewizard.h"
// #include "downloadmanager.h"
#include "songlistmodel.h"
#include "mytablewidget.h"

#include "svgWaveformSlider.h"
// #include "auditionbutton.h"
#include "songtempo.h"

#if defined(USE_QWEBENGINE)
#include "src/communicator.h"
#endif


// extern bool comparePlaylistExportRecord(const PlaylistExportRecord &a, const PlaylistExportRecord &b);

// experimental removal of silence at the beginning of the song
// disabled right now, because it's not reliable enough.
//#define REMOVESILENCE 1

// REMINDER TO FUTURE SELF: (I forget how to do this every single time) -- to set a layout to fill a single tab:
//    In designer, you should first in form preview select requested tab,
//    than in tree-view click to PARENT QTabWidget and set the layout as for all tabs.
//    Really this layout appears as new properties for selected tab only. Every tab has own layout.
//    And, the tab must have at least one widget on it already.
// https://stackoverflow.com/questions/3492739/auto-expanding-layout-with-qt-designer

// #include <iostream>
// #include <sstream>
// #include <iomanip>
using namespace std;

#include <taglib/toolkit/tlist.h>
#include <taglib/fileref.h>
#include <taglib/toolkit/tfile.h>
#include <taglib/tag.h>
#include <taglib/toolkit/tpropertymap.h>

#include <taglib/mpeg/mpegfile.h>
#include <taglib/mpeg/id3v2/id3v2tag.h>
#include <taglib/mpeg/id3v2/id3v2frame.h>
#include <taglib/mpeg/id3v2/id3v2header.h>

#include <taglib/mpeg/id3v2/frames/unsynchronizedlyricsframe.h>
#include <taglib/mpeg/id3v2/frames/commentsframe.h>
#include <taglib/mpeg/id3v2/frames/textidentificationframe.h>
// #include <string>

#include "typetracker.h"

using namespace TagLib;

// GLOBALS:

// M1 Silicon Mac only:
extern flexible_audio *cBass;  // make this accessible to PreferencesDialog
flexible_audio *cBass;

// TAGS
QString title_tags_prefix("&nbsp;<span style=\"background-color:%1; color: %2;\"> ");
QString title_tags_suffix(" </span>");
static QRegularExpression title_tags_remover("(\\&nbsp\\;)*\\<\\/?span( .*?)?>");

// TITLE COLORS
static QRegularExpression spanPrefixRemover("<span style=\"color:.*\">(.*)</span>", QRegularExpression::InvertedGreedinessOption);
const char *kCharStarStringTracks = "Tracks";
// The other two top-level treeWidget items.  Each is matched against in several places in this
//   file -- building the tree, the selection handler, the context menu -- so they are spelled
//   out once here (issue #1751).
const char *kCharStarStringPlaylists = "Playlists";
const char *kCharStarStringAppleMusic = "Apple Music";

#include <QProxyStyle>

class MySliderClickToMoveStyle : public QProxyStyle
{
public:
//    using QProxyStyle::QProxyStyle;

    int styleHint(QStyle::StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr, QStyleHintReturn* returnData = nullptr) const
    {
        if (hint == QStyle::SH_Slider_AbsoluteSetButtons) {
            return (Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};


void MainWindow::SetKeyMappings(const QHash<QString, KeyAction *> &hotkeyMappings, QHash<QString, QVector<QShortcut* > > hotkeyShortcuts)
{
    QStringList hotkeys(hotkeyMappings.keys());
    QVector<KeyAction *> availableActions = KeyAction::availableActions();
    QHash<QString, int> keysSetPerAction;
    for (auto action : availableActions)
    {
        keysSetPerAction[action->name()] = -1;
        for (int keypress = 0; keypress < MAX_KEYPRESSES_PER_ACTION; ++keypress)
        {
            hotkeyShortcuts[action->name()][keypress]->setEnabled(false);
            hotkeyShortcuts[action->name()][keypress]->setKey(0);
        }
    }

    std::sort(hotkeys.begin(), hotkeys.end(), LongStringsFirstThenAlpha);

    for (const QString &hotkey : hotkeys)
    {
        auto mapping = hotkeyMappings.find(hotkey);
        QKeySequence keySequence(mapping.key());
        QString actionName(mapping.value()->name());
        int index = keysSetPerAction[actionName];

        if (index < 0 && keybindingActionToMenuAction.contains(mapping.value()->name()))
        {
            keybindingActionToMenuAction[actionName]->setShortcut(keySequence);
            keysSetPerAction[actionName] = 0;
            continue;
        }

        if (index < 0) index = 0;
        
        if (index < hotkeyShortcuts[actionName].length())
        {
            hotkeyShortcuts[actionName][index]->setKey(keySequence);
            hotkeyShortcuts[actionName][index]->setEnabled(true);
        }
        ++index;
        keysSetPerAction[actionName] = index;
        }
    }
    
// Returns all key sequences currently bound to a hotkey action (menu shortcut plus
//   Hotkeys-tab shortcuts), rendered as native text (e.g. "u", "⌘U"), shortest first.
QStringList MainWindow::hotkeySequencesForAction(const QString &actionName)
{
    QStringList keys;

    if (keybindingActionToMenuAction.contains(actionName)) {
        QAction *menuAction = keybindingActionToMenuAction[actionName];
        if (menuAction && !menuAction->shortcut().isEmpty()) {
            keys.append(menuAction->shortcut().toString(QKeySequence::NativeText));
        }
    }

    if (hotkeyShortcuts.contains(actionName)) {
        const QVector<QShortcut *> &shortcuts = hotkeyShortcuts[actionName];
        for (QShortcut *shortcut : shortcuts) {
            if (shortcut->isEnabled() && !shortcut->key().isEmpty()) {
                keys.append(shortcut->key().toString(QKeySequence::NativeText));
            }
        }
    }

    keys.removeDuplicates();
    std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
        return (a.length() != b.length()) ? (a.length() < b.length()) : (a < b);
    });
    return keys;
}

// Rebuilds the tooltips that mention keyboard shortcuts, using the actual current
//   key bindings (issue #1644).  Called at startup and whenever the user changes
//   hotkeys in the Preferences dialog.
void MainWindow::updateHotkeyTooltips()
{
    // START LOOP: plain keys set Start; Shift-variant keys (e.g. "{") set Start AND End
    QStringList startKeys = hotkeySequencesForAction(keyActionName_StartLoop);
    QStringList plainStartKeys, shiftStartKeys;
    for (const QString &k : startKeys) {
        if (k.contains("Shift+") || k.contains(QChar(0x21e7)) || k == "{") {
            shiftStartKeys.append(k);
        } else {
            plainStartKeys.append(k);
        }
    }
    QString startTip("Sets start point of a loop (Patter) or Intro point (Singing Call)");
    QStringList startParts;
    if (!plainStartKeys.isEmpty()) {
        startParts.append("set Start " + plainStartKeys.join(","));
    }
    if (!shiftStartKeys.isEmpty()) {
        startParts.append("set Start and End: " + shiftStartKeys.join(","));
    }
    if (!startParts.isEmpty()) {
        startTip += "\n\nShortcuts: " + startParts.join(", ");
    }
    ui->startLoopButton->setToolTip(startTip);

    // END LOOP
    QStringList endKeys = hotkeySequencesForAction(keyActionName_EndLoop);
    QString endTip("Sets end point of a loop (Patter) or Outro point (Singing Call)");
    if (!endKeys.isEmpty()) {
        endTip += "\n\nShortcuts: set End " + endKeys.join(",");
    }
    ui->endLoopButton->setToolTip(endTip);

    // VOLUME
    QStringList volumeUpKeys   = hotkeySequencesForAction(keyActionName_VolumePlus);
    QStringList volumeDownKeys = hotkeySequencesForAction(keyActionName_VolumeMinus);
    QString volumeTip("Volume (in %)\nControls the loudness of this song.");
    QStringList volumeParts;
    if (!volumeUpKeys.isEmpty()) {
        volumeParts.append("volume up " + volumeUpKeys.join(","));
    }
    if (!volumeDownKeys.isEmpty()) {
        volumeParts.append("volume down " + volumeDownKeys.join(","));
    }
    if (!volumeParts.isEmpty()) {
        volumeTip += "\n\nShortcuts: " + volumeParts.join(", ");
    }
    ui->volumeSlider->setToolTip(volumeTip);

    // TEMPO
    QStringList tempoUpKeys   = hotkeySequencesForAction(keyActionName_TempoPlus);
    QStringList tempoDownKeys = hotkeySequencesForAction(keyActionName_TempoMinus);
    QString tempoTip("Tempo (in BPM)\nControls the tempo of this song (independent from Pitch).");
    QStringList tempoParts;
    if (!tempoUpKeys.isEmpty()) {
        tempoParts.append("faster " + tempoUpKeys.join(","));
    }
    if (!tempoDownKeys.isEmpty()) {
        tempoParts.append("slower " + tempoDownKeys.join(","));
    }
    if (!tempoParts.isEmpty()) {
        tempoTip += "\n\nShortcuts: " + tempoParts.join(", ");
    }
    ui->tempoSlider->setToolTip(tempoTip);

    // PITCH
    QStringList pitchUpKeys   = hotkeySequencesForAction(keyActionName_PitchPlus);
    QStringList pitchDownKeys = hotkeySequencesForAction(keyActionName_PitchMinus);
    QString pitchTip("Pitch (in semitones)\nControls the pitch of this song (relative to song's original pitch).");
    QStringList pitchParts;
    if (!pitchUpKeys.isEmpty()) {
        pitchParts.append("pitch up " + pitchUpKeys.join(","));
    }
    if (!pitchDownKeys.isEmpty()) {
        pitchParts.append("pitch down " + pitchDownKeys.join(","));
    }
    if (!pitchParts.isEmpty()) {
        pitchTip += "\n\nShortcuts: " + pitchParts.join(", ");
    }
    ui->pitchSlider->setToolTip(pitchTip);
}

void MainWindow::LyricsCopyAvailable(bool yes) {
    lyricsCopyIsAvailable = yes;
}

void InitializeSeekBar(MySlider *seekBar);  // forward decl

void MainWindow::haveDuration2(const QString &decodedFilename) {
//    qDebug() << "MainWindow::haveDuration -- StreamCreate duration and songBPM now available! *****";

    // A decode is asynchronous, and nothing stops a second song being loaded before the first
    //   one's decode lands.  Everything below applies this decode's BPM and duration to whatever
    //   song is current RIGHT NOW, so a late completion from the previous song would set up this
    //   song's tempo slider -- mode, range, centre and default -- from the wrong audio, and
    //   secondHalfOfLoad() would then finish the load as though that were correct.
    //
    // The BPM is also what decides whether the tempo slider is in BPM or percent for this song,
    //   and the saved tempo is stored with a flag saying which.  Get the pairing wrong once and
    //   the stored setting is wrong from then on (issue #1757).
    //
    // An empty name means the decoder didn't say, in which case trust it rather than drop the
    //   load on the floor.
    if (!decodedFilename.isEmpty() && decodedFilename != currentMP3filenameWithPath) {
        // qDebug() << "haveDuration2: ignoring stale decode for" << decodedFilename
        //          << "because the current song is" << currentMP3filenameWithPath;
        return;
    }

    // NOTE: This function is called once at load time, and adds less than 1ms
    currentSongMP3SampleRate = getMP3SampleRate(currentMP3filenameWithPath);

    cBass->StreamGetLength();  // tell everybody else what the length of the stream is...
    InitializeSeekBar(ui->seekBarCuesheet);  // and now we can set the max of the seekbars, so they show up

    ui->seekBar->setMinimum(0);
    ui->seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // tricky! see InitializeSeekBar

    cBass->getWaveform(waveform, WAVEFORMSAMPLES);
//    qDebug() << "updateBgPixmap called from haveDuration2";
//    ui->seekBar->updateBgPixmap(waveform, WAVEFORMSAMPLES);  // don't need this, because we call it in secondHalfOfLoad, too

//    qDebug() << "haveDuration2 BPM = " << cBass->Stream_BPM;

    handleDurationBPM();  // finish up the UI stuff, when we know duration and BPM

    secondHalfOfLoad(currentSongTitle);  // now that we have duration and BPM, can finish up asynchronous load.

//    qDebug() << "haveDuration2 snapToClosest starting";
    // #1604: this throwaway call initiates beat detection.  It used to happen ONLY if snapping was ON,
    //   but now we always do it, so that the loop alignment indicators (bracket colors) always work.
    double maybeError = cBass->snapToClosest(0.1, GRANULARITY_BEAT);
    // This is 0.1, so that if Vamp is not present, it will return -0.1 (error indication)
    //   it will take about 1/2 second to initiate the VAMP process, but the UX should already be updated at this point
    //   another 1.6 sec later, the beatMap and measureMap will be filled in.  User should see minimal delay.
//    qDebug() << "haveDuration2 snapToClosest returned" << maybeError;
    if (maybeError < 0.0) {
//        qDebug() << "haveDuration2: snap failed, turning off snapping!";
        ui->actionDisabled->setChecked(true); // turn off snapping
    }
}

void MainWindow::newFromTemplate() {
    QString templateName = sender()->property("name").toString();
    // qDebug() << "newFromTemplate()" << templateName;

    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);
    QFileInfo fi(currentMP3filenameWithPath);

    if (lastCuesheetSavePath.isEmpty()) {
        lastCuesheetSavePath = musicRootPath + "/lyrics";
    }

    loadedCuesheetNameWithPath = lastCuesheetSavePath + "/" + fi.baseName() + ".html";

    QString maybeFilename = loadedCuesheetNameWithPath;
    QFileInfo fi2(loadedCuesheetNameWithPath);
    if (fi2.exists()) {
        // choose the next name in the series (this won't be done, if we came from a template)
        QString cuesheetExt = loadedCuesheetNameWithPath.split(".").last();
        QString cuesheetBase = loadedCuesheetNameWithPath
                .replace(QRegularExpression(cuesheetExt + "$"),"")  // remove extension, e.g. ".html"
                .replace(QRegularExpression("[0-9]+\\.$"),"");      // remove .<number>, e.g. ".2"

        // find an appropriate not-already-used filename to save to
        bool done = false;
        int which = 2;  // I suppose we could be smarter than this at some point.
        while (!done) {
            maybeFilename = cuesheetBase + QString::number(which) + "." + cuesheetExt;
            QFileInfo maybeFile(maybeFilename);
            done = !maybeFile.exists();  // keep going until a proposed filename does not exist (don't worry -- it won't spin forever)
            which++;
        }
    }

    // qDebug() << "newFromTemplate proposed cuesheet filename: " << maybeFilename;

    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Save"), // TODO: this could say Lyrics or Patter
                                                    maybeFilename,
                                                    tr("HTML (*.html *.htm)"));
    if (!filename.isNull())
    {
        // this needs to be done BEFORE the actual write, because the reload will cause a bogus "are you sure" message
        // lockForEditing();

        // filewatcherShouldIgnoreOneFileSave = true;  // set flag so that Filewatcher is NOT triggered (one time)
        QString fromFilename = musicRootPath + "/lyrics/templates" + "/" + templateName + ".html";
        QString toFilename   = filename;

        // qDebug() << "newFromTemplate from/to = " << fromFilename << toFilename;

        QFile::copy(fromFilename, toFilename);

        // (re-)detect this cuesheet's level, update/add its pathStackCuesheets entry, and refresh the Levels column if it's in use
        updateCuesheetLevelInPathStack(toFilename);

        // and reload the cuesheets, to pick up the new one from the updated pathStack
        loadCuesheets(currentMP3filenameWithPath, filename); // ignoring return value

        saveCurrentSongSettings();
    }

}

// ----------------------------------------------------------------------
// load up the palette slots from what was in those slots before...
void MainWindow::reloadPaletteSlots() {
    QString loadThisPlaylist[MAX_PLAYLIST_SLOTS];
    loadThisPlaylist[0] = prefsManager.GetlastPlaylistLoaded();  // "" if no NAMED playlist was loaded
    loadThisPlaylist[1] = prefsManager.GetlastPlaylistLoaded2();
    loadThisPlaylist[2] = prefsManager.GetlastPlaylistLoaded3();

    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        if (loadThisPlaylist[i] != "") {
            QString fullPlaylistPath = musicRootPath + "/" + loadThisPlaylist[i] + ".csv";
            if (loadThisPlaylist[i].startsWith("tracks/")) {
                // it's a TRACK FILTER
                fullPlaylistPath.replace("/tracks/", "/Tracks/"); // create fake file path for track filter
            }
            int songCount;
            loadPlaylistFromFileToPaletteSlot(fullPlaylistPath, i, songCount); // load it!

            deleteUntitledSlotCache(i); // this slot has a NAMED playlist, so any leftover autosave is stale (issue #1688)
        } else {
            auto [theTableWidget, theLabel] = getSlotWidgets(i);
            Q_UNUSED(theLabel)
            if (theTableWidget->rowCount() == 0) {
                // The slot is empty (i.e. we're starting up, rather than just re-rendering the slots after a
                //   Preferences change), so bring back the Untitled playlist that was here last time, if any.
                restoreUntitledSlotFromCache(i); // issue #1688
            }
        }
    }

    // Initialize the recent playlists list if it's empty
    QString currentRecentPlaylists = prefsManager.GetlastNPlaylistsLoaded();
    if (currentRecentPlaylists.isEmpty()) {
        QStringList initialRecentPlaylists;

        // Add loaded playlists to the recent list (only real playlists, not tracks or Apple Music)
        for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
            if (loadThisPlaylist[i] == "" ||
                loadThisPlaylist[i].startsWith("tracks/") ||
                loadThisPlaylist[i].startsWith("/Apple Music/")) {
                continue;
            }

            // Remove "playlists/" prefix if present for consistency
            QString relativePath = loadThisPlaylist[i];
            if (relativePath.startsWith("playlists/")) {
                relativePath = relativePath.mid(10); // Remove "playlists/" prefix
            }

            if (!initialRecentPlaylists.contains(relativePath)) {
                initialRecentPlaylists.append(relativePath);
            }
        }

        // Save the initial recent playlists list
        if (!initialRecentPlaylists.isEmpty()) {
            QString initialRecentPlaylistsString = initialRecentPlaylists.join(";");
            prefsManager.SetlastNPlaylistsLoaded(initialRecentPlaylistsString);
        }
    }
}

void MainWindow::fileWatcherTriggered() {
    // qDebug() << "fileWatcherTriggered()";
    musicRootModified(QString("DONE"));
}

void MainWindow::fileWatcherDisabledTriggered() {
    // qDebug() << "***** fileWatcherDisabledTriggered(): FileWatcher is re-enabled now....";
    filewatcherIsTemporarilyDisabled = false;   // no longer disabled when this fires!
    fileWatcherDisabledTimer->stop();  // 5s expired, so we don't need to be notified again

}

void MainWindow::musicRootModified(QString s)
{
    // qDebug() << "musicRootModified() = " << s;

    if (s != "MANUAL_RESCAN") {
        if (!prefsManager.GetenableNewFileWatcher()) {
            // in the Preference UI, this is called "Rescan Music Directory when new songs are added"
            // qDebug() << "filewatcher is INTENTIONALLY disabled by User Preference, skipping the re-scan of songTable....";
            return;
        }

        if (filewatcherIsTemporarilyDisabled) {
            // qDebug() << "filewatcher is TEMPORARILY disabled, skipping the re-scan of songTable....";
            return;
        }

        if (s != "DONE") {
            // qDebug() << "(Re)triggering File Watcher for 2 seconds...";
            fileWatcherTimer->start(std::chrono::milliseconds(2000)); // wait 2000ms for things (like iCloud replication) to settle down
            // this timeout means that after a couple of seconds, after iCloud replication has happened,
            //  SquareDesk will rescan and pick up the new songs.  NOTE: If we use a shorter timeout, like 500ms, we actually end up
            //  the MusicDirectory rescanning 3 times, which wastes a lot of time.
            return;
        }

        fileWatcherTimer->stop();  // 500ms expired, so we don't need to be notified again.
    }


    // qDebug() << "Music root modified (File Watcher awakened for real!): " << s;
    if (s == "MANUAL_RESCAN" || !filewatcherShouldIgnoreOneFileSave) { // yes, we need this here, too...because root watcher watches playlists (don't ask me!)
        // NOTE: a MANUAL_RESCAN must never be suppressed by a stale filewatcherShouldIgnoreOneFileSave flag (#1648)
        // qDebug() << "*** File watcher awakens!!!";
        // reload the musicTable.  Note that it will switch to default sort order.
        //   TODO: At some point, this probably should save the sort order, and then restore it.
//        qDebug() << "WE ARE RELOADING THE SONG TABLE NOW ------";

        // // STATUS MESSAGE: START
        // ui->statusBar->showMessage("Scanning Music Directory....");
        // QCoreApplication::processEvents(); // show the message

        if (s == "MANUAL_RESCAN") {
            invalidateAppleMusicImport(); // the user's "re-read everything" escape hatch covers Apple Music too (issue #1784)
        }
        bool musicDirChanged = findMusic(musicRootPath, true, s == "MANUAL_RESCAN");  // get the filenames from the user's directories
                                                               // (a MANUAL_RESCAN bypasses the pathStack cache, so it's the
                                                               //  escape hatch if the cache ever goes stale -- Issue #1669)

        // Only reload the UI if the music directory actually changed (= a full scan ran).
        // A FileWatcher wakeup with a pathStack cache hit means nothing changed on disk --
        // e.g. iCloud's bird daemon updating extended attributes in a folder several
        // seconds AFTER a file was dropped in (and already rescanned) fires a second
        // directoryChanged event, which used to cause a second (identical) ~1s table
        // reload. Now that spurious wakeup is a ~50ms no-op with no table flicker. (Issue #1669)
        if (musicDirChanged) {
            loadMusicList(nullptr, currentTypeFilter, true, true); // also filter them into the songTable
            filterMusic();   // and redo the filtering (NOTE: might still scroll the songTable)
            // ui->songTable->horizontalHeader()->setSortIndicator(sortSection, sortOrder);

            refreshAllPlaylists(); // re-check file existence so deleted songs go red/strikethrough (#1589)
            adjustFontSizes(); // and make sure the playlist fonts don't change size
        }

        // STATUS MESSAGE: END
        // update the status message ------
        QString msg1 = QString("Songs found: %1")
                .arg(QString::number(pathStack->size()));
        ui->statusBar->showMessage(msg1);
    }
    filewatcherShouldIgnoreOneFileSave = false;
}

void MainWindow::changeApplicationState(Qt::ApplicationState state)
{
    currentApplicationState = state;
    microphoneStatusUpdate();  // this will disable the mics, if not Active state

    if (state == Qt::ApplicationActive) {
        justWentActive = true;
    }
}

void MainWindow::focusChanged(QWidget *old1, QWidget *new1)
{
    Q_UNUSED(old1)
    Q_UNUSED(new1)
}

void MainWindow::setCurrentSessionId(int id)
{
    songSettings.setCurrentSession(id);
}

// Age is in local calendar days (issue #1802): something played last night is Age 1 this
//   morning, even though less than 24 hours have elapsed.  The age rolls over at local midnight.
//   ageString (fractional elapsed days) is only the fallback when lastPlayed isn't known.
QString MainWindow::ageToIntString(QString ageString, const QDateTime &lastPlayed) {
    if (ageString == "") {
        return(QString(""));
    }
    int ageAsInt = (lastPlayed.isValid() ?
                        static_cast<int>(qMax(qint64(0), lastPlayed.toLocalTime().date().daysTo(QDate::currentDate()))) :
                        static_cast<int>(ageString.toFloat()));
    QString ageAsIntString(QString("%1").arg(ageAsInt, 3).trimmed());
//    qDebug() << "ageString: " << ageString << ", ageAsInt: " << ageAsInt << ", ageAsIntString: " << ageAsIntString;
    return(ageAsIntString);
}

QString MainWindow::ageToRecent(QString ageInDaysFloatString) {
    QDateTime now = QDateTime::currentDateTimeUtc();

    QString recentString = "";
    if (ageInDaysFloatString != "") {
        qint64 ageInSecs = static_cast<qint64>(60.0*60.0*24.0*ageInDaysFloatString.toDouble());
        bool newerThanFence = now.addSecs(-ageInSecs) > recentFenceDateTime;
        if (newerThanFence) {
//            qDebug() << "recent fence: " << recentFenceDateTime << ", now: " << now << ", ageInSecs: " << ageInSecs;
//            recentString = "🔺";  // this is a nice compromise between clearly visible and too annoying
            recentString = "*";  // this is a nice compromise between clearly visible and too annoying
        } // else it will be ""
    }
    return(recentString);
}

// SONGTABLEREFACTOR
void MainWindow::reloadSongAges()  // also reloads Recent columns entries
{
    // qDebug() << "================ reloadSongAges" << songSettings.getCurrentSession();
    PerfTimer t("reloadSongAges", __LINE__);
    t.start(__LINE__);

    QHash<QString,QString> ages;
    QHash<QString,QDateTime> lastPlayed;   // issue #1783
    songSettings.getSongAges(ages, &lastPlayed);   // for the club in the Clubs menu (issue #1721)

    // qDebug() << "***** ages *****";
    // for (auto [key, value] : ages.asKeyValueRange()) {
    //     if (key.contains("Ireland")) {
    //         qDebug() << qPrintable(key) << ": " << value;
    //     }
    // }

    MyTableWidget *thisTable;

    ui->songTable->setSortingEnabled(false);
    ui->songTable->hide();
    thisTable = ui->songTable;

    for (int i = 0; i < thisTable->rowCount(); i++) {
        QString origPath = thisTable->item(i,kPathCol)->data(Qt::UserRole).toString();
        QString path = songSettings.songKeyFor(origPath);   // songs.filename key (issue #1747)
        QHash<QString,QString>::const_iterator age = ages.constFind(path);

        QString theAgeString    = (age == ages.constEnd() ? "" : ageToIntString(age.value(), lastPlayed.value(path)));
        QString theRecentString = (age == ages.constEnd() ? "" : ageToRecent(age.value()));

        ui->songTable->item(i,kAgeCol)->setText(theAgeString);
        ui->songTable->item(i,kAgeCol)->setTextAlignment(Qt::AlignCenter);

        ui->songTable->item(i,kRecentCol)->setText(theRecentString);
        ui->songTable->item(i,kRecentCol)->setTextAlignment(Qt::AlignCenter);

        setDateLastPlayedCell(i, lastPlayed.value(path), ui->songTable->item(i,kAgeCol)->foreground());

        // ((SongTitleLabel *)(ui->songTable->cellWidget(i, kTitleCol)))->setSongUsed(theRecentString != ""); // rewrite the song's title to be strikethrough and/or green background
        QString thePath = ui->songTable->item(i, kPathCol)->data(Qt::UserRole).toString();
        if (theRecentString != "") {
            pathsOfCalledSongs.insert(thePath);
        } else {
            pathsOfCalledSongs.remove(thePath);
        }
    }

    ui->songTable->show();
    ui->songTable->setSortingEnabled(true);

    // now that we know what's strikethrough and what's not, update the palette slots, too
    // TODO: THIS IS DUPLICATED CODE, FACTOR IT OUT
    // qDebug() << "TIMERTICK pathsOfCalledSongs:" << pathsOfCalledSongs;
    // for (int r = 0; r < ui->playlist1Table->rowCount(); r++) {
    //     if (ui->playlist1Table->item(r,4) != nullptr) {
    //         QString pathToMP3 = ui->playlist1Table->item(r,4)->text();
    //         // qDebug() << "TIMERTICK playlist1Table thePath:" << pathToMP3;
    //         ((PaletteSongTitleLabel *)(ui->playlist1Table->cellWidget(r,1)))->setSongUsed(pathsOfCalledSongs.contains(pathToMP3));
    //     }
    // }
    // for (int r = 0; r < ui->playlist2Table->rowCount(); r++) {
    //     if (ui->playlist2Table->item(r,4) != nullptr) {
    //         QString pathToMP3 = ui->playlist2Table->item(r,4)->text();
    //         // qDebug() << "TIMERTICK playlist2Table thePath:" << pathToMP3;
    //         ((PaletteSongTitleLabel *)(ui->playlist2Table->cellWidget(r,1)))->setSongUsed(pathsOfCalledSongs.contains(pathToMP3));
    //     }
    // }
    // for (int r = 0; r < ui->playlist3Table->rowCount(); r++) {
    //     if (ui->playlist3Table->item(r,4) != nullptr) {
    //         QString pathToMP3 = ui->playlist3Table->item(r,4)->text();
    //         // qDebug() << "TIMERTICK playlist3Table thePath:" << pathToMP3;
    //         ((PaletteSongTitleLabel *)(ui->playlist3Table->cellWidget(r,1)))->setSongUsed(pathsOfCalledSongs.contains(pathToMP3));
    //     }
    // }
}

void MainWindow::setCurrentSessionIdReloadSongAges(int id)
{
    setCurrentSessionId(id);
    lastSessionID = id;
    // qDebug() << "***** manual change of session id to:" << id;
    reloadSongAges();
    on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex()); // this tab is gone now
    microphoneStatusUpdate();   // the "Session: ..." in the status bar, now rather than at the next unrelated update
}

void MainWindow::setCurrentSessionIdReloadSongAgesCheckMenu(int id)
{
    setCurrentSessionIdReloadSongAges(id);
}

static CallListCheckBox * AddItemToCallList(QTableWidget *tableWidget,
                                            const QString &number, const QString &name,
                                            const QString &taughtOn,
                                            const QString &timing)
{
    int initialRowCount = tableWidget->rowCount();
    tableWidget->setRowCount(initialRowCount + 1);
    int row = initialRowCount;


    QTableWidgetItem *numberItem = new QTableWidgetItem(number);
    numberItem->setTextAlignment(Qt::AlignCenter);  // center the #'s in the Teach column
    QTableWidgetItem *nameItem = new QTableWidgetItem(name);
    QTableWidgetItem *timingItem = new TableWidgetTimingItem(timing);

    numberItem->setFlags(numberItem->flags() & ~Qt::ItemIsEditable);
    nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
    timingItem->setFlags(timingItem->flags() & ~Qt::ItemIsEditable);
    timingItem->setTextAlignment(Qt::AlignCenter);  // center the dates

    tableWidget->setItem(row, kCallListOrderCol, numberItem);
    tableWidget->setItem(row, kCallListNameCol, nameItem);
    tableWidget->setItem(row, kCallListTimingCol, timingItem);

    QTableWidgetItem *dateItem = new QTableWidgetItem(taughtOn);
    dateItem->setFlags(dateItem->flags() | Qt::ItemIsEditable);
    dateItem->setTextAlignment(Qt::AlignCenter);  // center the dates
    tableWidget->setItem(row, kCallListWhenCheckedCol, dateItem);

    CallListCheckBox *checkbox = new CallListCheckBox();
    //   checkbox->setStyleSheet("margin-left:50%; margin-right:50%;");
    QHBoxLayout *layout = new QHBoxLayout();
    QWidget *widget = new QWidget();
    layout->setAlignment( Qt::AlignCenter );
    layout->addWidget( checkbox );
    layout->setContentsMargins(0,0,0,0);
    widget->setLayout( layout);
    checkbox->setCheckState((taughtOn.isNull() || taughtOn.isEmpty()) ? Qt::Unchecked : Qt::Checked);
    tableWidget->setCellWidget(row, kCallListCheckedCol, widget );;
    checkbox->setRow(row);
    return checkbox;
}

static QString findTimingForCall(QString danceProgram, const QString &call)
{
    int score = 0;
    QString timing;
    if (0 == danceProgram.compare("basic1", Qt::CaseInsensitive))
        danceProgram = "b1";
    if (0 == danceProgram.compare("basic2", Qt::CaseInsensitive))
        danceProgram = "b2";
    if (0 == danceProgram.compare("mainstream", Qt::CaseInsensitive))
        danceProgram = "ms";

    // The Sept 2026 Mainstream/Plus programs have their own timing data, taken from the 2026
    //   Callerlab definitions documents, and keyed to the exact teaching order names (#1717).
    //   If a call isn't in those tables, we fall back to the pre-2026 timing data below.
    QString program26;
    if (0 == danceProgram.compare("mainstream26", Qt::CaseInsensitive))
        program26 = "ms26";
    else if (0 == danceProgram.compare("plus26", Qt::CaseInsensitive))
        program26 = "plus26";

    if (!program26.isEmpty())
    {
        for (int i = 0; danceprogram_callinfo[i].name; ++i)
        {
            if ((0 == program26.compare(danceprogram_callinfo[i].program, Qt::CaseInsensitive))
                && (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
                && danceprogram_callinfo[i].timing)
            {
                return danceprogram_callinfo[i].timing;
            }
        }
        danceProgram = (program26 == "ms26" ? "ms" : "plus");  // not found: use the older timing data
    }

    // A1/A2 definitions did not change in 2026, so those use the existing timing data as-is.
    if (0 == danceProgram.compare("a1-26", Qt::CaseInsensitive))
        danceProgram = "a1";
    if (0 == danceProgram.compare("a2-26", Qt::CaseInsensitive))
        danceProgram = "a2";


    for (int i = 0; danceprogram_callinfo[i].name; ++i)
    {
        if ((0 == danceProgram.compare(danceprogram_callinfo[i].program, Qt::CaseInsensitive))
            && (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive)))
        {
            if (danceprogram_callinfo[i].timing)
            {
                timing = danceprogram_callinfo[i].timing;
                break;
            }
        }
        if (call.startsWith(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
        {
            int thisScore = 100 - abs(call.length() - QString(danceprogram_callinfo[i].name).length());
            if (0 == call.compare(danceprogram_callinfo[i].name, Qt::CaseInsensitive))
                thisScore += 100;
            if (thisScore > score)
            {
                if (danceprogram_callinfo[i].timing)
                {
                    timing = danceprogram_callinfo[i].timing;
                    score = thisScore;
                }
            }
        }
    } /* end of iterating through call info */
    return timing;
}

void MainWindow::loadCallList(SongSettings &songSettings, QTableWidget *tableWidget, const QString &danceProgram, const QString &filename)
{
    static QRegularExpression regex_numberCommaName(QRegularExpression("^((\\s*\\d+)(\\.\\w+)?)\\,?\\s+(.*)$"));
//    qDebug() << "loadCallList: " << danceProgram << filename;
    tableWidget->setRowCount(0);
    callListOriginalOrder.clear();

    QFile inputFile(filename);
    if (inputFile.open(QIODevice::ReadOnly))
    {
        QTextStream in(&inputFile);
        int line_number = 0;
        while (!in.atEnd())
        {
            line_number++;
            QString line = in.readLine();

            QString number(QString("%1").arg(line_number, 2));
            QString name(line);

            QRegularExpressionMatch match = regex_numberCommaName.match(line);
            if (match.hasMatch())
            {
                QString prefix("");
                if (match.captured(2).length() < 2)
                {
                    prefix = " ";
                }
                number = prefix + match.captured(1);
                name = match.captured(4);
            }
            QString taughtOn = songSettings.getCallTaughtOn(danceProgram, name);
            CallListCheckBox *checkbox = AddItemToCallList(tableWidget, number, name, taughtOn, findTimingForCall(danceProgram, name));
            callListOriginalOrder.append(name);
            checkbox->setMainWindow(this);

        }
        inputFile.close();
    }
}

void breakDanceProgramIntoParts(const QString &filename,
                                QString &name,
                                QString &program)
{
    QFileInfo fi(filename);
    name = fi.completeBaseName();
    program = name;
    int j = name.indexOf('.');
    if (-1 != j)
    {
        bool isSortOrder = true;
        for (int i = 0; i < j; ++i)
        {
            if (!name[i].isDigit())
            {
                isSortOrder = false;
            }
        }
        if (!isSortOrder)
        {
            program = name.left(j);
        }
        name.remove(0, j + 1);
        j = name.indexOf('.');
        if (-1 != j && isSortOrder)
        {
            program = name.left(j);
            name.remove(0, j + 1);
        }
        else
        {
            program = name;
        }
    }

}

// =============================================================================
void MainWindow::tableWidgetCallList_checkboxStateChanged(int clickRow, int state)
{
    int currentIndex = ui->comboBoxCallListProgram->currentIndex();
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    QString displayName;
    QString danceProgram;
    breakDanceProgramIntoParts(programFilename, displayName, danceProgram);

    QString callName = callListOriginalOrder[clickRow];
    int row = -1;

    for (row = 0; row < ui->tableWidgetCallList->rowCount(); ++row)
    {
        QTableWidgetItem *theItem = ui->tableWidgetCallList->item(row, kCallListNameCol);
        QString thisCallName = theItem->text();
        if (thisCallName == callName)
            break;
    }
    if (row < 0 || row >= ui->tableWidgetCallList->rowCount())
    {
//        qDebug() << "call list row original call name not found, clickRow " << clickRow << " name " << callName << " row " << row;
        return;
    }
    
    if (state == Qt::Checked)
    {
        songSettings.setCallTaught(danceProgram, callName);
    }
    else
    {
        songSettings.deleteCallTaught(danceProgram, callName);
    }

    QTableWidgetItem *dateItem(new QTableWidgetItem(songSettings.getCallTaughtOn(danceProgram, callName)));
    dateItem->setFlags(dateItem->flags() | Qt::ItemIsEditable);
    dateItem->setTextAlignment(Qt::AlignCenter);
    ui->tableWidgetCallList->setItem(row, kCallListWhenCheckedCol, dateItem);
}

// Called by CallListDateDelegate when the user picks a new taught-on date (#1766).
//   Saves it, and returns the date as the DB now reports it, for display.
QString MainWindow::tableWidgetCallList_dateEdited(const QString &callName, const QDate &date)
{
    int currentIndex = ui->comboBoxCallListProgram->currentIndex();
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    QString displayName;
    QString danceProgram;
    breakDanceProgramIntoParts(programFilename, displayName, danceProgram);

    songSettings.setCallTaughtOn(danceProgram, callName, date);
    return songSettings.getCallTaughtOn(danceProgram, callName);
}

void MainWindow::on_comboBoxCallListProgram_currentIndexChanged(int currentIndex)
{
    ui->tableWidgetCallList->setRowCount(0);
    ui->tableWidgetCallList->setSortingEnabled(false);
    QString programFilename(ui->comboBoxCallListProgram->itemData(currentIndex).toString());
    if (!programFilename.isNull() && !programFilename.isEmpty())
    {
        QString name;
        QString program;
        breakDanceProgramIntoParts(programFilename, name, program);

        loadCallList(songSettings, ui->tableWidgetCallList, program, programFilename);
        prefsManager.MySettings.setValue("lastCallListDanceProgram",program);
    }
    ui->tableWidgetCallList->setSortingEnabled(true);
}



void MainWindow::on_comboBoxCuesheetSelector_currentIndexChanged(int currentIndex)
{
//    qDebug() << "on_comboBoxCuesheetSelector_currentIndexChanged currentIndex = " << currentIndex;
    if (currentIndex != -1 && !cuesheetEditorReactingToCursorMovement) {
        if (currentIndex < 100) {
            // revert adds 100 to the currentIndex to force a reload
            //  the NON-revert cases will all be normal indices
            maybeSaveCuesheet(2);  // 2 options: don't save or save, no cancel
        } else {
            currentIndex -= 100; // revert case
        }

        QString cuesheetFilename = ui->comboBoxCuesheetSelector->itemData(currentIndex).toString();
//        qDebug() << "on_comboBoxCuesheetSelector_currentIndexChanged is about to load: " << cuesheetFilename;
        if (override_filename != "") {
            // qDebug() << "[load-cuesheets] Saving " << cuesheetFilename << " for " << override_filename;
            saveCuesheet(override_filename, cuesheetFilename);
        } else if (lyricsForDifferentSong && !patterOwnCuesheets.contains(cuesheetFilename)) {
            // ...but never save one of the loaded PATTER's own entries as the next singer's cuesheet:
            //   they share the peek dropdown, and only the singer's own cuesheets belong to it (issue #1808)
            // qDebug() << "[different-song] Saving " << cuesheetFilename << " for " << mp3ForDifferentCuesheet;
            saveCuesheet(mp3ForDifferentCuesheet, cuesheetFilename);
        }
        loadCuesheet(cuesheetFilename);

        // A different cuesheet may now load for that song, so its highlighted letter in the palette
        //   slots' Levels column may have changed.  While a song is loading, the dropdown just reflects
        //   the song's existing preference, so there is nothing new to show. (issue #1803)
        if (!loadingSong) {
            QString songWhoseCuesheetChanged = !override_filename.isEmpty() ? override_filename :
                                               lyricsForDifferentSong ? mp3ForDifferentCuesheet : currentMP3filenameWithPath;
            if (!songWhoseCuesheetChanged.isEmpty()) {
                updateAllPlaylistCurrentLevels(songWhoseCuesheetChanged);
            }
        }

        // Lyrics embedded in the song file itself cannot be edited: they live inside the audio
        //   file, and SquareDesk has nowhere to save an edit back to.  Disable the Unlock button
        //   rather than letting the user type into something that will silently discard their
        //   work.  This is per-SELECTION, so it has to be redone here on every dropdown change,
        //   not once per song alongside setVisible() in loadCuesheets() (issue #1740, item 5).
        bool embedded = isEmbeddedLyricsCuesheet(cuesheetFilename);
        ui->pushButtonEditLyrics->setEnabled(!embedded);
        ui->pushButtonEditLyrics->setToolTip(embedded ?
                    "Lyrics embedded in the song file itself cannot be edited" : "");

        // Update the Title field with the new cuesheet level (fix for issue #1510)
        // Only update if we're not in the middle of loading a song (to avoid duplicate suffixes)
        if (currentSongIsSinger && !flashCallsVisible && !loadingSong) {
            // First, remove any existing [L:xxx] suffix from currentSongTitle
            QRegularExpression regex(" \\[L:.*\\]$", QRegularExpression::CaseInsensitiveOption);
            currentSongTitle.replace(regex, "");

            // Get the newly selected cuesheet name (which includes the [L:xxx] suffix)
            QString cuesheetText = ui->comboBoxCuesheetSelector->currentText();

            // Extract the [L:xxx] suffix from the cuesheet name
            QRegularExpressionMatch match = regex.match(cuesheetText);
            if (match.hasMatch()) {
                QString levelStr = match.captured(0);
                currentSongTitle += levelStr; // Add the new level suffix to the title
            }

            // Update the display
            setNowPlayingLabelWithColor(currentSongTitle);
        }
    }
}

// The Clubs menu (issue #1721): Automatic, or a club to show Age and Recent for, or Other or All.
//   Only the view changes: a play still counts for whichever club's event was on when it happened.
void MainWindow::populateMenuSessionOptions()
{
    QList<QAction *> oldActions(sessionActionGroup->actions());
    for (auto action : oldActions)
    {
        sessionActionGroup->removeAction(action);
        ui->menuSession->removeAction(action);
    }

    QList<QAction *> menuActions(ui->menuSession->actions());
    QAction *topSeparator = menuActions[0];

    auto addChoice = [this, topSeparator](const QString &text, int clubID, bool checked) {
        QAction *action = new QAction(text, this);
        action->setCheckable(true);
        action->setChecked(checked);
        ui->menuSession->insertAction(topSeparator, action);
        connect(action, &QAction::triggered, this, [this, clubID]() { chooseClubForAges(clubID); });
        sessionActionGroup->addAction(action);
    };
    auto addSeparator = [this, topSeparator]() {
        QAction *separator = new QAction(this);
        separator->setSeparator(true);
        ui->menuSession->insertAction(topSeparator, separator);
        sessionActionGroup->addAction(separator);   // so that it's removed with the rest, next time
    };

    QList<ClubInfo> clubs(songSettings.getClubInfo());
    QString now = builtInClubName(kClubOther);
    for (const auto &club : std::as_const(clubs)) {
        if (club.id == clubForAges.automatic) {
            now = club.name;
        }
    }
    addChoice(QString("Automatic (now: %1)").arg(now), kClubNone, clubForAges.chosen == kClubNone);
    addSeparator();
    for (const auto &club : std::as_const(clubs)) {
        addChoice(club.name, club.id, club.id == clubForAges.chosen);
    }
    addSeparator();
    addChoice(builtInClubName(kClubOther), kClubOther, clubForAges.chosen == kClubOther);
    addChoice(builtInClubName(kClubAll), kClubAll, clubForAges.chosen == kClubAll);
}

// After the clubs or their schedules were saved (Preferences > Clubs, or Suggest Clubs).  The
//   sessions for new clubs are added here, since plays and taught-on dates are still recorded by
//   session (issue #1721).
void MainWindow::clubsChanged()
{
    songSettings.ensureSessionsForClubs();
    int clubID;
    int currentSessionID = songSettings.currentSessionIDByClubs(QDateTime::currentDateTime(), &clubID);
    clubForAges.setAutomatic(clubID);
    bool chosenStillExists = (clubForAges.chosen == kClubOther || clubForAges.chosen == kClubAll);   // a choice from the Clubs menu stays, unless that club was removed
    for (const auto &club : songSettings.getClubInfo()) {
        chosenStillExists = chosenStillExists || (club.id == clubForAges.chosen);
    }
    if (!chosenStillExists) {
        clubForAges.choose(kClubNone);
    }
    applyClubForAges();                    // Age and Recent come from this club's events (or Other)
    setCurrentSessionIdReloadSongAgesCheckMenu(currentSessionID);   // also sets lastSessionID
    populateMenuSessionOptions();
}

// Clubs > Suggest Clubs from Play History... (issue #1814): clubs worked out from when songs were
//   played, which the user reviews before anything is saved
void MainWindow::on_actionSuggest_Clubs_from_Play_History_triggered()
{
    const QDate today = QDate::currentDate();
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<ClubSuggestion> suggestions = suggestClubs(songSettings.getPlayTimesUtc(), today);
    matchExistingClubs(suggestions, clubs, today);
    QApplication::restoreOverrideCursor();

    if (suggestions.isEmpty()) {
        QMessageBox::information(this, "Suggest Clubs",
                                 "SquareDesk didn't find any regular events in your play history yet.\n\n"
                                 "It looks for songs played on the same day of the week, at about the same time,"
                                 " for an hour or more.  Try again after your clubs have met a few more times.");
        return;
    }

    reviewClubSuggestions(suggestions, clubs, today, "Suggest Clubs from Play History", QString());
}

// The review dialog, for Suggest Clubs and Import Club Rules from AI; OK saves what the user made of them
void MainWindow::reviewClubSuggestions(const QList<ClubSuggestion> &suggestions, const QList<ClubInfo> &clubs,
                                       const QDate &today, const QString &title, const QString &intro)
{
    SuggestClubsDialog dialog(suggestions, clubs, today, currentThemeString, this);
    dialog.setWindowTitle(title);
    if (!intro.isEmpty()) {
        dialog.setIntroText(intro);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    songSettings.setClubInfo(dialog.clubs());
    clubsChanged();
}

// Clubs > Set Up Clubs with AI > Export Play History for AI... (issue #1814): the text for the user to
//   give any AI, which asks it to work out club schedules from the events in it, and to answer in
//   the JSON that Import Club Rules from AI reads.  Copied to the clipboard (to paste straight into
//   an AI's chat), or saved to a file (to attach).
void MainWindow::on_actionExport_Play_History_for_AI_triggered()
{
    QMessageBox box(this);
    box.setWindowTitle("Export Play History for AI");
    box.setText("Get help from an AI with setting up your clubs.");
    box.setInformativeText("SquareDesk will give you your play history, with instructions for the AI. Paste it into"
                           " an AI assistant's chat (or attach the file), and answer its questions. When it gives"
                           " you its club schedules, copy its whole answer, and choose"
                           " Clubs > Set Up Clubs with AI > Import Club Rules from AI...\n\n"
                           "It has when you played songs, but not which songs.");
    QPushButton *copy = box.addButton("Copy to Clipboard", QMessageBox::AcceptRole);
    QPushButton *save = box.addButton("Save to File...", QMessageBox::ActionRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(copy);
    box.exec();
    if (box.clickedButton() != copy && box.clickedButton() != save) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString text = clubsAIExportText(songSettings.getPlayTimesUtc(), songSettings.getClubInfo(), QDate::currentDate());
    QApplication::restoreOverrideCursor();

    if (box.clickedButton() == copy) {
        QGuiApplication::clipboard()->setText(text);
        return;
    }

    const QString suggested = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                  .filePath("SquareDesk Play History for AI.md");
    const QString path = QFileDialog::getSaveFileName(this, "Export Play History for AI", suggested,
                                                      "Text (*.md *.txt)");
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QMessageBox::warning(this, "Export Play History for AI", QString("SquareDesk couldn't write %1.").arg(path));
        return;
    }
    file.write(text.toUtf8());
    file.close();
}

// Clubs > Set Up Clubs with AI > Import Club Rules from AI... (issue #1814): an AI's answer to the exported file, read and then
//   reviewed in the same dialog as Suggest Clubs, before anything is saved
void MainWindow::on_actionImport_Club_Rules_triggered()
{
    // an answer already on the clipboard is filled in (but not the exported file, still there from
    //   its Copy to Clipboard)
    const QString clipboard = QGuiApplication::clipboard()->text();
    const bool answerOnClipboard = clipboard.contains("\"clubs\"") && !isAIExportText(clipboard);
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(this, "Import Club Rules from AI",
                                                        "Paste your AI's whole answer here:",
                                                        answerOnClipboard ? clipboard : QString(), &ok);
    if (!ok || text.trimmed().isEmpty()) {
        return;
    }
    if (isAIExportText(text)) {
        QMessageBox::warning(this, "Import Club Rules from AI",
                             "That's the file from Export Play History for AI, not the AI's answer.\n\n"
                             "Give that file to your AI, and paste in what it answers.");
        return;
    }

    QStringList problems;
    const QList<ClubInfo> imported = clubsFromAIAnswer(text, &problems);
    auto problemText = [&problems]() {
        QStringList shown = problems.mid(0, 12);
        if (problems.size() > shown.size()) {
            shown << QString("...and %1 more").arg(problems.size() - shown.size());
        }
        return shown.join("\n");
    };
    if (imported.isEmpty()) {
        QMessageBox::warning(this, "Import Club Rules from AI",
                             "SquareDesk couldn't find any club schedules in that answer.\n\n" + problemText());
        return;
    }
    if (!problems.isEmpty()) {
        QMessageBox::information(this, "Import Club Rules from AI",
                                 "Some of the answer couldn't be read, and is left out:\n\n" + problemText());
    }

    const QDate today = QDate::currentDate();
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList upToDate;   // the user's clubs that the AI repeated exactly
    const QList<ClubSuggestion> suggestions = suggestionsForImportedClubs(imported, songSettings.getPlayTimesUtc(), clubs,
                                                                          today, &upToDate);
    QApplication::restoreOverrideCursor();
    if (suggestions.isEmpty()) {
        QMessageBox::information(this, "Import Club Rules from AI",
                                 "There's nothing new in that answer: your clubs already have all of its rules.\n\n"
                                 "Already up to date: " + upToDate.join(", ") + ".");
        return;
    }
    reviewClubSuggestions(suggestions, clubs, today, "Import Club Rules from AI", importedClubsIntroText(upToDate));
}

void MainWindow::applyClubForAges()
{
    songSettings.setClubForAges(clubForAges.effective());
}

// Clubs > <club>, Other or All (issue #1721): show Age and Recent for that, or for the schedule's
//   club again (kClubNone, Automatic)
void MainWindow::chooseClubForAges(int clubID)
{
    clubForAges.choose(clubID);
    applyClubForAges();
    reloadSongAges();
    populateMenuSessionOptions();
    microphoneStatusUpdate();
}

void MainWindow::on_menuLyrics_aboutToShow()
{
    // only allow Save if it's not a template, and the doc was modified
    ui->actionSave_Cuesheet->setEnabled(ui->textBrowserCueSheet->document()->isModified() && !loadedCuesheetNameWithPath.contains(".template.html"));
    ui->actionSave_Cuesheet_As->setEnabled(hasLyrics);  // Cuesheet > Save Cuesheet As... is enabled if there are lyrics
    ui->actionLyricsCueSheetRevert_Edits->setEnabled(ui->textBrowserCueSheet->document()->isModified());

    // qDebug() << "About to show:" << optionCurrentlyPressed;

    // Cuesheet > Explore Cuesheet Matching... dialog box option visible only when OPT is held down
    ui->actionExplore_Cuesheet_Matching->setVisible(true);
}

void MainWindow::on_actionLyricsCueSheetRevert_Edits_triggered(bool /*checked*/)
{
    on_comboBoxCuesheetSelector_currentIndexChanged(ui->comboBoxCuesheetSelector->currentIndex() + 100); // indicate that we do NOT want to check for being edited
}

// ----------------------------------------------------------------------
MainWindow::~MainWindow()
{
    cBass->Pause(); // if we don't do this, LoudMax will be called and will try to touch the window which will be dead already, and BOOM
    cBass->Stop();  // if we don't do this, LoudMax will be called and will try to touch the window which will be dead already, and BOOM

    // Pause() and Stop() above are NOT sufficient on their own -- in fact Stop() makes things
    //   worse. Stopping arms the LoudMax meter drain (loudMaxDrainFramesRemaining), and that
    //   drain loop in PlayerThread::run() runs precisely when we are NOT actively playing, so
    //   Stop() hands the audio thread a reason to keep calling processBlock() on its way out.
    //   Meanwhile nothing was actually stopping that thread, so it went on calling into a
    //   LoudMax plugin that this destructor had already freed -- confirmed by AddressSanitizer
    //   as a heap-use-after-free at audiodecoder.cpp, in PlayerThread::run().
    //
    // So shut the playback thread down for good, right here, before anything it points at is
    //   destroyed. This also clears its raw LoudMax pointer, because the "!= nullptr" guards
    //   around the processBlock() calls test a stale pointer, not a null one. (Issue #1266)
    cBass->shutdownAudioThread();

    // clearing the database lock as soon as possible, so that we don't put up scary messages later,
    //   if SD couldn't be killed.
    QString currentMusicRootPath = prefsManager.GetmusicPath();
    clearLockFile(currentMusicRootPath); // release the lock that we took (other locks were thrown away)

    // kill all the vamp subprocesses
    if (vampFuture.isRunning()) {
        vampFuture.cancel();  // ASAP stop any more Vamp jobs from starting
        killAllVamps = true;  // tell the running Vamps to kill themselves
        sleep(5);  // give them a few seconds to go away
    }

    if (darkmode) {
        playlistSlotWatcherTimer->stop();
        playlistSlotWatcherTriggered(); // auto-save anything that hasn't been saved yet
    }

    SDSetCurrentSeqs(0);  // this doesn't take very long

    // bug workaround: https://bugreports.qt.io/browse/QTBUG-56448
    QColorDialog colorDlg(nullptr);
    colorDlg.setOption(QColorDialog::NoButtons);
    colorDlg.setCurrentColor(Qt::white);

    if (sdthread)
    {
        // Shut down the SD thread BEFORE 'delete ui', because the SD thread can
        // still emit signals into MainWindow slots that dereference ui (#1519).
        // ~SDThread does a cooperative shutdown (no terminate(), which is what
        // caused the "QWaitCondition: mutex destroy failure" messages, #1649).
        delete sdthread;
        sdthread = nullptr;
    }

    // MainWindow installs itself as an event filter, on itself (mainwindow_JUCE.cpp:423) and on
    //   ui->endLoopButton (mainwindow_init.cpp:754), and MainWindow::eventFilter()
    //   dereferences ui on every event it sees. Plenty of things below this line still deliver
    //   events to MainWindow -- 'delete sessionActionGroup' runs ~QActionGroup, which unparents
    //   each of its actions, and each unparenting sends a ChildRemoved event straight back here.
    //   So take the filter off first, and null ui out immediately after freeing it, so that
    //   anything still reaching eventFilter() sees a dead ui instead of reading freed memory.
    //   (Issue #1686)
    removeEventFilter(this);

    delete ui;
    ui = nullptr;  // checked by eventFilter(); MUST be set, not just left dangling

    delete sd_redo_stack;

    // Clean up debug dialog
    if (cuesheetDebugDialog) {
        delete cuesheetDebugDialog;
        cuesheetDebugDialog = nullptr;
    }
//    if (ps) {
//        ps->kill();
//    }

    if (prefsManager.GetenableAutoAirplaneMode()) {
        airplaneMode(false);
    }

    if (pathStack) {
        delete pathStack;
    }
    if (pathStackCuesheets) {
        delete pathStackCuesheets;
    }
    if (pathStackPlaylists) {
        delete pathStackPlaylists;
    }
    if (pathStackApplePlaylists) {
        delete pathStackApplePlaylists;
    }
    if (pathStackNewApplePlaylists) {
        delete pathStackNewApplePlaylists; // new Apple track info for playlists
    }

    delete stopIcon;
    delete playIcon;
    delete pauseIcon;

    if (fileWatcherTimer) {
        fileWatcherTimer->stop();
        delete fileWatcherTimer;
    }
    if (fileWatcherDisabledTimer) {
        fileWatcherDisabledTimer->stop();
        delete fileWatcherDisabledTimer;
    }
    if (playlistSlotWatcherTimer) {
        playlistSlotWatcherTimer->stop();
        delete playlistSlotWatcherTimer;
    }

    if (waveform) { delete waveform;
                    waveform = nullptr;
    }

    delete[] danceProgramActions;
    delete sessionActionGroup;
    delete sdActionGroupDanceProgram;
    delete cBass;

#ifdef USE_JUCE
    // Destroy the LoudMax plugin HERE, explicitly, now that the audio engine and its playback
    //   thread are definitively gone. Left to member destruction it would be freed after this
    //   whole destructor body, which made the safety of it depend on the order members happen
    //   to be declared in -- exactly the kind of implicit ordering that produced the
    //   use-after-free in the first place. (Issue #1266)
    loudMaxPlugin.reset();

    // JUCE -------
    // delete loudMaxWin;
    // delete paramThresh;
#endif
}

// ----------------------------------------------------------------------
// songTable tells us when the user has finished resizing a column, and we persist the lot.
//   Same division of labour as handleNewSort(): the table knows the format, MainWindow owns the
//   preferences (issue #1744).
void MainWindow::handleNewColumnWidths(const QString &widthString)
{
    prefsManager.SetsongTableColumnWidths(widthString);
}

// ----------------------------------------------------------------------
void MainWindow::updateSongTableColumnView()
{
    QHeaderView *headerView = ui->songTable->horizontalHeader();

    // ORDER MATTERS: the header has to be configured BEFORE anything is hidden.
    //
    // QHeaderViewPrivate::hasAutoResizeSections() is
    //     stretchSections || stretchLastSection || contentsSections
    // -- setStretchLastSection() counts, contrary to what an earlier comment here claimed.  And
    //   setSectionHidden() branches on it:
    //
    //       if (!d->hasAutoResizeSections())
    //           resizeSection(logicalIndex, 0);   // zero it here and now
    //       ...
    //       if (d->hasAutoResizeSections())
    //           d->doDelayedResizeSections();     // or leave it to a delayed relayout
    //
    // The .ui ships with horizontalHeaderStretchLastSection = true.  With the hiding done first,
    //   the very first call took the auto-resize branch: sections were never zeroed, only a
    //   delayed relayout was posted -- and this same function then turned stretchLastSection off,
    //   so that relayout found no auto-resize sections and left every Interactive section at its
    //   stored size.  A column hidden at startup kept its full width, painting nothing, which is
    //   the blank column reported in issue #1744.  (Almost certainly also the "spurious blank
    //   column between Age and Album" seen in the attempts that were reverted.)
    //
    // Configuring the header first means stretchLastSection is already false by the time anything
    //   is hidden, so Qt takes the explicit resizeSection(col, 0) branch every time.
    headerView->setSectionResizeMode(kNumberCol, QHeaderView::Fixed);  // Audition: never user-resizable
    headerView->setSectionResizeMode(kTypeCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kLabelCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kTitleCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kLevelsCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kRecentCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAgeCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kPitchCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kTempoCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAlbumCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kAlbumArtistCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kComposerCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kCommentsCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kYearCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDurationCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kArtistCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kRatingCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDateAddedCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kDateLastPlayedCol, QHeaderView::Interactive);
    headerView->setSectionResizeMode(kPlaylistNameCol, QHeaderView::Interactive);  // issue #1799
    headerView->setSectionResizeMode(kItemNumberCol, QHeaderView::Interactive);

    // Title used to be the Stretch section, sitting in the MIDDLE of the header, which is what
    //   made most of the dividers misbehave: Stretch absorbs every width change, so dragging a
    //   divider to its right slid the column sideways instead of resizing it.  There is no
    //   stretch in the header at all now -- songTable nominates Title as its "slack" column
    //   and recomputes it when the VIEWPORT width changes, which keeps the familiar feel while
    //   leaving every divider alone, because dragging one doesn't change the viewport.
    //   See MyTableWidget::updateSlackColumn().
    headerView->setStretchLastSection(false);

    // The .ui sets horizontalScrollBarPolicy to ScrollBarAlwaysOff, so the scrollbar was switched
    //   off outright -- not merely suppressed by the Stretch section, as issue #1744 assumed.
    //   With Stretch gone the columns can legitimately total more than the viewport, and scrolling
    //   is the honest answer rather than forcing them to shrink to fit.  ScrollPerPixel matches
    //   the Apple Music preview table in Preferences, which already works this way.
    ui->songTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->songTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

    // ---- only now is it safe to hide anything ----
    ui->songTable->setColumnHidden(kTypeCol,  !prefsManager.GetshowTypeColumn());   // issue #1776
    ui->songTable->setColumnHidden(kLabelCol, !prefsManager.GetshowLabelColumn());
    ui->songTable->setColumnHidden(kLevelsCol,!prefsManager.GetshowLevelsColumn());
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn()); // as the View > Columns > Levels changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn()); //   so does visibility of the levels column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_LEVELS, !prefsManager.GetshowLevelsColumn());

    ui->songTable->setColumnHidden(kRecentCol,!prefsManager.GetshowRecentColumn());
    ui->songTable->setColumnHidden(kAgeCol,   !prefsManager.GetshowAgeColumn());
    ui->songTable->setColumnHidden(kPitchCol, !prefsManager.GetshowPitchColumn());

    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn()); // as the View > Columns > Pitch changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn()); //   so does visibility of the pitch column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_PITCH, !prefsManager.GetshowPitchColumn());

    ui->songTable->setColumnHidden(kTempoCol,!prefsManager.GetshowTempoColumn());

    // The Apple Music metadata columns (issue #1740, item 2).  No playlist-table counterpart:
    //   a palette slot shows a playlist, not the library, and these are library columns.
    ui->songTable->setColumnHidden(kAlbumCol,       !prefsManager.GetshowAlbumColumn());
    ui->songTable->setColumnHidden(kAlbumArtistCol, !prefsManager.GetshowAlbumArtistColumn());
    ui->songTable->setColumnHidden(kComposerCol,    !prefsManager.GetshowComposerColumn());
    ui->songTable->setColumnHidden(kCommentsCol,    !prefsManager.GetshowCommentsColumn());
    ui->songTable->setColumnHidden(kYearCol,        !prefsManager.GetshowYearColumn());
    ui->songTable->setColumnHidden(kDurationCol,    !prefsManager.GetshowDurationColumn());
    ui->songTable->setColumnHidden(kArtistCol,      !prefsManager.GetshowArtistColumn());
    ui->songTable->setColumnHidden(kRatingCol,      !prefsManager.GetshowRatingColumn());
    ui->songTable->setColumnHidden(kDateAddedCol,   !prefsManager.GetshowDateAddedColumn());
    ui->songTable->setColumnHidden(kDateLastPlayedCol, !prefsManager.GetshowDateLastPlayedColumn());
    ui->songTable->setColumnHidden(kPlaylistNameCol, !prefsManager.GetshowPlaylistNameColumn());  // issue #1799
    ui->songTable->setColumnHidden(kItemNumberCol,   !prefsManager.GetshowItemNumberColumn());
    ui->playlist1Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn()); // as the View > Columns > Tempo changes
    ui->playlist2Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn()); //   so does visibility of the tempo column in the playlists
    ui->playlist3Table->horizontalHeader()->setSectionHidden(COLUMN_TEMPO, !prefsManager.GetshowTempoColumn());

    ui->songTable->horizontalHeaderItem(kNumberCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kLevelsCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kRecentCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kAgeCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kPitchCol)->setTextAlignment( Qt::AlignCenter );
    ui->songTable->horizontalHeaderItem(kTempoCol)->setTextAlignment( Qt::AlignCenter );

    // Showing or hiding a column changes how much space is going spare, so Title has to be
    //   recomputed here as well as on window resize.
    ui->songTable->updateSlackColumn();
}


// ----------------------------------------------------------------------
void MainWindow::on_loopButton_toggled(bool checked)
{
    Q_UNUSED(checked)
    if (checked) {
        ui->actionLoop->setChecked(true);

        // Block signals to prevent recursive calls
        ui->loopToggleButton->blockSignals(true);
        ui->loopToggleButton->setChecked(true);
        ui->loopToggleButton->blockSignals(false);

        ui->seekBarCuesheet->SetLoop(true);
        ui->seekBar->setLoop(true);

        double songLength = cBass->FileLength;
        cBass->SetLoop(songLength * static_cast<double>(ui->seekBar->getOutroFrac()),
                      songLength * static_cast<double>(ui->seekBar->getIntroFrac()));

    }
    else {
        ui->actionLoop->setChecked(false);

        // Block signals to prevent recursive calls
        ui->loopToggleButton->blockSignals(true);
        ui->loopToggleButton->setChecked(false);
        ui->loopToggleButton->blockSignals(false);

        ui->seekBarCuesheet->SetLoop(false);
        ui->seekBar->setLoop(false);

        cBass->ClearLoop();
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_loopToggleButton_toggled(bool checked)
{
    // Update the action state to stay in sync
    ui->actionLoop->setChecked(checked);

    // Directly implement loop logic (button state is already correct from the click)
    if (checked) {
        ui->seekBarCuesheet->SetLoop(true);
        ui->seekBar->setLoop(true);

        double songLength = cBass->FileLength;
        cBass->SetLoop(songLength * static_cast<double>(ui->seekBar->getOutroFrac()),
                      songLength * static_cast<double>(ui->seekBar->getIntroFrac()));
    }
    else {
        ui->seekBarCuesheet->SetLoop(false);
        ui->seekBar->setLoop(false);

        cBass->ClearLoop();
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_monoButton_toggled(bool checked)
{
    Q_UNUSED(checked)
    if (checked) {
        ui->actionForce_Mono_Aahz_mode->setChecked(true);
        cBass->SetMono(true);
    }
    else {
        ui->actionForce_Mono_Aahz_mode->setChecked(false);
        cBass->SetMono(false);
    }

    // the Force Mono (Aahz Mode) setting is persistent across restarts of the application
    prefsManager.Setforcemono(ui->actionForce_Mono_Aahz_mode->isChecked());
}

// ----------------------------------------------------------------------
void MainWindow::randomizeFlashCall() {
    int numCalls = flashCalls.length();
    if (!numCalls)
        return;

    int newRandCallIndex;
    do {
//        newRandCallIndex = qrand() % numCalls;
        newRandCallIndex = QRandomGenerator::global()->bounded(numCalls); // 0 thru numCalls-1
    } while (newRandCallIndex == randCallIndex);
    randCallIndex = newRandCallIndex;
}

int MainWindow::getSelectionRowForFilename(const QString &filePath)
{
    for (int i=0; i < ui->songTable->rowCount(); i++) {
        QString origPath = ui->songTable->item(i,kPathCol)->data(Qt::UserRole).toString();
        if (filePath == origPath)
            return i;
    }
    return -1;
}

// ----------------------------------------------------------------------
void MainWindow::on_pitchSlider_valueChanged(int value)
{
    // qDebug() << "***** on_pitchSlider_valueChanged";

    cBass->SetPitch(value);
    currentPitch = value;
    QString plural;
    if (currentPitch == 1 || currentPitch == -1) {
        plural = "";
    }
    else {
        plural = "s";
    }
    QString sign = "";
    if (currentPitch > 0) {
        sign = "+";
    }

    if (sourceForLoadedSong == nullptr) {
        // not initialized yet, so just ignore
//        qDebug() << "sourceForLoadedSong not initialized yet...";
        return;
    }

    // The songTable is "the last pitch/tempo used on this song", so it is updated wherever the song was
    //   loaded from.  A song loaded from a playlist also updates that playlist's row (issue #1819).
    if ((sourceForLoadedSong == ui->playlist1Table && !relPathInSlot[0].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist2Table && !relPathInSlot[1].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist3Table && !relPathInSlot[2].startsWith("/tracks"))
        ) {
        // source was one of the playlists, so update this one playlist, too
        // first, find which playlist entry is the one that is loaded
        for (int i = 0; i < sourceForLoadedSong->rowCount(); i++) {
            if (sourceForLoadedSong->item(i, COLUMN_LOADED)->text() == "1") {
                // second, update the pitch in the playlist
                sourceForLoadedSong->item(i, COLUMN_PITCH)->setText(QString::number(currentPitch));

                // and mark the playlist modified ---------------
                int whichSlot = 0;
                if (sourceForLoadedSong == ui->playlist2Table) {
                    whichSlot = 1;
                } else if (sourceForLoadedSong == ui->playlist3Table) {
                    whichSlot = 2;
                }
                slotModified[whichSlot] = true; // this playlist was modified
                playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // 10 secs after last change, playlist will be written onto disk

                break; // and break out of the loop (because we found the one item we were looking for)
            }
        }
    }

    {
        // update the songTable, and all the palette slots containing Track Filters (which show the songTable's values)
        saveCurrentSongSettings();

        // and update the songTable, too
        ui->songTable->setSortingEnabled(false);
        int songRow = getSelectionRowForFilename(currentMP3filenameWithPath);
        if (songRow != -1)
        {
            ui->songTable->item(songRow, kPitchCol)->setText(QString::number(currentPitch)); // already trimmed()
        }
        ui->songTable->setSortingEnabled(true);

        // if the pitch changed, update it in all palette slots that have TRACK FILTERS that contain the currently loaded song
        //   NOTE: Only one track filter can match, because track filters are mutually exclusive...
        for (int i = 0; i < 3; i++) {
            QString rPath = relPathInSlot[i];
            QString rPath2 = rPath;
            rPath2.replace("/tracks", "");
            rPath2 = rPath2 + "/";

            QTableWidget *theTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
            QTableWidget *theTable = theTables[i];

            if (rPath.contains("/tracks/") &&
                currentMP3filenameWithPath.contains(rPath2)) {
                for (int j = 0; j < theTable->rowCount(); j++) {
                      if (theTable->item(j, COLUMN_PATH)->text() == currentMP3filenameWithPath) {
                        theTable->item(j, COLUMN_PITCH)->setText(QString::number(currentPitch)); // update pitch in palette slot table
                        break; // no need to look further, because only one item can match per track filter
                      }
                }
            }
        }
    }

    // special checking for playlist ------
    // if (targetNumber != "" && !loadingSong) {
    //     // THIS IS FOR THE LIGHT MODE SONGTABLE ONLY
    //     // current song is on a playlist, AND we're not doing the initial load
    //     // qDebug() << "current song is on playlist, and PITCH changed!" << targetNumber << loadingSong;
    //     markPlaylistModified(true); // turn ON the * in the status bar, because a playlist entry changed its tempo
    // }

    // update the label, too
    QString s = QString::number(value);
    if (value > 0) {
        s = "+" + s;
    }
    this->ui->pitchLabel->setText(s);

    showTempoPitchStatus();
}

// ----------------------------------------------------------------------
void MainWindow::Info_Volume(void)
{
}

// ----------------------------------------------------------------------
// Volume slider (0-100) --> the audio backend's volume (0-100), shared with Audition (issue #1817)
static int voltageLevelForVolumeSlider(int value)
{
    int voltageLevelToSet = static_cast<int>(100.0*pow(10.0,(((value*0.8)+20)/2.0 - 50)/20.0));
    if (value == 0) {
        voltageLevelToSet = 0;  // special case for slider all the way to the left (MUTE)
    }
    return(voltageLevelToSet);
}

void MainWindow::on_volumeSlider_valueChanged(int value)
{
    Q_UNUSED(value)

    // CODE SMELL TEST --------------
//     if (value < minimumVolume) {
// //        qDebug() << "volume too low, setting volume to:" << minimumVolume;
//         ui->volumeSlider->setValue(minimumVolume); // this will NOT recurse more than once
//     }

    int voltageLevelToSet = voltageLevelForVolumeSlider(value);
    cBass->SetVolume(voltageLevelToSet);     // now logarithmic, 0 --> 0.01, 50 --> 0.1, 100 --> 1.0 (values * 100 for the audio backend)
    currentVolume = static_cast<unsigned short>(value);    // this will be saved with the song (0-100)

//    Info_Volume();  // update the slider text

    // and update the volumeLabel (NOT via connect and lambda)
    QString s = QString::number(value);
    if (value == 100) {
        s = "MAX";
    } else if (value == 0) {
        s = "MIN";
    }
    this->ui->volumeLabel->setText(s);
    setProp(ui->volumeLabel,"volumeIsMin", value == 0);

    // -------------------------------
    if (value == 0) {
        ui->actionMute->setText("Un&mute");
    }
    else {
        ui->actionMute->setText("&Mute");
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_actionMute_triggered()
{
    if (ui->volumeSlider->value() != 0) {
        previousVolume = ui->volumeSlider->value();
        ui->volumeSlider->setValue(0);
        ui->actionMute->setText("Un&mute");
    }
    else {
        ui->volumeSlider->setValue(previousVolume);
        ui->actionMute->setText("&Mute");
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_tempoSlider_valueChanged(int value)
{
    // qDebug() << "on_tempoSlider_valueChanged:" << value;
    // same conversion Audition uses, so they agree (issue #1817)
    int newBASStempo = tempoPercentForSliderValue(tempoIsBPM, baseBPM, value);
    cBass->SetTempo(newBASStempo);
    if (tempoIsBPM) {
        // ui->tempoLabel->setText(QString::number(value) + " BPM (" + QString::number(newBASStempo) + "%)");
        ui->tempoLabel->setText(QString::number(value));
        fitTempoLabelFont();
    }
    else {
        ui->tempoLabel->setText(QString::number(value) + "%");
        fitTempoLabelFont();
    }

    QString tempoText = QString::number(value) + (tempoIsBPM ? "" : "%");

    if (sourceForLoadedSong == nullptr) {
        // not initialized yet, so just ignore
        //        qDebug() << "sourceForLoadedSong not initialized yet...";
        return;
    }

    // The songTable is "the last pitch/tempo used on this song", so it is updated wherever the song was
    //   loaded from.  A song loaded from a playlist also updates that playlist's row (issue #1819).
    if ((sourceForLoadedSong == ui->playlist1Table && !relPathInSlot[0].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist2Table && !relPathInSlot[1].startsWith("/tracks")) ||
        (sourceForLoadedSong == ui->playlist3Table && !relPathInSlot[2].startsWith("/tracks"))
        ) {
        // source was one of the playlists, so update this one playlist, too
        // first, find which playlist entry is the one that is loaded
        for (int i = 0; i < sourceForLoadedSong->rowCount(); i++) {
            if (sourceForLoadedSong->item(i, COLUMN_LOADED)->text() == "1") {
                // second, update the tempo in the playlist
                sourceForLoadedSong->item(i, COLUMN_TEMPO)->setText(tempoText);

                // and mark the playlist modified ---------------
                int whichSlot = 0;
                if (sourceForLoadedSong == ui->playlist2Table) {
                    whichSlot = 1;
                } else if (sourceForLoadedSong == ui->playlist3Table) {
                    whichSlot = 2;
                }
                slotModified[whichSlot] = true; // this playlist was modified
                playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // 10 secs after last change, playlist will be written onto disk

                break; // and break out of the loop (because we found the one item we were looking for)
            }
        }
    }

    {
        // update the songTable, and all the palette slots containing Track Filters (which show the songTable's values)
        saveCurrentSongSettings();

        // and update the songTable, too
        ui->songTable->setSortingEnabled(false);

        int songRow = getSelectionRowForFilename(currentMP3filenameWithPath);
        if (songRow != -1)
        {
            ui->songTable->item(songRow, kTempoCol)->setText(tempoText);
        }

        ui->songTable->setSortingEnabled(true);

        // if the tempo changed, update it in all palette slots that have TRACK FILTERS that contain the currently loaded song
        //   NOTE: Only one track filter can match, because track filters are mutually exclusive...
        for (int i = 0; i < 3; i++) {
            QString rPath = relPathInSlot[i];
            QString rPath2 = rPath;
            rPath2.replace("/tracks", "");
            rPath2 = rPath2 + "/";

            QTableWidget *theTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
            QTableWidget *theTable = theTables[i];

            if (rPath.contains("/tracks/") &&
                currentMP3filenameWithPath.contains(rPath2)) {
                for (int j = 0; j < theTable->rowCount(); j++) {
                      if (theTable->item(j, COLUMN_PATH)->text() == currentMP3filenameWithPath) {
                        theTable->item(j, COLUMN_TEMPO)->setText(tempoText); // update tempo in palette slot table
                        break; // no need to look further, because only one item can match per track filter
                      }
                }
            }
        }
    }

    ui->tempoLabel->setText(tempoText);
    fitTempoLabelFont();

    showTempoPitchStatus();
}

// ----------------------------------------------------------------------
QString MainWindow::position2String(int position, bool pad = false)
{
    int songMin = position/60;
    int songSec = position - 60*songMin;
    QString songSecString = QString("%1").arg(songSec, 2, 10, QChar('0')); // pad with zeros
    QString s(QString::number(songMin) + ":" + songSecString);

    // pad on the left with zeros, if needed to prevent numbers shifting left and right
    if (pad) {
        // NOTE: don't use more than 7 chars total, or Possum Sop (long) will cause weird
        //   shift left/right effects when the slider moves.
        switch (s.length()) {
            case 4:
                s = "   " + s; // 4 + 3 = 7 chars
                break;
            case 5:
                s = "  " + s;  // 5 + 2 = 7 chars
                break;
            default:
                break;
        }
    }

    return s;
}

void InitializeSeekBar(MySlider *seekBar)
{
    seekBar->setMinimum(0);
    seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // NOTE: TRICKY, counts on == below
    seekBar->setTickInterval(10);  // 10 seconds per tick
}

void SetSeekBarPositionWithoutValueChanged(QSlider *seekBar, int currentPos_i)
{
    seekBar->blockSignals(true); // setValue should NOT initiate a valueChanged()
    seekBar->setValue(currentPos_i);
    seekBar->blockSignals(false);
}

//void SetSeekBarNoSongLoaded(MySlider *seekBar)
void SetSeekBarNoSongLoaded(QSlider *seekBar)
{
    seekBar->setMinimum(0);
    seekBar->setValue(0);
//    seekBar->ClearMarkers();
}

// ----------------------------------------------------------------------
#define NEWINFOSEEKBAR

// update the text, and optionally move the slide to match cBass's current position
void MainWindow::Info_Seekbar(bool forceSlider)
{
    static bool in_Info_Seekbar = false;
    if (in_Info_Seekbar) {
        qDebug() << "info seekbar recursive return";
        return;
    }
    RecursionGuard recursion_guard(in_Info_Seekbar);

    if (!songLoaded) {
        SetSeekBarNoSongLoaded(ui->seekBarCuesheet);
        SetSeekBarNoSongLoaded(ui->seekBar);
        return;
    }

    cBass->StreamGetPosition();  // update cBass->Current_Position

    // float currentPos_f = static_cast<float>(cBass->Current_Position);
    int currentPos_i   = static_cast<int>(cBass->Current_Position);

    // UPDATE TEXT FIELDS --------------------------------
    int fileLen_i = static_cast<int>(cBass->FileLength);

    if (prefsManager.GetuseTimeRemaining()) {
        // time remaining in song
        ui->currentLocLabel_2->setText(position2String(fileLen_i - currentPos_i, true));  // pad on the left
        ui->currentLocLabel3->setText(position2String(fileLen_i - currentPos_i, true));  // pad on the left
    } else {
        // current position in song
        ui->currentLocLabel_2->setText(position2String(currentPos_i, true));              // pad on the left
        ui->currentLocLabel3->setText(position2String(currentPos_i, true));              // pad on the left
    }

    ui->timeSlash->setVisible(true);
    ui->songLengthLabel2->setText(position2String(fileLen_i));          // no padding, intentionally no prefix "/"

    // SINGING CALL SECTIONS ----------------------------------------------
    if (currentSongIsSinger || currentSongIsVocal) {
        double introLength = static_cast<double>(ui->seekBar->getIntroFrac()) * cBass->FileLength; // seconds
        double outroTime = static_cast<double>(ui->seekBar->getOutroFrac()) * cBass->FileLength; // seconds
        double outroLength = fileLen_i - outroTime;

        double anticipateSectionChange_sec = 2.5; // change singingCallSection indicator in warningLabel slightly before we actually get there

        if (cBass->isPaused()) {
            anticipateSectionChange_sec = 0.0; // override, if we're not playing
        }

        int section;
        if (currentPos_i + anticipateSectionChange_sec < introLength) {
            section = 0; // intro
        } else if (currentPos_i + anticipateSectionChange_sec > outroTime) {
            section = 8;  // tag
        } else {
            section = static_cast<int>(1.0 + 7.0*(((currentPos_i + anticipateSectionChange_sec) - introLength)/(fileLen_i-(introLength+outroLength))));
            if (section > 8 || section < 0) {
                section = 0; // needed for the time before fields are fully initialized
            }
        }

        QStringList sectionName;
        sectionName << "Intro" << "Opener" << "Figure 1" << "Figure 2"
                    << "Break" << "Figure 3" << "Figure 4" << "Closer" << "Tag";

        // if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING && (currentSongIsSinger || currentSongIsVocal)) {
        if (currentSongIsSinger || currentSongIsVocal) {
            // if singing call OR called, then tell the clock to show the section type
            ui->theSVGClock->setSingingCallSection(sectionName[section]);
        } else {
            // else tell the clock that there isn't a section type
            ui->theSVGClock->setSingingCallSection("");
        }

       // qDebug() << "currentPos:" << currentPos_i << ", fileLen: " << fileLen_i
       //          << "outroFrac:" << ui->seekBar->getOutroFrac()
       //          << "outroTime:" << outroTime
       //          << "introLength:" << introLength
       //          << "outroLength:" << outroLength
       //          << "section: " << section
       //          << "sectionName[section]: " << sectionName[section];

    } else {
        // ui->warningLabel->setText(""); // not a singing call
        ui->theSVGClock->setSingingCallSection("");
    }

    // FLASHCALLS ------------------------------------------------------
    int flashCallEverySeconds = prefsManager.Getflashcalltiming().toInt();
    if (currentPos_i % flashCallEverySeconds == 0 && currentPos_i != 0) {
        // Now pick a new random number, but don't pick the same one twice in a row.
        // TODO: should really do a permutation over all the allowed calls, with no repeats
        //   but this should be good enough for now, if the number of calls is sufficiently
        //   large.
        randomizeFlashCall();
    }

    if (flashCalls.length() != 0) {
        // if there are flash calls on the list, then Flash Calls are enabled.
        if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING && (currentSongIsPatter || currentSongIsUndefined)) { // FLASH calls enabled if Patter OR Unknown type
             // if playing, and Patter type
             // TODO: don't show any random calls until at least the end of the first N seconds
             setNowPlayingLabelWithColor(flashCalls[randCallIndex], true);

             flashCallsVisible = true;
         } else {
             // flash calls on the list, but not playing, or not patter
             if (flashCallsVisible) {
                 // if they were visible, they're not now
                 setNowPlayingLabelWithColor(currentSongTitle);

                 flashCallsVisible = false;
             }
         }
    } else {
        // no flash calls on the list
        if (flashCallsVisible) {
            // if they were visible, they're not now
            setNowPlayingLabelWithColor(currentSongTitle);

            flashCallsVisible = false;
        }
    }

    // FORCIBLY MOVE THE SLIDER ----------------------------------------
    if (forceSlider) {
        // force the sliders to reflect current position in the song ----------------
        SetSeekBarPositionWithoutValueChanged(ui->seekBarCuesheet, currentPos_i); // don't generate a ValueChanged event
        // SetSeekBarPositionWithoutValueChanged(ui->seekBar, currentPos_i);     // don't generate a ValueChanged event
        // qDebug() << "Info_Seekbar needs to be moved to:" << currentPos_i;
        ui->seekBar->setValue(currentPos_i);

        // and do auto-scroll -------------------
        int minScroll = ui->textBrowserCueSheet->verticalScrollBar()->minimum();
        int maxScroll = ui->textBrowserCueSheet->verticalScrollBar()->maximum();
        int maxSeekbar = ui->seekBar->maximum();  // NOTE: minSeekbar is always 0
        double fracSeekbar = static_cast<double>(currentPos_i)/static_cast<double>(maxSeekbar);
        double targetScroll = 1.08 * fracSeekbar * (maxScroll - minScroll) + minScroll;  // FIX: this is heuristic and not right yet

        if (cuesheetIsTwoColumnRendered) {
            // 2-column view (#1650): the two halves of the cuesheet are side by side, so
            //   scroll down the LEFT column during the first part of the song, then jump
            //   back to the top when singing crosses into the RIGHT column (a "page turn").
            //   NOTE: no 1.08 fudge factor here; that would make the page turn too early.
            double columnFrac = -1.0;

            if (cuesheetTotalSections > 0) {
                // section-structured cuesheet whose split is on a section header: the n
                //   64-beat sections span the time between the Intro and Outro markers, and
                //   column 2 starts at section k+1. Turn the page 2 seconds before that
                //   section starts, i.e. about halfway through the last sung line of column 1.
                double introSec = static_cast<double>(ui->seekBar->getIntroFrac()) * cBass->FileLength;
                double outroSec = static_cast<double>(ui->seekBar->getOutroFrac()) * cBass->FileLength;
                double k = static_cast<double>(cuesheetSectionsBeforeSplit);
                double n = static_cast<double>(cuesheetTotalSections);
                double crossoverSec = introSec + (k/n) * (outroSec - introSec) - 2.0;
                if (outroSec - introSec > 60.0 &&      // sanity check: the sections never fit in less than a minute
                    crossoverSec - introSec > 5.0) {   // and column 1 must take a meaningful amount of time
                    double t = static_cast<double>(currentPos_i);
                    columnFrac = (t < crossoverSec) ? (t - introSec)    / (crossoverSec - introSec)
                                                    : (t - crossoverSec) / (outroSec - crossoverSec);
                    columnFrac = qBound(0.0, columnFrac, 1.0);
                } // else: bogus intro/outro markers, fall through to the sung-line estimate
            }

            if (columnFrac < 0.0) {
                // non-canonical cuesheet: cuesheetTwoColumnCrossoverFrac = the fraction of the
                //   song at which singing crosses into column 2, estimated by counting sung
                //   lines (guaranteed to be in [0.1, 0.9], so no divide-by-zero)
                double F = qBound(0.0, fracSeekbar, 1.0);
                columnFrac = (F < cuesheetTwoColumnCrossoverFrac)
                                 ? F / cuesheetTwoColumnCrossoverFrac
                                 : (F - cuesheetTwoColumnCrossoverFrac) / (1.0 - cuesheetTwoColumnCrossoverFrac);
            }

            targetScroll = columnFrac * (maxScroll - minScroll) + minScroll;
        }

        // NOTE: only auto-scroll when the lyrics are LOCKED (if not locked, you're probably editing).
        //   AND you must be playing.  If you're not playing, we're not going to override the InfoBar position.
        if (effectiveAutoScroll() &&
                !ui->pushButtonEditLyrics->isChecked() &&
                cBass->currentStreamState() == BASS_ACTIVE_PLAYING &&
                !lyricsForDifferentSong) {
            // lyrics scrolling at the same time as the InfoBar
            ui->textBrowserCueSheet->verticalScrollBar()->setValue(static_cast<int>(targetScroll));
        }
    }
}


// --------------------------------1--------------------------------------

// blame https://stackoverflow.com/questions/4065378/qt-get-children-from-layout
bool isChildWidgetOfAnyLayout(QLayout *layout, QWidget *widget)
{
   if (layout == nullptr || widget == nullptr)
      return false;

   if (layout->indexOf(widget) >= 0)
      return true;

   for (const auto &o : layout->children())
   {
      if (isChildWidgetOfAnyLayout(dynamic_cast<QLayout*>(o),widget))
         return true;
   }

   return false;
}

void setVisibleWidgetsInLayout(QLayout *layout, bool visible)
{
   if (layout == nullptr)
      return;

   QWidget *pw = layout->parentWidget();
   if (pw == nullptr)
      return;

   for (const auto &w : pw->findChildren<QWidget*>())
   {
      if (isChildWidgetOfAnyLayout(layout,w))
          w->setVisible(visible);
   }
}

bool isVisibleWidgetsInLayout(QLayout *layout)
{
   if (layout == nullptr)
      return false;

   QWidget *pw = layout->parentWidget();
   if (pw == nullptr)
      return false;

   for (const auto &w : pw->findChildren<QWidget*>())
   {
      if (isChildWidgetOfAnyLayout(layout,w))
          return w->isVisible();
   }
   return false;
}


void MainWindow::setCueSheetAdditionalControlsVisible(bool visible)
{
    setVisibleWidgetsInLayout(ui->verticalLayoutCueSheetAdditional, visible);
}

bool MainWindow::cueSheetAdditionalControlsVisible()
{
    return isVisibleWidgetsInLayout(ui->verticalLayoutCueSheetAdditional);
}

// --------------------------------1--------------------------------------


double timeToDouble(const QString &str, bool *ok)
{
    double t = -1;
    static QRegularExpression regex = QRegularExpression("((\\d+)\\:)?(\\d+(\\.\\d+)?)");
    QRegularExpressionMatch match = regex.match(str);
    if (match.hasMatch())
    {
        t = match.captured(3).toDouble(ok);
        if (*ok)
        {
            if (match.captured(2).length())
            {
                t += 60 * match.captured(2).toDouble(ok);
            }
        }
    }
//    qDebug() << "timeToDouble: " << str << ", out: " << t;
    return t;
}


void MainWindow::on_pushButtonClearTaughtCalls_clicked()
{
    QString danceProgram(ui->comboBoxCallListProgram->currentText());

    QMessageBox msgBox;
    msgBox.setText("Do you really want to clear all calls taught for the " + danceProgram + " dance program for the current session?");
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
    msgBox.setDefaultButton(QMessageBox::Yes);
    int ret = msgBox.exec();

    if (ret == QMessageBox::Yes) {
        songSettings.clearTaughtCalls(danceProgram);
        on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex());
    }
}

// --------------------------------1--------------------------------------
void MainWindow::getCurrentPointInStream(double *pos, double *len) {
    double position, length;

//    if (cBass->Stream_State == BASS_ACTIVE_PLAYING) {
    if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
        // if we're playing, this is accurate to sub-second.
        cBass->StreamGetPosition(); // snapshot the current position
        position = cBass->Current_Position;
        length = cBass->FileLength;  // always use the value with maximum precision

    } else {
        // if we're NOT playing, this is accurate to the second.  (This should be fixed!)
        position = static_cast<double>(ui->seekBarCuesheet->value());
        length = ui->seekBarCuesheet->maximum();
    }

    // return values
    *pos = position;
    *len = length;
}

// --------------------------------1--------------------------------------
void MainWindow::on_pushButtonSetIntroTime_clicked()
{
    double position, length;
    getCurrentPointInStream(&position, &length);
//    qDebug() << "MainWindow::on_pushButtonSetIntroTime_clicked: " << position << length;

    QTime currentOutroTime = ui->dateTimeEditOutroTime->time();
    double currentOutroTimeSec = 60.0*currentOutroTime.minute() + currentOutroTime.second() + currentOutroTime.msec()/1000.0;
    position = fmax(0.0, fmin(position, static_cast<int>(currentOutroTimeSec)-6) );

    // snap to nothing/bar/beat, depending on current snap setting --------
    unsigned char granularity = GRANULARITY_NONE;
    if (ui->actionNearest_Beat->isChecked()) {
        granularity = GRANULARITY_BEAT;
    } else if (ui->actionNearest_Measure->isChecked()) {
        granularity = GRANULARITY_MEASURE;
    }

    position = cBass->snapToClosest(position, granularity);

    if (position < 0) {
        qDebug() << "***** on_pushButtonSetIntroTime_clicked: snap failed, turning off snapping!";
        // ui->actionDisabled->setChecked(true); // turn off snapping
        position *= -1; // and make it positive
    }

    // set in ms
    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    ui->startLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    // set in fractional form
    double frac = position/length;
    ui->seekBarCuesheet->SetIntro(frac);  // after the events are done, do this.

    ui->seekBar->setIntro(frac);
    ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)

    Qt::KeyboardModifiers modifiers = QGuiApplication::keyboardModifiers();

    if (modifiers & Qt::ShiftModifier) {
        // SHIFT-[ also sets the end point of the loop to:
        //   singer: position + 7 * 64 beats = 448 beats later

        // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
        //                      songTypeNamesForCalled.contains(currentSongType);

        bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

        // qDebug() << "on_pushButtonSetIntroTime_clicked(): isSingingCall = " << isSingingCall;

        if (!isSingingCall) {
            qDebug() << "***** INFO: We have not implemented SHIFT-[ for Patter yet.";
            return;  // we're done here.
        }

        double outroPosition;
        outroPosition = cBass->snapToClosest(position + (7 * 64 * (60.0/baseBPM)), granularity); // Always 7 sections of 64 beats in a singer
                                                                                                 //  If it's a weird singer that's different, don't use this feature.

        if (outroPosition < 0) {
            qDebug() << "***** setting outroPosition: snap failed, turning off snapping!";
            outroPosition *= -1; // and make it positive
        }

        // qDebug() << "SETTING THE OUTRO POSITION BECAUSE THIS IS A SINGING CALL! " << baseBPM << outroPosition;

        // set in ms
        ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroPosition+0.5))); // milliseconds
        ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroPosition+0.5))); // milliseconds
        // set in fractional form
        double frac = outroPosition/length;
        ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

        // qDebug() << "pushButtonSetIntro:" << frac;
        ui->seekBar->setOutro(frac);
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

        on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    }
}

// --------------------------------1--------------------------------------
void MainWindow::on_pushButtonSetOutroTime_clicked()
{
    double position, length;
    getCurrentPointInStream(&position, &length);
//    qDebug() << "MainWindow::on_pushButtonSetOutroTime_clicked: " << position << length;

    QTime currentIntroTime = ui->dateTimeEditIntroTime->time();
    double currentIntroTimeSec = 60.0*currentIntroTime.minute() + currentIntroTime.second() + currentIntroTime.msec()/1000.0;
    position = fmin(length, fmax(position, static_cast<int>(currentIntroTimeSec)+6) );

    // snap to nothing/bar/beat, depending on current snap setting --------
    //   this call dups that of setIntroTimeClicked above, in case we need to snap in and out points separately
    //   so I am intentionally NOT putting this into getCurrentPointInStream() right now...
    unsigned char granularity = GRANULARITY_NONE;
    if (ui->actionNearest_Beat->isChecked()) {
        granularity = GRANULARITY_BEAT;
    } else if (ui->actionNearest_Measure->isChecked()) {
        granularity = GRANULARITY_MEASURE;
    }

    position = cBass->snapToClosest(position, granularity);

    if (position < 0) {
//        qDebug() << "on_pushButtonSetOutroTime_clicked: snap failed, turning off snapping!";
        ui->actionDisabled->setChecked(true); // turn off snapping
        position *= -1; // and make it positive
    }

    // set in ms
    ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position+0.5))); // milliseconds
    // set in fractional form
    double frac = position/length;
    ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

    // qDebug() << "pushButtonSetOutro:" << frac;
    ui->seekBar->setOutro(frac);
    ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
}

// --------------------------------1--------------------------------------
void MainWindow::on_seekBarCuesheet_valueChanged(int value)
{
    // qDebug() << "*** on_seekBarCuesheet_valueChanged" << value;
    cBass->StreamSetPosition(value);
    Info_Seekbar(false);
}

// ----------------------------------------------------------------------
void MainWindow::on_seekBar_sliderMoved(int value)
{
    // These must happen in this order.
    // qDebug() << "*** on seekBar sliderMoved" << value;
    cBass->StreamSetPosition(value);
    Info_Seekbar(false);
}

// ----------------------------------------------------------------------
void MainWindow::on_seekBar_valueChanged(int value)
{
    Q_UNUSED(value)
}

// ----------------------------------------------------------------------
void MainWindow::on_actionLoop_triggered()
{
    on_loopButton_toggled(ui->actionLoop->isChecked());
}

// ----------------------------------------------------------------------
void MainWindow::on_UIUpdateTimerTick(void)
{
    if (!mainWindowReady) {
        return;
    }

    // NOTE: mp3Results is written by processOneFile() on the thread pool, under this same lock.
    //   Reading it here on the main thread without taking the lock was a data race on a QMap.
    mp3ResultsLock.lock();
    int xx = mp3Results.size();
    mp3ResultsLock.unlock();

    int outOf = mp3FilenamesToProcess.size();
    if (xx < outOf) {
        // xx is how many are DONE, but the status bar counts the song we're WORKING ON, so that
        //   2 songs read "1/2" then "2/2" rather than "0/2" then "1/2" and out -- the old version
        //   never showed the last song at all, because reaching outOf takes the else branch below.
        ui->statusBar->showMessage(QString("Calculating section info: " + QString::number(xx + 1) + "/" + QString::number(outOf)));
    } else {
        int n = QThread::idealThreadCount();
        if (QThreadPool::globalInstance()->maxThreadCount() < QThread::idealThreadCount()) {
            ui->statusBar->showMessage("");
            // qDebug() << "back to " << n << " threads";
            QThreadPool::globalInstance()->setMaxThreadCount(n); // allow use of all threads again

            ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case we now have section info on the loaded song, only update ONCE
        }
    }

    // This is called once per second, to update the seekbar and associated dynamic text

//    qDebug() << "VERTICAL SCROLL VALUE: " << ui->textBrowserCueSheet->verticalScrollBar()->value();

    Info_Seekbar(true);
    
    // update the session coloring analog clock
    QTime time = QTime::currentTime();
    int theType = NONE;
//    qDebug() << "Stream_State:" << cBass->Stream_State; //FIX
//    if (cBass->Stream_State == BASS_ACTIVE_PLAYING) {
    uint32_t Stream_State = cBass->currentStreamState();
    
    // Update Now Playing info when state changes, and less frequently during playback  
    static uint32_t lastStreamState = 0;
    static int nowPlayingUpdateCounter = 0;
    
    bool stateChanged = (Stream_State != lastStreamState);
    lastStreamState = Stream_State;
    
    if (songLoaded && (Stream_State == BASS_ACTIVE_PLAYING || Stream_State == BASS_ACTIVE_PAUSED || Stream_State == BASS_ACTIVE_STOPPED)) {
        // Update immediately if state changed (play/pause/stop)
        if (stateChanged) {
            // printf("Stream state changed from %u to %u, updating Now Playing immediately\n", lastStreamState, Stream_State);
            updateNowPlayingMetadata();
            nowPlayingUpdateCounter = 0;
        }
        // Update periodically during playback for position updates (every 10 seconds)
        else if (Stream_State == BASS_ACTIVE_PLAYING) {
            nowPlayingUpdateCounter++;
            if (nowPlayingUpdateCounter >= 10) {
                // printf("Periodic Now Playing update during playback\n");
                updateNowPlayingMetadata();
                nowPlayingUpdateCounter = 0;
            }
        }
    }
    
    if (Stream_State == BASS_ACTIVE_PLAYING) {
        // if it's currently playing (checked once per second), then color this segment
        //   with the current segment type
        if (currentSongIsPatter || currentSongIsUndefined) { // undefined songs are treated as patter
            theType = PATTER;
        }
        else if (currentSongIsSinger) {
            theType = SINGING;
        }
        else if (currentSongIsVocal) {
            theType = SINGING_CALLED;
        }
        else if (currentSongIsExtra) {
            theType = XTRAS;
        }
        else {
            theType = NONE;
        }

        ui->theSVGClock->breakLengthAlarm = false;  // if playing, then we can't be in break
//    } else if (cBass->Stream_State == BASS_ACTIVE_PAUSED) {
    } else if (Stream_State == BASS_ACTIVE_PAUSED || Stream_State == BASS_ACTIVE_STOPPED) {  // TODO: Check to make sure it doesn't mess up X86.
        // if we paused due to FADE, for example...
        // FIX: this could be factored out, it's used twice.
        ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY
        // ui->actionPlay->setText("Play");
        // qDebug() << "updateTimerTick: " << currentSongTitle;
        setNowPlayingLabelWithColor(currentSongTitle);

#ifdef USE_JUCE
        // JUCE ---------
        // if (paramThresh) {
            // qDebug() << "THRESHOLD: " << paramThresh->getValue()
            //          << paramThresh->getCurrentValueAsText().toStdString();
        // }
#endif
    }

#ifndef DEBUGCLOCK
    ui->theSVGClock->setSegment(static_cast<unsigned int>(time.hour()),
                                static_cast<unsigned int>(time.minute()),
                                static_cast<unsigned int>(time.second()),
                                static_cast<unsigned int>(theType));  // always called once per second

#else
    ui->theSVGClock->setSegment(static_cast<unsigned int>(time.minute()),
                            static_cast<unsigned int>(time.second()),
                            0,
                            static_cast<unsigned int>(theType));  // always called once per second
#endif

    // ------------------------
    // Sounds associated with Tip and Break Timers (one-shots)
    newTimerState = ui->theSVGClock->currentTimerState;

    if ((newTimerState & THIRTYSECWARNING)&&!(oldTimerState & THIRTYSECWARNING)) {
        // one-shot transition to 30 second warning
        if (tipLength30secEnabled) {
            playSFX("thirty_second_warning");  // play this file (once), if warning enabled and we cross T-30 boundary
        }
    }

    if ((newTimerState & LONGTIPTIMEREXPIRED) && !(oldTimerState & LONGTIPTIMEREXPIRED)) {
        // one-shot transition to Long Tip
        //  2 => visual indicator only
        //  3 => long_tip sound
        //  4 => play "1.*.mp3", the first item in the user-provided soundfx list
        //  ...
        //  11 => play "8.*.mp3", the 8th item in the user-provided soundfx list
//        qDebug() << "tipLengthAlarmAction:" << tipLengthAlarmAction;
        switch (tipLengthAlarmAction) {
            case 2:
                break;  // visual indicator only
            case 3:
                playSFX("long_tip");
                break;
            default:
                playSFX(QString::number(tipLengthAlarmAction-3));
                break;
        }
    }

    if ((newTimerState & BREAKTIMEREXPIRED) && !(oldTimerState & BREAKTIMEREXPIRED)) {
        // one-shot transition to End of Break
        //  2 => visual indicator only
        //  3 => break_over sound
        //  4 => play "1.*.mp3", the first item in the user-provided soundfx list
        //  ...
        //  11 => play "8.*.mp3", the 8th item in the user-provided soundfx list
//        qDebug() << "breakLengthAlarmAction:" << tipLengthAlarmAction;
        switch (breakLengthAlarmAction) {
            case 2:
                break;
            case 3:
                playSFX("break_over");
                break;
            default:
                playSFX(QString::number(breakLengthAlarmAction-3));
                break;
        }
    }
    oldTimerState = newTimerState;

    // check for Audio Device changes, and set UI status bar, if there's a change
    if ((cBass->currentAudioDevice != lastAudioDeviceName)||(lastAudioDeviceName == "")) {
//        qDebug() << "NEW CURRENT AUDIO DEVICE: " << cBass->currentAudioDevice;
        lastAudioDeviceName = cBass->currentAudioDevice;
        microphoneStatusUpdate();  // now also updates the audioOutputDevice status
//        ui->statusBar->showMessage("Audio output: " + lastAudioDeviceName);
    }

    // figure out which club's event we are in, once per minute (issue #1721)
    {
        int currentMinuteInHour = time.minute();
        if ((currentMinuteInHour != lastMinuteInHour) || (lastSessionID < 0)) { // or cached sessionID is invalid
            // this code is executed once per minute, we're now in a new minute
            int clubID = kClubNone;
            int currentSessionID = songSettings.currentSessionIDByClubs(QDateTime::currentDateTime(), &clubID);   // the session named after the club whose event is on
            bool clubChanged = clubForAges.setAutomatic(clubID);   // also ends a choice from the Clubs menu
            if (currentSessionID != lastSessionID || clubChanged) {
                // only happens at event boundaries, so update the Age and Recent columns
                applyClubForAges();                    // Age and Recent come from this club's events (or Other)
                setCurrentSessionId(currentSessionID); // save it in songSettings: plays and taught-on dates are still recorded by session
                populateMenuSessionOptions(); // update the Clubs menu with whatever is checked now
                reloadSongAges();
                on_comboBoxCallListProgram_currentIndexChanged(ui->comboBoxCallListProgram->currentIndex());
                lastSessionID = currentSessionID;
                currentSongSecondsPlayed = 0; // reset the counter, because this is a new session
                currentSongSecondsPlayedRecorded = false; // not reported yet, because this is a new session
                microphoneStatusUpdate(); // the "Club: ..." in the status bar
            }
            lastMinuteInHour = currentMinuteInHour;
        }
    }

    if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
            currentSongSecondsPlayed++;  // goes from 0 to Inf, but only increments if we're playing
            // qDebug() << "currentSongSecondsPlayed:" << currentSongSecondsPlayed;
    }

    if (!currentSongSecondsPlayedRecorded && (currentSongSecondsPlayed >= 1)) { // GEMA compliance is 15 seconds
        // using 1 second here so that the Recent column is always saved, if playback was >= 1 second
        if (!ui->actionDon_t_Save_Plays->isChecked())
        {
            // qDebug() << "actionDon_t_Save_Plays was NOT checked.";
            // marking song "played", because it's been 15 or more seconds of playback in this session
            // qDebug() << "Marking PLAYED:" << currentMP3filename << " in session" << lastSessionID;
            songSettings.markSongPlayed(currentMP3filename, currentMP3filenameWithPath);  // this call is session-aware
            currentSongSecondsPlayedRecorded = true; // not reported yet, because this is a new session

            // now update the songTable because we have now "played" the song
            int row = getSelectionRowForFilename(currentMP3filenameWithPath);
            if (row != -1)
            {
                pathsOfCalledSongs.insert(ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString());
                // ((SongTitleLabel *)(ui->songTable->cellWidget(row,kTitleCol)))->setSongUsed(true);

                // Only update Age, Recent and Date Last Played when this play counts for the club
                //   currently shown (issue #1831).
                const QDateTime now = QDateTime::currentDateTime();
                if (songSettings.playCountsForCurrentClub(now.toUTC()))
                {
                    // update songTable with Recent * and Age 0, because it's been played!
                    ui->songTable->item(row, kAgeCol)->setText("0");
                    ui->songTable->item(row, kAgeCol)->setTextAlignment(Qt::AlignCenter);

                    ui->songTable->item(row, kRecentCol)->setText(ageToRecent("0"));
                    ui->songTable->item(row, kRecentCol)->setTextAlignment(Qt::AlignCenter);

                    // Last, because with sorting on this can move the row, and row is not used again.
                    setDateLastPlayedCell(row, now,
                                          ui->songTable->item(row, kAgeCol)->foreground());  // issue #1783
                }
            }
        }
    }
}

// ----------------------------------------------------------------------
void MainWindow::on_vuMeterTimerTick(void)
{
    double currentVolumeSlider = ui->volumeSlider->value();
    int levelR      = cBass->StreamGetVuMeterR();        // do not reset peak detector
    int levelL_mono = cBass->StreamGetVuMeterL_mono();   // get AND reset peak detector
    
#ifdef USE_JUCE
    // Update FX button LED based on LoudMax parameters
    if (loudMaxPlugin != nullptr) {
        float thresh = loudMaxPlugin->getHostedParameter(0)->getValue(); // Thresh parameter
        float output = loudMaxPlugin->getHostedParameter(1)->getValue(); // Output parameter
        bool isActive = (thresh != 1.0f || output != 1.0f); // 1.0 = 0dB
        // qDebug() << "vu says:" << thresh << output;
        updateFXButtonLED(isActive);
    } else {
        updateFXButtonLED(false);
    }
#endif

    // levelL_mono = 32768.0; // DEBUG DEBUG DEBUG

    double levelL_monof = (currentVolumeSlider/100.0)*levelL_mono/32768.0;
    double levelRf      = (currentVolumeSlider/100.0)*levelR/32768.0;

    bool isMono = cBass->GetMono();

    // TODO: iff music is playing.
    QString currentTabName = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
    if (currentTabName == "Music") {
        ui->vuMeter->levelChanged(levelL_monof, levelRf, isMono);  // 10X/sec, update the vuMeter
    }
}


// --------------
// Asks what to do about an unsaved 'Untitled playlist' that is about to be REPLACED by something else
//   being loaded into its slot.  Returns false iff the user cancelled (so don't replace it).
// NOTE: this is no longer called at quit time, or when the music directory changes.  In both of those
//   cases the Untitled playlist is autosaved and comes back by itself, so there's nothing to ask about.
bool MainWindow::maybeSavePlaylist(int whichSlot) {
    if (!slotModified[whichSlot]) {
        // slot has not been modified
//        qDebug() << "SLOT HAS NOT BEEN MODIFIED" << whichSlot;
        return true; // all is well
    }

    if (relPathInSlot[whichSlot] != "") {
        // slot has a named something in it
//        qDebug() << "SLOT HAS A NAMED SOMETHING IN IT" << whichSlot << relPathInSlot[whichSlot];
        return true; // all is well
    }

    QMessageBox msgBox;
    msgBox.setText(QString("The 'Untitled playlist' in slot ") + QString::number(whichSlot + 1) + " has been modified.");
    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setInformativeText("It will be replaced by what you're loading into that slot. Do you want to save your changes first?");
    msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    msgBox.setDefaultButton(QMessageBox::Save);
    int ret = msgBox.exec();

    switch (ret) {

        case QMessageBox::Save:
            saveSlotAsPlaylist(whichSlot); // Save As it gives it a name
            return true; // all is well

        case QMessageBox::Cancel:
            //            qDebug() << "User clicked CANCEL, returning FALSE";
            return false; // STOP THE QUIT!

        default:
            //            qDebug() << "DEFAULT (DISCARD)";
            deleteUntitledSlotCache(whichSlot); // user threw it away on purpose, so don't restore it later (issue #1688)
            break;
    }

    //    qDebug() << "RETURNING TRUE, ALL IS WELL.";
    return true;
}

// --------------
// Issue #1558: Restore splitter sizes after window is shown and layout is fully calculated
// This ensures that with large fonts, the layout has been properly computed before
// we apply saved splitter sizes, avoiding minimum size constraint conflicts
void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event); // Call base class implementation first

    if (!splittersRestored) {
        splittersRestored = true;

        // Use singleShot to defer restoration until after the event loop processes the show event
        // and the layout is fully calculated (Issue #1558)
        QTimer::singleShot(0, [this]{
            // MUSIC TAB VERTICAL SPLITTER IS PERSISTENT ---------
            QString sizesStr = prefsManager.GetMusicTabVerticalSplitterPosition();
            //sizesStr = "";  // DEBUG ONLY
            // qDebug() << "prefsManager Vertical sizes: " << sizesStr;
            QList<int> sizes;
            if (!sizesStr.isEmpty())
            {
                // override the current sizes with the previously saved sizes
                for (const QString &sizeStr : sizesStr.split(","))
                {
                    sizes.append(sizeStr.toInt());
                }
            } else {
                sizes.append(1000);
                sizes.append(4000);
            }
            // qDebug() << "    Music Tab Vertical splitter using: " << sizes;
            ui->splitterMusicTabVertical->setSizes(sizes);

            // MUSIC TAB HORIZONTAL SPLITTER IS PERSISTENT ---------
            sizesStr = prefsManager.GetMusicTabHorizontalSplitterPosition();
            // sizesStr = "";  // DEBUG ONLY
            // qDebug() << "prefsManager Horizontal sizes: " << sizesStr;
            sizes.clear();
            if (!sizesStr.isEmpty())
            {
                // override the current sizes with the previously saved sizes
                for (const QString &sizeStr : sizesStr.split(","))
                {
                    sizes.append(sizeStr.toInt());
                }
            } else {
                sizes.append(1000);
                sizes.append(3000);
            }
            // qDebug() << "    Music Tab Horizontal splitter using: " << sizes;
            ui->splitterMusicTabHorizontal->setSizes(sizes);
        });
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Work around bug: https://codereview.qt-project.org/#/c/125589/
    if (closeEventHappened) {
        event->accept();
        return;
    }

    // Flush any slot changes that the playlistSlotWatcherTimer hasn't gotten around to writing yet.
    // NOTE: we do NOT ask the user what to do about an unsaved 'Untitled playlist' anymore.  It gets
    //   autosaved here, and restored into the same slot at next app start, so there is nothing to lose
    //   and nothing to ask about.  If the user wants it gone they can clear the slot, and if they want
    //   it kept under a real name they can Save As... (issue #1688)
    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        if (slotModified[i]) {
            saveSlotNow(i);
        }
    }

    if (!maybeSaveCuesheet(3)) {
        //        qDebug() << "closeEvent ignored, because user cancelled.";
        event->ignore();
        return;
    }

    closeEventHappened = true;

    if (/* DISABLES CODE */ (true)) {
        on_actionAutostart_playback_triggered();  // write AUTOPLAY setting back
        event->accept();  // OK to close, if user said "OK" or "SAVE"
        saveCurrentSongSettings();

        // Guard against accessing UI widgets during early startup/shutdown
        if (ui && ui->splitterSDTabVertical && ui->splitterSDTabHorizontal &&
            ui->splitterMusicTabVertical && ui->splitterMusicTabHorizontal) {
            {
                // SAVE SD TAB VERTICAL SPLITTER SIZES ----------
                QList<int> sizes = ui->splitterSDTabVertical->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetSDTabVerticalSplitterPosition(sizeStr);
        }        

        {
            // SAVE SD TAB HORIZONTAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterSDTabHorizontal->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetSDTabHorizontalSplitterPosition(sizeStr);
        }

        {
            // SAVE MUSIC TAB VERTICAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterMusicTabVertical->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetMusicTabVerticalSplitterPosition(sizeStr);
        }

        {
            // SAVE MUSIC TAB HORIZONTAL SPLITTER SIZES ----------
            QList<int> sizes = ui->splitterMusicTabHorizontal->sizes();
            QString sizeStr("");
            for (int s : sizes)
            {
                if (sizeStr.length())
                {
                    sizeStr += ",";
                }
                QString sstr(QString("%1").arg(s));
                sizeStr += sstr;
            }
            prefsManager.SetMusicTabHorizontalSplitterPosition(sizeStr);
        }
        }

        // as per http://doc.qt.io/qt-5.7/restoring-geometry.html
        prefsManager.MySettings.setValue("lastCuesheetSavePath", lastCuesheetSavePath);
        prefsManager.MySettings.setValue("geometry", saveGeometry());
        prefsManager.MySettings.setValue("windowState", saveState());

        // Tear the web views down HERE, by hand, while the event loop is still running and the
        //   QtWebEngine render/GPU processes are all still alive. (In the WKWebView build there
        //   are no such processes, but deleting the views here is harmless and keeps one path.)
        //
        // If they are left to the widget tree instead, ~QWebEngineView runs from
        //   QObjectPrivate::deleteChildren() inside ~MainWindow, long after the event loop has
        //   stopped and after QtWebEngine has shut its subprocesses down. Destroying a view then
        //   makes the compositor call ReleaseLayerTreeFrameSink(), which does a SYNCHRONOUS
        //   Finish() on the GPU command buffer -- a mojo round trip to a GPU process that no
        //   longer exists. The reply never arrives and the main thread blocks in mach_msg
        //   forever: a hang at quit, not a crash. (Issue #1686)
        //
        // deleteLater() would be wrong here: it would just defer the same destructor back out to
        //   the very shutdown phase we are trying to get away from. These have to go now.
        for (SDWebView *view : std::as_const(webViews)) {
            delete view;  // removes itself from its parent tab/layout on the way out
        }
        webViews.clear();

        QMainWindow::closeEvent(event);
    }
    else {
        event->ignore();  // do not close, if used said "CANCEL"
        closeEventHappened = false;
    }
}

// ------------------------------------------------------------------------------------------
void MainWindow::aboutBox()
{
    QMessageBox msgBox;
#if defined(Q_OS_MAC)
    // as of Qt6.5, links and rich text no longer work in QMessageBoxes
    msgBox.setText("<h2>SquareDesk, V" + QString(VERSIONSTRING) + QString(" (Qt") + QString(QT_VERSION_STR) + QString(")</h2>"));
    msgBox.setText(QString("<p><h2>SquareDesk, V") + QString(VERSIONSTRING) + QString(" (Qt") + QString(QT_VERSION_STR) + QString(")") + QString("</h2>") +
                   QString("<p>Visit our website at <a href=\"http://squaredesk.net\">squaredesk.net</a></p>") +
                   QString("Uses: ") +
                   QString("<a href=\"https://www.tamtwirlers.org/taminations\">Taminations</a>, ") +
                   QString("<a href=\"http://www.lynette.org/sd\">sd</a>, ") +
                   QString("<a href=\"https://github.com/yshurik/qpdfjs\">qpdfjs</a>, ") +
                   QString("<a href=\"https://juce.com\">JUCE</a>, ") +
                   QString("<a href=\"https://github.com/breakfastquay/minibpm\">miniBPM</a>, ") +
                   QString("<a href=\"https://vamp-plugins.org/plugin-doc/qm-vamp-plugins.html\">QM Vamp</a>, ") +
                   QString("<a href=\"https://icons8.com\">Icons8</a>, ") +
                   QString("<a href=\"https://www.kfrlib.com\">kfr</a>, and ") +
                   QString("<a href=\"https://www.surina.net/soundtouch/\">SoundTouch</a>.") +
                   QString("<p>Thanks to: <a href=\"http://all8.com\">all8.com</a>"));
#endif
    msgBox.setStandardButtons(QMessageBox::Ok);
    msgBox.setDefaultButton(QMessageBox::Ok);
    msgBox.exec();
}

bool MainWindow::someWebViewHasFocus() {
    bool hasFocus = false;
    QListIterator<SDWebView*> i(webViews);
    while (!hasFocus && i.hasNext()) {
        hasFocus = hasFocus || (i.next()->hasFocus());
    }
    return(hasFocus);
}

// ------------------------------------------------------------------------
// http://www.codeprogress.com/cpp/libraries/qt/showQtExample.php?key=QApplicationInstallEventFilter&index=188
bool GlobalEventFilter::eventFilter(QObject *Object, QEvent *Event)
{
    // // OPTION key monitoring
    // MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());

    // if (maybeMainWindow != nullptr) {
    //     if (Event->type() == QEvent::KeyPress || Event->type() == QEvent::KeyRelease) {
    //         QKeyEvent *keyEvent = static_cast<QKeyEvent*>(Event);
    //         if (keyEvent->key() == Qt::Key_Alt) {
    //             maybeMainWindow->optionCurrentlyPressed = (Event->type() == QEvent::KeyPress);
    //             // qDebug() << "optionCurrentlyPressed:" << maybeMainWindow->optionCurrentlyPressed;
    //         }
    //     }
    // }

    if (Event->type() == QEvent::KeyPress || Event->type() == QEvent::KeyRelease) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(Event);
        if (keyEvent->key() == Qt::Key_Alt || keyEvent->key() == Qt::Key_Shift) {
            if (keyEvent->key() == Qt::Key_Alt && keyEvent->isAutoRepeat()) {
                return true;  // ignore ALT auto-repeats
            }
            MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
            if (maybeMainWindow == nullptr) {
                return QObject::eventFilter(Object,Event);
            }
            if (keyEvent->key() == Qt::Key_Alt) {
                maybeMainWindow->optionCurrentlyPressed = (Event->type() == QEvent::KeyPress);
                // qDebug() << "optionCurrentlyPressed:" << maybeMainWindow->optionCurrentlyPressed;
            }

            // while OPTION is held, the Lyrics button previews the alternate "lyrics2" highlight color;
            //   with SHIFT also held, it previews the "lyrics3" color (issue #1660)
            // NOTE: uses a dynamic property + rules in Themes.qss (NOT a widget-level stylesheet),
            //   so the button stays styled by the app-level theme and its geometry never changes
            Qt::KeyboardModifiers mods = QApplication::queryKeyboardModifiers();  // current hardware state
            QString altPreview = "0";
            if ((mods & Qt::AltModifier) && ui->pushButtonCueSheetEditLyrics->isEnabled()) {
                altPreview = (mods & Qt::ShiftModifier) ? "3" : "2";
            }
            if (ui->pushButtonCueSheetEditLyrics->property("altpreview").toString() != altPreview) {
                ui->pushButtonCueSheetEditLyrics->setProperty("altpreview", altPreview);
                ui->pushButtonCueSheetEditLyrics->style()->unpolish(ui->pushButtonCueSheetEditLyrics);
                ui->pushButtonCueSheetEditLyrics->style()->polish(ui->pushButtonCueSheetEditLyrics);
            }
        }
    }

    if (Event->type() == QEvent::KeyRelease) {
        QKeyEvent *KeyEvent = dynamic_cast<QKeyEvent *>(Event);
        int theKey = KeyEvent->key();

        MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
        if (maybeMainWindow == nullptr) {
            // if the PreferencesDialog is open, for example, do not dereference the NULL pointer (duh!).
//            qDebug() << "QObject::eventFilter()";
            return QObject::eventFilter(Object,Event);
        }

        // if (KeyEvent->key() == Qt::Key_Alt) {
        //     maybeMainWindow->optionCurrentlyPressed = false;
        // }

        // Qt::ControlModifier == CMD on MacOS
        // Qt::AltModifier     == OPT on MacOS
        // Qt::ShiftModifier   == SHIFT on MacOS

        // qDebug() << "Release: " << theKey << KeyEvent->nativeVirtualKey() << KeyEvent->nativeScanCode();

        if (maybeMainWindow->auditionPlaying && (KeyEvent->modifiers() & Qt::AltModifier)) {
            // qDebug() << "KeyRelease OPTION stopped Audition playback";
            maybeMainWindow->auditionPlaying = false;
            maybeMainWindow->auditionByKeyRelease(); // stop audition playback
            return true;
        }

        if (maybeMainWindow->auditionPlaying && theKey == Qt::Key_Slash) {
            // qDebug() << "KeyRelease SLASH stopped Audition playback";
            maybeMainWindow->auditionPlaying = false;
            maybeMainWindow->auditionByKeyRelease(); // stop audition playback
            return true;
        }

    } else if (Event->type() == QEvent::KeyPress) {

        QKeyEvent *KeyEvent = dynamic_cast<QKeyEvent *>(Event);
        int theKey = KeyEvent->key();

        // qDebug() << "Press: " << theKey << KeyEvent->nativeVirtualKey() << KeyEvent->nativeScanCode();

        // qDebug() << "eventFilter: theKey is " << theKey;
        MainWindow *maybeMainWindow = dynamic_cast<MainWindow *>((dynamic_cast<QApplication *>(Object))->activeWindow());
        if (maybeMainWindow == nullptr) {
            // if the PreferencesDialog is open, for example, do not dereference the NULL pointer (duh!).
//            qDebug() << "QObject::eventFilter()";
            return QObject::eventFilter(Object,Event);
        }

        // if (KeyEvent->key() == Qt::Key_Alt) {
        //     maybeMainWindow->optionCurrentlyPressed = true;
        // }

        // special handling for OPT-Slash, which is AUDITION HIGHLIGHTED ITEM
        if (theKey == Qt::Key_Slash) {
            if (KeyEvent->isAutoRepeat()) {
                return true;  // ignore auto-repeated slashes
            } else if ((KeyEvent->modifiers() & Qt::AltModifier) && !(KeyEvent->modifiers() & Qt::ControlModifier)) {
                // qDebug() << "KeyPress OPTION Slash started Audition playback";
                maybeMainWindow->auditionPlaying = true;
                maybeMainWindow->auditionByKeyPress(); // start audition playback
                return true;  // was exactly OPT-SLASH.
            }
            // else do regular processing with /, e.g. CMD-/, CMD-SHIFT-/, CMD-OPT-/
        }

//        qDebug() << "Key event: " << KeyEvent->key() << KeyEvent->modifiers() << ui->tableWidgetCurrentSequence->hasFocus();

        int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
        bool tabIsCuesheet = (ui->tabWidget->tabText(cindex) == CUESHEET_TAB_NAME);
        bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");
        bool tabIsTaminations = (ui->tabWidget->tabText(cindex) == "Taminations");
        bool tabIsDarkMode = (ui->tabWidget->tabText(cindex) == "Music");

        bool cmdC_KeyPressed = (KeyEvent->modifiers() & Qt::ControlModifier) && KeyEvent->key() == Qt::Key_C;

//        qDebug() << "tabIsCuesheet: " << tabIsCuesheet << ", cmdC_KeyPressed: " << cmdC_KeyPressed <<
//                    "lyricsCopyIsAvailable: " << maybeMainWindow->lyricsCopyIsAvailable << "has focus: " << ui->textBrowserCueSheet->hasFocus();

        // if any of these widgets has focus, let them process the key
        //  otherwise, we'll process the key
        // UNLESS it's one of the search/timer edit fields and the ESC key is pressed (we must still allow
        //   stopping of music when editing a text field).  Sorry, can't use the SPACE BAR
        //   when editing a search field, because " " is a valid character to search for.
        //   If you want to do this, hit ESC to get out of edit search field mode, then SPACE.

        if (tabIsSD) {
//            qDebug() << "eventFilter: " << ui->tableWidgetCurrentSequence->hasFocus() << (theKey == Qt::Key_Left);

            // TODO: Move this stuff to handleSDFunctionKey()....
            if (ui->lineEditSDInput->hasFocus() && theKey == Qt::Key_Tab) {
                maybeMainWindow->do_sd_tab_completion();
                return true;
            } else if ((theKey >= Qt::Key_F1 && theKey <= Qt::Key_F12) ||
                       (!ui->lineEditSDInput->hasFocus() &&
                        !ui->sdCurrentSequenceTitle->hasFocus() &&
                        !ui->boy1->hasFocus() &&
                        !ui->boy2->hasFocus() &&
                        !ui->boy3->hasFocus() &&
                        !ui->boy4->hasFocus() &&
                        !ui->girl1->hasFocus() &&
                        !ui->girl2->hasFocus() &&
                        !ui->girl3->hasFocus() &&
                        !ui->girl4->hasFocus() &&
                        (theKey == Qt::Key_G || theKey == Qt::Key_B))
                       ) {
                // this has to come first.
                return (maybeMainWindow->handleSDFunctionKey(KeyEvent->keyCombination(), KeyEvent->text()));
            } else if (ui->tableWidgetCurrentSequence->hasFocus() && theKey == Qt::Key_Left) {
                // NOTE: for this to work, the LEFT ARROW must not be assigned to Move -15 sec in Hot Keys
                QKeyCombination combo1(KeyEvent->modifiers(), Qt::Key_F11); // LEFT --> F11, and SHIFT-LEFT --> SHIFT-F11, if on SD page
                return (maybeMainWindow->handleSDFunctionKey(combo1, QString("LEFT_ARROW")));
            } else if (ui->tableWidgetCurrentSequence->hasFocus() && theKey == Qt::Key_Right) {
                // NOTE: for this to work, the RIGHT ARROW must not be assigned to Move +15 sec in Hot Keys
                QKeyCombination combo2(KeyEvent->modifiers(), Qt::Key_F12); // RIGHT --> F12, and SHIFT-RIGHT --> SHIFT-F12, if on SD page
                return (maybeMainWindow->handleSDFunctionKey(combo2, QString("RIGHT_ARROW")));
            } else if (ui->tableWidgetCurrentSequence->hasFocus()) {
                // this has to be second.
                return QObject::eventFilter(Object,Event); // let the tableWidget handle UP/DOWN normally
            } else if (
                       (ui->boy1->hasFocus() || ui->boy2->hasFocus() || ui->boy3->hasFocus() || ui->boy4->hasFocus() ||
                       ui->girl1->hasFocus() || ui->girl2->hasFocus() || ui->girl3->hasFocus() || ui->girl4->hasFocus())
                       ) {
                // Handles TAB from field to field.
                // Arrows won't work (they move from sequence to sequence)
                // TODO: If ENTER is pressed, move to the next field in order.
                if (theKey == Qt::Key_Return) {
                    // ENTER moves between fields in TAB order, in a ring (Girl4 goes back to Boy1)
                    // Note: This is hard-coded, so TAB order and this code must be manually matched.
                    if (ui->boy1->hasFocus()) {
                        ui->girl1->setFocus();
                        ui->girl1->selectAll();
                    } else if (ui->girl1->hasFocus()) {
                        ui->boy2->setFocus();
                        ui->boy2->selectAll();
                    } else if (ui->boy2->hasFocus()) {
                        ui->girl2->setFocus();
                        ui->girl2->selectAll();
                    } else if (ui->girl2->hasFocus()) {
                        ui->boy3->setFocus();
                        ui->boy3->selectAll();
                    } else if (ui->boy3->hasFocus()) {
                        ui->girl3->setFocus();
                        ui->girl3->selectAll();
                    } else if (ui->girl3->hasFocus()) {
                        ui->boy4->setFocus();
                        ui->boy4->selectAll();
                    } else if (ui->boy4->hasFocus()) {
                        ui->girl4->setFocus();
                        ui->girl4->selectAll();
                    } else if (ui->girl4->hasFocus()) {
                        ui->boy1->setFocus();
                        ui->boy1->selectAll();
                    }
                    return(true);
                } else {
                    // TAB moves between fields in TAB order
                    return QObject::eventFilter(Object,Event); // let the lineEditWidget handle it normally
                }
            }
        } else if (tabIsTaminations) {
            if (!(KeyEvent->modifiers() & Qt::ControlModifier)) {
                // if it's NOT a CMD key, let it go through to Taminations
                // qDebug() << "Letting it go thru to Taminations:" << theKey;
                return QObject::eventFilter(Object,Event); // let the lineEditWidget handle it normally
            }
        }    else if (tabIsCuesheet &&  // we're on the Lyrics editor tab
                 cmdC_KeyPressed &&      // When CMD-C is pressed
                 maybeMainWindow->lyricsCopyIsAvailable    // and the lyrics edit widget told us that copy was available
                 ) {
            ui->textBrowserCueSheet->copy();  // Then let's do the copy to clipboard manually anyway, even though we might not have focus
            return true;
        }
        else if (tabIsDarkMode && (theKey == Qt::Key_F) && (KeyEvent->modifiers() & Qt::ControlModifier)) {
            // CMD-F moves focus to the dark search field, if we're on the DarkMode tab
            ui->search->setFocus();
            ui->search->setSelection(0, ui->search->text().length());  // select the whole thing when CMD-F is pressed
        }
        else if (KeyEvent->matches(QKeySequence::SelectAll) && maybeMainWindow->selectAllInFocusedTable()) {
            // #1795: CMD-A selects all rows of the focused song/palette table.  Must come before the
            //   handleKeypress() path below, which would otherwise swallow it.
            return true;
        }
        else if ((theKey == Qt::Key_Backspace || theKey == Qt::Key_Delete) &&
                 (KeyEvent->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier &&
                 maybeMainWindow->removeFromFocusedPlaylist()) {
            // #1792: DELETE removes the selected items from the focused palette table.  Must come before
            //   the handleKeypress() path below, which would otherwise swallow it.
            return true;
        }
        else if ( !(
               ui->search->hasFocus() ||
               (ui->textBrowserCueSheet->hasFocus() && ui->pushButtonEditLyrics->isChecked()) ||
               ui->dateTimeEditIntroTime->hasFocus() ||
               ui->dateTimeEditOutroTime->hasFocus() ||
               ui->startLoopTime->hasFocus() ||
               ui->endLoopTime->hasFocus() ||
               ui->lineEditSDInput->hasFocus() ||
#ifdef EXPERIMENTAL_CHOREOGRAPHY_MANAGEMENT
               ui->lineEditCountDownTimer->hasFocus() ||
               ui->lineEditChoreographySearch->hasFocus() ||
#endif // ifdef EXPERIMENTAL_CHOREOGRAPHY_MANAGEMENT
               maybeMainWindow->someWebViewHasFocus() ) ||           // safe now (won't crash, if there are no webviews!)

             ( (
                ui->search->hasFocus() ||

                ui->dateTimeEditIntroTime->hasFocus() ||
                ui->dateTimeEditOutroTime->hasFocus() ||
                     ui->startLoopTime->hasFocus() ||
                     ui->endLoopTime->hasFocus() ||
                ui->lineEditSDInput->hasFocus() || 
                ui->textBrowserCueSheet->hasFocus()) &&
                (theKey == Qt::Key_Escape
#if defined(Q_OS_MACOS)
                 // on MAC OS X, backtick is equivalent to ESC (e.g. devices that have TouchBar)
                 || theKey == Qt::Key_QuoteLeft
#endif
                                                          ) )  ||
                  // OR, IF ONE OF THE SEARCH FIELDS HAS FOCUS, AND RETURN/UP/DOWN_ARROW IS PRESSED
             ( (
                     ui->search->hasFocus()
               ) &&
               (theKey == Qt::Key_Return || theKey == Qt::Key_Up || theKey == Qt::Key_Down || theKey == Qt::Key_Left || theKey == Qt::Key_Right)
             )
                  // These next 3 help work around a problem where going to a different non-SDesk window and coming back
                  //   puts the focus into a the Type field, where there was NO FOCUS before.  But, that field usually doesn't
                  //   have any characters in it, so if the user types SPACE, the right thing happens, and it goes back to NO FOCUS.
                  // I think this is a reasonable tradeoff right now.
                  // OR, IF THE DARK TITLE SEARCH FIELD HAS FOCUS, AND IT HAS NO CHARACTERS OF TEXT YET, AND SPACE OR PERIOD IS PRESSED
                  || (ui->search->hasFocus() && ui->search->text().length() == 0 && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))

                   // OR, IF THE LYRICS TAB SET INTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
                   || (ui->dateTimeEditIntroTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
                   // OR, IF THE LYRICS TAB SET OUTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
                   || (ui->dateTimeEditOutroTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
                   // OR, IF THE LYRICS TAB SET INTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
                   || (ui->startLoopTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
                   // OR, IF THE LYRICS TAB SET OUTRO FIELD HAS FOCUS, AND SPACE OR PERIOD IS PRESSED
                   || (ui->endLoopTime->hasFocus() && (theKey == Qt::Key_Space || theKey == Qt::Key_Period))
           ) {
            // call handleKeypress on the Applications's active window ONLY if this is a MainWindow
//            qDebug() << "eventFilter SPECIAL KEY:" << ui << maybeMainWindow << theKey << KeyEvent->text();
            // THEN HANDLE IT AS A SPECIAL KEY

            if ((KeyEvent->modifiers() & Qt::ControlModifier) && (KeyEvent->modifiers() & Qt::ShiftModifier)) {
                // qDebug() << "Control + Shift:  theKey = " << theKey;
                switch (theKey) {
                    case Qt::Key_Up:        maybeMainWindow->PlaylistItemsMoveUp();           return true; break;
                    case Qt::Key_Down:      maybeMainWindow->PlaylistItemsMoveDown();         return true; break;
                    case Qt::Key_Left:      maybeMainWindow->PlaylistItemsToTop();            return true; break;
                    case Qt::Key_Right:     maybeMainWindow->PlaylistItemsToBottom();         return true; break;
                    case Qt::Key_Backspace: maybeMainWindow->PlaylistItemsRemove();           return true; break;
                    case Qt::Key_1:         maybeMainWindow->addPlaylistItemsToBottom(0); return true; break; // THIS DOES NOT WORK YET except in certain contexts
                    case Qt::Key_2:         maybeMainWindow->addPlaylistItemsToBottom(1); return true; break;
                    case Qt::Key_3:         maybeMainWindow->addPlaylistItemsToBottom(2); return true; break;
                    default: break;
                }
            }
            // qDebug() << "KeyEvent->text() is " << KeyEvent->text();
            return (maybeMainWindow->handleKeypress(KeyEvent->key(), KeyEvent->text()));
        }

    }
    return QObject::eventFilter(Object,Event);
}

void MainWindow::actionTempoPlus()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() + 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::actionTempoMinus()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() - 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::actionFadeOutAndPause()
{
    cBass->FadeOutAndPause();
}

void MainWindow::actionNextTab()
{
    int currentTabNumber = ui->tabWidget->currentIndex();

    if (currentTabNumber == 0) {
        ui->tabWidget->setCurrentIndex(lyricsTabNumber);
    } else {
        ui->tabWidget->setCurrentIndex(0); // Dark Music tab (name: "Music")
    }
}

void MainWindow::actionSwitchToTab(const char *tabname)
{
    for (int tabnum = 0; tabnum < ui->tabWidget->count(); ++tabnum)
    {
        QString tabTitle = ui->tabWidget->tabText(tabnum);
        if (tabTitle.contains(tabname))
        {
            ui->tabWidget->setCurrentIndex(tabnum);
            return;
        }
    }
    qDebug() << "Could not find tab " << tabname;
}


void MainWindow::actionFilterSongsPatterSingersToggle()
{
    QList<QTreeWidgetItem *> items = ui->treeWidget->selectedItems();
    QString currentFilter(items.length() > 0 ? items[0]->text(0) : "");
    if (songTypeToggleList.length() > 1)
    {
        int nextToggle = 0;
        QTreeWidgetItem *trackItem = treeWidgetTrackItem();
        
        for (int i = 0; i < songTypeToggleList.length(); ++i)
        {
            QString s = songTypeToggleList[i];
            if (currentFilter.contains(s, Qt::CaseInsensitive))
            {
                nextToggle = i + 1;
            }
        }
        if (nextToggle >= songTypeToggleList.length()) {
            nextToggle = 0;
        }
        QString nextSearch = songTypeToggleList[nextToggle];
        for (int i = 0; i < trackItem->childCount(); ++i) {
            QTreeWidgetItem *item = trackItem->child(i);
            QString t = item->text(0);
            if (t.contains(nextSearch, Qt::CaseInsensitive)) {
                ui->treeWidget->setCurrentItem(item);
                break;
            }
        }
        
        return;
    }
    else
    {
        for (const QString &s : songTypeNamesForPatter)
        {
            if (0 == s.compare(currentFilter, Qt::CaseInsensitive))
            {
                actionFilterSongsToSingers();
                return;
            }
        }
    }
    actionFilterSongsToPatter();
}

QTreeWidgetItem * MainWindow::treeWidgetTrackItem() {
    QList<QTreeWidgetItem *> trackItems = ui->treeWidget->findItems(kCharStarStringTracks, Qt::MatchExactly);
    return trackItems[0];
}

void MainWindow::filterSongsToFirstItemInList(QStringList &list) {
    QTreeWidgetItem *trackItem = treeWidgetTrackItem();
    for (int i = 0; i < trackItem->childCount(); ++i) {
        QTreeWidgetItem *item = trackItem->child(i);
        QString t = item->text(0);
        for (int j = 0; j < list.length(); ++j) {
            QString s = list[j];
            if (t.contains(s, Qt::CaseInsensitive)) {
                ui->treeWidget->setCurrentItem(item);
                return;
            }
        }
    }
}

void MainWindow::actionFilterSongsToPatter()
{
    filterSongsToFirstItemInList(songTypeNamesForPatter);
}

void MainWindow::actionFilterSongsToSingers()
{
    filterSongsToFirstItemInList(songTypeNamesForSinging);
}

void MainWindow::actionToggleCuesheetAutoscroll()
{
    // cycle THIS cuesheet through: follow the Preferences default -> always -> never (#1724)
    cycleCuesheetAutoScroll();
}


// ----------------------------------------------------------------------
// #1795: CMD-A in the songTable or a palette table selects all of its rows.
//   Returns false if none of those tables has focus, so the key is processed normally.
bool MainWindow::selectAllInFocusedTable()
{
    if (ui->songTable->hasFocus()) {
        // Don't use QTableWidget::selectAll(), which also selects rows hidden by the search filter.
        //   Build the selection from runs of visible rows instead, and apply it in one call so
        //   there is only one selectionChanged signal, even for a large library.
        QItemSelection visibleRows;
        int rows = ui->songTable->rowCount();
        int lastCol = ui->songTable->columnCount() - 1;
        int runStart = -1;
        for (int row = 0; row <= rows; row++) {
            bool visible = (row < rows) && !ui->songTable->isRowHidden(row);
            if (visible && runStart < 0) {
                runStart = row;
            } else if (!visible && runStart >= 0) {
                visibleRows.select(ui->songTable->model()->index(runStart, 0),
                                   ui->songTable->model()->index(row - 1, lastCol));
                runStart = -1;
            }
        }
        ui->songTable->selectionModel()->select(visibleRows, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        return true;
    }

    for (MyTableWidget *table : {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table}) {
        if (table->hasFocus()) {
            table->selectAll();  // palette tables never hide rows
            return true;
        }
    }

    return false;
}

bool MainWindow::handleKeypress(int key, QString text)
{
    Q_UNUSED(text)
    QString tabTitle;

//    qDebug() << "handleKeypress(" << key << ")";
    if (inPreferencesDialog || !trapKeypresses || (prefDialog != nullptr)) {
        return false;
    }
//    qDebug() << "YES: handleKeypress(" << key << ")";

    QTreeWidgetItem *trackItem = treeWidgetTrackItem();

    switch (key) {

        case Qt::Key_Escape:
#if defined(Q_OS_MACOS)
        // on MAC OS X, backtick is equivalent to ESC (e.g. devices that have TouchBar)
        case Qt::Key_QuoteLeft:
#endif
            // ESC is special:  it always gets you out of editing a search field or timer field, and it can
            //   also STOP the music (second press, worst case)

            oldFocusWidget = nullptr;  // indicates that we want NO FOCUS on restore
            if (QApplication::focusWidget() != nullptr) {
                QApplication::focusWidget()->clearFocus();  // clears the focus from ALL widgets
            }
            oldFocusWidget = nullptr;  // indicates that we want NO FOCUS on restore, yes both of these are needed.

            ui->textBrowserCueSheet->clearFocus();  // ESC should always get us out of editing lyrics/patter

            // clear the Search field, and set focus there
            ui->search->setText("");
            ui->search->setFocus();  // When Clear Search is clicked (or ESC ESC), set focus to the search field, so that UP/DOWN works

            // ESC also now clears out the selected filter in the TreeWidget
            ui->treeWidget->clearSelection(); // unselect all
            trackItem->setSelected(true); // and select just this one

            filterMusic();               // highlights first visible row (if there are any rows)

            // GET ME OUT OF HERE is now "Hit ESC".  (There is no "ESC ESC" sequence anymore...)
            //    and, CLEAR SEARCH is just ESC (or click on the Clear Search button).
            if (cBass->currentStreamState() == BASS_ACTIVE_PLAYING) {
                on_playButton_clicked();  // we were playing, so PAUSE now.
            }

            cBass->StopAllSoundEffects();  // and, it also stops ALL sound effects
            break;

        case Qt::Key_PageDown:
            // only move the scrolled Lyrics area, if the Lyrics tab is currently showing, and lyrics are loaded
            //   or if Patter is currently showing and patter is loaded
            tabTitle = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
            if (tabTitle == CUESHEET_TAB_NAME) {
                ui->textBrowserCueSheet->verticalScrollBar()->setValue(ui->textBrowserCueSheet->verticalScrollBar()->value() + 200);
            }
            break;

        case Qt::Key_PageUp:
            // only move the scrolled Lyrics area, if the Lyrics tab is currently showing, and lyrics are loaded
            //   or if Patter is currently showing and patter is loaded
            tabTitle = ui->tabWidget->tabText(ui->tabWidget->currentIndex());
            if (tabTitle == CUESHEET_TAB_NAME) {
                ui->textBrowserCueSheet->verticalScrollBar()->setValue(ui->textBrowserCueSheet->verticalScrollBar()->value() - 200);
            }
            break;

        case Qt::Key_Space:
            // SPECIAL CASE: do the "Play/Pause Song" (SPACE) action defined in keyactions.h
            KeyAction::actionByName("Play/Pause Song")->doAction(this);
            break;

        case Qt::Key_Period:
            // SPECIAL CASE: do the "Restart Song" (PERIOD) action defined in keyactions.h
            KeyAction::actionByName("Restart Song")->doAction(this);
            break;

        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (ui->search->hasFocus() || ui->songTable->hasFocus()) {
            // else if (ui->search->hasFocus() || (selectedSongRow() > 0)) {
                // also now allow pressing Return to load, if songTable or search field have focus
                int row = selectedSongRow();
                if (row < 0) {
                    // more than 1 row or no rows at all selected (BAD)
                    return true;
                }

                if (ui->songTable->isRowHidden(row)) {
                    // if the selected row isn't even visible on the screen, ENTER has no effect.
                    return true;
                }

                on_songTable_itemDoubleClicked(ui->songTable->item(row,1)); // note: alters focus

                //                lastWidget->setFocus(); // restore focus to widget that had it before
                ui->songTable->setFocus(); // THIS IS BETTER
            } else if (ui->playlist1Table->hasFocus() || ui->playlist2Table->hasFocus() || ui->playlist3Table->hasFocus()) {
                auto playlistTable = qobject_cast<QTableWidget*>(QApplication::focusWidget());
                if (playlistTable && playlistTable->selectedItems().count() > 0) {
                    handlePlaylistDoubleClick(playlistTable->selectedItems().at(0));
                }
            }
            break;

        case Qt::Key_Down:
        case Qt::Key_Up:
//            qDebug() << "Key up/down detected.";
            if (ui->search->hasFocus() || ui->songTable->hasFocus()) {
                bool searchHasFocus = ui->search->hasFocus();
                if (key == Qt::Key_Up) {
                    int row = previousVisibleSongRow();
                    if (row < 0) {
                        // more than 1 row or no rows at all selected (BAD)
                        return true;
                    }
                    ui->songTable->selectRow(row); // select new row!
                } else {
                    int row = nextVisibleSongRow();
                    if (row < 0) {
                        // more than 1 row or no rows at all selected (BAD)
                        return true;
                    }
                    ui->songTable->selectRow(row); // select new row!
                }
                // now restore focus after selectRow()
                if (searchHasFocus) {
                    ui->search->setFocus();
                } else {
                    ui->songTable->setFocus();
                }

            } else if (ui->playlist1Table->hasFocus() || ui->playlist2Table->hasFocus() || ui->playlist3Table->hasFocus()) {
//                qDebug() << "PLAYLIST HAS FOCUS, and UP/DOWN pressed...";
                if (key == Qt::Key_Up) {
                    ui->playlist1Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist2Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist3Table->moveSelectionUp();  // if this slot doesn't have anything selected, this call will be ignored.
                } else if (key == Qt::Key_Down){
                    ui->playlist1Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist2Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                    ui->playlist3Table->moveSelectionDown();  // if this slot doesn't have anything selected, this call will be ignored.
                } else {
                    // nothing
                }
            }
            break;

    // Bluetooth Remote keys (mapped by Karabiner on Mac OS X to F18/19/20) -----------
    //    https://superuser.com/questions/554489/how-can-i-remap-a-play-button-keypress-from-a-bluetooth-headset-on-os-x
    //    https://pqrs.org/osx/karabiner/

    default:
//        default:
//            auto keyMapping = hotkeyMappings.find((Qt::Key)(key));
//            if (keyMapping != hotkeyMappings.end())
//            {
//                keyMapping.value()->doAction(this);
//            }
//            qDebug() << "unhandled key:" << key;
            break;
    }

    Info_Seekbar(true);
    return true;
}

// ------------------------------------------------------------------------
void MainWindow::on_actionSpeed_Up_triggered()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() + 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

void MainWindow::on_actionSlow_Down_triggered()
{
    ui->tempoSlider->setValue(ui->tempoSlider->value() - 1);
    on_tempoSlider_valueChanged(ui->tempoSlider->value());
}

// ------------------------------------------------------------------------
void MainWindow::on_actionSkip_Forward_triggered()
{
    cBass->StreamGetPosition();  // update the position
    // set the position to one second before the end, so that RIGHT ARROW works as expected
    cBass->StreamSetPosition(static_cast<int>(fmin(cBass->Current_Position + 10.0, cBass->FileLength-1.0)));
    Info_Seekbar(true);
}

void MainWindow::on_actionSkip_Backward_triggered()
{
    Info_Seekbar(true);
    cBass->StreamGetPosition();  // update the position
    cBass->StreamSetPosition(static_cast<int>(fmax(cBass->Current_Position - 10.0, 0.0)));
    Info_Seekbar(true);
}

// ------------------------------------------------------------------------
void MainWindow::on_actionVolume_Up_triggered()
{
    ui->volumeSlider->setValue(ui->volumeSlider->value() + 5);
}

void MainWindow::on_actionVolume_Down_triggered()
{
    ui->volumeSlider->setValue(ui->volumeSlider->value() - 5);
}

// ------------------------------------------------------------------------
void MainWindow::on_actionPlay_triggered()
{
    on_playButton_clicked();
}

void MainWindow::on_actionStop_triggered()
{
    on_stopButton_clicked();
}

// ------------------------------------------------------------------------
void MainWindow::on_actionForce_Mono_Aahz_mode_triggered()
{
    on_monoButton_toggled(ui->actionForce_Mono_Aahz_mode->isChecked());
}

void MainWindow::secondHalfOfLoad(QString songTitle) {
    // This function is called when the files is actually loaded into memory, and the filelength is known.
    // qDebug() << "***** secondHalfOfLoad()" << loadTimer.elapsed();

    // qDebug() << "secondHalfOfLoad: clearing the secondsPlayed for the loaded song";
    currentSongSecondsPlayed = 0; // reset the counter, because this is a new session
    currentSongSecondsPlayedRecorded = false; // not reported yet, because this is a new session

    // We are NOT doing automatic start-of-song finding right now.
    startOfSong_sec = 0.0;
    endOfSong_sec = cBass->FileLength;  // used by setDefaultIntroOutroPositions below

    // qDebug() << "***** secondHalfOfLoad(): " << startOfSong_sec << endOfSong_sec;

    // song is loaded now, so init the seekbar min/max (once)
    InitializeSeekBar(ui->seekBarCuesheet);

    ui->seekBar->setMinimum(0);
    ui->seekBar->setMaximum(static_cast<int>(cBass->FileLength)-1); // tricky! see InitializeSeekBar


    Info_Seekbar(true);  // update the slider and all the text

    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0));
    ui->startLoopTime->setTime(QTime(0,0,0,0));

    ui->dateTimeEditOutroTime->setTime(QTime(23,59,59,0));
//    qDebug() << "second half of load!";
    ui->endLoopTime->setTime(QTime(23,59,59,0));

    // ------------------------------------
    // let's do a quick preview (takes <1ms), to see if the intro/outro are already set.
    SongSetting settings1;

    songSettings.loadSettings(currentMP3filenameWithPath, settings1);
    bool isSetIntro1 = settings1.isSetIntroPos();
    bool isSetOutro1 = settings1.isSetOutroPos();

    uint32_t sampleRate = getMP3SampleRate(currentMP3filenameWithPath);

    // qDebug() << "secondHalfOfLoad checking ID3v2 tags ------";
    printID3Tags(currentMP3filenameWithPath);

    double bpm = 0.0;
    double tbpm = 0.0;
    uint32_t loopStartSamples = 0;
    uint32_t loopLengthSamples = 0;

    int result = readID3Tags(currentMP3filenameWithPath, &bpm, &tbpm, &loopStartSamples, &loopLengthSamples);
    // qDebug() << "secondHalfOfLoad result: " << result << loopStartSamples << loopLengthSamples << sampleRate;

    // #1604: remember the producer's loop points, so we can color the loop brackets by alignment
    currentSongHasID3Loop = (result != -1 && loopLengthSamples != 0 && sampleRate > 0);
    if (currentSongHasID3Loop) {
        id3LoopStart_sec = (double)loopStartSamples/(double)sampleRate;
        id3LoopEnd_sec   = (double)(loopStartSamples + loopLengthSamples)/(double)sampleRate;
    } else {
        id3LoopStart_sec = id3LoopEnd_sec = 0.0;
    }

    // enable the "Restore Loop Points from ID3v2 Tag" menu item ONLY if
    //   the LOOPLENGTH (in samples) is non-zero.  It's OK for the loopStart to be zero,
    //   since a loop can indeed start at the beginning of the song.
    //
    ui->actionIn_Out_Loop_points_to_default->setEnabled(loopLengthSamples != 0);

    if (sampleRate > 0 && (double)(cBass->FileLength) > 0.0 && result != -1 && loopLengthSamples != 0 && (!isSetIntro1 || !isSetOutro1)) {
        // There is a Music Provider loop available!
        //    AND the user has NOT set one or both of intro/outro yet
        // NOTE: it's OK (although uncommon) for the loopStart to be zero.
        // So, set the default loop to be the Music Provider's LOOPSTART/LOOPLENGTH

        double iFrac = ((double)loopStartSamples/(double)sampleRate)/(double)(cBass->FileLength);
        double oFrac = ((double)(loopStartSamples + loopLengthSamples)/(double)sampleRate)/(double)(cBass->FileLength);

        // qDebug() << "Music Provider loop available!" << loopStartSamples << loopLengthSamples << iFrac << oFrac;

        ui->seekBarCuesheet->SetIntro(iFrac);
        ui->seekBarCuesheet->SetOutro(oFrac);

        qDebug() << "secondHalfOfLoad:" << iFrac;
        ui->seekBar->setIntro(iFrac); // note lowercase 's'
        ui->seekBar->setOutro(oFrac);

        snapDefaultLoopPointsToBars = false;  // #1604: ID3 loop points are exact, don't touch them
    } else {
        // The user has set Intro/Outro, OR the MP3 file did NOT contain LOOPSTART/LOOPLENGTH,
        //   OR there was a problem trying to read the ID3v2 tags, or this isn't an MP3 file.
        // So, let's go with a guess (algorithm in SetDefaultIntroOutroPositions)
        //
        // THIS IS A MYSLIDER
        ui->seekBarCuesheet->SetDefaultIntroOutroPositions(tempoIsBPM, cBass->Stream_BPM,
                                                           currentSongIsSinger || currentSongIsVocal,
                                                           startOfSong_sec, endOfSong_sec, cBass->FileLength);
        // set the defaults, but only for one of the two seekBars
        // THIS IS A SVGWAVEFORMSLIDER
        ui->seekBar->SetDefaultIntroOutroPositions(tempoIsBPM, cBass->Stream_BPM,
                                                       currentSongIsSinger || currentSongIsVocal,
                                                       startOfSong_sec, endOfSong_sec, cBass->FileLength);

        // #1604: first-time load of a patter song (no ID3 loop, no saved loop points): the guess above
        //   is often way off, so snap it to the nearest bars when beat/bar detection results arrive
        //   (they're not available yet at this point; updateLoopAlignmentIndicators consumes this flag)
        snapDefaultLoopPointsToBars = currentSongIsPatter && !isSetIntro1 && !isSetOutro1;
    }

    // in case loadSettings fails (no settings on the very first load!), we need to set these edit fields
//    qDebug() << "*** secondHalfOfLoad now needs to set these default times into edit fields:" << ui->seekBarCuesheet->GetIntro() << ui->seekBarCuesheet->GetOutro();
    double introFrac = ui->seekBarCuesheet->GetIntro();
    double outroFrac = ui->seekBarCuesheet->GetOutro();
    double length = cBass->FileLength;

    QTime iTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*introFrac*length+0.5));
    QTime oTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outroFrac*length+0.5));

    ui->dateTimeEditIntroTime->setTime(iTime); // milliseconds --> cuesheet edit fields
    ui->dateTimeEditOutroTime->setTime(oTime);

    if (darkmode) {
        ui->startLoopTime->setTime(iTime); // milliseconds
        ui->endLoopTime->setTime(oTime);   // milliseconds
    }

    // -------------------
    ui->dateTimeEditIntroTime->setEnabled(true);
    ui->dateTimeEditOutroTime->setEnabled(true);

    ui->pushButtonSetIntroTime->setEnabled(true);  // always enabled now, because anything CAN be looped now OR it has an intro/outro
    ui->pushButtonSetOutroTime->setEnabled(true);
    ui->pushButtonTestLoop->setEnabled(true);

    ui->startLoopTime->setEnabled(true);
    ui->endLoopTime->setEnabled(true);

    ui->startLoopButton->setEnabled(true);  // always enabled now, because anything CAN be looped now OR it has an intro/outro
    ui->endLoopButton->setEnabled(true);
    ui->loopToggleButton->setEnabled(true);
    ui->testLoopButton->setEnabled(true);

    cBass->SetVolume(100);
    currentVolume = 100;
    previousVolume = 100;
    Info_Volume();

//    qDebug() << "**** NOTE: currentSongTitle = " << currentSongTitle;
    // qDebug() << "secondHalfOfLoad is calling loadSettingsForSong: " << songTitle;

    // loadSettingsForSong will set Intro/Outro, if there was one saved in the settings
    //   This will override the defaults possibly set above.
    loadSettingsForSong(songTitle); // also loads replayGain, if song has one; also loads tempo from DB (not necessarily same as songTable if playlist loaded)

    loadGlobalSettingsForSong(songTitle); // sets global eq (e.g. Intelligibility Boost), AFTER song is loaded

    // A song loaded from a playlist plays at that playlist row's pitch and tempo, not the songTable's
    //   (issue #1819).  They have to be applied down here, after loadSettingsForSong() has applied the
    //   DB's, and after handleDurationBPM() has decided this song's tempo units and range.
    bool loadedFromPlaylist = (playlistPitchTempoForPath != "" && playlistPitchTempoForPath == currentMP3filenameWithPath);
    playlistPitchTempoForPath = "";  // used up
    if (loadedFromPlaylist) {
        ui->pitchSlider->setValue(targetPitch.trimmed().toInt());

        // The tempo text says its own units: "138" is BPM, "105%" is percent.  "0" means "the default",
        //   which is what the slider already has if the DB has nothing better.  A tempo in the other
        //   units is ignored, exactly as a saved one would be (issue #1757).
        QString tempoText = targetTempo.trimmed();
        bool tempoTextIsPercent = tempoText.endsWith("%");
        int tempoValue = tempoText.remove("%").toInt();
        if (tempoValue != 0) {
            SongSetting playlistTempo;
            playlistTempo.setTempo(tempoValue);
            playlistTempo.setTempoIsPercent(tempoTextIsPercent);
            ui->tempoSlider->setValue(savedTempoForSlider(playlistTempo, tempoIsBPM,
                                                          ui->tempoSlider->minimum(), ui->tempoSlider->maximum(),
                                                          ui->tempoSlider->value()));
        }
    }

    // NOTE: this needs to be down here, to override the tempo setting loaded by loadSettingsForSong()
    // This is a preference, e.g. to "[X] set all songs to 125BPM"
    bool tryToSetInitialBPM = prefsManager.GettryToSetInitialBPM();
    int initialBPM = prefsManager.GetinitialBPM();

   // qDebug() << "tryToSetInitialBPM: " << tryToSetInitialBPM << initialBPM;

    if (tryToSetInitialBPM && tempoIsBPM) {
       // qDebug() << "tryToSetInitialBPM overrides tempoSlider to: " << initialBPM;
        // if the user wants us to try to hit a particular BPM target, use that value
        //  iff the tempo is actually measured in BPM for this song
        ui->tempoSlider->setValue(initialBPM);
        emit ui->tempoSlider->valueChanged(initialBPM);  // fixes bug where second song with same BPM doesn't update songtable::tempo
    }

//    qDebug() << "setting stream position to: " << startOfSong_sec;
    cBass->StreamSetPosition(startOfSong_sec);  // last thing we do is move the stream position to 1 sec before start of music

    songLoaded = true;  // now seekBar can be updated
    setInOutButtonState();
    loadingSong = false;

    if (loadedFromPlaylist) {
        // The playlist's pitch and tempo are now the last ones used on this song, so the songTable
        //   (the DB) gets them too.  This couldn't happen above: saves are ignored while loadingSong.
        saveCurrentSongSettings();
    }

    updateLoopAlignmentIndicators();  // #1604: color the loop brackets, now that intro/outro are set

    // Update Now Playing info with new song metadata
    updateNowPlayingMetadata();

    // UPDATE THE WAVEFORM since load is complete! ---------------
//    qDebug() << "end of second half of load...";
//    ui->seekBar->updateBgPixmap(waveform, WAVEFORMWIDTH);
    // qDebug() << "updateBgPixmap called from secondHalfOfLoad";
    if (ui->actionNormalize_Track_Audio->isChecked()) {
        ui->seekBar->setWholeTrackPeak(cBass->GetWholeTrackPeak()); // scale the waveform
    } else {
        ui->seekBar->setWholeTrackPeak(1.0); // don't scale the waveform
    }
    // qDebug() << "now updating BgPixmap";

    ui->seekBar->setAbsolutePathToSegmentFile(sectionResultsPathForSong(currentMP3filenameWithPath));
    ui->seekBar->updateBgPixmap(waveform, WAVEFORMSAMPLES);
    // ------------------
    if (ui->actionAutostart_playback->isChecked()) {
//        qDebug() << "----- AUTO START PRESSING PLAY, BECAUSE SONG IS NOW LOADED";
        on_playButton_clicked();
    }

    if (currentSongIsSinger) {
        QString cuesheet = ui->comboBoxCuesheetSelector->currentText();
        // qDebug() << "current cuesheet! " << cuesheet;

        QRegularExpression regex(" \\[L:.*\\]$", QRegularExpression::CaseInsensitiveOption); // e.g. " [L: Plus]"
        QRegularExpressionMatch match = regex.match(cuesheet);
        if (match.hasMatch()) {
            QString levelStr = match.captured(0);
            // qDebug() << "found match: " << levelStr;
            currentSongTitle += levelStr; // Note: this will get saved in the DB, but that shouldn't hurt anything
            // NOTE: I now remove the levelStr before it gets shoved into the DB, even though I think that DB column
            //   is no longer in use.
        }
    }

    ui->theSVGClock->resetPatter();     // ALL songs (patter, singer, etc.)
                                        //   will reset the patter timer at load time now.
}

void MainWindow::on_actionOpen_MP3_file_triggered()
{
    on_stopButton_clicked();  // if we're loading a new MP3 file, stop current playback

    saveCurrentSongSettings();

    // http://stackoverflow.com/questions/3597900/qsettings-file-chooser-should-remember-the-last-directory
    QString startingDirectory = prefsManager.Getdefault_dir();

    QString MP3FileName =
        QFileDialog::getOpenFileName(this,
                                     tr("Import Audio File"),
                                     startingDirectory,
                                     tr("Audio Files (*.mp3 *.m4a *.wav *.flac)"));
    if (MP3FileName.isNull()) {
        return;  // user cancelled...so don't do anything, just return
    }

    // not null, so save it in Settings (File Dialog will open in same dir next time)
    QDir CurrentDir;
    prefsManager.Setdefault_dir(CurrentDir.absoluteFilePath(MP3FileName));

    // ui->nextSongButton->setEnabled(false);  // and, next/previous song buttons are disabled
    // ui->previousSongButton->setEnabled(false);

    // --------
    loadMP3File(MP3FileName, QString(""), QString(""), QString(""));  // "" means use title from the filename
}


// this function stores the absolute paths of each file in a QVector
// finds music and cuesheets, but NOT Local playlists or Apple playlists

void MainWindow::checkLockFile() {
//    qDebug() << "checkLockFile()";
    QString musicRootPath = prefsManager.GetmusicPath();

    QString databaseDir(musicRootPath + "/.squaredesk");

    QString lockFilePath = databaseDir + "/lock.txt";
    QFileInfo checkFile(lockFilePath);
    if (checkFile.exists()) {

        // get the hostname of who is using it
        QFile file(lockFilePath);
        file.open(QIODevice::ReadOnly | QIODevice::Text);
        QTextStream lockfile(&file);
        QString hostname = lockfile.readLine();
        file.close();

        QString myHostName = QHostInfo::localHostName();

        if (hostname != myHostName) {
            // there's probably another instance of SquareDesk somewhere, and we're sharing the database using a Cloud service
            hostname.replace(".local", ""); // let's make the hostname more friendly to the user
            QMessageBox msgBox(QMessageBox::Warning,
                               "TITLE",
                               QString("The SquareDesk database is currently being used by '") + hostname + QString("'.")
                               );
            msgBox.setInformativeText(QString("If you continue, any unsaved changes made by '") + hostname + QString("' might be lost."));
            QAbstractButton *continueButton =
                    msgBox.addButton(tr("&Continue anyway"), QMessageBox::AcceptRole);
            Q_UNUSED(continueButton)
            QAbstractButton *quitButton = msgBox.addButton(tr("&Quit"), QMessageBox::RejectRole);
            theSplash->close();  // if we have a lock problem, let's close the splashscreen before this dialog goes up,
                              //   so splashscreen doesn't cover up the dialog.

            msgBox.exec();
            if (msgBox.clickedButton() == quitButton) {
                exit(-1);
            }
            // else user clicked on "Continue Anyway" button
        } else {
            // probably a recent crash of SquareDesk on THIS device
            // so we're already locked.  Just return, since we already have the lock.
            return;
        }
    }

    // Lock file does NOT exist yet: create a new lock file with our hostname inside
    QFile file2(databaseDir + "/lock.txt");
    file2.open(QIODevice::WriteOnly | QIODevice::Text);
    QTextStream outfile(&file2);
//    qDebug() << "localHostName: " << QHostInfo::localHostName();
    outfile << QHostInfo::localHostName();
    file2.close();
}

void MainWindow::clearLockFile(QString musicRootPath) {
//    qDebug() << "clearLockFile()";
//    QString musicRootPath = prefsManager.GetmusicPath();

    QString databaseDir(musicRootPath + "/.squaredesk");
    QFileInfo checkFile(databaseDir + "/lock.txt");
    if (checkFile.exists()) {
        QFile file(databaseDir + "/lock.txt");
        file.remove();
    }
}



// Add one hierarchical playlist name, e.g. "Jokers/2024/Jokers_2024.01.12", to the treeWidget
//   underneath the given top-level item, creating whatever folder items along the way aren't
//   there yet, and returning the leaf item so the caller can hang a tooltip on it.
// Shared by the Playlists and the Apple Music sections (issue #1751): they build identical
//   hierarchies, and differ only in which root item they hang from and where the names came from.
static QTreeWidgetItem *addPlaylistToTree(QTreeWidgetItem *rootItem, const QString &hierName)
{
    const QStringList parts = hierName.split("/");

    QTreeWidgetItem *parentItem = rootItem;
    for (int i = 0; i < parts.size() - 1; ++i) { // every part but the last is a folder
        QTreeWidgetItem *folderItem = nullptr;
        for (int j = 0; j < parentItem->childCount(); ++j) {
            if (parts[i] == parentItem->child(j)->text(0)) {
                folderItem = parentItem->child(j); // this folder is already here, from a sibling playlist
                break;
            }
        }

        if (folderItem == nullptr) {
            folderItem = new QTreeWidgetItem(parentItem);
            folderItem->setText(0, parts[i]);
        }

        parentItem = folderItem;
    }

    QTreeWidgetItem *leafItem = new QTreeWidgetItem(parentItem);
    leafItem->setText(0, parts.last());
    return leafItem;
}

// The slash-separated path of a treeWidget item, e.g. "Apple Music/Flor/Christmas", used to
//   find the same item again after updateTreeWidget() rebuilds the tree (issue #1774).
static QString treeItemPath(const QTreeWidgetItem *item)
{
    QString path = item->text(0);
    for (const QTreeWidgetItem *parent = item->parent(); parent != nullptr; parent = parent->parent()) {
        path = parent->text(0) + "/" + path;
    }
    return path;
}

// Remember which treeWidget items are expanded, in treeWidgetExpandedPaths and in the prefs, so
//   that updateTreeWidget() can put them back after a rebuild, and so they survive a restart
//   (issue #1774).  Called whenever the user expands or collapses an item.
void MainWindow::saveTreeWidgetExpandedPaths() {
    if (rebuildingTreeWidget) {
        return; // updateTreeWidget() is expanding/collapsing items itself, from treeWidgetExpandedPaths
    }

    // Keep what we know about any top-level section that isn't in the tree right now (e.g. Apple
    //   Music while it's turned off), so that it comes back the way the user left it.
    QSet<QString> topLevelTexts;
    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); ++i) {
        topLevelTexts.insert(ui->treeWidget->topLevelItem(i)->text(0));
    }
    QSet<QString> expandedPaths;
    for (const QString &path : std::as_const(treeWidgetExpandedPaths)) {
        if (!topLevelTexts.contains(path.section("/", 0, 0))) {
            expandedPaths.insert(path);
        }
    }

    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it) {
        if ((*it)->isExpanded()) {
            expandedPaths.insert(treeItemPath(*it));
        }
    }

    treeWidgetExpandedPaths = expandedPaths;

    QStringList sortedPaths(expandedPaths.begin(), expandedPaths.end());
    sortedPaths.sort();
    prefsManager.SettreeWidgetExpandedPaths(sortedPaths.join("\n") + "\n"); // trailing newline: "all collapsed" must not look unset
}

void MainWindow::updateTreeWidget() {

    // updateTreeWidget() throws the whole tree away and rebuilds it, so the items the user had
    //   expanded (treeWidgetExpandedPaths) and the one that was highlighted are put back at the
    //   bottom.  Without this, every rebuild (Prefs OK, a FileWatcher rescan, saving or deleting a
    //   playlist, Resync with Apple Music) collapsed the Apple Music section and every playlist
    //   folder, and lost the highlight (issue #1774).
    rebuildingTreeWidget = true;
    QString previousCurrentPath;
    if (ui->treeWidget->currentItem() != nullptr) {
        previousCurrentPath = treeItemPath(ui->treeWidget->currentItem());
    }

    // updateTreeWidget always rescans for playlists, so we need to clear pathStackPlaylists here.
    pathStackPlaylists->clear();
    // but do NOT clear pathStackNewApplePlaylists, which has a cache of the tracks from new Apple Music playlists

    // GET LIST OF TYPES AND POPULATE TREEWIDGET > TRACKS -------------
    QListIterator<QString> iter(*pathStack); // Tracks = search thru music (MP3, M4A) files

    QStringList types;

    while (iter.hasNext()) {
        QString s = iter.next();
        QString type1 = (s.replace(musicRootPath + "/", "").split("/"))[0];
        QStringList sl1 = type1.split("#!#");
        QString theType = sl1[0];  // the type (of original pathname, before following aliases)

        if (theType != "" && theType != "lyrics" && !theType.contains("$!$")) {  // screen OUT the Apple Music entries
//            types[theType] += 1;
            types.append(theType);
        }
    }

    types.removeDuplicates();
    types.sort(Qt::CaseInsensitive);  // sort them

//    qDebug() << "types: " << types;

    QTreeWidgetItem *tracksItem = new QTreeWidgetItem();
    tracksItem->setText(0, kCharStarStringTracks);
//    tracksItem->setIcon(0, QIcon(":/graphics/darkiTunes.png"));
    tracksItem->setIcon(0, QIcon(":/graphics/icons8-musical-note-60.png"));

//    QMapIterator<QString, int> i(types);
    QStringListIterator i(types);
    while (i.hasNext()) {
        QString s = i.next();
        QTreeWidgetItem *trackTypeItem = new QTreeWidgetItem(tracksItem); // child of tracksItem
//        trackTypeItem->setText(0, i.key());
        trackTypeItem->setText(0, s);
    }

    ui->treeWidget->clear();
    ui->treeWidget->insertTopLevelItem(0, tracksItem);

    // --------------------------------------------------------------------
    // GET LIST OF LOCAL PLAYLISTS AND POPULATE TREEWIDGET > PLAYLISTS ----------
    QStringList playlists;

    QDirIterator it(musicRootPath + "/playlists", QStringList() << "*.csv", QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);

    while(it.hasNext()) {
        QString thePath = it.next().replace(musicRootPath + "/", "");
        QString theType = (thePath.split("/"))[0];

//        qDebug() << "thePath/theType = " << theType << thePath;

        if (theType == "playlists") {
            QString thePath2 = thePath.replace("playlists/", "");
            if (thePath2.endsWith("csv") && !thePath2.startsWith("templates/")) {
                playlists.append(thePath2.replace(".csv", ""));
            }
        }
    }

    playlists.sort(Qt::CaseInsensitive);

    // NOTE: Apple Music playlists used to be merged into this list, so that they showed up under
    //   Playlists with an Apple symbol in front of each name to tell them apart.  They have their
    //   own top-level item now, built further down from their own pathStack (issue #1751), so
    //   Playlists holds local SquareDesk playlists and nothing else.

    // top level Playlists item with icon
    QTreeWidgetItem *playlistsItem = new QTreeWidgetItem();
    playlistsItem->setText(0, kCharStarStringPlaylists);
//    playlistsItem->setIcon(0, QIcon(":/graphics/darkPlaylists.png"));
    playlistsItem->setIcon(0, QIcon(":/graphics/icons8-menu-64.png"));
    ui->treeWidget->addTopLevelItem(playlistsItem);  // add this one to the tree

    // insert filenames
    for (const auto &fileName : std::as_const(playlists))
    {
        addPlaylistToTree(playlistsItem, fileName);
    }

    // TODO: remove all of the local playlist entries from the pathStack

    // and replace them with:
    // Now, find all of the playlist entries, and stick the songs into the pathStack without Greek Xi
    for (const auto &fileName : std::as_const(playlists)) {

        QString fullPathName = musicRootPath + "/playlists/" + fileName + ".csv";
        QFile file(fullPathName);
        // qDebug() << "fullPathName:" << fullPathName;
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            QString line;

            // header
            line = in.readLine();
            if (line == "relpath,pitch,tempo") {
                // qDebug() << "GOOD HEADER.";
            } else {
                continue; // skip playlists whose format we do not understand
            }

            int currentLineNumber = 1;
            while (!in.atEnd()) {
                line = in.readLine();
                QStringList SL = parseCSV(line);
                // relpath,pitch,tempo
                if (SL.length() != 3) {
                    continue; // ignore lines that don't parse to exactly 3 fields
                }
                QString relpath = SL[0];
                QString fullPath = musicRootPath + relpath;
                // QStringList relPathSplit = relpath.split("/");
                // int lastIndex = relPathSplit.size() - 1;
                QString extraZero = (currentLineNumber < 10 ? "0" : "");   // playlists can contain line numbers up to 99 == 01, 02, ... 10, 11, ... 99
                extraZero        += (currentLineNumber < 100 ? "0" : "");  // playlists can contain line numbers up to 999 == 001, 002, ... 099, 100, ... 999
                // relPathSplit[lastIndex] = extraZero + QString::number(currentLineNumber++)  + " - " + relPathSplit[lastIndex];
                // QString revisedrelpath = relPathSplit.join("/");
                // QString revisedFullPath = musicRootPath + revisedrelpath;
                QString pitch = SL[1];
                QString tempo = SL[2];
                // e.g. "SquareDeskPlaylistName%!%pitch,tempo,currentPlaylistLineNumber#!#FullPathname"
                QString pathStackEntry = fileName + "%!%" + pitch + "," + tempo + "," + extraZero + QString::number(currentLineNumber++) + "#!#" + fullPath;
                // qDebug() << pathStackEntry;
                pathStackPlaylists->append(pathStackEntry);
            }

            file.close();
        } else {
            // Handle file opening error
        }

    }

    // --------------------------------------------------------------------
    // GET LIST OF PLAYLISTS AND POPULATE TREEWIDGET > APPLE MUSIC ----------
    // Apple Music playlists get their own top-level item, hierarchical exactly like Playlists
    //   (issue #1751).  The Apple symbol goes on THIS item and nowhere below it, the same way
    //   the Tracks and Playlists icons sit on their top-level item alone -- being in this
    //   section is what identifies a playlist as Apple's, so repeating the mark on every child
    //   says nothing extra.
    // These names come out of allAppleMusicPlaylists rather than off the disk, and their tracks
    //   live in pathStackNewApplePlaylists, which getAppleMusicInfo() filled on the last resync
    //   and which we deliberately do NOT clear at the top of this function.
    if (prefsManager.GetenableAppleMusic()) {
        QStringList appleMusicPlaylists;
        for (const QStringList &list : std::as_const(allAppleMusicPlaylists)) {
            if (!list.isEmpty()) {
                appleMusicPlaylists.append(list.first()); // hierarchical playlist name, e.g. "Flor/Christmas"
            }
        }

        appleMusicPlaylists.removeDuplicates(); // one entry per TRACK comes in, and we want one per PLAYLIST
        appleMusicPlaylists.sort(Qt::CaseInsensitive);

        // If nothing came back -- the user has no playlists, or Music isn't set up on this Mac --
        //   don't put up an empty section for them to click on.
        if (!appleMusicPlaylists.isEmpty()) {
            QTreeWidgetItem *appleMusicItem = new QTreeWidgetItem();
            appleMusicItem->setText(0, kCharStarStringAppleMusic);
            appleMusicItem->setIcon(0, QIcon(":/graphics/icons8-apple-48.png"));
            ui->treeWidget->addTopLevelItem(appleMusicItem);

            for (const auto &hierName : std::as_const(appleMusicPlaylists)) {
                QTreeWidgetItem *leafItem = addPlaylistToTree(appleMusicItem, hierName);

                // Smart Apple Music playlists look exactly like static ones here (both read-only,
                //   both imported the same way), but their contents are maintained by Music and
                //   can change between resyncs, so say so in a tooltip (issue #1740).
                if (allAppleMusicSmartPlaylistNames.contains(hierName)) {
                    leafItem->setToolTip(0, "Apple Music smart playlist - contents are maintained by Music");
                }
            }
        }
    }

    // --------------------------------------------------------------------
    // PUT BACK THE USER'S EXPANDED ITEMS AND HIGHLIGHT (issue #1774) ----------
    // Items the user has never expanded (e.g. a new playlist folder) come out collapsed.  A
    //   first-time user gets Tracks and Playlists expanded, from the pref's default value.
    QTreeWidgetItem *previousCurrentItem = nullptr;
    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it) {
        QString path = treeItemPath(*it);
        if (path == previousCurrentPath) {
            previousCurrentItem = *it;
        }
        if ((*it)->childCount() > 0) {
            (*it)->setExpanded(treeWidgetExpandedPaths.contains(path));
        }
    }

    // Re-highlighting the item must not go through on_treeWidget_itemSelectionChanged(), which
    //   would clear the search field and reload the songTable -- the songTable is still showing
    //   what this item selected, so there is nothing to reload.
    // If the item is gone (e.g. the playlist was just deleted), nothing is highlighted, which is
    //   what clear() left us with anyway.
    if (previousCurrentItem != nullptr) {
        const QSignalBlocker blocker(ui->treeWidget);
        ui->treeWidget->setCurrentItem(previousCurrentItem);
    }

    rebuildingTreeWidget = false;
}

void addStringToLastRowOfSongTable(QColor &textCol, MyTableWidget *songTable,
                                   QString str, int column)
{
    QTableWidgetItem *newTableItem;
    if (column == kNumberCol || column == kAgeCol || column == kPitchCol || column == kTempoCol) {
        newTableItem = new TableNumberItem( str.trimmed() );  // does sorting correctly for numbers
    } else if (column == kLabelCol) {
        newTableItem = new TableLabelItem( str.trimmed() );  // does sorting correctly for labels
    } else {
        newTableItem = new QTableWidgetItem( str.trimmed() );
    }
    newTableItem->setFlags(newTableItem->flags() & ~Qt::ItemIsEditable);      // not editable
    newTableItem->setForeground(textCol);
    if (column == kRecentCol || column == kAgeCol || column == kPitchCol || column == kTempoCol) {
        newTableItem->setTextAlignment(Qt::AlignCenter);
    }
    songTable->setItem(songTable->rowCount()-1, column, newTableItem);
}

static QString getTitleColText(MyTableWidget *songTable, int row)
{
    return dynamic_cast<QLabel*>(songTable->cellWidget(row,kTitleCol))->text();
}

QString getTitleColTitle(MyTableWidget *songTable, int row)
{
    QString title = getTitleColText(songTable, row);

    title.replace(spanPrefixRemover, "\\1"); // remove <span style="color:#000000"> and </span> title string coloring

    int where = title.indexOf(title_tags_remover);
    if (where >= 0) {
        title.truncate(where);
    }

    title.replace("&quot;","\"").replace("&amp;","&").replace("&gt;",">").replace("&lt;","<");  // if filename contains HTML encoded chars, put originals back

    return title;
}

// --------------------------------------------------------------------------------
QString MainWindow::FormatTitlePlusTags(const QString &title, bool setTags, const QString &strtags, QString titleColor)
{
    // qDebug() << "FormatTitlePlusTags:" << title << setTags << strtags << titleColor;
    QString titlePlusTags(title.toHtmlEscaped());

    // if the titleColor is not explicitly specified (defaults to ""), do not add a <span> to specify color.
    // but if specified, surround the title with a span that specifies its color.
    if (titleColor != "") {
        titlePlusTags = QString("<span style=\"color: %1;\">").arg(titleColor) + titlePlusTags + QString("</span>");
//        qDebug() << "titlePlusTags: " << titlePlusTags;
    }

    if (setTags && !strtags.isEmpty() && ui->actionViewTags->isChecked())
    {
        titlePlusTags += "&nbsp;";
        QStringList tags = strtags.split(" ");
        for (const auto &tag : tags)
        {
            QString tagTrimmed(tag.trimmed());
            if (tagTrimmed.length() > 0)
            {
                QPair<QString,QString> color = songSettings.getColorForTag(tag);
//                QString prefix = title_tags_prefix.arg(color.first).arg(color.second);
                QString prefix = title_tags_prefix.arg(color.first, color.second);
                titlePlusTags +=  prefix + tag.toHtmlEscaped() + title_tags_suffix;
            }
        }
    }
    return titlePlusTags;
}

// --------------------------------------------------------------------------------

// --------------------------------------------------------------------------------
// filter from a pathStack into the songTable, BUT
//   nullptr: just refresh what's there (currentlyShowingPathStack)
//   pathStack, pathStackPlaylists: use one of these
//
// Note: if aPathStack == currentShowingPathStack, then don't do anything
QStringList MainWindow::getUncheckedItemsFromCurrentCallList()
{
    QStringList uncheckedItems;
    for (int row = 0; row < ui->tableWidgetCallList->rowCount(); ++row)
    {
        if (ui->tableWidgetCallList->item(row, kCallListCheckedCol)->checkState() == Qt::Unchecked)
        {
            uncheckedItems.append(ui->tableWidgetCallList->item(row, kCallListNameCol)->data(0).toString());
        }
    }
    return uncheckedItems;
}

static void addToProgramsAndWriteTextFile(QStringList &programs, QDir outputDir,
                                   const char *filename,
                                   const char *fileLines[])
{
    // write the program file IFF it doesn't already exist
    // this allows users to modify the files manually, and they
    //   won't get overwritten by us at startup time.
    // BUT, if there are updates from us, the user will now have to manually
    //   delete those files, so that they will be recreated from the newer versions.

    // NOTE: the ONLY test is the exact filename.  We intentionally do NOT skip creation just
    //   because some other numbered file with the same program name exists (e.g. an older
    //   030.Mainstream26.txt does not suppress the new 031.Mainstream26.txt).  See issue #1717.

    QString outputFile = outputDir.canonicalPath() + "/" + filename;

    QFileInfo info(outputFile);
    if (!info.exists()) {
        QFile file(outputFile);
        if (file.open(QIODevice::ReadWrite)) {
            QTextStream outStream(&file);
            for (int i = 0; fileLines[i]; ++i)
            {
                // qDebug() << "writing new program file:" << fileLines[i];
                outStream << fileLines[i] << ENDL;  // write to file
            }
            programs << outputFile; // and append to programs list
        }
    } else {
        programs << outputFile; // just append filename to programs list
    }
}

void MainWindow::loadDanceProgramList(QString lastDanceProgram)
{
    ui->comboBoxCallListProgram->clear();
    QListIterator<QString> iter(*pathStackReference); // Reference items are now in the pathStackReference
    QStringList programs;

    while (iter.hasNext()) {
        QString s = iter.next();

        // Dance Program file names must begin with 0 then exactly 2 numbers followed by a dot, followed by the dance program name, dot text.
//        if (QRegularExpression("reference/0[0-9][0-9]\\.[a-zA-Z0-9' ]+\\.txt$", Qt::CaseInsensitive).indexIn(s) != -1)  // matches the Dance Program files in /reference
        static QRegularExpression re1("reference/0[0-9][0-9]\\.[a-zA-Z0-9'\\- ]+\\.txt$", QRegularExpression::CaseInsensitiveOption);
        if (s.indexOf(re1) != -1)  // matches the Dance Program files in /reference
        {
            // qDebug() << "Dance Program Match:" << s;
            QStringList sl1 = s.split("#!#");
//            QString type = sl1[0];  // the type (of original pathname, before following aliases)
            QString origPath = sl1[1];  // everything else
            QFileInfo fi(origPath);
            if (fi.dir().canonicalPath().endsWith("/reference", Qt::CaseInsensitive))
            {
                programs << origPath;
            }
        }
    }

    // qDebug() << "Programs" << programs << programs.length();

    QString referencePath = musicRootPath + "/reference";
    QDir outputDir(referencePath);
    // if (!outputDir.exists())
    // {
    //     outputDir.mkpath(".");
    // }

    // addToProgramsAndWriteTextFile NEW BEHAVIOR:
    //   checks to see if a program with that name exists,
    //     and if not, it creates it and adds it to the list
    //
    // As of the Sept 2026 Callerlab definitions, these are the only Dance Programs that we create.
    //   The old ones (basic1, basic2, SSD, NEW mainstream teaching order, mainstream, plus, a1, a2)
    //   are deprecated.  We no longer create them, but any that are already in the user's
    //   reference folder are still found by the scan above, and still appear in the pulldown,
    //   until the user deletes them.
    // NOTE: all four use new filenames, because addToProgramsAndWriteTextFile() never overwrites
    //   an existing file, so existing users would otherwise never see the updated lists.  The
    //   Mainstream26/Plus26 numbers are 031/041, so that they sort just after any deprecated
    //   030.mainstream.txt/040.plus.txt the user has not deleted yet.  See issue #1717.
    addToProgramsAndWriteTextFile(programs, outputDir, "031.Mainstream26.txt", danceprogram_mainstream26);
    addToProgramsAndWriteTextFile(programs, outputDir, "041.Plus26.txt",       danceprogram_plus26);
    addToProgramsAndWriteTextFile(programs, outputDir, "050.A1-26.txt",        danceprogram_a1_26);
    addToProgramsAndWriteTextFile(programs, outputDir, "060.A2-26.txt",        danceprogram_a2_26);

    programs.sort(Qt::CaseInsensitive);
    programs.removeDuplicates();  // belt-and-suspenders: never show the same file twice in the pulldown

    QListIterator<QString> program(programs);
    while (program.hasNext())
    {
        QString origPath = program.next();
        QString name;
        QString program;
        breakDanceProgramIntoParts(origPath, name, program);
        ui->comboBoxCallListProgram->addItem(name, origPath);
    }

    if (ui->comboBoxCallListProgram->maxCount() == 0)
    {
        ui->comboBoxCallListProgram->addItem("<no dance programs found>", "");
    }

    for (int i = 0; i < ui->comboBoxCallListProgram->count(); ++i)
    {
        if (ui->comboBoxCallListProgram->itemText(i) == lastDanceProgram)
        {
            ui->comboBoxCallListProgram->setCurrentIndex(i);
            break;
        }
    }
}

void MainWindow::titleLabelDoubleClicked(QMouseEvent * /* event */)
{
    int row = selectedSongRow();
    if (row >= 0) {
        on_songTable_itemDoubleClicked(ui->songTable->item(row, kPathCol));
    } else {
        // more than 1 row or no rows at all selected (BAD)
    }
}

void MainWindow::on_actionClear_Search_triggered()
{
    ui->search->setText("");
    ui->search->setFocus();  // When Clear Search is clicked (or ESC ESC), set focus to the search field, so that UP/DOWN works

    // on_clearSearchButton_clicked();
}

void MainWindow::on_actionPitch_Up_triggered()
{
    ui->pitchSlider->setValue(ui->pitchSlider->value() + 1);
}

void MainWindow::on_actionPitch_Down_triggered()
{
    ui->pitchSlider->setValue(ui->pitchSlider->value() - 1);
}

void MainWindow::on_actionAutostart_playback_triggered()
{
    // Guard against accessing UI widgets during early startup/shutdown
    if (!ui || !ui->actionAutostart_playback) {
        return;
    }

    // the Autostart on Playback mode setting is persistent across restarts of the application
    prefsManager.Setautostartplayback(ui->actionAutostart_playback->isChecked());
}

void MainWindow::on_actionImport_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);
    // qDebug() << "IMPORT TRIGGERED";
 
    ImportDialog *importDialog = new ImportDialog();
    setDynamicPropertyRecursive(importDialog, "theme", currentThemeString);

    int dialogCode = importDialog->exec();
    RecursionGuard keypress_guard(trapKeypresses);
    if (dialogCode == QDialog::Accepted)
    {
        importDialog->importSongs(songSettings, pathStack); // insert into pathStack for SONGS
        loadMusicList(pathStack, currentTypeFilter, true, true);
    }
    delete importDialog;
    importDialog = nullptr;
}

void MainWindow::on_actionExport_Play_Data_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);

    SongHistoryExportDialog *dialog = new SongHistoryExportDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->populateOptions(songSettings);
    int dialogCode = dialog->exec();
    RecursionGuard keypress_guard(trapKeypresses);
    if (dialogCode == QDialog::Accepted)
    {
        QString lastExportSaveHistoryDir = prefsManager.MySettings.value("lastExportSaveHistoryDir").toString();
        QString lastExportSaveHistoryExt = prefsManager.MySettings.value("lastExportSaveHistoryExt", ".csv").toString();

        lastExportSaveHistoryDir = dialog->exportSongPlayData(songSettings, lastExportSaveHistoryDir, lastExportSaveHistoryExt, this);

        if (lastExportSaveHistoryDir != "") {
            prefsManager.MySettings.setValue("lastExportSaveHistoryDir", lastExportSaveHistoryDir);
            prefsManager.MySettings.setValue("lastExportSaveHistoryExt", lastExportSaveHistoryExt);
        }
    }
    delete dialog;
    dialog = nullptr;
}

void MainWindow::on_actionExport_Current_Song_List_triggered()
{
    // Ask me where to save it...
    RecursionGuard dialog_guard(inPreferencesDialog);

    QString startingPath = QDir::homePath() + "/currentSongList.csv";
    QString filename = QFileDialog::getSaveFileName(this,
                                                    tr("Export Current Song List"),
                                                    startingPath,
                                                    tr("CSV (*.csv)"));

    if (!filename.isNull())
    {
        QFile CSVfile(filename);
        CSVfile.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream outfile(&CSVfile);
        outfile << "type,label,title,tags\n"; // HEADER ----------

        for (int row=0; row < ui->songTable->rowCount(); row++) {
            if (!ui->songTable->isRowHidden(row)) {
                QString songTitle = getTitleColTitle(ui->songTable, row).trimmed();
                songTitle.replace("\"", "\"\"");  // Titles can have double quotes in them, must quote them
                QString songType = ui->songTable->item(row,kTypeCol)->text().toLower().trimmed();
                QString songLabel = ui->songTable->item(row,kLabelCol)->text().toUpper().trimmed();

                QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
                pathToMP3.replace(musicRootPath,"");

                SongSetting settings;
                songSettings.loadSettings(pathToMP3, settings);

                // qDebug() << songTitle << songType << songLabel << pathToMP3 << settings.getTags();

                const QString dq = "\""; // double quote

                // WRITE A SINGLE ROW ------------
                outfile << dq << songType << dq << ",";
                outfile << dq << songLabel << dq << ",";
                outfile << dq << songTitle << dq << ",";
                if (settings.isSetTags()) {
                    outfile << dq << settings.getTags() << dq << "\n";  // HAS TAGS (which never themselves contain double quotes)
                } else {
                    outfile << dq << dq << "\n";                        // DOES NOT HAVE ANY TAGS
                }
            }
        }

        CSVfile.close();
    }
}

void MainWindow::on_actionExport_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);

    if (/* DISABLES CODE */ (true))
    {
        QString filename =
            QFileDialog::getSaveFileName(this, tr("Select Export File"),
                                         QDir::homePath(),
                                         tr("Comma Separated (*.csv);;Tab Separated (*.tsv)")); // defaults to CSV
        if (!filename.isNull())
        {
            QFile file( filename );
            if ( file.open(QIODevice::WriteOnly) )
            {
                QTextStream stream( &file );

                enum ColumnExportData outputFields[7];
                int outputFieldCount = sizeof(outputFields) / sizeof(*outputFields);
                char separator = filename.endsWith(".csv", Qt::CaseInsensitive) ? ',' :
                    '\t';

                outputFields[0] = ExportDataFileName;
                outputFields[1] = ExportDataPitch;
                outputFields[2] = ExportDataTempo;
                outputFields[3] = ExportDataIntro;
                outputFields[4] = ExportDataOutro;
                outputFields[5] = ExportDataVolume;
                outputFields[6] = ExportDataCuesheetPath;

                exportSongList(stream, songSettings, pathStack,  // export list of SONGS only
                               outputFieldCount, outputFields,
                               separator,
                               true, true, songTypeNamesForSinging + songTypeNamesForCalled + songTypeNamesForPatter); // export using RELATIVE pathnames only, so it's portable
            }
        }
    }
    else
    {
        // THIS CODE IS OBSOLETE NOW
        ExportDialog *exportDialog = new ExportDialog();
        setDynamicPropertyRecursive(exportDialog, "theme", currentThemeString);

        int dialogCode = exportDialog->exec();
        RecursionGuard keypress_guard(trapKeypresses);
        if (dialogCode == QDialog::Accepted)
        {
            exportDialog->exportSongs(songSettings, pathStack);
        }
        delete exportDialog;
        exportDialog = nullptr;
    }
}

void MainWindow::AddHotkeyMappingsFromMenus(QHash<QString, KeyAction *> &hotkeyMappings)
{
    // Add the menu hotkeys back in.
    for (auto binding = keybindingActionToMenuAction.cbegin(); binding != keybindingActionToMenuAction.cend(); ++binding)
    {
        if (binding.value() && !hotkeyMappings.contains(binding.value()->shortcut().toString()))
        {
            hotkeyMappings[binding.value()->shortcut().toString()] =
                KeyAction::actionByName(binding.key());
        }
    }    
}

void MainWindow::AddHotkeyMappingsFromShortcuts(QHash<QString, KeyAction *> &hotkeyMappings)
{
    for (auto hotkey = hotkeyShortcuts.cbegin(); hotkey != hotkeyShortcuts.cend(); ++hotkey)
    {
        QVector<QShortcut *> shortcuts(hotkey.value());
        for (int keypress = 0; keypress < shortcuts.length(); ++keypress)
        {
            QShortcut *shortcut = shortcuts[keypress];
            if (shortcut->isEnabled())
            {
                hotkeyMappings[shortcut->key().toString()] = KeyAction::actionByName(hotkey.key());
            }
        }
    }
}

// --------------------------------------------------------
void MainWindow::on_actionPreferences_triggered()
{
    RecursionGuard dialog_guard(inPreferencesDialog);
    trapKeypresses = false;
//    on_stopButton_clicked();  // stop music, if it was playing...
    QHash<QString, KeyAction *> hotkeyMappings;

    AddHotkeyMappingsFromShortcuts(hotkeyMappings);
    AddHotkeyMappingsFromMenus(hotkeyMappings);

    prefDialog = new PreferencesDialog(&soundFXname, this);

    setDynamicPropertyRecursive(prefDialog, "theme", currentThemeString);

    prefsManager.SetHotkeyMappings(hotkeyMappings);
    prefsManager.setTagColors(songSettings.getTagColors());
    prefsManager.populatePreferencesDialog(prefDialog);
    prefDialog->songTableReloadNeeded = false;  // nothing has changed...yet.

    prefDialog->swallowSoundFX = false;  // OK to play soundFX now

    prefDialog->setClubInfoList(songSettings.getClubInfo());   // the first time, seeded from the sessions (issue #1721)
    prefDialog->setSelectedClubId(prefsManager.GetprefsDialogLastClubId());   // the club selected last time

    // modal dialog
    int dialogCode = prefDialog->exec();
    trapKeypresses = true;

    // Remember the selected club, on Cancel too: it's where the user was, not a setting.  A club
    //   added in this visit has no rowid yet; that case is handled after it's saved, below.
    int selectedClubRow = prefDialog->getSelectedClubRow();
    if (selectedClubRow >= 0 && prefDialog->getClubInfoList()[selectedClubRow].id != -1) {
        prefsManager.SetprefsDialogLastClubId(prefDialog->getClubInfoList()[selectedClubRow].id);
    }

    QString oldMusicRootPath = prefsManager.GetmusicPath();

    // the other prefs that change what findMusic() produces (see below, issue #1774)
    bool oldEnableAppleMusic      = prefsManager.GetenableAppleMusic();
    bool oldEnableCuesheetSearch  = prefsManager.GetenableCuesheetSearch();
    bool oldEnableNewFileWatcher  = prefsManager.GetenableNewFileWatcher();
    QString oldAppleMusicSettings = AppleMusicFilter::settingsSignature(prefsManager);  // issue #1805

    // act on dialog return code
    if(dialogCode == QDialog::Accepted) {
        // OK clicked

        // Applying settings can take a noticeable while: the Apple Music library is re-read, the
        //   song table is rebuilt, and the palette slots are reloaded.  Until now that was a
        //   silent pause with the dialog already dismissed and nothing to look at.
        // Add one dot per phase, the same idiom findMusic() uses during a scan, so the pause
        //   visibly makes progress instead of looking frozen.  The phases are NOT equal slices
        //   of time -- they just show forward motion.
        // ExcludeUserInputEvents for the same reason findMusic() uses it: the event loop needs to
        //   run far enough to repaint the status bar, but not far enough to deliver a click that
        //   would re-enter any of this.
        // (issue #1743)
        int applyPhase = 0;
        auto applyProgress = [&]() {
            ui->statusBar->showMessage("Applying settings" + QString(++applyPhase, '.'));
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        };

        applyProgress(); // "." -- settings being written out

        // Save the new value for musicPath --------
        prefsManager.extractValuesFromPreferencesDialog(prefDialog);
        songSettings.setTagColors(prefsManager.getTagColors());

        // #1724: the auto-scroll default changes what EVERY non-overridden cuesheet does, and
        //   changes the auto-scroll button's icon (not just its background) for the open one.
        autoScrollCuesheetsByDefault = prefsManager.Getenableautoscrolllyrics();
        updateAutoScrollButton();
        QHash<QString, KeyAction *> hotkeyMappings = prefsManager.GetHotkeyMappings();
        SetKeyMappings(hotkeyMappings, hotkeyShortcuts);
        updateHotkeyTooltips(); // tooltips reflect the actual current key bindings (issue #1644)
        songSettings.setDefaultTagColors( prefsManager.GettagsBackgroundColorString(), prefsManager.GettagsForegroundColorString());

        QString newMusicRootPath = prefsManager.GetmusicPath();

        if (oldMusicRootPath != newMusicRootPath) {
//            qDebug() << "MUSIC ROOT PATH CHANGED!";
            // before we actually make the change to the music root path,

            // Flush anything the playlistSlotWatcherTimer hasn't written yet, while musicRootPath still
            //   points at the OLD music directory, then empty out the slots.
            // NOTE: as at quit time, we don't ask the user about unsaved 'Untitled playlists' anymore.  We
            //   pass false to clearSlot() so their autosaves stay behind in the OLD music directory, and so
            //   they come back if the user ever switches back to it (issue #1688)
            for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
                if (slotModified[i]) {
                    saveSlotNow(i);
                }
                clearSlot(i, false);  // clear out the slot, mark not modified, and no relPathInSlot
            }

            // and do NOT reload these slots when app restarts
            prefsManager.SetlastPlaylistLoaded("");
            prefsManager.SetlastPlaylistLoaded2("");
            prefsManager.SetlastPlaylistLoaded3("");

            // if the cuesheet was edited, allow last minute save
            maybeSaveCuesheet(2);  // 2 options: don't save or save, no cancel

            // 1) release the lock on the old music directory (if it exists), before we change the music root path
            clearLockFile(oldMusicRootPath);

            musicRootPath = prefsManager.GetmusicPath(); // FROM HERE ON IN, IT'S THE NEW MUSICDIR ---------

            // 2) take a lock on the new music directory
            checkLockFile();

            maybeMakeAllRequiredFolders(); // make all the required folders (if needed) in the NEW musicDir

            maybeInstallSoundFX();
            maybeInstallReferencefiles();

            // 3) TODO: clear out the cuesheet from the UI
            // 4) TODO: clear out the reference tab from the UI and reload
        }

        // USER SAID "OK", SO HANDLE THE UPDATED PREFS ---------------
        musicRootPath = prefsManager.GetmusicPath();

        songSettings.setClubInfo(prefDialog->getClubInfoList());   // issue #1721
        if (selectedClubRow >= 0 && prefDialog->getClubInfoList()[selectedClubRow].id == -1) {
            QList<ClubInfo> savedClubs = songSettings.getClubInfo();   // same order, now with rowids
            if (selectedClubRow < savedClubs.size()) {
                prefsManager.SetprefsDialogLastClubId(savedClubs[selectedClubRow].id);
            }
        }

        clubsChanged();   // the clubs or their schedules may have changed

        // musicDirChanged is true iff a full scan actually ran, i.e. something changed on disk
        //   since the last scan -- the songTable must be reloaded in that case, or the new songs
        //   sit in the pathStack unseen (Issue #1719).
        // Only call findMusic() if a pref that changes what it produces actually changed (issue #1774).
        //   Every other pref just changes how the songTable is drawn, and songTableReloadNeeded
        //   covers those.  Calling it unconditionally reopened the database, re-read the whole
        //   Apple Music library, and rebuilt the treeWidget (collapsing its Apple Music section)
        //   on every OK.
        //   - the music directory: everything must be rescanned (and the database reopened)
        //   - Apple Music on/off: adds or removes the Apple Music tracks and playlists
        //   - ?call search on/off: findMusic() builds or frees the cuesheet search index
        //   - FileWatcher turned ON: pick up songs added while it was off (Issue #1719)
        //   - any Apple Music import setting (filter, Type mapping, Label field): each track's Type,
        //     Label and playlist membership are worked out once, at import, so a change there does
        //     nothing until Apple Music is re-imported.  Without this, the table kept showing Types
        //     from the old mapping, even though the Preferences preview showed the new one
        //     (issue #1805).
        const bool appleMusicSettingsChanged = prefsManager.GetenableAppleMusic()
            && (oldAppleMusicSettings != AppleMusicFilter::settingsSignature(prefsManager));
        bool rescanNeeded = (oldMusicRootPath != newMusicRootPath)
                            || appleMusicSettingsChanged
                            || (oldEnableAppleMusic != prefsManager.GetenableAppleMusic())
                            || (oldEnableCuesheetSearch != prefsManager.GetenableCuesheetSearch())
                            || (!oldEnableNewFileWatcher && prefsManager.GetenableNewFileWatcher());

        // Of those, only these need Apple Music read again.  The ?call search and FileWatcher prefs
        //   don't change anything Apple Music hands us, so findMusic() keeps what it has for those.
        //   A new music root means a new database, which hasn't had its Apple Music rows re-keyed
        //   or its Apple Music plays imported yet (issue #1784).
        if ((oldMusicRootPath != newMusicRootPath)
            || appleMusicSettingsChanged
            || (oldEnableAppleMusic != prefsManager.GetenableAppleMusic())) {
            invalidateAppleMusicImport();
        }

        bool musicDirChanged = false;
        if (rescanNeeded) {
            applyProgress(); // ".." -- about to re-scan (findMusic shows its own message if it really scans)
            musicDirChanged = findMusic(musicRootPath, true);
            applyProgress(); // "..." -- music directory and Apple Music re-read
        }

        // ?call cuesheet search (Issue #1598): findMusic() just built the index (with a progress
        //   dialog) if the checkbox was just turned on, or freed it if it was just turned off.
        //   Read the cuesheet text now too, while a wait is expected, rather than making the
        //   first ?call keystroke pay for it.
        if (prefsManager.GetenableCuesheetSearch()) {
            loadCuesheetSearchText();
        }
        updateSearchTooltip();
        on_search_textChanged(ui->search->text()); // a "?..." already in the search field changes meaning

        switchToLyricsOnPlay = prefsManager.GetswitchToLyricsOnPlay();
        updateAppleMusicMenuItems(); // the "Resync with Apple Music" item follows the Apple Music pref

        // FileWatcher on/off (Issue #1669): watch paths are only registered while the
        // "Rescan Music Directory when new songs are added" pref is ON (registering them
        // costs ~300ms on a large library, so startup skips it when the pref is OFF).
        if (prefsManager.GetenableNewFileWatcher()) {
            if (musicRootWatcher.directories().isEmpty()) {
                initializeMusicRootWatcher(); // user just turned it ON -- register the watch paths now
            }
        } else {
            if (!musicRootWatcher.directories().isEmpty()) {
                musicRootWatcher.removePaths(musicRootWatcher.directories()); // user just turned it OFF
            }
        }

        // Save the new value for music type colors --------
        patterColorString = prefsManager.GetpatterColorString();
        singingColorString = prefsManager.GetsingingColorString();
        calledColorString = prefsManager.GetcalledColorString();
        extrasColorString = prefsManager.GetextrasColorString();

        if (prefsManager.GetSwapSDTabInputAndAvailableCallsSides() != sdSliderSidesAreSwapped)
        {
            // if they are in the wrong swappage, swap them.  This is a toggle.
            sdSliderSidesAreSwapped = prefsManager.GetSwapSDTabInputAndAvailableCallsSides();
            ui->splitterSDTabHorizontal->addWidget(ui->splitterSDTabHorizontal->widget(0));
        }

        // ----------------------------------------------------------------
        // Show the Lyrics tab, if it is enabled now
//        lyricsTabNumber = (showTimersTab ? 2 : 1);

        ui->tabWidget->setTabText(lyricsTabNumber, CUESHEET_TAB_NAME);

        // -----------------------------------------------------------------------
        // Save the new settings for experimental break and patter timers --------
        tipLengthTimerEnabled = prefsManager.GettipLengthTimerEnabled();  // save new settings in MainWindow, too
        tipLength30secEnabled = prefsManager.GettipLength30secEnabled();
        tipLengthTimerLength = prefsManager.GettipLengthTimerLength();
        tipLengthAlarmAction = prefsManager.GettipLengthAlarmAction();

        breakLengthTimerEnabled = prefsManager.GetbreakLengthTimerEnabled();
        breakLengthTimerLength = prefsManager.GetbreakLengthTimerLength();
        breakLengthAlarmAction = prefsManager.GetbreakLengthAlarmAction();

        // and tell the clock, too.
        ui->theSVGClock->tipLengthTimerEnabled = tipLengthTimerEnabled;
        ui->theSVGClock->tipLength30secEnabled = tipLength30secEnabled;
        ui->theSVGClock->tipLengthAlarmMinutes = tipLengthTimerLength;
        ui->theSVGClock->tipLengthAlarm = tipLengthAlarmAction;

        ui->theSVGClock->breakLengthTimerEnabled = breakLengthTimerEnabled;
        ui->theSVGClock->breakLengthAlarmMinutes = breakLengthTimerLength;

        // ----------------------------------------------------------------
        // Save the new value for experimentalClockColoringEnabled --------
        clockColoringHidden = !prefsManager.GetexperimentalClockColoringEnabled();
        // analogClock->setHidden(clockColoringHidden);
        ui->theSVGClock->setHidden(clockColoringHidden);

        SetAnimationSpeed(static_cast<AnimationSpeed>(prefsManager.GetAnimationSpeed()));
        
        {
            QString value;
            value = prefsManager.GetMusicTypeSinging();
            songTypeNamesForSinging = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypePatter();
            songTypeNamesForPatter = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypeExtras();
            songTypeNamesForExtras = value.toLower().split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetMusicTypeCalled();
            songTypeNamesForCalled = value.split(";", Qt::KeepEmptyParts);

            value = prefsManager.GetToggleSingingPatterSequence();
            songTypeToggleList = value.toLower().split(';', Qt::KeepEmptyParts);
        }
        songFilenameFormat = static_cast<enum SongFilenameMatchingType>(prefsManager.GetSongFilenameFormat());

        // appleMusicSettingsChanged: findMusic() re-imported Apple Music above, but reports that
        //   nothing on disk changed, so the table and slots need telling separately (issue #1805).
        if (prefDialog->songTableReloadNeeded || musicDirChanged || appleMusicSettingsChanged) {
//            qDebug() << "LOAD MUSIC LIST TRIGGERED FROM PREFERENCES TRIGGERED";

            loadMusicList(nullptr, currentTypeFilter, true, true); // just refresh whatever is there
            filterMusic();  // and re-apply whatever is in the search field, because loadMusicList
                                //   makes every row visible again (Issue #1719).  This is the same
                                //   load-then-filter pair that musicRootModified() does.
            applyProgress();    // "...." -- song table rebuilt
            reloadPaletteSlots();
        }

        // The tip numbers vs. line numbers setting may have just changed, so relabel the # column
        //   of each palette slot right now, rather than waiting for the next reload (issue #1714)
        refreshAllPlaylists();
        applyProgress(); // "....." -- palette slots reloaded

        if (prefsManager.GetenableAutoAirplaneMode()) {
            // if the user JUST set the preference, turn Airplane Mode on RIGHT NOW (radios OFF).
            airplaneMode(true);
        } else {
            // if the user JUST set the preference, turn Airplane Mode OFF RIGHT NOW (radios ON).
            airplaneMode(false);
        }

        ui->statusBar->clearMessage(); // done applying: the status bar goes back to whatever it was
    }
    setInOutButtonState();

    delete prefDialog;
    prefDialog = nullptr;
}

QString MainWindow::removePrefix(QString prefix, QString s)
{
    QString s2 = s.remove( prefix );
    return s2;
}

bool MainWindow::compareRelative(QString relativePlaylistPath, QString absolutePathstackPath) {
    // compare paths with MusicDir stripped off of the left (relative compare to root of MusicDir)
    QString stripped2 = absolutePathstackPath.replace(musicRootPath, "");
//    return(relativePlaylistPath == stripped2);
    return(QString::compare(relativePlaylistPath, stripped2, Qt::CaseInsensitive) == 0); // 0 if they are equal -> return true
}

// ---------------------------------------------------------
void MainWindow::showInFinderOrExplorer(QString filePath)
{
// From: http://lynxline.com/show-in-finder-show-in-explorer/
#if defined(Q_OS_MAC)
    QStringList args;
    args << "-e";
    args << "tell application \"Finder\"";
    args << "-e";
    args << "activate";
    args << "-e";
    args << "select POSIX file \""+filePath+"\"";
    args << "-e";
    args << "end tell";

//    QProcess::startDetached("osascript", args);

    // same as startDetached, but suppresses output from osascript to console
    //   as per: https://www.qt.io/blog/2017/08/25/a-new-qprocessstartdetached
    QProcess process;
    process.setProgram("osascript");
    process.setArguments(args);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid;
    process.startDetached(&pid);
#endif

#ifdef Q_OS_LINUX
    QStringList args;
    args << QFileInfo(filePath).absoluteDir().canonicalPath();
    QProcess::startDetached("xdg-open", args);
#endif // ifdef Q_OS_LINUX
}

// ----------------------------------------------------------------------
int MainWindow::selectedSongRow()
{
    QItemSelectionModel *selectionModel = ui->songTable->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1
    return row;
}

// Return the previous visible song row if just one selected, else -1
int MainWindow::previousVisibleSongRow()
{
    int row = selectedSongRow();
    if (row < 0) {
        // more than 1 row or no rows at all selected (BAD)
        return row;
    }

    // which is the next VISIBLE row?
    int lastVisibleRow = row;
    row = (row-1 < 0 ? 0 : row-1); // bump backwards by 1

    while (ui->songTable->isRowHidden(row) && row > 0) {
        // keep bumping backwards, until the previous VISIBLE row is found, or we're at the BEGINNING
        row = (row-1 < 0 ? 0 : row-1); // bump backwards by 1
    }
    if (ui->songTable->isRowHidden(row)) {
        // if we try to go past the beginning of the VISIBLE rows, stick at the first visible row (which
        //   was the last one we were on.  Well, that's not always true, but this is a quick and dirty
        //   solution.  If I go to a row, select it, and then filter all rows out, and hit one of the >>| buttons,
        //   hilarity will ensue.
        row = lastVisibleRow;
    }
    return row;
}

// Return the next visible song row if just one selected, else -1
int MainWindow::nextVisibleSongRow() {
    int row = selectedSongRow();
    if (row < 0) {
        return row;
    }

    int maxRow = ui->songTable->rowCount() - 1;

    // which is the next VISIBLE row?
    int lastVisibleRow = row;
    row = (maxRow < row+1 ? maxRow : row+1); // bump up by 1
    while (ui->songTable->isRowHidden(row) && row < maxRow) {
        // keep bumping, until the next VISIBLE row is found, or we're at the END
        row = (maxRow < row+1 ? maxRow : row+1); // bump up by 1
    }
    if (ui->songTable->isRowHidden(row)) {
        // if we try to go past the end of the VISIBLE rows, stick at the last visible row (which
        //   was the last one we were on.  Well, that's not always true, but this is a quick and dirty
        //   solution.  If I go to a row, select it, and then filter all rows out, and hit one of the >>| buttons,
        //   hilarity will ensue.
        row = lastVisibleRow;
    }

    return row;
}

// END OF PLAYLIST SECTION ================

void MainWindow::changeTagOnPathToMP3(QString pathToMP3, QString tag, bool add) {
    // QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);

    QStringList tags;
    QString oldTags;
    if (settings.isSetTags())
    {
        oldTags = settings.getTags();
        tags = oldTags.split(" ");
        songSettings.removeTags(oldTags); // remove all the tags
    }

    if (add && !tags.contains(tag)) {
         // modify: add a tag
        tags.append(tag);
    }

    if (!add) {
        // modify: remove a tag
        int i = tags.indexOf(tag);
        if (i >= 0) {
            tags.removeAt(i);
        }
    }
    settings.setTags(tags.join(" "));
    // qDebug() << "changeTagOnPathToMP3" << settings;
    songSettings.saveSettings(pathToMP3, settings); // and put back the modified tags
}

void MainWindow::changeTagOnCurrentSongSelection(QString tag, bool add)
{
    int row = selectedSongRow();
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        QStringList tags;
        QString oldTags;
        if (settings.isSetTags())
        {
            oldTags = settings.getTags();
            tags = oldTags.split(" ");
            songSettings.removeTags(oldTags);
        }

        // if (add && !tags.contains(tag, Qt::CaseInsensitive))
        if (add && !tags.contains(tag))
            tags.append(tag);
        if (!add)
        {
            // int i = tags.indexOf(tag, Qt::CaseInsensitive);
            int i = tags.indexOf(tag);
            if (i >= 0)
                tags.removeAt(i);
        }
        settings.setTags(tags.join(" "));
        songSettings.saveSettings(pathToMP3, settings);

        // extract the text color of the title
        QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
        static QRegularExpression re("^<span style=[\"]color: (.*?);");
        QRegularExpressionMatch match = re.match(title1);

        QString theOriginalColor = "";
        if (match.hasMatch()) {
            theOriginalColor = match.captured(1);
        }

        QString title = getTitleColTitle(ui->songTable, row);
        // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));

        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
    }
}

void MainWindow::removeAllTagsFromSongRow(int row) {
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        // QStringList tags;
        QString oldTags;
        if (settings.isSetTags())
        {
            oldTags = settings.getTags();
            // tags = oldTags.split(" ");
            songSettings.removeTags(oldTags);
        }

        QString newtags = "";
        songSettings.removeTags(oldTags);
        settings.setTags(newtags);
        songSettings.saveSettings(pathToMP3, settings);
        songSettings.addTags(newtags);

        // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly

        // extract the text color of the title
        QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
        static QRegularExpression re("^<span style=[\"]color: (.*?);");
        QRegularExpressionMatch match = re.match(title1);

        QString theOriginalColor = "";
        if (match.hasMatch()) {
            theOriginalColor = match.captured(1);
        }

        // then, put the title back, with the original color, but without the tags
        QString title = getTitleColTitle(ui->songTable, row);
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
    }
}


void MainWindow::removeAllTagsFromSong()
{
    int row = selectedSongRow();  // from THIS row
    removeAllTagsFromSongRow(row);
}

void MainWindow::editTags()
{
    int row = selectedSongRow();
    if (row >= 0) {
        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        QString tags;
        bool ok(false);
        QString title = getTitleColTitle(ui->songTable, row);
        if (settings.isSetTags()) {
            tags = settings.getTags();
        }

        // dialog needs to be bigger, so we have to do all this...
        QString newtags;
        QInputDialog *dialog = new QInputDialog();
        setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

        dialog->setWindowTitle("Edit Tags for '" + title + "'");
        dialog->setInputMode(QInputDialog::TextInput);
        dialog->setLabelText("Note: separate tags by spaces.\n");
        dialog->setTextValue(tags);
        dialog->resize(500,200);
        dialog->exec();

        ok = dialog->result();

        if (ok) {
            newtags = dialog->textValue();
            songSettings.removeTags(tags);
            settings.setTags(newtags);
            songSettings.saveSettings(pathToMP3, settings);
            songSettings.addTags(newtags);

            // extract the text color of the title
            QString title1 = getTitleColText(ui->songTable, row); // e.g. "<span style=\"color: #7963ff;\">'Cuda NEW</span>"
            static QRegularExpression re("^<span style=[\"]color: (.*?);");
            QRegularExpressionMatch match = re.match(title1);

            QString theOriginalColor = "";
            if (match.hasMatch()) {
                theOriginalColor = match.captured(1);
            }

            // we know for sure that this item is selected (because that's how we got here), so let's highlight text color accordingly
            QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
            dynamic_cast<QLabel*>(ui->songTable->cellWidget(row,kTitleCol))->setText(titlePlusTags);
        }
    }
    else {
        // more than 1 row or no rows at all selected (BAD)
    }
}

// Path-based wrapper for playlist context menu --------
// Helper function to update songTable row if the song is visible there
void MainWindow::updateSongTableRowForPath(QString pathToMP3) {
    // Find and update the row in songTable if this song is visible
    for (int row = 0; row < ui->songTable->rowCount(); row++) {
        QString rowPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        if (rowPath == pathToMP3) {
            // Found it - update the title column with new tags
            SongSetting settings;
            songSettings.loadSettings(pathToMP3, settings);

            QString title1 = getTitleColText(ui->songTable, row);
            static QRegularExpression re("^<span style=[\"]color: (.*?);");
            QRegularExpressionMatch match = re.match(title1);

            QString theOriginalColor = "";
            if (match.hasMatch()) {
                theOriginalColor = match.captured(1);
            }

            QString title = getTitleColTitle(ui->songTable, row);
            QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
            dynamic_cast<QLabel*>(ui->songTable->cellWidget(row, kTitleCol))->setText(titlePlusTags);
            break;
        }
    }
}

void MainWindow::editTagsForPath(QString pathToMP3) {
    // Works identically to editTags() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QString tags;
    bool ok(false);

    if (settings.isSetTags()) {
        tags = settings.getTags();
    }

    QString newtags;
    QInputDialog *dialog = new QInputDialog();
    setDynamicPropertyRecursive(dialog, "theme", currentThemeString);

    dialog->setWindowTitle("Edit Tags");
    dialog->setInputMode(QInputDialog::TextInput);
    dialog->setLabelText("Note: separate tags by spaces.\n");
    dialog->setTextValue(tags);
    dialog->resize(500,200);
    dialog->exec();

    ok = dialog->result();

    if (ok) {
        newtags = dialog->textValue();
        songSettings.removeTags(tags);
        settings.setTags(newtags);
        songSettings.saveSettings(pathToMP3, settings);
        songSettings.addTags(newtags);

        // Refresh both playlists and songTable
        refreshAllPlaylists();
        updateSongTableRowForPath(pathToMP3);
    }
}

void MainWindow::changeTagForPath(QString pathToMP3, QString tag, bool add) {
    // Works identically to changeTagOnCurrentSongSelection() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QStringList tags;
    QString oldTags;

    if (settings.isSetTags()) {
        oldTags = settings.getTags();
        tags = oldTags.split(" ");
        songSettings.removeTags(oldTags);
    }

    if (add && !tags.contains(tag))
        tags.append(tag);
    if (!add) {
        int i = tags.indexOf(tag);
        if (i >= 0)
            tags.removeAt(i);
    }

    settings.setTags(tags.join(" "));
    songSettings.saveSettings(pathToMP3, settings);
    songSettings.addTags(tags.join(" "));

    // Refresh both playlists and songTable
    refreshAllPlaylists();
    updateSongTableRowForPath(pathToMP3);
}

void MainWindow::removeAllTagsForPath(QString pathToMP3) {
    // Works identically to removeAllTagsFromSongRow() but accepts path parameter
    SongSetting settings;
    songSettings.loadSettings(pathToMP3, settings);
    QString oldTags;

    if (settings.isSetTags()) {
        oldTags = settings.getTags();
        songSettings.removeTags(oldTags);
    }

    QString newtags = "";
    songSettings.removeTags(oldTags);
    settings.setTags(newtags);
    songSettings.saveSettings(pathToMP3, settings);
    songSettings.addTags(newtags);

    // Refresh both playlists and songTable
    refreshAllPlaylists();
    updateSongTableRowForPath(pathToMP3);
}

// #1782: add one tag to, remove one tag from, or remove all tags from many songs at once.
//   Unlike calling changeTagForPath() in a loop, this saves everything in one transaction and
//   refreshes the palette slots and the songTable only once, so it stays fast on big selections.
void MainWindow::changeTagsForPaths(const QStringList &paths, BulkTagOp op, const QString &tag) {
    QSet<QString> changedPaths;

    songSettings.beginBulkUpdate();
    for (const auto &pathToMP3 : paths) {
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);

        QString oldTags;
        if (settings.isSetTags()) {
            oldTags = settings.getTags();
        }
        QStringList tags = oldTags.split(" ", Qt::SkipEmptyParts);

        switch (op) {
        case BulkTagOp::AddTag:
            if (tags.contains(tag)) continue;  // already has it, leave the song alone
            tags.append(tag);
            break;
        case BulkTagOp::RemoveTag:
            if (!tags.contains(tag)) continue;
            tags.removeAll(tag);
            break;
        case BulkTagOp::RemoveAllTags:
            if (tags.isEmpty()) continue;
            tags.clear();
            break;
        }

        QString newTags = tags.join(" ");
        songSettings.removeTags(oldTags);  // keep the tag counts (which feed the Tags menus) in step
        settings.setTags(newTags);
        songSettings.saveSettings(pathToMP3, settings);
        if (!newTags.isEmpty()) {
            songSettings.addTags(newTags);
        }
        changedPaths.insert(pathToMP3);
    }
    songSettings.endBulkUpdate();

    if (changedPaths.isEmpty()) {
        return;
    }

    refreshAllPlaylists();

    // update the title (with its tags) of every changed song that is visible in the songTable
    static QRegularExpression re("^<span style=[\"]color: (.*?);");
    for (int row = 0; row < ui->songTable->rowCount(); row++) {
        QString rowPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        if (!changedPaths.contains(rowPath)) {
            continue;
        }
        SongSetting settings;
        songSettings.loadSettings(rowPath, settings);

        QRegularExpressionMatch match = re.match(getTitleColText(ui->songTable, row));
        QString theOriginalColor = match.hasMatch() ? match.captured(1) : "";

        QString title = getTitleColTitle(ui->songTable, row);
        QString titlePlusTags(FormatTitlePlusTags(title, settings.isSetTags(), settings.getTags(), theOriginalColor));
        dynamic_cast<QLabel*>(ui->songTable->cellWidget(row, kTitleCol))->setText(titlePlusTags);
    }
}

// #1782: the tag items for a context menu with 2+ songs selected (songTable or a palette slot)
void MainWindow::addMultiSongTagActions(QMenu *menu, const QStringList &paths) {
    QString these = "these " + QString::number(paths.count()) + " songs";

    // which tags are on at least one of the selected songs?
    QSet<QString> tagsInSelection;
    for (const auto &pathToMP3 : paths) {
        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        if (settings.isSetTags()) {
            const QStringList songTags = settings.getTags().split(" ", Qt::SkipEmptyParts);
            for (const auto &t : songTags) {
                tagsInSelection.insert(t);
            }
        }
    }

    menu->addSeparator();

    // ADD TAG ----------
    QMenu *addMenu = menu->addMenu("Add Tag to " + these);
    addMenu->setProperty("theme", currentThemeString);

    QStringList allTags(songSettings.getTagColors().keys());
    allTags.sort(Qt::CaseInsensitive);
    for (const auto &tagUntrimmed : allTags) {
        QString tag(tagUntrimmed.trimmed());
        if (tag.isEmpty()) continue;
        addMenu->addAction(tag, this, [this, paths, tag]() {
            changeTagsForPaths(paths, BulkTagOp::AddTag, tag);
        });
    }
    addMenu->addSeparator();
    addMenu->addAction("New Tag...", this, [this, paths, these]() {
        QInputDialog dialog;
        setDynamicPropertyRecursive(&dialog, "theme", currentThemeString);
        dialog.setWindowTitle("Add New Tag to " + these);
        dialog.setInputMode(QInputDialog::TextInput);
        dialog.setLabelText("Tag name (no spaces):\n");
        dialog.resize(500, 200);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        QString tag = dialog.textValue().trimmed();
        if (tag.isEmpty()) {
            return;
        }
        if (tag.contains(QRegularExpression("\\s"))) {
            // tags are stored space-separated, so "Christmas Songs" would silently become two tags
            QMessageBox::warning(this, "Add New Tag",
                                 "Tag names cannot contain spaces.\n\nTry e.g. \"" +
                                 tag.simplified().replace(" ", "_") + "\" instead.");
            return;
        }
        changeTagsForPaths(paths, BulkTagOp::AddTag, tag);
    });

    // REMOVE TAG / REMOVE ALL TAGS ----------
    if (!tagsInSelection.isEmpty()) {
        QMenu *removeMenu = menu->addMenu("Remove Tag from " + these);
        removeMenu->setProperty("theme", currentThemeString);

        QStringList selectionTags(tagsInSelection.values());
        selectionTags.sort(Qt::CaseInsensitive);
        for (const auto &tag : selectionTags) {
            removeMenu->addAction(tag, this, [this, paths, tag]() {
                changeTagsForPaths(paths, BulkTagOp::RemoveTag, tag);
            });
        }

        menu->addAction("Remove all Tags from " + these, this, [this, paths]() {
            changeTagsForPaths(paths, BulkTagOp::RemoveAllTags);
        });
    }
}

void MainWindow::columnHeaderSorted(int logicalIndex, Qt::SortOrder order)
{
    Q_UNUSED(logicalIndex)
    Q_UNUSED(order)
    adjustFontSizes();  // when sort triangle is added, columns need to adjust width a bit...
}


void MainWindow::columnHeaderResized(int logicalIndex, int /* oldSize */, int newSize)
{
    Q_UNUSED(logicalIndex)
    Q_UNUSED(newSize)
}

// HELPER FUNCTIONS ----------------------
// The Old Light Mode sliders are gone, but we need to convert to/from their ranges for settings.
// EQ Knob range is 0 to 100
// EQ Slider range is -15 to +15

int KnobToSlider(int knobValue) {
    int equivalentSliderValue = round(-15 + 30 * (knobValue/100.0)); // rounded to nearest int
    return(equivalentSliderValue);
}

int SliderToKnob(int sliderValue) {
    int equivalentKnobValue = round((sliderValue + 15) * (100.0/30.0));
    return(equivalentKnobValue);
}

// ----------------------------------------------------------------------
void MainWindow::saveCurrentSongSettings()
{
    if (loadingSong) {
        // qDebug() << "***** WARNING: MainWindow::saveCurrentSongSettings tried to save while loadingSong was true";
        return;
    }

    // Guard against accessing UI widgets during early startup/shutdown
    if (!ui || !ui->title || !ui->pitchSlider || !ui->tempoSlider ||
        !ui->comboBoxCuesheetSelector || !ui->seekBarCuesheet ||
        !ui->trebleKnob || !ui->bassKnob || !ui->midKnob || !ui->actionLoop) {
        return;
    }

//    qDebug() << "MainWindow::saveCurrentSongSettings trying to save settings...";
    QString currentSong = ui->title->text();

    if (!currentSong.isEmpty()) {
        int pitch = ui->pitchSlider->value();
        int tempo = ui->tempoSlider->value();
        int cuesheetIndex = ui->comboBoxCuesheetSelector->currentIndex();
        QString cuesheetFilename = !lyricsForDifferentSong && cuesheetIndex >= 0 ?
            ui->comboBoxCuesheetSelector->itemData(cuesheetIndex).toString()
            : "";

        // qDebug() << "saveCurrentSongSettings: " << currentMP3filename << " | " << cuesheetFilename;
        SongSetting setting;
        setting.setFilename(currentMP3filename);
        setting.setFilenameWithPath(currentMP3filenameWithPath);
        setting.setSongname(currentSong);
        setting.setVolume(currentVolume);
        setting.setPitch(pitch);
        setting.setTempo(tempo);
        setting.setTempoIsPercent(!tempoIsBPM);
        setting.setIntroPos(ui->seekBarCuesheet->GetIntro());
        setting.setOutroPos(ui->seekBarCuesheet->GetOutro());
//        qDebug() << "saveCurrentSongSettings: " << ui->seekBarCuesheet->GetIntro() << ui->seekBarCuesheet->GetOutro();
        setting.setIntroOutroIsTimeBased(false);
        // A cuesheet that a ?call search picked automatically is NOT the user's choice, so it must
        //   not replace the song's preferred cuesheet: leave that DB field untouched (Issue #1598).
        //   Picking it from the dropdown by hand clears cuesheetSearchAutoSelectedCuesheet.
        bool autoSelectedBySearch = !cuesheetSearchAutoSelectedCuesheet.isEmpty() &&
                                    cuesheetFilename == cuesheetSearchAutoSelectedCuesheet;
        // Nor is a cuesheet peeked from the next song, which is not this (patter) song's at all (issue #1808).
        if (!lyricsForDifferentSong && !cuesheetIsPeekedFromNextSong && !autoSelectedBySearch) {
            setting.setCuesheetName(cuesheetFilename);
        }
        setting.setSongLength(static_cast<double>(ui->seekBarCuesheet->maximum()));

        // qDebug() << "saveCurrentSongSettings:" << ui->trebleKnob->value() << KnobToSlider(ui->trebleKnob->value());
        // qDebug() << "saveCurrentSongSettings:" << ui->midKnob->value() << KnobToSlider(ui->midKnob->value());
        // qDebug() << "saveCurrentSongSettings:" << ui->bassKnob->value() << KnobToSlider(ui->bassKnob->value());

        setting.setTreble(   KnobToSlider(ui->trebleKnob->value()) );
        setting.setBass(     KnobToSlider(ui->bassKnob->value())   );
        setting.setMidrange( KnobToSlider(ui->midKnob->value())    );
        // setting.setMix( ui->mixSlider->value() );

//        setting.setReplayGain();  // TODO:

        // only update the LoudMax setting if the LoudMax plugin is present.
        //  otherwise, leave it alone.  This prevents SquareDesk from erasing previous
        //  LoudMax settings, if transferring to a laptop that temporarily does not
        //  have LoudMax installed.
#ifdef USE_JUCE
        if (loudMaxPlugin != nullptr) {
            setting.setVSTsettings(getCurrentLoudMaxSettings()); // get parameters from LoudMax plugin, and persist them
        }
#endif
        // Hovering ']' turns looping off only temporarily (see eventFilter), and clicking ']'
        //   saves from in here while that's happening, so the user's real choice is the
        //   pre-hover one.  Saving the hover state stored loop=-1 for patter (#1809).
        if (ui->actionLoop->isChecked() || loopingWasEnabledBeforeHover) {
            setting.setLoop( 1 );
        } else {
            setting.setLoop( -1 );
        }

//        // When it comes time to save the replayGain value, it should be done being calculated.
//        // So, save it, whatever it is.  This will fail, if the song is quickly clicked through.
//        // We guard against this by NOT saving, if it's exactly 0.0 dB (meaning not calculated yet).
//        if (cBass->Stream_replayGain_dB != 0.0) {
////            qDebug() << "***** saveCurrentSongSettings: saving replayGain value for" << currentSong << "= " << cBass->Stream_replayGain_dB;
//            setting.setReplayGain(cBass->Stream_replayGain_dB);
//        } else {
////            qDebug() << "***** saveCurrentSongSettings: NOT saving replayGain value for" << currentSong << ", because it's 0.0dB, so not set yet";
//        }

        songSettings.saveSettings(currentMP3filenameWithPath,
                                  setting);

//        if (ui->checkBoxAutoSaveLyrics->isChecked())
//        {
//            //writeCuesheet(cuesheetFilename);
//        }
    }


}

// Save just the cuesheet.  This is called when "Load Cuesheets" has been called and
// using the dropdown menu a different cuesheet has been selected.
// We need to do it here because this song (songFilename) is different
// from the current song playing (currentMP3filenameWithPath).
void MainWindow::saveCuesheet(const QString songFilename, const QString cuesheetFilename) {
//    SongSetting oldSettings;
//    QString prevcuesheetName = "";
//    if (songSettings.loadSettings(songFilename, oldSettings)) {
//        if (oldSettings.isSetCuesheetName()) {
//            prevcuesheetName = oldSettings.getCuesheetName();
//            qDebug() << "Cuesheet for " << songFilename
//                     << " was " << prevcuesheetName;
//        }
//    }
    SongSetting setting;
    setting.setCuesheetName(cuesheetFilename);
    songSettings.saveSettings(songFilename, setting);
//    qDebug() << "Cuesheet for " << songFilename
//             << " changed to " << cuesheetFilename;
}


QString MainWindow::convertCuesheetPathNameToCurrentRoot(QString str1) {
    // attempts to converts any pathname (even one from an old musicRoot) to a full absolute pathname
    //   in the CURRENT musicRoot.  The file is guaranteed to exist, and is (presumably)
    //   the new location of the file.
    //
    // returns the ABSOLUTE pathname, if everything was OK
    //   or "", if the pathname couldn't be mapped to an existing file in the current musicRoot.

    if (str1 == "") {
        return str1;
    }
    QFileInfo fi1(str1);

    if (str1.startsWith(musicRootPath) && fi1.exists()) {
        // str1 was already an absolute pathname in the CURRENT root, and the file exists, all is well
        return str1;
    }

    // OK, now we're in the more complicated case, where we need to try to peel off parts off the front of the abs pathname
    //   to see if we can find the file in the current musicRoot.
    //
    // leverage the function that does this for Export Song Data ----
    //   let's have it look in called/vocals and patter folders, too, since some people stick cuesheets there as well.
    QString leftOverPiece = removeCuesheetDirs(str1, songTypeNamesForSinging + songTypeNamesForCalled + songTypeNamesForPatter);
    // qDebug() << "convertCuesheetPathNameToCurrentRoot leftOverPiece " << musicRootPath + leftOverPiece;
    return(musicRootPath + leftOverPiece);
}

bool MainWindow::compareCuesheetPathNamesRelative(QString str1, QString str2) {
    // returns true, if str1 and str2 have equal RELATIVE pathnames, even though
    //   the musicRoots might have been different.
    // This is to fix a bug where the last_cuesheet field in the sqlite3 DB is absolute,
    //   instead of relative (#1379).
    //
    // EXAMPLE: these string are all identical RELATIVE to the roots, which are different:
    // /Users/mpogue/Dropbox/__squareDanceMusic/lyrics/BS 2623 - Besame Mucho.html
    // /Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/lyrics/BS 2623 - Besame Mucho.html
    // /Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/lyrics/BS 2623 - Besame Mucho.html
    //
    // The current musicRootPath could be any of these three folders, which makes this a hard problem to solve.
    //   We don't have a record of what the other musicRootPaths might have been.
    //   And, cuesheets could have been residing in subdirectories of the musicRoot.
    //
    // So, this implementation is probably not 100% correct for some cases where files have
    //   copies with the same name in other subdirectories, but it's probably close enough for now to get around bug #1379.

    if (str1 == str2) {
        // simplest case, the two strings are identical
        return true;
    }

    // but, if they didn't match, we need to check for matching with possibly different musicRootPaths,
    //  which is more complicated

    int len1 = str1.length();
    int len2 = str2.length();
    int maxlen = (len1 < len2 ? len1 : len2); // the smaller of the two
    QString commonStr = "";  // what the strings have in common

    // look at the string in backwards order
    int i;
    for (i = 0; i < maxlen; i++) {
        QChar c1 = str1[len1 - i - 1];
        QChar c2 = str2[len2 - i - 1];
        if (c1 != c2) {
            break; // if they don't match, exit the for loop, we're done.
        }
        commonStr = c1 + commonStr; // tack this matching character on at the BEGINNING of the string
    }

    // qDebug() << "-----------------------------------------";
    // qDebug() << "compareCuesheetPathNamesRelative str1: " << str1;
    // qDebug() << "compareCuesheetPathNamesRelative str2: " << str2;
    // qDebug() << "compareCuesheetPathNamesRelative commonStr:" << commonStr;
    // qDebug() << "-----------------------------------------";

    bool result = false;  // default answer is false.

    if (commonStr.startsWith(".")) {
        // common case: the basenames don't match at all, so the matching part at the end of the strings is just ".html"
        //   so don't bother to look further
        return false;
    } else if (commonStr.startsWith("/lyrics/")) {
        // another simple case: different roots, but both cuesheets were in /lyrics, so they are RELATIVE equal
        //   they might be in a subdirectory of /lyrics, but they are in the SAME subdirectory, relative to the musicRoot
        // str1 is the correct pathname in the current musicRoot
        result = true;
    } else if (commonStr.startsWith("/singing/")) {
        // a common case: different roots, but both cuesheets were in /singing/, probably along with the MP3 file
        // str1 is the correct pathname in the current musicRoot
        result = true;
    } else if (commonStr.startsWith("/singers/")) {
        // a common case: different roots, but both cuesheets were in /singers/, probably along with the MP3 file in a subdirectory
        // str1 is the correct pathname in the current musicRoot
        result = true;
    }

    // if you changed the names of the singing call folders in Preferences, this function will fail, and you'll need
    //   to manually change the cuesheetComboBox to the correct item in the new musicRoot.

    // qDebug() << "result: " << result;
    return result;
}

void MainWindow::loadSettingsForSong(QString songTitle)
{
    Q_UNUSED(songTitle)

    // qDebug() << "loadSettingsForSong" << songTitle;

    int pitch = ui->pitchSlider->value();
    int tempo = ui->tempoSlider->value();  // qDebug() << "loadSettingsForSong, current tempo slider: " << tempo;
    int volume = ui->volumeSlider->value();
    double intro = ui->seekBarCuesheet->GetIntro();
    double outro = ui->seekBarCuesheet->GetOutro();
    QString cuesheetName = "";

    SongSetting settings;
    settings.setFilename(currentMP3filename);
    settings.setFilenameWithPath(currentMP3filenameWithPath);
    settings.setSongname(songTitle);
    settings.setVolume(volume);
    settings.setPitch(pitch);
    settings.setTempo(tempo);
    settings.setIntroPos(intro);
    settings.setOutroPos(outro);

    if (songSettings.loadSettings(currentMP3filenameWithPath,
                                  settings))
    {
        if (settings.isSetPitch()) { pitch = settings.getPitch(); }

        // handleDurationBPM() has already chosen this load's units (tempoIsBPM) and sized the
        //   slider to match; a saved tempo in the other units is ignored (issue #1757).
        tempo = savedTempoForSlider(settings, tempoIsBPM,
                                    ui->tempoSlider->minimum(), ui->tempoSlider->maximum(), tempo);
        if (settings.isSetVolume()) { volume = settings.getVolume(); }
        if (settings.isSetIntroPos()) { intro = settings.getIntroPos(); }
        if (settings.isSetOutroPos()) { outro = settings.getOutroPos(); }

        if (settings.isSetCuesheetName()) { cuesheetName = settings.getCuesheetName(); } // ADDED *****

        // double length = (double)(ui->seekBarCuesheet->maximum());  // This is not correct, results in non-round-tripping
        double length = cBass->FileLength;  // This seems to work better, and round-tripping looks like it is working now.
        if (settings.isSetIntroOutroIsTimeBased() && settings.getIntroOutroIsTimeBased())
        {
            // qDebug() << "INTRO/OUTRO ARE IN SECONDS, CONVERTING TO FRACTION NOW..."; // I think this is old
            intro = intro / length;
            outro = outro / length;
        }
        // qDebug() << "loadSettingsForSong: INTRO/OUTRO ARE: " << intro << outro;

        // setup Markers for this song in the seekBar ----------------------------------
        // TODO: key to toggle a marker at (OR NEAR WITHIN A THRESHOLD) the current song position
        // TODO: repurpose |<< and >>| to jump to the next/previous marker (and if at beginning, go to prev song, at end, go to next song)
        // TODO: load from/store to DB for this song
        // -----------------------------------------------------------------------------

        ui->pitchSlider->setValue(pitch);
        ui->tempoSlider->setValue(tempo); // qDebug() << "loadSettingsForSong: just set tempo slider to: " << tempo;
        ui->volumeSlider->setValue(volume);

        ui->seekBarCuesheet->SetIntro(intro);
        ui->seekBarCuesheet->SetOutro(outro);

        ui->seekBar->setIntro(intro);
        ui->seekBar->setOutro(outro);

        QTime iTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*intro*length+0.5));
        QTime oTime = QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*outro*length+0.5));
        ui->dateTimeEditIntroTime->setTime(iTime); // milliseconds
        ui->dateTimeEditOutroTime->setTime(oTime);
#ifdef DARKMODE
        ui->startLoopTime->setTime(iTime); // milliseconds
        ui->endLoopTime->setTime(oTime); // milliseconds
#endif

       
        if (lyricsForDifferentSong || cuesheetIsPeekedFromNextSong) {
            // A peek defaults to the next singer's cuesheet, so the patter's saved preference (e.g. its own
            //   Suno USLT text, saved back when that was the default) must not override it (issue #1808).
            // qDebug() << "loadSettingsForSong: ignoring cuesheet for " << songTitle << " because lyricsForDifferentSong";
        } else {
        
            // qDebug() << "***** loadSettingsForSong cuesheetName: " << cuesheetName;
            if (cuesheetName.length() > 0)
                {
                    for (int i = 0; i < ui->comboBoxCuesheetSelector->count(); ++i)
                        {
                            QString itemName = ui->comboBoxCuesheetSelector->itemData(i).toString();
                            // qDebug() << "***** loadSettingsForSong itemName:" << itemName;
                            bool relativeEqual = compareCuesheetPathNamesRelative(itemName, cuesheetName); // ignore the musicRootPath parts

                            // if (itemName == cuesheetName)
                            if (relativeEqual)
                                {
                                    // qDebug() << "RELATIVE EQUAL --------";
                                    ui->comboBoxCuesheetSelector->setCurrentIndex(i);  // This will always select a cuesheet in the CURRENT MusicRootPath
                                    break;
                                }
                        }
                }
        }
        // qDebug() << "***** loadSettingsForSong:" << currentMP3filename;
        // qDebug() << "loadSettingsForSong:" << settings.isSetTreble() << settings.getTreble();
        // qDebug() << "loadSettingsForSong:" << settings.isSetMidrange() << settings.getMidrange();
        // qDebug() << "loadSettingsForSong:" << settings.isSetBass() << settings.getBass();

        if (settings.isSetTreble())
        {
            ui->trebleKnob->setValue( SliderToKnob(settings.getTreble()) );
        }
        else
        {
            ui->trebleKnob->setValue( SliderToKnob(0) ) ;
        }
        if (settings.isSetBass())
        {
            ui->bassKnob->setValue( SliderToKnob(settings.getBass()) );
        }
        else
        {
            ui->bassKnob->setValue( SliderToKnob(0) );
        }
        if (settings.isSetMidrange())
        {
            ui->midKnob->setValue( SliderToKnob(settings.getMidrange()) );
        }
        else
        {
            ui->midKnob->setValue( SliderToKnob(0) );
        }

        // Looping is similar to Mix, but it's a bit more complicated:
        //   If the DB says +1, turn on loop.
        //   If the DB says -1, turn looping off.
        //   otherwise, the DB says "NULL", so use the default that we currently have (patter = loop).
        if (settings.isSetLoop())
        {
            if (settings.getLoop() == -1) {
                on_loopButton_toggled(false);
            } else if (settings.getLoop() == 1) {
                on_loopButton_toggled(true);
            } else {
                // DO NOTHING
                qDebug() << "ERROR 103: isSetLoop was true, but getLoop was not -1 or 1.";
            }
        } else {
            qDebug() << "NOTE: isSetLoop was false, so using default loop setting for this song type.";
        }

        // LoudMax settings for this song -----------------
#ifdef USE_JUCE
        if (settings.isSetVSTsettings()) {
            // qDebug() << "Calling setLoudMaxFromPersistedSettings for:" << settings.getFilename();
            // qDebug() << "Calling setLoudMaxFromPersistedSettings from loadSettingsFor Song...";
            setLoudMaxFromPersistedSettings(settings.getVSTsettings());
        }
        // qDebug() << "done with settings for" << settings.getFilename();
#endif
    }
    else
    {
        // qDebug() << "song" << currentMP3filename << "not seen before.";
        ui->trebleKnob->setValue(SliderToKnob(0)); // song not seen before, so T/M/B = (0 Slider, 50 Knob) = 0dB
        ui->bassKnob->setValue(SliderToKnob(0));
        ui->midKnob->setValue(SliderToKnob(0));
        // ui->mixSlider->setValue(0);

#ifdef USE_JUCE
        resetLoudMax(); // reset back to initial conditions, because song not seen before
#endif
    }

}

void MainWindow::loadGlobalSettingsForSong(QString songTitle) {
   Q_UNUSED(songTitle)
//   qDebug() << "loadGlobalSettingsForSong";
   cBass->SetGlobals();
}

// ------------------------------------------------------------------------------------------

void MainWindow::on_warningLabelCuesheet_clicked() {
    // this one is clickable, too!
    on_warningLabel_clicked();
}

void MainWindow::on_warningLabel_clicked() {
    // this one is clickable, too!
    // on_warningLabel_clicked();
    // remember to implement this, used to be analogClock->clearPatter()
    ui->theSVGClock->resetPatter();
}

void MainWindow::on_tabWidget_currentChanged(int index)
{
    // disable all dynamic menu items
    // ui->actionSave_Playlist_2->setEnabled(false);       // PLAYLIST > SAVE PLAYLIST
    // ui->actionSave_Playlist->setEnabled(false);         // PLAYLIST > SAVE PLAYLIST AS...
    // ui->actionPrint_Playlist->setEnabled(false);        // PLAYLIST > PRINT PLAYLIST...

    ui->actionSave_Cuesheet->setEnabled(false);         // CUESHEET > SAVE CUESHEET
    ui->actionSave_Cuesheet_As->setEnabled(false);      // CUESHEET > SAVE CUESHEET AS...
    ui->actionPrint_Cuesheet->setEnabled(false);        // CUESHEET > PRINT CUESHEET...

    ui->actionSave_Sequence->setEnabled(false);         // SD > SAVE SEQUENCE
    ui->actionSave_Sequence_As->setEnabled(false);      // SD > SAVE SEQUENCE TO FILE...
    ui->actionPrint_Sequence->setEnabled(false);        // SD > PRINT SEQUENCE...

    // clear shortcuts from all dynamic menu items (Print menu items don't get shortcuts, so don't bother with those)
    // ui->actionSave_Playlist_2->setShortcut(QKeySequence());     // PLAYLIST > SAVE PLAYLIST
    // ui->actionSave_Playlist->setShortcut(QKeySequence());       // PLAYLIST > SAVE PLAYLIST AS...

    ui->actionSave_Cuesheet->setShortcut(QKeySequence());       // CUESHEET > SAVE CUESHEET
    ui->actionSave_Cuesheet_As->setShortcut(QKeySequence());    // CUESHEET > SAVE CUESHEET AS...

    ui->actionSave_Sequence->setShortcut(QKeySequence());       // SD > SAVE SEQUENCE
    ui->actionSave_Sequence_As->setShortcut(QKeySequence());    // SD > SAVE SEQUENCE TO FILE...

    QString currentTabName = ui->tabWidget->tabText(index);

//    qDebug() << "on_tabWidget_currentChanged: " << index << currentTabName;

    if (currentTabName == "Music") {
        // MUSIC PLAYER TAB -------------
//        qDebug() << "linesInCurrentPlaylist: " << linesInCurrentPlaylist << playlistHasBeenModified;
        // ui->actionSave_Playlist_2->setEnabled(linesInCurrentPlaylist != 0);  // playlist can be saved if there are >0 lines (this is SAVE PLAYLIST)
        // ui->actionSave_Playlist_2->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        // ui->actionSave_Playlist->setEnabled(playlistHasBeenModified); // this is SAVE PLAYLIST AS
        // ui->actionSave_Playlist->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        // ui->actionPrint_Playlist->setEnabled(true);

        if (cBass->isPaused()) {
            ui->search->setFocus();
        }
    } else if (currentTabName == CUESHEET_TAB_NAME) {
        // CUESHEET TAB -----------
        ui->actionSave_Cuesheet->setEnabled(cuesheetIsUnlockedForEditing); // CUESHEET > SAVE CUESHEET
        ui->actionSave_Cuesheet->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        ui->actionSave_Cuesheet_As->setEnabled(hasLyrics);
        ui->actionSave_Cuesheet_As->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        ui->actionPrint_Cuesheet->setEnabled(hasLyrics);
    } else if (currentTabName == "SD") {
        // SD TAB ---------------
        ui->actionSave_Sequence->setEnabled(editSequenceInProgress);
        ui->actionSave_Sequence->setShortcut(QKeyCombination(Qt::ControlModifier, Qt::Key_S));  // Cmd-S

        ui->actionSave_Sequence_As->setEnabled(true);
        ui->actionSave_Sequence_As->setShortcut(QKeyCombination(Qt::ShiftModifier|Qt::ControlModifier, Qt::Key_S)); // SHIFT-Cmd-S

        ui->actionPrint_Sequence->setEnabled(true);

        ui->lineEditSDInput->setFocus();
    } else {
        // DANCE PROGRAMS, REFERENCE TABS --------
        // nothing, leave everything disabled
    }

    // and update the lower right hand status message
    microphoneStatusUpdate();
}

void MainWindow::microphoneStatusUpdate() {

    // CLUB (center): "[chosen] ECR" or "[chosen] All" for a choice from the Clubs menu, "[automatic] Jokers"
    //   during Jokers' event, and nothing for Other, the way Practice showed nothing (issues #1721, #1812)
    const int shownClub = clubForAges.effective();
    QString clubName = builtInClubName(shownClub);
    if (clubName.isEmpty() && songSettings.isDatabaseOpened()) {
        for (const auto &club : songSettings.getClubInfo()) {
            if (club.id == shownClub) {
                clubName = club.name;
            }
        }
    }
    if (clubForAges.chosen != kClubNone) {
        statusClubLabel->setText(statusIcon("club_chosen") + "&nbsp;" + clubName.toHtmlEscaped());
        statusClubLabel->setToolTip("Club chosen from the Clubs menu");
    } else if (shownClub != kClubOther && !clubName.isEmpty()) {
        statusClubLabel->setText(statusIcon("club_automatic") + "&nbsp;" + clubName.toHtmlEscaped());
        statusClubLabel->setToolTip("Club picked automatically from the schedule");
    } else {
        statusClubLabel->setText("");
        statusClubLabel->setToolTip("");
    }

    // SD (right, SD tab only): "[SD] Plus · Dance 3"
    int currentTabNumber = ui->tabWidget->currentIndex();           // what tab are we on?
    QString tabTitle = ui->tabWidget->tabText(currentTabNumber);    // what's its title?
    bool onSDTab = tabTitle.contains("SD");
    if (onSDTab) {
        QString sdStatus = currentSDKeyboardLevel.toHtmlEscaped();
        if (!frameName.isEmpty()) {
            sdStatus += " &middot; " + frameName.toHtmlEscaped();
        }
        statusSDLabel->setText(statusIcon("sd") + "&nbsp;" + sdStatus);
    }
    statusSDLabel->setVisible(onSDTab);
    statusSDDivider->setVisible(onSDTab);

    // AUDIO (right edge): "[speaker] MacBook Air Speakers"
    statusAudioLabel->setText(statusIcon("speaker") + "&nbsp;" + lastAudioDeviceName.toHtmlEscaped());
    // text colors come from Themes.qss ("QStatusBar QLabel"), so they follow the Light/Dark theme
}

// rich-text icon for the status bar (issue #1812), e.g. statusIcon("tempo") -> graphics/status_tempo(_white).svg
QString MainWindow::statusIcon(const QString &name) const {
    int px = ui->statusBar->fontMetrics().height();
    QString suffix = (currentThemeString == "Light" ? "" : "_white");  // light icons to match the Dark theme's #ccc text
    return QString("<img src=\":/graphics/status_%1%2.svg\" width=\"%3\" height=\"%3\" style=\"vertical-align: bottom;\">")  // bottom: keeps the text on the same baseline as plain messages
        .arg(name, suffix, QString::number(px));
}

void MainWindow::showTempoPitchStatus() {
    ui->statusBar->showMessage(statusIcon("tempo") + "&nbsp;" + ui->tempoLabel->text().toHtmlEscaped() +
                               "&nbsp;&nbsp;&nbsp;&nbsp;" +
                               statusIcon("pitch") + "&nbsp;" + ui->pitchLabel->text().toHtmlEscaped());
}

void MainWindow::refreshStatusBar() {
    microphoneStatusUpdate();
    if (ui->statusBar->currentMessage().contains("<img")) {
        showTempoPitchStatus(); // the only temporary message with icons
    }
}

// ---------------------------------------------
void MainWindow::initReftab() {
    static QRegularExpression re1("reference/0[0-9][0-9]\\.[a-zA-Z0-9'\\- ]+\\.txt$", QRegularExpression::CaseInsensitiveOption);

    documentsTab = new QTabWidget();

    // Items in the Reference tab are sorted, and are ordered by an optional 3 digits: 1 X X then a dot, then the tabname, then .txt/pdf
    QString referencePath = musicRootPath + "/reference";
    QDir dir(referencePath);
    dir.setFilter(QDir::Files | QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot);
    dir.setSorting(QDir::Name);

    QFileInfoList list = dir.entryInfoList();

    // FOR EACH FILE IN /REFERENCE
    for (int i = 0; i < list.size(); ++i) {
        QFileInfo fileInfo = list.at(i);
        QString filename = fileInfo.absoluteFilePath();
//        qDebug() << "filename: " << filename;

        QFileInfo info1(filename);
        QString tabname;
        bool HTMLfolderExists = false;
        QString whichHTM = "";
        if (info1.isDir()) {
            QFileInfo info2(filename + "/index.html");
            if (info2.exists()) {
//                qDebug() << "    FOUND INDEX.HTML";
                tabname = filename.split("/").last();
                static QRegularExpression re1("^1[0-9][0-9]\\.");
                tabname.remove(re1);  // 101.foo/index.html -> "foo"
                HTMLfolderExists = true;
                whichHTM = "/index.html";
            } else {
                QFileInfo info3(filename + "/index.htm");
                if (info3.exists()) {
//                    qDebug() << "    FOUND INDEX.HTM";
                    tabname = filename.split("/").last();
                    static QRegularExpression re2("^1[0-9][0-9]\\.");
                    tabname.remove(re2);  // 101.foo/index.htm -> "foo"
                    HTMLfolderExists = true;
                    whichHTM = "/index.htm";
                }
            }
            if (HTMLfolderExists) {
                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QString indexFileURL = "file://" + filename + whichHTM;   // UNIX-like OS's only need one slash.

                newView->setUrl(QUrl(indexFileURL));
#if defined(USE_QWEBENGINE)
                newView->page()->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);  // allow index.html to access 3P remote website
#endif
                documentsTab->addTab(newView, tabname);
            }

        } else if ((filename.endsWith(".txt",  Qt::CaseInsensitive) ||
                    filename.endsWith(".htm",  Qt::CaseInsensitive) ||
                    filename.endsWith(".html", Qt::CaseInsensitive)) &&   // ends in .{txt,htm,html}, AND
//                   QRegExp("reference/0[0-9][0-9]\\.[a-zA-Z0-9' ]+\\.txt$", Qt::CaseInsensitive).indexIn(filename) == -1) {  // is not a Dance Program file in /reference
            filename.indexOf(re1) == -1) {
//                qDebug() << "    FOUND TXT/HTM/HTML FILE";
                    static QRegularExpression re2(".(txt|htm|html)$", QRegularExpression::CaseInsensitiveOption);
                tabname = filename.split("/").last().remove(re2);
                static QRegularExpression re3("^1[0-9][0-9]\\.");
                tabname.remove(re3);  // 122.bar.txt -> "bar"

                // qDebug() << "    txt/htm/html tabname:" << tabname;

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QString indexFileURL = "file://" + filename;   // UNIX-like OS's only need one slash.
//                qDebug() << "    indexFileURL:" << indexFileURL;

                newView->setUrl(QUrl(indexFileURL));
                documentsTab->addTab(newView, tabname);

        } else if (filename.endsWith(".md", Qt::CaseInsensitive)) {  // is not a Dance Program file in /reference
                static QRegularExpression re4(".[Mm][Dd]$");
                tabname = filename.split("/").last().remove(re4);

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

                QFile f1(filename);
                f1.open(QIODevice::ReadOnly | QIODevice::Text);
                QTextStream in(&f1);
                QString html = markdownToHTMLlyrics(in.readAll(), filename);

                // qDebug() << "the HTML:" << html;

                newView->setHtml(html);
                newView->setZoomFactor(1.5);
                documentsTab->addTab(newView, tabname);

        } else if (filename.endsWith(".pdf")) {
//                qDebug() << "PDF FILE DETECTED:" << filename;

                SDWebView *newView = new SDWebView();
                webViews.append(newView);

#if defined(USE_QWEBENGINE)
                QString app_path = qApp->applicationDirPath();
                auto url = QUrl::fromLocalFile(app_path+"/../Resources/minified/web/viewer.html");  // point at the viewer
//                qDebug() << "    Viewer URL:" << url;

                QDir dir(app_path+"/../Resources/minified/web/");
                QString pdf_path = dir.relativeFilePath(filename);  // point at the file to be viewed (relative!)
//                qDebug() << "    pdf_path: " << pdf_path;

                Communicator *m_communicator = new Communicator(this);
                m_communicator->setUrl(pdf_path);

                QWebChannel * channel = new QWebChannel(this);
                channel->registerObject(QStringLiteral("communicator"), m_communicator);

                newView->page()->setWebChannel(channel);
                newView->load(url);
#else
                // WKWebView displays PDFs natively; no pdf.js viewer needed (#1791)
                newView->load(QUrl::fromLocalFile(filename));
#endif

//                QString indexFileURL = "file://" + filename;
//                qDebug() << "    indexFileURL:" << indexFileURL;

//                QFileInfo fInfo(filename);
                static QRegularExpression re5(".pdf$");
                tabname = filename.split("/").last().remove(re5);      // get basename, remove .pdf
                static QRegularExpression re6("^1[0-9][0-9]\\.");
                tabname.remove(re6);                         // 122.bar.txt -> "bar"  // remove optional 1##. at front

                documentsTab->addTab(newView, tabname);
        }

    } // for loop, iterating through <musicRoot>/reference

    ui->refGridLayout->addWidget(documentsTab, 0,1);
}

void MainWindow::initSDtab() {
    // SD -------------------------------------------
    copyrightShown = false;  // haven't shown it once yet
}

// ==========================================================
void MainWindow::on_actionStartup_Wizard_triggered()
{
    StartupWizard wizard;
    int dialogCode = wizard.exec();

    if(dialogCode == QDialog::Accepted) {
        // must setup internal variables, from updated Preferences..
        musicRootPath = prefsManager.GetmusicPath();

        QString value;
        value = prefsManager.GetMusicTypeSinging();
        songTypeNamesForSinging = value.toLower().split(";", Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypePatter();
        songTypeNamesForPatter = value.toLower().split(";", Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypeExtras();
        songTypeNamesForExtras = value.toLower().split(';', Qt::KeepEmptyParts);

        value = prefsManager.GetMusicTypeCalled();
        songTypeNamesForCalled = value.toLower().split(';', Qt::KeepEmptyParts);

        value = prefsManager.GetToggleSingingPatterSequence();
        songTypeToggleList = value.toLower().split(';', Qt::KeepEmptyParts);
        
        // used to store the file paths
        invalidateAppleMusicImport(); // the wizard can change the music root, so the new database needs Apple Music keys and plays too (issue #1784)
        findMusic(musicRootPath, true);  // get the filenames from the user's directories
        filterMusic(); // and filter them into the songTable
//        qDebug() << "LOAD MUSIC LIST FROM STARTUP WIZARD TRIGGERED";
        loadMusicList(nullptr, kCharStarStringTracks, true, true); // just refresh whatever is showing

        // install soundFX if not already present
        maybeInstallSoundFX();

        // FIX: When SD directory is changed, we need to kill and restart SD, or SD output will go to the old directory.
        // initSDtab();  // sd directory has changed, so startup everything again.
    }
}

void MainWindow::sortByDefaultSortOrder()
{
    // these must be in "backwards" order to get the right order, which
    //   is that Playlist is primary, then # (the position in that playlist), then Type, Title
    //   and Label.  Playlist and # are blank for Tracks, so Tracks sorts exactly as it did
    //   before they existed, while a playlist comes out in its own order (issue #1799).
    ui->songTable->initializeSortOrder(); // clear out the queue and start over

    ui->songTable->sortItems(kLabelCol);  // sort last by label/label #
    ui->songTable->sortItems(kTitleCol);  // sort by title in alphabetical order
    ui->songTable->sortItems(kTypeCol);   // sort by type (singing vs patter)
    ui->songTable->sortItems(kItemNumberCol);    // sort by position within the playlist
    ui->songTable->sortItems(kPlaylistNameCol);  // sort first by playlist
}

// Issue #1799.  The default sort above only applies when no sort order has been saved yet, or
//   after Reset Sort Order, so everyone who already had a saved order would never see a playlist
//   in its own order.  Once, and only once, put # and Playlist on the end of the saved order --
//   the end is the PRIMARY key in this stable-sort queue -- the same as the default does.  The
//   one-shot flag is what lets a user who later sorts those two away keep that choice.
// Must run before the first loadMusicList(), which is what applies the saved order.
void MainWindow::migrateSortOrderForPlaylistColumns()
{
    if (prefsManager.GetsortOrderHasPlaylistColumns()) {
        return; // already done
    }

    const QString saved = prefsManager.GetcurrentSortOrder();
    if (!saved.isEmpty()) {
        // e.g. "c:2,so:0;c:3,so:0;c:1,so:0" -- see sortOperation in mytablewidget.h
        QStringList ops;
        for (const QString &op : saved.split(";", Qt::SkipEmptyParts)) {
            static const QRegularExpression wellFormed("^c:\\d+,so:\\d+$");
            if (!wellFormed.match(op).hasMatch()) {
                continue; // malformed, and sortOperation(QString) would index past the end
            }
            const int col = sortOperation(op).column;
            if (col != kItemNumberCol && col != kPlaylistNameCol) {
                ops.append(op);
            }
        }
        ops.append(sortOperation(kItemNumberCol, Qt::AscendingOrder).toString());
        ops.append(sortOperation(kPlaylistNameCol, Qt::AscendingOrder).toString());

        // The queue holds at most 7 (MyTableWidget::maxSortOperations), so drop the oldest, i.e.
        //   least significant, sorts if adding these two went over.
        while (ops.size() > 7) {
            ops.removeFirst();
        }
        prefsManager.SetcurrentSortOrder(ops.join(";"));
    }
    // An empty saved order needs nothing: loadMusicList() will use the default sort, which
    //   already includes them.

    prefsManager.SetsortOrderHasPlaylistColumns(true);
}

void MainWindow::sdActionTriggered(QAction * action) {
//    qDebug() << "***** sdActionTriggered()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
//    renderArea->setCoupleColoringScheme(action->text());  // removed: causes crash on Win32, and not needed
    setSDCoupleColoringScheme(action->text());
}

// SD VIEW =====================================
void MainWindow::sdViewActionTriggered(QAction * action) {
    action->setChecked(true);  // check the new one
//    qDebug() << "***** sdViewActionTriggered()" << action << action->isChecked();

//    ui->labelWorkshop->setHidden(true); // DEBUG

    if (action->text() == "Sequence Designer") {
        // turn on thumbnails
        ui->actionFormation_Thumbnails->setChecked(true);
        on_actionFormation_Thumbnails_triggered();

        // SD Output intentionally not touched by this, since it's default is OFF now
        // Can't make the Options/?/Additional/Names size zero, because Names is now used by SD Dance Arranger (manual resize works tho)
        // instead, set Options as current tab
        ui->tabWidgetSDMenuOptions->setCurrentIndex(0);
        ui->actionNormal_3->setChecked(true);
        setSDCoupleNumberingScheme("Numbers");

        ui->tableWidgetCurrentSequence->clearSelection();
//        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::ContiguousSelection); // can select any set of contiguous items with SHIFT
        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::SingleSelection); // can select any set of contiguous items with SHIFT
        ui->tableWidgetCurrentSequence->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);  // auto set height of rows

        ui->tabWidgetSDMenuOptions->setTabVisible(0, true); // Options
        ui->tabWidgetSDMenuOptions->setTabVisible(1, true); // ?
        ui->tabWidgetSDMenuOptions->setTabVisible(2, true); // Additional

        ui->lineEditSDInput->setVisible(true);  // make SD input field visible
        ui->lineEditSDInput->setFocus(); // put the focus in the SD input field

        ui->label_SD_Resolve->setVisible(true); // show resolve field

        ui->actionShow_Frames->setChecked(false); // hide frames
        on_actionShow_Frames_triggered();

//        ui->labelWorkshop->setText("<B>BAD</B>");
        ui->label_CurrentSequence->setText("<B>Current Sequence");
    } else {
        // Dance Arranger
        ui->actionFormation_Thumbnails->setChecked(false); // these are not shown, but they are still there..., so we can reference them onDoubleClick below
        on_actionFormation_Thumbnails_triggered();

        bool inSDEditMode = ui->lineEditSDInput->isVisible(); // if we're in UNLOCK/EDIT mode, can do Add/Delete Comments
        ui->sdCurrentSequenceTitle->setFrame(inSDEditMode);  // edit is enabled, so show the frame

        ui->tableWidgetCurrentSequence->clearSelection();
        ui->tableWidgetCurrentSequence->setFocus();
        ui->tableWidgetCurrentSequence->setSelectionMode(QAbstractItemView::SingleSelection); // can only select ONE item
        if (ui->tableWidgetCurrentSequence->rowCount() != 0) {
            ui->tableWidgetCurrentSequence->item(0,0)->setSelected(true); // select first item (if there is a first item)
            //on_tableWidgetCurrentSequence_itemDoubleClicked(ui->tableWidgetCurrentSequence->item(0,1)); // double click on first item to render it (kColCurrentSequenceFormation)

            ui->tableWidgetCurrentSequence->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);  // auto set height of rows
        }

        // NOTE: These tabs need to be visible all the time, OR ELSE we get weird crash **in Qt code** when going from SDesk to QtCreator
        ui->tabWidgetSDMenuOptions->setTabVisible(0, true); // Options
        ui->tabWidgetSDMenuOptions->setTabVisible(1, true); // ?
        ui->tabWidgetSDMenuOptions->setTabVisible(2, true); // Additional
        ui->tabWidgetSDMenuOptions->setTabVisible(3, true); // Names

        // We're going to hide the SDInput field when in Dance Arranger mode for now, because if something is typed in here,
        //   I don't want to have to figure out what happens to changes to that sequence (do they get written back to the Fn frame automatically?
        //   Do I need to ask the user, when they Fn to another frame?  etc.).
        // It is OK to have it visible, it just means more work to figure out what to do for the above cases.  For now, it's off.
        ui->lineEditSDInput->setVisible(false);  // hide SD input field // TEMPORARY FIX FIX FIX when "true"
        ui->tableWidgetCurrentSequence->setFocus(); // put the focus in the current sequence pane, where the first one will be bright blue (not gray)

        // ui->label_SD_Resolve->setVisible(false); // hide resolve field // let's NOT hide it, because AL and RLG can't appear in the Current Sequence right now

        ui->actionShow_Frames->setChecked(true); // show frames
        on_actionShow_Frames_triggered();

//        ui->labelWorkshop->setText("<html><head/><body><p><span style=\" font-weight:700; color:#ff0000;\">BAD</span></p></body></html>");
    }
}

// SD Colors, Numbers, and Genders ------------
void MainWindow::sdActionTriggeredColors(QAction * action) {
//    qDebug() << "***** sdActionTriggeredColors()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleColoringScheme(action->text());
}

void MainWindow::sdActionTriggeredNumbers(QAction * action) {
//    qDebug() << "***** sdActionTriggeredNumbers()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleNumberingScheme(action->text());
}

void MainWindow::sdActionTriggeredGenders(QAction * action) {
//    qDebug() << "***** sdActionTriggeredGenders()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    setSDCoupleGenderingScheme(action->text());
}

void MainWindow::sdAction2Triggered(QAction * action) {
//    qDebug() << "***** sdAction2Triggered()" << action << action->isChecked();
    action->setChecked(true);  // check the new one
    currentSDKeyboardLevel = action->text().toLower();   // convert to all lower case for SD
    microphoneStatusUpdate();  // update status message, based on new keyboard SD level
}

void MainWindow::airplaneMode(bool turnItOn) {
#if defined(Q_OS_MAC)
    char cmd[100];
    if (turnItOn) {
        snprintf(cmd, sizeof(cmd), "osascript -e 'do shell script \"networksetup -setairportpower en0 off\"'\n");
    } else {
        snprintf(cmd, sizeof(cmd), "osascript -e 'do shell script \"networksetup -setairportpower en0 on\"'\n");
    }
    system(cmd);
#else
    Q_UNUSED(turnItOn)
#endif
}

void MainWindow::on_action_1_triggered()
{
    playSFX("1");
}

void MainWindow::on_action_2_triggered()
{
    playSFX("2");
}

void MainWindow::on_action_3_triggered()
{
    playSFX("3");
}

void MainWindow::on_action_4_triggered()
{
    playSFX("4");
}

void MainWindow::on_action_5_triggered()
{
    playSFX("5");
}

void MainWindow::on_action_6_triggered()
{
    playSFX("6");
}

void MainWindow::stopSFX() {
    cBass->StopAllSoundEffects();
}

void MainWindow::playSFX(QString which) {
    QString soundEffectFile;

    if (which.toInt() > 0) {
        soundEffectFile = soundFXfilenames[which.toInt()-1];
    } else {
        // conversion failed, this is break_end or long_tip.mp3
        soundEffectFile = musicRootPath + "/soundfx/" + which + ".mp3";
    }

//    if(QFileInfo(soundEffectFile).exists()) {
    if(QFileInfo::exists(soundEffectFile)) {
        // play sound FX only if file exists...
        cBass->PlayOrStopSoundEffect(which.toInt(),
                                    soundEffectFile.toLocal8Bit().constData());  // convert to C string; defaults to volume 100%
    } else {
        qDebug() << "***** ERROR: sound FX " << which << " does not exist: " << soundEffectFile;
    }
}


void MainWindow::on_actionCheck_for_Updates_triggered()
{
    QString latestVersionURL = "https://raw.githubusercontent.com/mpogue2/SquareDesk/master/latest";

    QNetworkAccessManager* manager = new QNetworkAccessManager();

    QUrl murl = latestVersionURL;
    QNetworkReply *reply = manager->get(QNetworkRequest(murl));

    QEventLoop loop;
    connect(reply, SIGNAL(finished()), &loop, SLOT(quit()));

    QTimer timer;
    connect(&timer, SIGNAL(timeout()), &loop, SLOT(quit())); // just in case
    timer.start(5000);

    loop.exec();

    QByteArray result = reply->readAll();

    if ( reply->error() != QNetworkReply::NoError ) {
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Warning);
        msgBox.setText("<B>ERROR</B><P>Sorry, the update server is not reachable right now.<P>" + reply->errorString());
        msgBox.exec();
        return;
    }

    // "latest" is of the form "X.Y.Z\n", so trim off the NL
    QString latestVersionNumber = QString(result).trimmed();

    // extract the pieces of the latest one
    static QRegularExpression rxVersion("^(\\d+)\\.(\\d+)\\.(\\d+)");
    QRegularExpressionMatch match1 = rxVersion.match(latestVersionNumber);
    unsigned int major1 = static_cast<unsigned int>(match1.captured(1).toInt());
    unsigned int minor1 = static_cast<unsigned int>(match1.captured(2).toInt());
    unsigned int little1 = static_cast<unsigned int>(match1.captured(3).toInt());
    unsigned int iVersionLatest = 100*(100*major1 + minor1) + little1;

    // extract the pieces of the current one
    QRegularExpressionMatch match2 = rxVersion.match(VERSIONSTRING);
    unsigned int major2 = static_cast<unsigned int>(match2.captured(1).toInt());
    unsigned int minor2 = static_cast<unsigned int>(match2.captured(2).toInt());
    unsigned int little2 = static_cast<unsigned int>(match2.captured(3).toInt());
    unsigned int iVersionCurrent = 100*(100*major2 + minor2) + little2;

//    qDebug() << "***** iVersionLatest: " << iVersionLatest << match1.captured(1) << match1.captured(2) << match1.captured(3);
//    qDebug() << "***** iVersionCurrent: " << iVersionCurrent << match2.captured(1) << match2.captured(2) << match2.captured(3);

    QMessageBox msgBox;
    msgBox.setIcon(QMessageBox::Information);

    if (iVersionLatest == iVersionCurrent) {
        msgBox.setText("<B>You are running the latest version of SquareDesk.</B>");
    } else if (iVersionLatest < iVersionCurrent) {
        msgBox.setText("<H2>You are ahead of the latest version.</H2>\nYour version of SquareDesk: " + QString(VERSIONSTRING) +
                       "<P>Latest version of SquareDesk: " + latestVersionNumber);
    } else {
        msgBox.setText("<H2>Newer version available</H2>\nYour version of SquareDesk: " + QString(VERSIONSTRING) +
                       "<P>Latest version of SquareDesk: " + latestVersionNumber +
                       "<P><a href=\"https://github.com/mpogue2/SquareDesk/releases\">Download new version</a>");
    }

    msgBox.exec();
}

void MainWindow::maybeInstallReferencefiles() {

#if defined(Q_OS_MAC)
    QString pathFromAppDirPathToResources = "/../Resources";

    // Let's make a "reference" directory in the Music Directory, if it doesn't exist already
    QString musicDirPath = prefsManager.GetmusicPath();
    QString referenceDir = musicDirPath + "/reference";

    // // if the reference directory doesn't exist, create it (always, automatically)
    // QDir dir(referenceDir);
    // if (!dir.exists()) {
    //     dir.mkpath(".");  // make it
    // }

    // ---------------
    // and populate it with the SD doc, if it didn't exist (somewhere) already
    bool hasSDpdf = false;
    bool hasNOSD = false;
    QString latestSDFilename = "197.SD_V";
    latestSDFilename = latestSDFilename + SD_VERSION + ".pdf";

    QDirIterator it(referenceDir);
    while(it.hasNext()) {
        QString s2 = it.next();
        QString s1 = it.fileName();

        // if already has a "196.SD.pdf" don't copy the latest SD doc into the Resources folder in musicDir
        if (s1.contains(latestSDFilename)) {
           hasSDpdf = true;
        } else if (s1.contains("NOSD", Qt::CaseInsensitive)) {  // if user has done "touch NOSD", then they do NOT want the latest SD_doc.pdf copied in to "196.SD_V<version>.pdf"
            hasNOSD = true;
        }
        // qDebug() << "Resource: " << s1 << hasSDpdf << hasNOSD;
    }

    if (!hasSDpdf && !hasNOSD) {
        // qDebug() << "Copying in...";
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToResources + "/sd_doc.pdf";
        QString destination = referenceDir + "/" + latestSDFilename;
        QFile::copy(source, destination);
    }
#endif
}

void MainWindow::maybeInstallSoundFX() {

#if defined(Q_OS_MAC)
    QString pathFromAppDirPathToStarterSet = "/../soundfx";
#elif defined(Q_OS_LINUX)
    // WARNING: untested
    QString pathFromAppDirPathToStarterSet = "/soundfx";
#endif

    // Let's make a "soundfx" directory in the Music Directory, if it doesn't exist already
    QString musicDirPath = prefsManager.GetmusicPath();
    QString soundfxDir = musicDirPath + "/soundfx";

    // and populate it with the starter set, if it didn't exist already
    // check for break_over.mp3 and copy it in, if it doesn't exist already
    QFile breakOverSound(soundfxDir + "/break_over.mp3");
    if (!breakOverSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/break_over.mp3";
        QString destination = soundfxDir + "/break_over.mp3";
        //            qDebug() << "COPY from: " << source << " to " << destination;
        QFile::copy(source, destination);
    }

    // check for long_tip.mp3 and copy it in, if it doesn't exist already
    QFile longTipSound(soundfxDir + "/long_tip.mp3");
    if (!longTipSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/long_tip.mp3";
        QString destination = soundfxDir + "/long_tip.mp3";
        QFile::copy(source, destination);
    }

    // check for thirty_second_warning.mp3 and copy it in, if it doesn't exist already
    QFile thirtySecSound(soundfxDir + "/thirty_second_warning.mp3");
    if (!thirtySecSound.exists()) {
        QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/thirty_second_warning.mp3";
        QString destination = soundfxDir + "/thirty_second_warning.mp3";
        QFile::copy(source, destination);
    }

    // check for individual soundFX files, and copy in a starter-set sound, if one doesn't exist,
    // which is checked when the App starts, and when the Startup Wizard finishes setup.  In which case, we
    //   only want to copy files into the soundfx directory if there aren't already files there.
    //   It might seem like overkill right now (and it is, right now).
    bool foundSoundFXfile[NUMBEREDSOUNDFXFILES];
    for (int i=0; i<NUMBEREDSOUNDFXFILES; i++) {
        foundSoundFXfile[i] = false;
    }

    QDirIterator it(soundfxDir);
    while(it.hasNext()) {
        QString s1 = it.next();

        QString baseName = s1.replace(soundfxDir + "/","");
        QStringList sections = baseName.split(".");

        if (sections.length() == 3 &&
            sections[0].toInt() >= 1 &&
            sections[0].toInt() <= NUMBEREDSOUNDFXFILES &&   // don't allow accesses to go out-of-bounds (e.g. "9.foo.mp3")
            sections[2].compare("mp3",Qt::CaseInsensitive) == 0) {
            foundSoundFXfile[sections[0].toInt() - 1] = true;  // found file of the form <N>.<something>.mp3
//            qDebug() << "Found soundfx[" << sections[0].toInt() << "]";
        }
    } // while

    QString starterSet[] = {
        "1.whistle.mp3",
        "2.clown_honk.mp3",
        "3.submarine.mp3",
        "4.applause.mp3",
        "5.fanfare.mp3",
        "6.fade.mp3",
        "7.short_bell.mp3",
        "8.ding_ding.mp3"
    };
    for (int i=0; i<NUMBEREDSOUNDFXFILES; i++) {
        if (!foundSoundFXfile[i]) {
            QString destination = soundfxDir + "/" + starterSet[i];
            QFile dest(destination);
            if (!dest.exists()) {
                QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToStarterSet + "/" + starterSet[i];
                QFile::copy(source, destination);
            }
        }
    } // for

}

void MainWindow::on_actionStop_Sound_FX_triggered()
{
    // whatever SFX are playing, stop them.
    cBass->StopAllSoundEffects();
}


void MainWindow::on_actionViewTags_toggled(bool checked)
{
    // qDebug() << "VIEW TAGS TOGGLED, and isChecked:" << ui->actionViewTags->isChecked() << checked;

    // prefsManager.SetshowSongTags(ui->actionViewTags->isChecked());
    prefsManager.SetshowSongTags(checked);

    if (!doNotCallLoadMusicList) { // I hate this, but I can't change the signature of actionViewTags or ThemeToggled, or they won't match
        refreshAllPlaylists(); // tags changed, so update the playlist views based on ui->actionViewTags->isChecked()
        loadMusicList(nullptr, currentTypeFilter, true, false); // just refresh whatever is showing
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Issue #1776.  Hiding Type only hides the column: its items are still there, so the type
//   filters and the Type sort, which read item(row, kTypeCol), work exactly as before.
void MainWindow::on_actionType_toggled(bool checked)
{
    ui->actionType->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showTypeColumn setting is persistent across restarts of the application
    prefsManager.SetshowTypeColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionLabel_toggled(bool checked)
{
    ui->actionLabel->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRecentColumn setting is persistent across restarts of the application
    prefsManager.SetshowLabelColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionLevels_toggled(bool checked)
{
    ui->actionLevels->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showLevelsColumn setting is persistent across restarts of the application
    prefsManager.SetshowLevelsColumn(checked);

    if (checked && !songLevelsComputed) {
        // first time Levels has been turned on this session -- pay the (one-time) cost now
        computeSongLevels();
        songLevelsComputed = true;
        refreshLevelsColumnDisplay();
    }

    updateSongTableColumnView();
}

void MainWindow::on_actionRecent_toggled(bool checked)
{
    ui->actionRecent->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRecentColumn setting is persistent across restarts of the application
    prefsManager.SetshowRecentColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionAlbum_toggled(bool checked)
{
    ui->actionAlbum->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAlbumColumn setting is persistent across restarts of the application
    prefsManager.SetshowAlbumColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionAlbumArtist_toggled(bool checked)
{
    ui->actionAlbumArtist->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAlbumArtistColumn setting is persistent across restarts of the application
    prefsManager.SetshowAlbumArtistColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionComposer_toggled(bool checked)
{
    ui->actionComposer->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showComposerColumn setting is persistent across restarts of the application
    prefsManager.SetshowComposerColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionComments_toggled(bool checked)
{
    ui->actionComments->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showCommentsColumn setting is persistent across restarts of the application
    prefsManager.SetshowCommentsColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionYear_toggled(bool checked)
{
    ui->actionYear->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showYearColumn setting is persistent across restarts of the application
    prefsManager.SetshowYearColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDuration_toggled(bool checked)
{
    ui->actionDuration->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDurationColumn setting is persistent across restarts of the application
    prefsManager.SetshowDurationColumn(checked);

    updateSongTableColumnView();

    if (checked) {
        // NOT VISIBLE -> VISIBLE.  updateSongTableColumnView() only shows and hides columns; it
        //   never touches cell contents.  While the column was off, loadMusicList() didn't
        //   open any audio files, so the Duration cells of songs in the Music Directory are still
        //   empty (issue #1753).  Fill them in now.  A loadMusicList() reload would do it too,
        //   but it costs far more than the read itself and would throw away the selection and the
        //   scroll position, on what is only a column toggle.
        // NOTE: must come after SetshowDurationColumn() above, which is what unlocks the read.
        fillDurationColumn();
    }
}

void MainWindow::on_actionArtist_toggled(bool checked)
{
    ui->actionArtist->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showArtistColumn setting is persistent across restarts of the application
    prefsManager.SetshowArtistColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionRating_toggled(bool checked)
{
    ui->actionRating->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showRatingColumn setting is persistent across restarts of the application
    prefsManager.SetshowRatingColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDateAdded_toggled(bool checked)
{
    ui->actionDateAdded->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDateAddedColumn setting is persistent across restarts of the application
    prefsManager.SetshowDateAddedColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionDateLastPlayed_toggled(bool checked)
{
    ui->actionDateLastPlayed->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showDateLastPlayedColumn setting is persistent across restarts of the application
    prefsManager.SetshowDateLastPlayedColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionPlaylistName_toggled(bool checked)
{
    ui->actionPlaylistName->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showPlaylistNameColumn setting is persistent across restarts of the application
    prefsManager.SetshowPlaylistNameColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionItemNumber_toggled(bool checked)
{
    ui->actionItemNumber->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showItemNumberColumn setting is persistent across restarts of the application
    prefsManager.SetshowItemNumberColumn(checked);

    updateSongTableColumnView();
}

// Turns off every column below the FIRST separator in the Columns menu, i.e. the whole optional
//   metadata block, leaving the usual Label/Levels/Recent/Age/Pitch/Tempo group alone.
//
// Deliberately driven by the menu's own structure rather than a hardcoded list of actions: a
//   metadata column added to that section later is then reset by this too, with no second place
//   to remember to update.  Unchecking each action fires its own on_action*_toggled(), which is
//   what persists the preference and updates the table.
void MainWindow::on_actionResetColumnVisibility_triggered()
{
    const QList<QAction *> actions = ui->menuColumns->actions();

    bool pastFirstSeparator = false;
    for (QAction *action : actions) {
        if (action->isSeparator()) {
            pastFirstSeparator = true;
            continue;
        }
        if (pastFirstSeparator && action->isCheckable()) {
            action->setChecked(false);   // no-op, and no signal, if it is already off
        }
    }

    // Playlist and # sit at the TOP of the menu, above that separator, because that is where
    //   they are in the table -- but they are off by default too, since most people don't use
    //   Apple Music, so Reset turns them off as well (issue #1799).
    ui->actionPlaylistName->setChecked(false);
    ui->actionItemNumber->setChecked(false);
}

void MainWindow::on_actionAge_toggled(bool checked)
{
    ui->actionAge->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowAgeColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionPitch_toggled(bool checked)
{
    ui->actionPitch->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowPitchColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionTempo_toggled(bool checked)
{
    ui->actionTempo->setChecked(checked);  // when this function is called at constructor time, preferences sets the checkmark

    // the showAgeColumn setting is persistent across restarts of the application
    prefsManager.SetshowTempoColumn(checked);

    updateSongTableColumnView();
}

void MainWindow::on_actionFade_Out_triggered()
{
    cBass->FadeOutAndPause();
}

// For improving as well as measuring performance of long songTable operations
// The hide() really gets most of the benefit:
//
//                                          no hide()   with hide()
// loadMusicList                             129ms      112ms
// finishLoadingPlaylist (50 items list)    3227ms     1154ms
// clear playlist                           2119ms      147ms
//
// I also now disable signals on songTable, which will stop itemChanged from being called.
//   I saw one crash where it looked like itemChanged was being called recursively at app startup
//   time, and hopefully this will ensure that it can't happen again.  Plus, it should speed up
//   app startup time.
void MainWindow::startLongSongTableOperation(QString s) {
    Q_UNUSED(s)
}

void MainWindow::stopLongSongTableOperation(QString s) {
    Q_UNUSED(s)
}

QString MainWindow::filepath2SongCategoryName(QString MP3Filename) const
{
    // returns the category name (as a string).  patter, hoedown -> "patter", as per user prefs

    // delete the <path to musicDir> from the front of the pathname.  This used to compile a
    //   fresh QRegularExpression("^" + musicRootPath) on every call, which is both slow (this
    //   is called once per row when filling a palette slot, issue #1695) and wrong if
    //   musicRootPath happens to contain regex metacharacters.
    if (MP3Filename.startsWith(musicRootPath)) {
        MP3Filename.remove(0, musicRootPath.length());
    }
    QStringList parts = MP3Filename.split("/");

    if (parts.length() <= 1) {
        return("unknown");
    } else {
        QString folderTypename = parts[1].toLower();
        if (songTypeNamesForPatter.contains(folderTypename)) {
            return("patter");
        } else if (songTypeNamesForSinging.contains(folderTypename)) {
            return("singing");
        } else if (songTypeNamesForCalled.contains(folderTypename)) {
            return("called");
        } else if (songTypeNamesForExtras.contains(folderTypename)) {
            return("extras");
        } else {
            return(folderTypename);
        }
    }
}

void MainWindow::on_actionFilePrint_triggered()
{
}

void MainWindow::on_actionSave_triggered()
{
}

void MainWindow::on_actionSave_As_triggered()
{
}

QList<QString> MainWindow::getListOfMusicFiles()
{
    QList<QString> list;

    QListIterator<QString> iter(*pathStack); // iterate over list of SONGS
    while (iter.hasNext()) {
        QString s = iter.next();
        QStringList sl1 = s.split("#!#");
        QString type = sl1[0].toLower();      // the type (of original pathname, before following aliases)
        QString filename = sl1[1];  // everything else

        // qDebug() << "getListOfMusicFiles(): type = " << type;

        // TODO: should we allow "patter" to match cuesheets?
        // if ((type == "singing" || type == "vocals") &&
        if ((songTypeNamesForSinging.contains(type) || songTypeNamesForCalled.contains(type)) &&
                                                        (filename.endsWith("mp3", Qt::CaseInsensitive) ||
                                                         filename.endsWith("m4a", Qt::CaseInsensitive) ||
                                                         filename.endsWith("flac", Qt::CaseInsensitive) ||
                                                        filename.endsWith("wav", Qt::CaseInsensitive))) {
            QFileInfo fi(filename);
            QString justFilename = fi.fileName();
            list.append(justFilename);
//            qDebug() << "music that might have a cuesheet: " << type << ":" << justFilename;
        }
    }

    return(list);
}


void MainWindow::on_actionTest_Loop_triggered()
{

    if (!songLoaded) {
        return;  // if there is no song loaded, no point in doing anything.
    }

    cBass->Stop();  // always pause playback

    // If we clicked on Test Loop, we want to make sure that looping is enabled.
    //  Doesn't really make sense otherwise, right?
    on_loopButton_toggled(true);

    double songLength = cBass->FileLength;
    double outro = ui->seekBar->getOutroFrac(); // 0.0 - 1.0

    double startPosition_sec = fmax(0.0, songLength*outro - 5.0);

    cBass->StreamSetPosition(startPosition_sec);
    Info_Seekbar(false);  // update just the text

//    on_playButton_clicked();  // play, starting 5 seconds before the loop

    cBass->Play();  // currently paused, so start playing at new location
}

void MainWindow::on_dateTimeEditIntroTime_timeChanged(const QTime &time)
{
//    qDebug() << "on_dateTimeEditIntroTime_timeChanged: " << time;

    double position_sec = 60*time.minute() + time.second() + time.msec()/1000.0;
    double length = cBass->FileLength;
//    double t_ms = position_ms/length;

//    ui->seekBarCuesheet->SetIntro((float)t_ms/1000.0);

//    on_loopButton_toggled(ui->actionLoop->isChecked()); // call this, so that cBass is told what the loop points are (or they are cleared)

    QTime currentOutroTime = ui->dateTimeEditOutroTime->time();
    double currentOutroTimeSec = 60.0*currentOutroTime.minute() + currentOutroTime.second() + currentOutroTime.msec()/1000.0;
    position_sec = fmax(0.0, fmin(position_sec, static_cast<int>(currentOutroTimeSec)-6) );

    // set in ms
//    qDebug() << "dateTimeEditIntro changed: " << currentOutroTimeSec << "," << position_sec;
    ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE FIRST
    ui->startLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE SECOND

    // set in fractional form
    double frac = position_sec/length;
    ui->seekBarCuesheet->SetIntro(frac);  // after the events are done, do this.
    ui->seekBar->setIntro(frac);
    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    saveCurrentSongSettings();
    if (!loadingSong) {
        snapDefaultLoopPointsToBars = false;  // #1604: user changed a loop point, so a pending snap-to-bars must not override it
    }
    updateLoopAlignmentIndicators();  // #1604
}

void MainWindow::on_dateTimeEditOutroTime_timeChanged(const QTime &time)
{
//    qDebug() << "on_dateTimeEditOutroTime_timeChanged: " << time;

    double position_sec = 60*time.minute() + time.second() + time.msec()/1000.0;
    double length = cBass->FileLength;
//    double t_ms = position_ms/length;

//    ui->seekBarCuesheet->SetOutro((float)t_ms/1000.0);

//    on_loopButton_toggled(ui->actionLoop->isChecked()); // call this, so that cBass is told what the loop points are (or they are cleared)

    QTime currentIntroTime = ui->dateTimeEditIntroTime->time();
    double currentIntroTimeSec = 60.0*currentIntroTime.minute() + currentIntroTime.second() + currentIntroTime.msec()/1000.0;
    position_sec = fmin(length, fmax(position_sec, static_cast<int>(currentIntroTimeSec)+6) );

    // set in ms
//    qDebug() << "dateTimeEditOutro changed: " << currentIntroTimeSec << "," << position_sec << time << length;
    ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE FIRST
    ui->endLoopTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*position_sec+0.5))); // milliseconds NOTE: THIS ONE MUST BE SECOND

    // set in fractional form
    double frac = position_sec/length;
    // qDebug() << "dateTimeEditOutro:" << frac;
    ui->seekBarCuesheet->SetOutro(frac);  // after the events are done, do this.

    ui->seekBar->setOutro(frac);

    on_loopButton_toggled(ui->actionLoop->isChecked()); // then finally do this, so that cBass is told what the loop points are (or they are cleared)
    saveCurrentSongSettings();
    if (!loadingSong) {
        snapDefaultLoopPointsToBars = false;  // #1604: user changed a loop point, so a pending snap-to-bars must not override it
    }
    updateLoopAlignmentIndicators();  // #1604
}

// #1604: Loop alignment indicators ----------------------------------
//   Classify a single loop point:
//     ID3ALIGNEDCOLOR:  exactly matches (at ms resolution) the producer's LOOPSTART/LOOPLENGTH ID3v2 tags
//     BARALIGNEDCOLOR:  within LOOPALIGNMENTTOLERANCE_SEC of a detected bar (beat 1 of a measure)
//     BEATALIGNEDCOLOR: within LOOPALIGNMENTTOLERANCE_SEC of a detected beat
//     UNALIGNEDCOLOR:   none of the above
//   If beat detection results aren't available (yet), we default to BARALIGNEDCOLOR; the brackets
//   will be recolored when the beatMapReady signal fires.
QColor MainWindow::colorForLoopPoint(double time_sec) {
    if (currentSongHasID3Loop) {
        // loop times are stored at millisecond resolution (QTime), so "exact match" means within 1 ms
        if (fabs(time_sec - id3LoopStart_sec) <= 0.001 || fabs(time_sec - id3LoopEnd_sec) <= 0.001) {
            return(QColor(ID3ALIGNEDCOLOR));
        }
    }
    if (cBass->isAlignedToBar(time_sec, LOOPALIGNMENTTOLERANCE_SEC)) {
        return(QColor(BARALIGNEDCOLOR));
    }
    if (cBass->isAlignedToBeat(time_sec, LOOPALIGNMENTTOLERANCE_SEC)) {
        return(QColor(BEATALIGNEDCOLOR));
    }
    if (!cBass->hasBeatMap()) {
        return(QColor(BARALIGNEDCOLOR));  // don't know yet, so show the default color
    }
    return(QColor(UNALIGNEDCOLOR));
}

void MainWindow::updateLoopAlignmentIndicators() {
    if (cBass->FileLength <= 0.0 || loadingSong) {
        return;  // no song fully loaded yet; secondHalfOfLoad will call us at the right time
    }

    QTime iTime = ui->dateTimeEditIntroTime->time();
    QTime oTime = ui->dateTimeEditOutroTime->time();
    double intro_sec = 60.0*iTime.minute() + iTime.second() + iTime.msec()/1000.0;
    double outro_sec = 60.0*oTime.minute() + oTime.second() + oTime.msec()/1000.0;

    // #1604: first-time load of a patter song, and beat/bar detection results just arrived:
    //   the default guess is often way off, so snap both loop points to the nearest bar.
    //   They might still be wrong, but they'll be closer to right than before.
    if (snapDefaultLoopPointsToBars && cBass->hasBeatMap()) {
        snapDefaultLoopPointsToBars = false;  // one-shot
        double snappedIntro_sec = cBass->snapToClosest(intro_sec, GRANULARITY_MEASURE);
        double snappedOutro_sec = cBass->snapToClosest(outro_sec, GRANULARITY_MEASURE);
        if (snappedIntro_sec >= 0.0 && snappedOutro_sec > snappedIntro_sec) {
            // setting the time fields triggers the timeChanged handlers, which update both seekbars,
            //   save the settings, and call us again (flag is already cleared, so no infinite loop)
            ui->dateTimeEditIntroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*snappedIntro_sec+0.5)));
            ui->dateTimeEditOutroTime->setTime(QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*snappedOutro_sec+0.5)));
            return;
        }
    }

    // NOTE: each bracket is classified independently, so they can have different colors
    QColor introColor = colorForLoopPoint(intro_sec);
    QColor outroColor = colorForLoopPoint(outro_sec);

    ui->seekBarCuesheet->SetIntroColor(introColor);
    ui->seekBarCuesheet->SetOutroColor(outroColor);
    ui->seekBar->setIntroColor(introColor);
    ui->seekBar->setOutroColor(outroColor);
}

void MainWindow::on_pushButtonTestLoop_clicked()
{
    on_actionTest_Loop_triggered();
}

void MainWindow::on_actionClear_Recent_triggered()
{
    // QString nowISO8601 = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // add days is for later <-- deprecated soon
    QString nowISO8601 = QDateTime::currentDateTime().toTimeZone(QTimeZone::UTC).toString(Qt::ISODate);  // add days is for later
//    qDebug() << "Setting fence to: " << nowISO8601;

    prefsManager.SetrecentFenceDateTime(nowISO8601);  // e.g. "2018-01-01T01:23:45Z"
    recentFenceDateTime = QDateTime::fromString(prefsManager.GetrecentFenceDateTime(),
                                                          "yyyy-MM-dd'T'hh:mm:ss'Z'");
    // recentFenceDateTime.setTimeSpec(Qt::UTC);  // set timezone (all times are UTC) <-- deprecated soon
    recentFenceDateTime.setTimeZone(QTimeZone::UTC);  // set timezone (all times are UTC)

    firstTimeSongIsPlayed = true;   // this forces writing another record to the songplays DB when the song is next played
                                    //   so that the song will be marked Recent if it is played again after a Clear Recents,
                                    //   even though it was already loaded and played once before the Clear Recents.

    // update the song table
    pathsOfCalledSongs.clear(); // no songs have been played at this point
    reloadSongAges();
}


// --------------------------
QString MainWindow::logFilePath;  // static members must be explicitly instantiated if in class scope

void MainWindow::customMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    QHash<QtMsgType, QString> msgLevelHash({{QtDebugMsg, "Debug"}, {QtInfoMsg, "Info"}, {QtWarningMsg, "Warning"}, {QtCriticalMsg, "Critical"}, {QtFatalMsg, "Fatal"}});
//    QByteArray localMsg = msg.toLocal8Bit();

    // QString dateTime = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps <-- deprecated soon
    QString dateTime = QDateTime::currentDateTime().toTimeZone(QTimeZone::UTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps
    QString logLevelName = msgLevelHash[type];
    QString txt = QString("%1 %2: %3 (%4)").arg(dateTime, logLevelName, msg, context.file);

    if (msg.contains("The provided value 'moz-chunked-arraybuffer' is not a valid enum value of type XMLHttpRequestResponseType")) {
//         This is a known warning that is spit out once per loaded PDF file.  It's just noise, so suppressing it from the debug.log file.
        return;
    }

    if (msg.contains("js:") ||
        txt.contains("minified/web/pdf.viewer.js") ||
        txt.contains("Warning: Populating font family aliases") ||
        txt.contains("Warning: Path override") ||
        txt.contains("Warning: #thumb_page_title")
        ) {
//         Suppressing lots of javascript noise from the debug.log file.
        return;
    }


    QFile outFile(logFilePath);
    outFile.open(QIODevice::WriteOnly | QIODevice::Append);
    QTextStream ts(&outFile);
    ts << txt << ENDL;
    outFile.close();

    if (type == QtFatalMsg) {
        abort();
    }
}

void MainWindow::customMessageOutputQt(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(type)
    Q_UNUSED(context)
//    QHash<QtMsgType, QString> msgLevelHash({{QtDebugMsg, "Debug"}, {QtInfoMsg, "Info"}, {QtWarningMsg, "Warning"}, {QtCriticalMsg, "Critical"}, {QtFatalMsg, "Fatal"}});
//    QByteArray localMsg = msg.toLocal8Bit();

//    QString dateTime = QDateTime::currentDateTime().toTimeSpec(Qt::OffsetFromUTC).toString(Qt::ISODate);  // use ISO8601 UTC timestamps
//    QString logLevelName = msgLevelHash[type];
////    QString txt = QString("%1 %2: %3 (%4)").arg(dateTime, logLevelName, msg, context.file);
//    QString txt = QString("%1: %2").arg(logLevelName, msg);

    if (msg.contains("invalid nullptr parameter")) {
        // qDebug() << "FOUND IT.";
    }

    // suppress known warnings from QtCreator Application Output window
    if (msg.contains("The provided value 'moz-chunked-arraybuffer' is not a valid enum value of type XMLHttpRequestResponseType") ||
            msg.contains("js:") ||
//            txt.contains("Warning: #") ||
            msg.startsWith("#") ||
            msg.startsWith("skipping QEventPoint") ||
            msg.contains("Accessing QMediaDevices") ||
            msg.contains("GL Type: core_profile")
        ) {
        return;
    }

//    qDebug() << txt; // inside QtCreator, just log it to the console
    qDebug().noquote() << msg; // inside QtCreator, just log it to the console

}

// ----------------------------------------------------------------------
// sets the NowPlaying label, and color (based on whether it's a flashcall or not)
//   this is done many times, so factoring it out to here.
// flashcall defaults to false
void MainWindow::setNowPlayingLabelWithColor(QString s, bool flashcall) {
    if (flashcall != lastFlashcall) {
        // if what user sees is not what we want them to see...
        lastFlashcall = flashcall;
        if (flashcall) {
//            ui->title->setStyleSheet("QLabel { color : #D04040; font-style: italic; }");
#ifndef DEBUG_LIGHT_MODE
            ui->title->setStyleSheet("QLabel { color : red; font-style: italic; }"); // flashcall color
#else
            setProp(ui->title, "flashcall", true);
#endif
        } else {
#ifndef DEBUG_LIGHT_MODE
            ui->title->setStyleSheet("QLabel { color : #D9D9D9; font-style: normal; }"); // normal color
#else
            setProp(ui->title, "flashcall", false);
#endif
        }
    }
    if (ui->title->text() != s) {
//         // update ONLY if there is a change, to save CPU time in relayout
// #ifdef DARKMODE
        ui->title->setText(s);
        // qDebug() << "WTF:" << s;
// #endif
    }
}

int MainWindow::getRsyncFileCount(QString sourceDir, QString destDir) {
#if defined(Q_OS_MAC)
    QString rsyncCommand = "/usr/bin/rsync";
//    qDebug() << "sourceDir" << sourceDir;
//    qDebug() << "destDir" << destDir;

    QStringList parmsDryRun;
    parmsDryRun << "-avn" << "--no-times" << "--no-perms" << "--size-only" << sourceDir << destDir;
    // parms1DryRun << "-avn" << "--modify-window=2" << sourceDir << destDir;

    QProcess rsync;
    rsync.start(rsyncCommand, parmsDryRun);
    rsync.waitForFinished();
    QString outputString(rsync.readAllStandardOutput());
    QStringList pieces = outputString.split( "\n" );

//    qDebug() << outputString << pieces << pieces4.length()-5;
//    qDebug() << pieces.length() << pieces;

    return(pieces.length());
#else
    Q_UNUSED(sourceDir)
    Q_UNUSED(destDir)
    return(0);
#endif
}

void MainWindow::on_actionMake_Flash_Drive_Wizard_triggered()
{
#if defined(Q_OS_MAC)
    MakeFlashDriveWizard wizard(this);
    int dialogCode = wizard.exec();

    if (dialogCode == QDialog::Accepted) {
        QString destVol = wizard.field("destinationVolume").toString();
//        qDebug() << "MAKE FLASH DRIVE WIZARD ACCEPTED." << destVol;

        // make the directory, if it doesn't already exist
        QDir dir(QString("/Volumes/%1/SquareDesk").arg(destVol));
        if (!dir.exists()) {
//            qDebug() << "Making it...";
            dir.mkpath(".");
        }

        // --------------------
        // DRY RUN for the app ----
        QString sourceDir1 = QCoreApplication::applicationDirPath();  // e.g.
        sourceDir1 += "/../..";
        QString destDir1 = QString("/Volumes/%1/SquareDesk/SquareDesk.app").arg(destVol); // e.g. /Volumes/PATRIOT/squareDesk

        int AppDryRunCount = getRsyncFileCount(sourceDir1, destDir1);
//        qDebug() << "AppDryRunCount: " << AppDryRunCount;

        // DRY RUN for the music files ----
        PreferencesManager prefs;
        QDir musicDir(prefs.GetmusicPath());
        QString sourceDir = musicDir.canonicalPath();  // e.g. /Users/mpogue/squareDanceMusic  (NOTE: no trailing '/')
        QString destDir = QString("/Volumes/%1/SquareDesk").arg(destVol); // e.g. /Volumes/PATRIOT/SquareDesk/ (NOTE: no trailing '/')

        int MusicDryRunCount = getRsyncFileCount(sourceDir, destDir);
//        qDebug() << "Music count:" << MusicDryRunCount;

        int filesToBeCopied = AppDryRunCount + MusicDryRunCount; // total files to be copied
        double p = 0;

        QProgressDialog progress("Copying SquareDesk...", "Abort Copy", 0, 10, this);
        progress.setRange(0,filesToBeCopied);
        progress.setValue(static_cast<int>(p));
        progress.setWindowModality(Qt::WindowModal);

        // COPY THE APP -----------
        QString rsyncCommand = "/usr/bin/rsync";
//        qDebug() << "Copying the SquareDesk.app files ....\n----------";

        QStringList appParms;
        appParms << "-av" << "--no-times" << "--no-perms" << "--size-only" << sourceDir1 << destDir1;

        QProcess rsync;
        rsync.start(rsyncCommand, appParms);

        if (!rsync.waitForStarted()) {
            return;
        }

        while(1) {
            if (rsync.waitForFinished(1000)) { // 1 sec at a time
                // rsync completed
                progress.setValue(AppDryRunCount); // finished copying just the app so far
                break;
            }

            while(rsync.canReadLine()) {
                QString line4 = QString::fromLocal8Bit(rsync.readLine());
                int count4 = line4.count("\n");
                p += count4;
//                qDebug() << count4 << line4;
                progress.setValue(static_cast<int>(p));
            }

            QCoreApplication::processEvents();
            if (progress.wasCanceled()) {
                // user manually cancelled the dialog
                return;  // get outta here, if the user cancelled the copy (no finish dialog)
            }
        }

        // COPY THE MUSIC FILES ==========
//        qDebug() << "Copying music files....\n----------";
        progress.setLabelText(QString("Copying Music..."));

        QStringList musicParms;

        musicParms << "-av" << "--no-times" << "--no-perms" << "--size-only"
                   << "--exclude" << "lock.txt"   // note: do NOT copy the 'lock.txt' file, because flash copy is never locked
                   << "--exclude" << "debug.log"  // note: do NOT copy the 'debug.log' file, because flash copy does not need it
                   << sourceDir << destDir;

        // ------- HERE IS THE REAL FILE COPY (takes a long time, maybe)
        QProcess rsync3;
        rsync3.start(rsyncCommand, musicParms);
        rsync3.setReadChannel(QProcess::StandardOutput);

        if (!rsync3.waitForStarted()) {
            return;
        }

        while(1) {
            if (rsync3.waitForFinished(1000)) { // 1 sec at a time
                // rsync completed
                progress.setValue(filesToBeCopied);  // all done!
//                qDebug() << "rsync of music finished.";
                break;
            }

            while(rsync3.canReadLine()) {
                QString line = QString::fromLocal8Bit(rsync3.readLine());
                int count = line.count("\n");
                p += count;
//                qDebug() << count << line;
                progress.setValue(static_cast<int>(p));
            }

            QCoreApplication::processEvents();
            if (progress.wasCanceled()) {
                // user manually cancelled the dialog
                return;  // get outta here, and don't show the final dialog
            }
        }

//        qDebug() << "Done with copy.\n----------";

        // FINAL DIALOG: copy is done, remember to Eject!
        //    TODO: provide a button to eject it!
        QMessageBox msgBox;
        msgBox.setText(QString("The SquareDesk application and your Music Directory have been copied to '%1'.").arg(destVol));
        msgBox.setInformativeText("NOTE: Be sure to use Finder to eject the flash drive before unplugging it.");
        msgBox.setStandardButtons(QMessageBox::Ok);
        msgBox.setDefaultButton(QMessageBox::Ok);
        msgBox.exec();

    } // if accepted
#endif
}


void MainWindow::handleDurationBPM() {
//    qDebug() << "***** handleDurationBPM()";
    int length_sec = static_cast<int>(cBass->FileLength);
    int songBPM = static_cast<int>(round(cBass->Stream_BPM));  // MiniBPM's idea of the BPM
//    qDebug() << "***** handleDurationBPM(): " << songBPM;

    // The units, range and default come from tempoRangeForSong(), which Audition also uses (issue #1817).
    //   An ID3 TBPM tag, if there is one, overrides the MiniBPM auto-detect of BPM.
    double songBPM_ID3 = getID3BPM(currentMP3filenameWithPath);  // returns 0.0, if not found or not understandable
    SongTempoRange tempoRange = tempoRangeForSong(songBPM, songBPM_ID3, currentSongCategoryName);

    baseBPM = tempoRange.baseBPM;  // remember the base-level BPM of this song, for when the Tempo slider changes later

    // Switching the tempo slider over to this song is ONE change of three things that have to
    //   agree: the mode flag (tempoIsBPM), the range, and the value.  They cannot be changed
    //   atomically, because setMinimum()/setMaximum() emit valueChanged() whenever they clamp
    //   what the slider is currently holding -- and what it is holding right now is the PREVIOUS
    //   song's tempo, in the previous song's units.
    //
    // Anything that ran on those intermediate emissions would see this song's mode flag paired
    //   with the last song's number.  on_tempoSlider_valueChanged() is one of those things,
    //   and it calls saveCurrentSongSettings(), which stores tempo together with
    //   tempoIsPercent = !tempoIsBPM.  Store that pair once with the units wrong and every later
    //   load of the song reads a value in the wrong units (issue #1757).
    //
    // So: block the slider's signals, settle mode + range + value, then emit once, deliberately.
    const bool sliderWasBlocked = ui->tempoSlider->blockSignals(true);

    tempoIsBPM = tempoRange.tempoIsBPM;
    int newTempoMinimum = tempoRange.minimum;
    int newTempoMaximum = tempoRange.maximum;
    int newTempoValue   = tempoRange.defaultValue;

    // Range first, then value: setValue() clamps to the range, so setting the value against the
    //   PREVIOUS song's range would silently pin it to that range's nearest end.  setRange()
    //   rather than setMinimum()+setMaximum(), because the latter pair passes through a moment
    //   where the new minimum is above the old maximum and Qt drags the maximum along with it.
    ui->tempoSlider->setRange(newTempoMinimum, newTempoMaximum);
    ui->tempoSlider->setValue(newTempoValue);
    ui->tempoSlider->setDefaultValue(newTempoValue);  // when double-clicked, goes here

    ui->tempoSlider->blockSignals(sliderWasBlocked);

    // Mode, range and value now agree, so it is safe to let everyone hear about it.  This is
    //   emitted unconditionally rather than relying on setValue() above, because setValue() stays
    //   silent when the number happens to be unchanged -- which is how a second song with the
    //   same BPM as the first used to leave the tempo label and the song table's tempo column
    //   showing the previous song's values.
    emit ui->tempoSlider->valueChanged(newTempoValue);

    // NOTE: we need to set the bounds BEFORE we set the actual positions
//    qDebug() << "MainWindow::handleDurationBPM: length_sec = " << length_sec;
    ui->dateTimeEditIntroTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
    ui->dateTimeEditOutroTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));

    bool isSinger = currentSongIsSinger || currentSongIsVocal;

    if (darkmode) {
        ui->startLoopTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
        ui->endLoopTime->setTimeRange(QTime(0,0,0,0), QTime(0,0,0,0).addMSecs(static_cast<int>(1000.0*length_sec+0.5)));
        ui->seekBar->setSingingCall(currentSongIsSinger || currentSongIsVocal);
    }

    ui->seekBarCuesheet->SetSingingCall(isSinger); // if singing call, color the seek bar

    if (currentSongIsPatter || currentSongIsUndefined) {
        on_loopButton_toggled(currentSongIsPatter); // default is to ENABLE LOOPING if type is patter (but defaults to OFF if Undefined type)
        ui->pushButtonSetIntroTime->setText("Start Loop");
        ui->pushButtonSetOutroTime->setText("End Loop");
        ui->pushButtonTestLoop->setHidden(false);
        if (darkmode) {
            ui->testLoopButton->setHidden(false);
        }
        // analogClock->setSingingCallSection("");
        ui->theSVGClock->setSingingCallSection("");
    } else {
        // Either it's a SINGER, VOCAL (also a type of SINGER), or XTRA
        on_loopButton_toggled(false); // default is to loop, if type is patter
        ui->pushButtonSetIntroTime->setText("In");
        ui->pushButtonSetOutroTime->setText("Out");
    }

}

void MainWindow::on_actionSquareDesk_Help_triggered()
{
    QString linkToQuickReference = "https://github.com/mpogue2/SquareDesk/wiki/SquareDesk-Quick-Reference-Manual";
    QDesktopServices::openUrl(QUrl(linkToQuickReference));
}

void MainWindow::on_actionSD_Help_triggered()
{
    QString musicDirPath = prefsManager.GetmusicPath();
    QString referenceDir = musicDirPath + "/reference";

    // ---------------
    // Find something that looks like the SD doc (we probably copied it there).
    // Each SD update installs a new numbered copy alongside the old ones, e.g.
    // 196.SD_V39.71.pdf and 197.SD_V39.84.pdf, so take the HIGHEST-numbered
    // one -- QDirIterator does not promise any particular order. (#1713)
    bool hasSDpdf = false;
    QString pathToSDdoc;
    int bestSDnum = -1;

    QDirIterator it(referenceDir);
    while(it.hasNext()) {
        it.next();
        QString s1 = it.fileName();
        // if 123.SD.pdf or SD.pdf, then do NOT copy one in as 195.SD.pdf
        static QRegularExpression re10("^([0-9]+)\\.SD_V[0-9]+\\.[0-9]+.pdf$"); // new hotness
        // static QRegularExpression re11("^[0-9]+\\.SD.pdf$"); // old
        // static QRegularExpression re12("^SD.pdf$");  // oldest
        QRegularExpressionMatch m10 = re10.match(s1);
        if (m10.hasMatch()) {
            int thisSDnum = m10.captured(1).toInt();
            if (thisSDnum > bestSDnum) {
                bestSDnum = thisSDnum;
                hasSDpdf = true;
                pathToSDdoc = QString("file://") + referenceDir + "/" + s1;
            }
        }
    }

    if (hasSDpdf) {
        // qDebug() << "FOUND SD DOC:" << pathToSDdoc;
        QDesktopServices::openUrl(QUrl(pathToSDdoc, QUrl::TolerantMode));
    }
}

void MainWindow::on_actionReport_a_Bug_triggered()
{
    QString pathToGithubSquaredeskIssues = "https://github.com/mpogue2/SquareDesk/issues";
    QDesktopServices::openUrl(QUrl(pathToGithubSquaredeskIssues, QUrl::TolerantMode));
}


// SNAP actions (mutually exclusive) ---------------------
void MainWindow::on_actionDisabled_triggered()
{
    prefsManager.Setsnap("disabled");
}

void MainWindow::on_actionNearest_Beat_triggered()
{
    prefsManager.Setsnap("beat");
    if (songLoaded) {
        // if a song is loaded, and we're just switching to BEAT detect ON,
        //   initiate a VAMP beat detection in the background (it'll be done after 2 sec)
        double maybeError = cBass->snapToClosest(0.1, GRANULARITY_BEAT);  // intentionally 0.1, so that -0.1 is error flag
        if (maybeError < 0.0) {
           // error! vamp didn't work
//           qDebug() << "on_actionNearest_Beat_triggered: snap didn't work, disabling snapping.";
           ui->actionDisabled->setChecked(true);
        }
    }
}

void MainWindow::on_actionNearest_Measure_triggered()
{
    prefsManager.Setsnap("measure");
    if (songLoaded) {
        // if a song is loaded, and we're just switching to BEAT detect ON,
        //   initiate a VAMP beat detection in the background (it'll be done after 2 sec)
        double maybeError = cBass->snapToClosest(0.1, GRANULARITY_MEASURE);  // intentionally 0.1, so that -0.1 is error flag
        if (maybeError < 0.0) {
           // error! vamp didn't work
//           qDebug() << "on_actionNearest_Beat_triggered: snap didn't work, disabling snapping.";
           ui->actionDisabled->setChecked(true);
        }
    }
}

void MainWindow::on_actionOpen_Audio_File_triggered()
{
    // This is Music > Open Audio File
    on_actionOpen_MP3_file_triggered();
}

// DARK MODE CONTROLS ----------------------
void MainWindow::on_stopButton_clicked()
{
    ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY

    cBass->Stop();                 // Stop playback, rewind to the beginning
    cBass->StopAllSoundEffects();  // and, it also stops ALL sound effects

#ifdef USE_JUCE
    if (loudMaxPlugin != nullptr) {
        // qDebug() << "Clearing LoudMax's buffers...";
        loudMaxPlugin->reset();  // clear out the LoudMax audio buffers
    }
#endif

    setNowPlayingLabelWithColor(currentSongTitle);
    
    // Update Now Playing info for remote control  
    updateNowPlayingMetadata();

    ui->seekBarCuesheet->setValue(0);
        ui->seekBar->setValue(0);

    int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
    bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");

     // if it's the SD tab, do NOT change focus to songTable, leave it in the Current Sequence pane
    if (!tabIsSD) {
        ui->songTable->setFocus();
    } else {
        qDebug() << "stopButtonClicked: Tab was SD, so NOT changing focus to songTable";
    }
}


void MainWindow::on_playButton_clicked()
{
    PerfTimer t("MainWindow::on_playButtonClicked", __LINE__);
    t.start(__LINE__);

    if (!songLoaded) {
        return;  // if there is no song loaded, no point in toggling anything.
    }

    int cindex = ui->tabWidget->currentIndex();  // get index of tab, so we can see which it is
    bool tabIsSD = (ui->tabWidget->tabText(cindex) == "SD");

    uint32_t Stream_State = cBass->currentStreamState();
    if (Stream_State != BASS_ACTIVE_PLAYING) {
        cBass->Play();  // currently stopped or paused or stalled, so try to start playing

        on_UIUpdateTimerTick();  // do an update, so we pick up clock coloring quicker

        // randomize the Flash Call, if PLAY (but not PAUSE) is pressed
        randomizeFlashCall();

        if (firstTimeSongIsPlayed)
        {
            PerfTimer t("MainWindow::on_playButtonClicked firstTimeSongIsPlayed", __LINE__);
            t.start(__LINE__);

            firstTimeSongIsPlayed = false;
            saveCurrentSongSettings();
            if (!ui->actionDon_t_Save_Plays->isChecked()) {
                // Only update Age, Recent and Date Last Played when this play counts for the club
                //   currently shown (issue #1831).
                const QDateTime now = QDateTime::currentDateTime();
                if (songSettings.playCountsForCurrentClub(now.toUTC())) {
                    ui->songTable->setSortingEnabled(false);

                    int row;
                    row = getSelectionRowForFilename(currentMP3filenameWithPath);

                    if (row != -1)
                    {
                            ui->songTable->item(row, kAgeCol)->setText("0");
                            ui->songTable->item(row, kAgeCol)->setTextAlignment(Qt::AlignCenter);

                            ui->songTable->item(row, kRecentCol)->setText(ageToRecent("0"));
                            ui->songTable->item(row, kRecentCol)->setTextAlignment(Qt::AlignCenter);

                            setDateLastPlayedCell(row, now,
                                                  ui->songTable->item(row, kAgeCol)->foreground());  // issue #1783
                    }

                    ui->songTable->setSortingEnabled(true);
                }
            }

            // qDebug() << "on_playButton_clicked(): " << switchToLyricsOnPlay << songTypeNamesForSinging << currentSongTypeName;

            // The setting is "Switch to Cuesheet tab on first play (when a cuesheet is available)",
            //   so switch when a cuesheet is actually available, embedded lyrics included.  This
            //   used to test the song's CATEGORY instead (singing call or vocal), so a song in any
            //   other folder never switched no matter what was in the dropdown -- the parenthetical
            //   in the setting's own label had never been true (issue #1740).
            //
            // ...but NOT for a cuesheet that came from the "peek".  Load a patter and the Cuesheet
            //   tab holds the cuesheet of the singing call that comes NEXT in the playlist, which
            //   is not what the caller asked to play, so first play stays put.  Reading ahead to
            //   the next singer is a deliberate act: that is what CMD-N is for.
            //
            // ...and NEVER for patter, even one with entries of its own: patter has no cuesheets, and
            //   its USLT "lyrics" frame can hold something else entirely, like the Suno AI prompt that
            //   generated the track (issue #1808).  Those entries stay in the dropdown, after the peek.
            if (switchToLyricsOnPlay && hasLyrics && !cuesheetIsPeekedFromNextSong && !currentSongIsPatter)
            {
                ui->tabWidget->setCurrentIndex(lyricsTabNumber);
            }
        }

        // If we just started playing, clear focus from all widgets
        if (QApplication::focusWidget() != nullptr) {
            oldFocusWidget = QApplication::focusWidget();

            if (!tabIsSD) {
//                qDebug() << "playButtonClicked: Tab was NOT SD, so clearing focus from existing widget";
                QApplication::focusWidget()->clearFocus();  // we don't want to continue editing the search fields after a STOP
                                                            //  or it will eat our keyboard shortcuts (like P, J, K, period, etc.)
            } else {
//                qDebug() << "playButtonClicked: Tab was SD, so NOT clearing focus from existing widget";
            }
        }
        ui->playButton->setIcon(*pauseIcon);  // change PLAY to PAUSE
        ui->actionPlay->setText("Pause");
        
        // Update Now Playing info for remote control  
        updateNowPlayingMetadata();


        // if it's the SD tab, do NOT change focus to songTable, leave it in the Current Sequence pane
        if (!tabIsSD) {
//            qDebug() << "playButtonClicked: Tab was NOT SD, so changing focus to songTable";
            ui->songTable->setFocus();
        } else {
//            qDebug() << "playButtonClicked: Tab was SD, so NOT changing focus to songTable";
        }

    }
    else {
        // TODO: we might want to restore focus here....
        // currently playing, so pause playback
        cBass->Pause();
        ui->playButton->setIcon(*playIcon);  // change PAUSE to PLAY
        ui->actionPlay->setText("Play");
        // qDebug() << "on_play" << currentSongTitle;
        setNowPlayingLabelWithColor(currentSongTitle);

        // Update Now Playing info for remote control  
        updateNowPlayingMetadata();

        // restore focus
        if (oldFocusWidget != nullptr  && !tabIsSD) { // only set focus back on pause when tab is NOT SD
            oldFocusWidget->setFocus();
        }

    }

}


void MainWindow::on_startLoopButton_clicked()
{
    on_pushButtonSetIntroTime_clicked();
}


void MainWindow::on_endLoopButton_clicked()
{
    on_pushButtonSetOutroTime_clicked();
}


void MainWindow::on_testLoopButton_clicked()
{
    on_pushButtonTestLoop_clicked();
}


void MainWindow::on_trebleKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider

    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(2, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}

void MainWindow::on_midKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider
    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(1, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}

void MainWindow::on_bassKnob_valueChanged(int value)
{
    // FOR NOW: the range of the knob is alway 0 - 100
    //  we translate to -15 to 15 for the regular slider
    int translatedValue = round(-15 + 30 * (value/100.0)); // rounded to nearest int

    cBass->SetEq(0, static_cast<double>(translatedValue));
    saveCurrentSongSettings();
}

void MainWindow::on_search_textChanged(const QString &s)
{
    // ?call search (Issue #1598): "?recycle" shows only songs that have a cuesheet containing
    //   "recycle". Checked BEFORE the ':' split below, so that "?l:ssd" works too. Only when
    //   it's turned on in Preferences; otherwise a leading '?' is just ordinary search text.
    cuesheetSearchMode = prefsManager.GetenableCuesheetSearch() && s.startsWith(u'?');
    if (cuesheetSearchMode) {
        cuesheetSearchPhrase = s.mid(1).toLower().simplified(); // normalized the same way as the cuesheet text
        filterMusic();
        return;
    }

    QStringList pieces = s.split(u':'); // use ":" to delimit type:label:title search fields
    int count = pieces.length();

    // qDebug() << pieces.length() << count << pieces;

    // EXAMPLES:
    //    foo = search for types OR labels OR titles containing 'foo'
    //    s::foo = search for singing calls containing 'foo' (NOTE the double colon, because "label" is blank
    //    s:riv = search for singing calls from Riverboat
    //    :riv:world = search for anything (patter or singing etc.) from Riverboat containing 'world'
    //    p:riv:bar  = search for patter from riverboat containing 'bar'

    switch (count) {
        case 0:
            // e.g. ""
            typeSearch = "";
            labelSearch = "";
            titleSearch = "";
            searchAllFields = true;  // search is OR, not AND (really doesn't matter here)
            break;
        case 1:
            // e.g. "foo" = search ALL 3 fields for "foo"
            typeSearch = "";
            labelSearch = "";
            titleSearch = pieces[0];
            searchAllFields = true;  // search is OR, not AND
            break;
        case 2:
            // e.g. "p:riv" = search for "patter" records from "Riverboat"
            typeSearch = pieces[0];
            labelSearch = pieces[1];
            titleSearch = "";
            searchAllFields = false;  // search is OR, not AND
            break;
        default: // 3 or more (only look at first 3 pieces, if 4 or more)
            // e.g. "p:riv:hello" = search for "patter" records from "Riverboat" where the title contains "hello"
            typeSearch = pieces[0];
            labelSearch = pieces[1];
            titleSearch = pieces[2];
            searchAllFields = false;  // search is OR, not AND
            break;
    }

    filterMusic();
}


void MainWindow::on_treeWidget_itemSelectionChanged()
{
    QList<QTreeWidgetItem *> items = ui->treeWidget->selectedItems();
    if (items.length() > 0) {
        QTreeWidgetItem *thisItem = items[0];
        QTreeWidgetItem *maybeParentsItem = thisItem->parent();

        if (thisItem != nullptr) {
            QString theText = thisItem->text(0);
            if (!doNotCallLoadMusicList) {
                ui->search->setText(""); // clear the search to show all Local Tracks
                if (theText == kCharStarStringTracks) {
                    loadMusicList(pathStack, kCharStarStringTracks, true, false);  // show MUSIC
                    return;
                } else if (theText == kCharStarStringPlaylists) {
                    loadMusicList(pathStackPlaylists, kCharStarStringPlaylists, true, false);  // show PLAYLISTS
                    return;
                } else if (theText == kCharStarStringAppleMusic) {
                    // Every Apple Music track, de-duped: loadMusicList() takes the whole stack
                    //   for a top-level item, and collapses a song that is on several playlists
                    //   down to one row (issue #1750).
                    loadMusicList(pathStackNewApplePlaylists, kCharStarStringAppleMusic, true, false);  // show APPLE MUSIC
                    return;
                }
            }
        }

        // let's get the full path of the thing the user clicked on, e.g. "Playlists/Jokers/2024/Jokers_2024.01.12"
        // thisItem is a pointer to a QTreeWidgetItem, which is what we clicked on

        QString treePath = thisItem->text(0);
        QTreeWidgetItem *parent = thisItem->parent();
        while (parent != nullptr) {
            treePath = parent->text(0) + "/" + treePath;
            parent = parent->parent();
        }

        // qDebug() << "childCount: " << thisItem->childCount();

        if (thisItem->childCount() > 0) {
            treePath += "/"; // SLASH AT THE END MEANS THIS IS NOT A LEAF, SO USE treePath/* to search
        }

        // qDebug() << "FINAL TREEPATH:" << treePath;

        QString shortTreePath = treePath;
        const QRegularExpression firstItem("^.*?/");
        shortTreePath.replace(firstItem, "");
        // qDebug() << "on_treeWidget_itemSelectionChanged -- TREEPATH/SHORT TREE PATH:" << treePath << shortTreePath;

        // clicked on some item (not a top level category) -------
        if (maybeParentsItem == nullptr) {
//            qDebug() << "PARENT ITEM:" << thisItem->text(0);
            ui->search->setText(""); // clear the search to show all Tracks
            if (!doNotCallLoadMusicList) {
                currentTreePath = "Tracks/";
                loadMusicList(pathStack, kCharStarStringTracks, true, false);  // show MUSIC TRACKS
            }
        } else {
            ui->search->setText(""); // clear the search to show all Tracks
            if (!doNotCallLoadMusicList) {
                currentTreePath = treePath; // e.g. "Tracks/patter", "Playlists/CPSD/" "Apple Music/CuriousBlend"
                if (treePath.startsWith(kCharStarStringTracks)) {
                    loadMusicList(pathStack, shortTreePath, true, false);  // show MUSIC TRACKS
                } else if (treePath.startsWith(kCharStarStringPlaylists)) {
                    loadMusicList(pathStackPlaylists, shortTreePath, true, false);  // show MUSIC TRACKS
                } else if (treePath.startsWith(kCharStarStringAppleMusic)) {
                    // shortTreePath is the hierarchical Apple Music playlist name, e.g.
                    //   "Flor/Christmas" for a leaf, or "Flor/" for a folder -- which is exactly
                    //   how getAppleMusicInfo() keyed the entries in this stack (issue #1751).
                    loadMusicList(pathStackNewApplePlaylists, shortTreePath, true, false);  // show MUSIC TRACKS
                } else {
                }
            }
        }
    } else {
//        qDebug() << "empty TreeWidget selection";
    }
}

void MainWindow::on_songTable_itemDoubleClicked(QTableWidgetItem *item)
{
    PerfTimer t("on_songTable_itemDoubleClicked", __LINE__);
    t.start(__LINE__);

    on_stopButton_clicked();  // if we're loading a new MP3 file, stop current playback
    saveCurrentSongSettings();

    t.elapsed(__LINE__);

    int row = item->row();
    QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();

    currentSongPlaylistTable = nullptr; // CMDK for songTable not implemented right now
    currentSongPlaylistRow = -1;

    QString songTitle = getTitleColTitle(ui->songTable, row);
    // FIX:  This should grab the title from the MP3 metadata in the file itself instead.

    QString songType = ui->songTable->item(row,kTypeCol)->text().toLower();
    QString songLabel = ui->songTable->item(row,kLabelCol)->text().toLower();

    // these must be up here to get the correct values...
    QString pitch = ui->songTable->item(row,kPitchCol)->text();
    QString tempo = ui->songTable->item(row,kTempoCol)->text();
    QString number = ui->songTable->item(row, kNumberCol)->text();

    targetPitch = pitch;  // save this string, and set pitch slider AFTER base BPM has been figured out
    targetTempo = tempo;  // save this string, and set tempo slider AFTER base BPM has been figured out
    targetNumber = number; // save this, because tempo changes when this is set are playlist modifications, too
    playlistPitchTempoForPath = "";  // the songTable's pitch/tempo are the DB's, which loadSettingsForSong() applies

    //    qDebug() << "on_songTable_itemDoubleClicked: " << songTitle << songType << songLabel << pitch << tempo;

    t.elapsed(__LINE__);

    loadMP3File(pathToMP3, songTitle, songType, songLabel);

    t.elapsed(__LINE__);

    // set the LOADED flag -----
    for (int slot = 0; slot < 3; slot++) {
        MyTableWidget *tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
        MyTableWidget *table = tables[slot];
        for (int i = 0; i < table->rowCount(); i++) {
            if (table->item(i, COLUMN_LOADED)->text() == "1") {
                // clear the arrows out of the other tables
                QString currentTitleTextWithoutArrow = table->item(i, 1)->text().replace(editingArrowStart, "");
                table->item(i, 1)->setText(currentTitleTextWithoutArrow);

                QFont currentFont = table->item(i, COLUMN_NUMBER)->font(); // font goes to neutral (not bold or italic, and normal size) for NOT-loaded items
                currentFont.setBold(false);
                currentFont.setItalic(false);
//                    currentFont.setPointSize(currentFont.pointSize() - 1);
                table->item(i, COLUMN_NUMBER)->setFont(currentFont);
                // For COLUMN_TITLE, we need to modify the QLabel widget's HTML (issue #1547)
                QLabel *titleLabel = dynamic_cast<QLabel*>(table->cellWidget(i, COLUMN_TITLE));
                if (titleLabel) {
                    QString html = titleLabel->text();
                    // Remove <b><i> tags if present
                    html.replace(QRegularExpression("</?b>"), "");
                    html.replace(QRegularExpression("</?i>"), "");
                    titleLabel->setText(html);
                }
                if (table->item(i, COLUMN_LEVELS)) table->item(i, COLUMN_LEVELS)->setFont(currentFont);
                table->item(i, COLUMN_PITCH)->setFont(currentFont);
                table->item(i, COLUMN_TEMPO)->setFont(currentFont);
            }
            table->item(i, COLUMN_LOADED)->setText(""); // clear out the old table
        }
    }

    sourceForLoadedSong = ui->songTable; // THIS is where we got the currently loaded song (this is the NEW table)

    // these must be down here, to set the correct values...
    int pitchInt = pitch.toInt();
    ui->pitchSlider->setValue(pitchInt);

    // on_pitchSlider_valueChanged(pitchInt); // manually call this, in case the setValue() line doesn't call valueChanged() when the value set is
        //   exactly the same as the previous value.  This will ensure that cBass->setPitch() gets called (right now) on the new stream.

    if (ui->actionAutostart_playback->isChecked()) {
        on_playButton_clicked();
    }

//    sourceForLoadedSong = ui->songTable; // THIS is where we got the currently loaded song

    t.elapsed(__LINE__);
}

void MainWindow::on_startLoopTime_timeChanged(const QTime &time)
{
    QTime otherTime = (const QTime)(ui->dateTimeEditIntroTime->time());
    qint64 dTime_ms = abs(otherTime.msecsTo(time));

    // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
    //                      songTypeNamesForCalled.contains(currentSongType);

    bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

    if (dTime_ms != 0) {
        on_dateTimeEditIntroTime_timeChanged(time); // just call over there to set the times on both
    }

    if (isSingingCall && !loadingSong) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}

void MainWindow::on_endLoopTime_timeChanged(const QTime &time)
{
    QTime otherTime = (const QTime)(ui->dateTimeEditOutroTime->time());
    qint64 dTime_ms = abs(otherTime.msecsTo(time));

    // bool isSingingCall = songTypeNamesForSinging.contains(currentSongType) ||
    //                      songTypeNamesForCalled.contains(currentSongType);

    bool isSingingCall = currentSongIsSinger || currentSongIsVocal;

    if (dTime_ms != 0) {
        on_dateTimeEditOutroTime_timeChanged(time); // just call over there to set the times on both
    }

    if (isSingingCall && !loadingSong) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}


void MainWindow::on_toggleShowPaletteTables_toggled(bool checked)
{
    Q_UNUSED(checked)
}

void MainWindow::on_songTable_itemSelectionChanged()
{
    ui->playlist1Table->blockSignals(true);
    ui->playlist2Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist2Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist2Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);
}

// ===============================================
void MainWindow::customPlaylistMenuRequested(QPoint pos) {
    Q_UNUSED(pos)

    QMenu *plMenu = new QMenu(this);

    plMenu->setProperty("theme", currentThemeString);

    int whichSlot = 0;
    MyTableWidget *theTableWidget = ui->playlist1Table;

    if (sender()->objectName() == "playlist2Label") {
        whichSlot = 1;
        theTableWidget = ui->playlist2Table;
    } else if (sender()->objectName() == "playlist3Label") {
        whichSlot = 2;
        theTableWidget = ui->playlist3Table;
    }

    plMenu->addAction(QString("Load Playlist..."), // to THIS slot
                      [whichSlot, this]() {
                          Q_UNUSED(this)
                          loadPlaylistFromFileToSlot(whichSlot);
                      }
                      );

    // Add "Load Recent Playlist" submenu
    QString recentPlaylistsString = prefsManager.GetlastNPlaylistsLoaded();
    if (!recentPlaylistsString.isEmpty()) {
        QStringList recentPlaylists = recentPlaylistsString.split(";", Qt::SkipEmptyParts);

        // Prune entries whose files no longer exist (issue #1584)
        QStringList existingPlaylists;
        for (const QString &relativePath : recentPlaylists) {
            if (!relativePath.isEmpty()) {
                QString fullPath = musicRootPath + "/playlists/" + relativePath + ".csv";
                if (QFile::exists(fullPath))
                    existingPlaylists.append(relativePath);
            }
        }
        if (existingPlaylists.size() < recentPlaylists.size())
            prefsManager.SetlastNPlaylistsLoaded(existingPlaylists.join(";"));

        if (!existingPlaylists.isEmpty()) {
            QMenu *recentMenu = new QMenu("Load Recent Playlist", this);
            recentMenu->setProperty("theme", currentThemeString);

            for (const QString &relativePath : existingPlaylists) {
                recentMenu->addAction(relativePath, [this, whichSlot, relativePath]() {
                    QString fullPath = musicRootPath + "/playlists/" + relativePath + ".csv";
                    int songCount;
                    if (loadPlaylistFromFileToPaletteSlot(fullPath, whichSlot, songCount)) {
                        updateRecentPlaylistsList(fullPath);
                    }
                });
            }

            plMenu->addMenu(recentMenu);

            // Add "Clear Recent Playlists" menu item (only when there are recent playlists)
            plMenu->addAction(QString("Clear Recent Playlists"), [this]() {
                prefsManager.SetlastNPlaylistsLoaded("");
            });
        }
    }

    if (relPathInSlot[whichSlot] != "" &&
            !relPathInSlot[whichSlot].startsWith("/tracks/") &&
            !relPathInSlot[whichSlot].startsWith("/Apple Music/")
            ) {
        // context menu only available if something is actually in this slot

        // PLAYLIST IS IN SLOT ---------
        QString playlistFilePath = musicRootPath + "/playlists/" + relPathInSlot[whichSlot] + ".csv";
        QString playlistShortName = playlistFilePath.split('/').last().replace(".csv","");

//        qDebug() << "customPlaylistMenuRequested:" << playlistFilePath << playlistShortName << relPathInSlot[whichSlot];

        plMenu->addAction(QString("Save Playlist As..."), // from THIS slot
                          [whichSlot, this]() {
                              Q_UNUSED(this)
                              // qDebug() << "Save Playlist As..." << whichSlot;
                              saveSlotAsPlaylist(whichSlot);
                          }
                          );

        plMenu->addAction(QString("Print Playlist..."), // to THIS slot
                          [whichSlot, this]() {
                              Q_UNUSED(this)
                              // qDebug() << "Print Playlist..." << whichSlot;
                              printPlaylistFromSlot(whichSlot);
                          }
                          );

        plMenu->addSeparator();

        plMenu->addAction(QString("Edit '%1' in text editor").arg(relPathInSlot[whichSlot]),
                          [playlistFilePath]() {
#if defined(Q_OS_MAC)
                              QStringList args;
                              args << "-e";
                              args << "tell application \"TextEdit\"";
                              args << "-e";
                              args << "activate";
                              args << "-e";
                              args << "open POSIX file \"" + playlistFilePath + "\"";
                              args << "-e";
                              args << "end tell";

                              //    QProcess::startDetached("osascript", args);

                              // same as startDetached, but suppresses output from osascript to console
                              //   as per: https://www.qt.io/blog/2017/08/25/a-new-qprocessstartdetached
                              QProcess process;
                              process.setProgram("osascript");
                              process.setArguments(args);
                              process.setStandardOutputFile(QProcess::nullDevice());
                              process.setStandardErrorFile(QProcess::nullDevice());
                              qint64 pid;
                              process.startDetached(&pid);
#endif
                          });

        // NOTE: RELOAD DOESN'T GET BACK TO THE ORIGINAL STATE, IF A SONG WAS LOADED FROM THAT PLAYLIST.
        //  SO, I AM DISABLING THIS FOR NOW.  IT WAS ONLY USED FOR ONE USE CASE:
        //  MANUAL EDITING THE FILE VIA "EDIT IN TEXT EDITOR", and THEN HIT RELOAD.
        //  SINCE MANUAL EDITING IS INFREQUENT, JUST RESTART THE APP TO GET BACK TO A KNOWN STATE.
//         plMenu->addAction(QString("Reload '%1'").arg(relPathInSlot[whichSlot]),
//                           [this, playlistFilePath, whichSlot]() {
// //                              qDebug() << "RELOAD PLAYLIST: " << playlistFilePath;
//                               int songCount;
//                               this->loadPlaylistFromFileToPaletteSlot(playlistFilePath, whichSlot, songCount);
//                           });

        plMenu->addSeparator();

        plMenu->addAction(QString("Remove from Palette"),
                          [this, whichSlot]() {
                              saveSlotNow(whichSlot);  // if modified, save it now
                              clearSlot(whichSlot);    // clear table and label, mark not modified, and no relPath
                              switch (whichSlot) {
                                  case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                  case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                  case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                  default: break;
                              }
                          }
                          );


    } else {
        // NOTHING OR TRACKS FILTER OR APPLE MUSIC IS IN SLOT ---------

        // if (!relPathInSlot[whichSlot].startsWith("/tracks/")) {
        if (relPathInSlot[whichSlot] == "") {
            // it's an UNTITLED PLAYLIST ---------
            int playlistRowCount = theTableWidget->rowCount();

            if (playlistRowCount > 0 ) {
                plMenu->addAction(QString("Save 'Untitled playlist' As..."),
                                  [whichSlot, this]() {
                                      Q_UNUSED(this)
//                                      qDebug() << "SAVE AS..." << whichSlot;
                                      saveSlotAsPlaylist(whichSlot);
                                  }
                                  );
            }
            if (theTableWidget->rowCount() > 0) {
                plMenu->addSeparator();

                plMenu->addAction(QString("Remove All Songs from 'Untitled playlist'"),
                                  [this, whichSlot]() {
                                      // removes without asking to save it
                                      clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot
                                  }
                                  );
            }
        } else if (relPathInSlot[whichSlot].startsWith("/Apple Music/")) {
            // IT'S AN APPLE MUSIC FILTER
            int playlistRowCount = theTableWidget->rowCount();

            // NOT NEEDED: just multiple select the Apple Music songs, and drag to an Untitled Playlist, then Right-click Save As...
            // if (playlistRowCount > 0 ) {
            //     plMenu->addAction(QString("Save Apple Music List As SquareDesk Playlist..."),
            //                       [whichSlot, this]() {
            //                           Q_UNUSED(this)
            //                           qDebug() << "TBD: SAVE APPLE MUSIC AS SQUAREDESK PLAYLIST..." << whichSlot;
            //                           // saveSlotAsPlaylist(whichSlot);
            //                       }
            //                       );
            // }
            // plMenu->addSeparator();

            if (playlistRowCount > 0 ) {
                plMenu->addAction(QString("Update Apple Music List from Apple Music"),
                                  [whichSlot, this]() {
                                      Q_UNUSED(this)
                                      // qDebug() << "Update Apple Music List from Apple Music" << whichSlot;
                                      if (prefsManager.GetenableAppleMusic()) {
#ifdef OLDAPPLEMUSICPLAYLISTS
                                          getAppleMusicPlaylists(); // update from Apple Music
#endif
#ifdef NEWAPPLEMUSICINTEGRATION
                                          getAppleMusicInfo(); // update from Apple Music
#endif
                                      }
                                      // saveSlotAsPlaylist(whichSlot);
                                      // now filter into the table
                                      int songCount;
                                      loadPlaylistFromFileToPaletteSlot(relPathInSlot[whichSlot], whichSlot, songCount);
                                  }
                                  );
            }
            plMenu->addSeparator();

            plMenu->addAction(QString("Remove from Palette"),
                              [this, whichSlot]() {
                                  saveSlotNow(whichSlot);  // save contents of that slot, if it was modified
                                  clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot

                                  // and do NOT reload this slot when app starts
                                  switch (whichSlot) {
                                      case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                      case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                      case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                      default: break;
                                  }
                              }
                              );

        } else {
            // it's a TRACK filter ------------
            plMenu->addSeparator();

            plMenu->addAction(QString("Remove from Palette"),
                              [this, whichSlot]() {
                                  saveSlotNow(whichSlot);  // save contents of that slot, if it was modified
                                  clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot

                                  // and do NOT reload this slot when app starts
                                  switch (whichSlot) {
                                      case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                      case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                      case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                      default: break;
                                  }
                              }
                              );
        }
    }

    plMenu->addSeparator();

    // Add "New From Template" submenu (issue #1629)
    QMenu *newFromTemplateMenu = new QMenu("New Playlist From Template", this);
    newFromTemplateMenu->setProperty("theme", currentThemeString);

    QString templatesDirPath = musicRootPath + "/playlists/templates";
    QDir templatesDir(templatesDirPath);
    QStringList templateFiles = templatesDir.entryList(QStringList("*.csv"), QDir::Files | QDir::NoSymLinks, QDir::Name);

    if (templateFiles.isEmpty()) {
        QAction *noTemplatesAction = newFromTemplateMenu->addAction("(no templates found)");
        noTemplatesAction->setEnabled(false);
    } else {
        for (const QString &templateFile : templateFiles) {
            QString templateName = templateFile;
            templateName.replace(CSV_FILE_EXTENSION, "");
            QString templateFullPath = templatesDirPath + "/" + templateFile;
            newFromTemplateMenu->addAction(templateName, [this, whichSlot, templateFullPath]() {
                loadTemplateToSlot(templateFullPath, whichSlot);
            });
        }
    }

    plMenu->addMenu(newFromTemplateMenu);

    // Add "Save As Template..." action (issue #1629)
    QAction *saveAsTemplateAction = plMenu->addAction(QString("Save Playlist As Template..."), [whichSlot, this]() {
        saveSlotAsTemplate(whichSlot);
    });
    saveAsTemplateAction->setEnabled(theTableWidget->rowCount() > 0);

    plMenu->popup(QCursor::pos());
    plMenu->exec();

    // delete(plMenu);
}

void MainWindow::on_playlist1Table_itemSelectionChanged()
{
//    qDebug() << "playlist1Table_itemSelectionChanged";

    ui->playlist2Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist2Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist2Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist1Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist1 selection changed to: " << row << ui->playlist1Table->item(row, 1)->text();
    }
}

void MainWindow::on_playlist2Table_itemSelectionChanged()
{
//    qDebug() << "playlist2Table_itemSelectionChanged";
    ui->playlist1Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist2Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist2 selection changed to: " << row << ui->playlist2Table->item(row, 1)->text();
    }
}

void MainWindow::on_playlist3Table_itemSelectionChanged()
{
//    qDebug() << "playlist3Table_itemSelectionChanged";
    ui->playlist1Table->blockSignals(true);
    ui->playlist2Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist2Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist2Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist3Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist3 selection changed to: " << row << ui->playlist3Table->item(row, 1)->text();
    }
}

// ===============================================
void MainWindow::customTreeWidgetMenuRequested(QPoint pos) {
    Q_UNUSED(pos)

    QTreeWidgetItem *treeItem = ui->treeWidget->itemAt(pos);

    if (treeItem == nullptr) {
        return; // if you didn't click on an item, fuggedabout it
    }

    QMenu *twMenu = new QMenu(this);
    twMenu->setProperty("theme", currentThemeString);

    // Build full path to the clicked item and determine the top-level category
    QString fullPathToLeaf = treeItem->text(0);
    QTreeWidgetItem *currentItem = treeItem;

    while (currentItem->parent() != NULL)
    {
        fullPathToLeaf = currentItem->parent()->text(0) + "/" + fullPathToLeaf;
        currentItem = currentItem->parent();
    }

    // The top-level category is the root of the path
    QString topLevelCategory = fullPathToLeaf.split("/")[0];

    // Check if this is a top-level item (don't show reveal for these)
    bool isTopLevel = (treeItem->parent() == NULL);

    // Check if this is a leaf node (no children)
    bool isLeafNode = (treeItem->childCount() == 0);

    // The three "Show in palette slot #N" actions, and the greying out that the 0/1/2 palette
    //   slots preference does to them.  All three sections want exactly this, so it lives here
    //   once rather than being pasted a third time for Apple Music (issue #1751).
    // updateRecents is false for the read-only sections: a Track filter and an Apple Music
    //   playlist are not files, and don't belong on the Recent Playlists menu.
    auto addPaletteSlotActions = [this, twMenu](const QString &PlaylistFileName, bool updateRecents) {
        QAction *slotAction[3];
        for (int slot = 0; slot < 3; ++slot) {
            slotAction[slot] = twMenu->addAction(QString("Show in palette slot #%1").arg(slot + 1),
                                                 [this, PlaylistFileName, slot, updateRecents](){
                                                     int songCount;
                                                     loadPlaylistFromFileToPaletteSlot(PlaylistFileName, slot, songCount);
                                                     if (updateRecents) {
                                                         updateRecentPlaylistsList(PlaylistFileName);
                                                     }
                                                 }
                                                 );
        }

        // Hold on to the QActions rather than indexing twMenu->actions(), which only worked
        //   because these happened to be the first three items in the menu.
        if (ui->action0paletteSlots->isChecked()) {
            slotAction[0]->setEnabled(false);
            slotAction[1]->setEnabled(false);
            slotAction[2]->setEnabled(false);
        } else if (ui->action1paletteSlots->isChecked()) {
            slotAction[1]->setEnabled(false);
            slotAction[2]->setEnabled(false);
        } else if (ui->action2paletteSlots->isChecked()) {
            slotAction[2]->setEnabled(false);
        }
    };

    // Handle based on the section
    if (topLevelCategory == kCharStarStringAppleMusic) {
        // Apple Music section (issue #1751).  Read-only, because ITLibrary has no write API and
        //   there is no .csv file behind any of this: a leaf playlist can be shown in a palette
        //   slot, and that is all.  Nothing to reveal in the Finder, nothing to move to the Trash.
        if (!isTopLevel && isLeafNode) {
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString(kCharStarStringAppleMusic).length() + 1); // + 1 for the "/"

            // A fake /Apple Music/ path, which loadPlaylistFromFileToPaletteSlot() dispatches to
            //   loadAppleMusicPlaylistToSlot().  No such file exists, and none is ever written.
            QString PlaylistFileName = musicRootPath + APPLE_MUSIC_PATH_PREFIX + relativePath + CSV_FILE_EXTENSION;
            addPaletteSlotActions(PlaylistFileName, false);
        }
    } else if (topLevelCategory == kCharStarStringPlaylists) {
        // Playlists section
        if (!isTopLevel) {
            // Remove "Playlists/" prefix to get relative path
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString("Playlists/").length());

            if (isLeafNode) {
                // Every leaf here is a local SquareDesk .csv playlist.  Apple Music playlists used
                //   to land in this branch too, and were picked out by the Apple symbol in their
                //   name; they have their own section now (issue #1751).
                QString PlaylistFileName = musicRootPath + "/playlists/" + relativePath + CSV_FILE_EXTENSION;

                // Add palette slot menu items
                addPaletteSlotActions(PlaylistFileName, true);

                // Add separator before reveal action
                twMenu->addSeparator();

                // Add "Reveal Playlist in Finder"
                twMenu->addAction("Reveal Playlist in Finder",
                                  [this, PlaylistFileName](){
                                      QString pathToReveal = PlaylistFileName;
                                      QFileInfo fileInfo(pathToReveal);

                                      // If .csv doesn't exist, reveal the folder instead
                                      if (!fileInfo.exists()) {
                                          pathToReveal = fileInfo.absolutePath();
                                      }

                                      QFileInfo finalFileInfo(pathToReveal);

                                      if (finalFileInfo.exists()) {
                                          showInFinderOrExplorer(pathToReveal);
                                      }
                                  }
                                  );

                twMenu->addSeparator();

                // Add "Move Playlist to Trash"
                twMenu->addAction("Move Playlist to Trash",
                                  [this, PlaylistFileName, relativePath](){
                                      QMessageBox msgBox;
                                      msgBox.setText("Playlist \"" + relativePath + "\" will be moved to the Trash.\nThis operation cannot be undone.");
                                      msgBox.setIcon(QMessageBox::Question);
                                      msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
                                      msgBox.setDefaultButton(QMessageBox::No);
                                      int ret = msgBox.exec();

                                      if (ret != QMessageBox::Yes) {
                                          return;
                                      }

                                      // If this playlist is loaded in a palette slot, save any pending
                                      //  modifications first (so the trashed file is fully recoverable),
                                      //  then clear that slot.
                                      clearDuplicateSlots(relativePath);

                                      if (QFile::moveToTrash(PlaylistFileName)) {
                                          removeFromRecentPlaylistsList(PlaylistFileName);
                                          updateTreeWidget();

                                          // the songTable may be showing the contents of the now-deleted
                                          //  playlist (right-click selected it), so go back to showing all Tracks,
                                          //  like at app-start time
                                          currentTreePath = "Tracks/";
                                          ui->treeWidget->setCurrentItem(treeWidgetTrackItem()); // triggers reload of songTable

                                          ui->statusBar->showMessage(QString("Moved playlist \"%1\" to the Trash").arg(relativePath));
                                      } else {
                                          ui->statusBar->showMessage(QString("ERROR: could not move playlist \"%1\" to the Trash").arg(relativePath));
                                      }
                                  }
                                  );
            } else {
                // NON-LEAF node: this is a folder containing playlists
                QString folderPath = musicRootPath + "/playlists/" + relativePath;

                // Add "Reveal Folder in Finder"
                twMenu->addAction("Reveal Folder in Finder",
                                  [this, folderPath](){
                                      QFileInfo fileInfo(folderPath);

                                      if (fileInfo.exists()) {
                                          showInFinderOrExplorer(folderPath);
                                      }
                                  }
                                  );
            }
        }
    } else if (topLevelCategory == kCharStarStringTracks) {
        // Tracks section
        if (!isTopLevel) {
            // Remove "Tracks/" prefix to get relative path
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString("Tracks/").length());

            QString folderPath = musicRootPath + "/" + relativePath;

            if (isLeafNode) {
                // Track Filter leaf: use the fake path that identifies this filter
                QString TrackFilterFileName = musicRootPath + "/" + fullPathToLeaf + ".csv";

                addPaletteSlotActions(TrackFilterFileName, false);

                twMenu->addSeparator();
            }

            // Add "Reveal Folder in Finder"
            twMenu->addAction("Reveal Folder in Finder",
                              [this, folderPath](){
                                  QFileInfo fileInfo(folderPath);

                                  if (fileInfo.exists()) {
                                      showInFinderOrExplorer(folderPath);
                                  }
                              }
                              );
        }
    }

    twMenu->popup(QCursor::pos());
    twMenu->exec();

    // delete(twMenu);
}


void MainWindow::on_treeWidget_itemDoubleClicked(QTreeWidgetItem *treeItem, int column)
{
    Q_UNUSED(treeItem)
    Q_UNUSED(column)
}

// ======================================================
void MainWindow::on_songTable_customContextMenuRequested(const QPoint &pos)
{
    Q_UNUSED(pos)
    QStringList currentTags;

    // qDebug() << "***** on_songTable_customContextMenuRequested";

    // ------------------------------------------------------------------------------------
    // we already know that we have at LEAST one row selected (because it's a context menu)
    //  let's find the row numbers
    QList<int> selectedRows = songTableSelectedVisibleRows();
    int rowCount = selectedRows.count();
    // qDebug() << "rows selected: " << selectedRows;

    QString plural;
    if (rowCount <= 1) {
        plural = "track";
    } else {
        plural = QString::number(rowCount) + " tracks";
    }

    // ------------------------------------------------------------------------------------
    QMenu menu(this);

    menu.setProperty("theme", currentThemeString);

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    // examples of relPathInSlot:
    // Local Playlist in a slot :: relPathInSlot[0]  =  "CPSD/2024/CPSD_2024.07.11"
    // Track Filter in a slot :: relPathInSlot[1]  =  "/tracks/patter"
    // Untitled Playlist (e.g. Apple Music just loaded into a slot, or nothing in a slot) :: relPathInSlot[2]  =  ""

    // ADD TO BOTTOM OF SLOT {1,2,3} = allows multiple selections
    QString actionString;

    if (!ui->action0paletteSlots->isChecked()) {
        QString rp0 = relPathInSlot[0];
        if (rp0 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #1";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); });
        } else if (rp0.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp0.replace("/tracks/", "") + "' in slot #1 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp0.startsWith("/Apple Music/")) {
            // Track filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp0.replace("/Apple Music/", "") + "' in slot #1 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp0 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); });
        }
    }

    if (!ui->action0paletteSlots->isChecked() && !ui->action1paletteSlots->isChecked()) {
        QString rp1 = relPathInSlot[1];
        if (rp1 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #2";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); });
        } else if (rp1.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp1.replace("/tracks/", "") + "' in slot #2 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp1.startsWith("/Apple Music/")) {
            // Apple Music filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp1.replace("/Apple Music/", "") + "' in slot #2 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp1 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(1); });
        }
    }

    if (!ui->action0paletteSlots->isChecked() && !ui->action1paletteSlots->isChecked() && !ui->action2paletteSlots->isChecked()) {
        QString rp2 = relPathInSlot[2];
        if (rp2 == "") {
            // "Untitled playlist" (also could have been just imported from Apple Music)
            actionString = "Add " + plural + " to BOTTOM of 'Untitled playlist' in slot #3";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); });
        } else if (rp2.startsWith("/tracks/")) {
            // Track filter, e.g. "/tracks/patter"
            actionString = "Track filter '" + rp2.replace("/tracks/", "") + "' in slot #3 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); })->setEnabled(false);  // it's there, but grey it out
        } else if (rp2.startsWith("/Apple Music/")) {
            // Apple Music filter, e.g. "/Apple Music/Second Playlist"
            actionString = "Apple Playlist '" + rp2.replace("/Apple Music/", "") + "' in slot #3 is not editable"; // DO NOT MODIFY relPathInSlot[] with replace!
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(0); })->setEnabled(false);  // it's there, but grey it out
        } else {
            // Local playlist, e.g. "CPSD/2025/CPSD_2024.12.23"
            actionString = "Add " + plural + " to BOTTOM of playlist '" + rp2 + "'";
            menu.addAction(actionString, this, [this] { addPlaylistItemsToBottom(2); });
        }
    }

#if defined(Q_OS_MAC)
    if (rowCount == 1) {
        QString pathToMP3 = ui->songTable->item(selectedRows[0],kPathCol)->data(Qt::UserRole).toString();

        QFileInfo f(pathToMP3);

        if (f.exists()) {
            // REVEAL STUFF ==============
            // can only reveal a single file or cuesheet in Finder
            menu.addSeparator();
            menu.addAction( "Reveal Audio File in Finder",       this, SLOT (revealInFinder()) );

            QString cuesheetPath;
            SongSetting settings1;
            if (songSettings.loadSettings(pathToMP3, settings1)) {
                // qDebug() << "here are the settings: " << settings1;
                cuesheetPath = settings1.getCuesheetName();
                if (cuesheetPath != "")  {
                    menu.addAction( "Reveal Current Cuesheet in Finder",
                                    [this, cuesheetPath]() {
                                        showInFinderOrExplorer(cuesheetPath);
                                    }
                                    );
                    menu.addAction( "Load Cuesheets",
                                    [this, pathToMP3, cuesheetPath]() {
                                        maybeLoadCuesheets(pathToMP3, cuesheetPath);
                                    }
                                    );
                }
            }
            // SECTIONS STUFF ============
            // just do ONE
            menu.addSeparator();
            menu.addAction("Calculate Section Info for this song...",
                           this, [this, pathToMP3]{ EstimateSectionsForThisSong(pathToMP3); });
            menu.addAction("Remove Section info for this song....",
                           this, [this, pathToMP3]{ RemoveSectionsForThisSong(pathToMP3);   });
        } else {
            // REVEAL STUFF for a file that doesn't exist ==============
            // can only reveal a single file or cuesheet in Finder
            menu.addSeparator();
            menu.addAction( "Reveal Enclosing Folder in Finder",       this, SLOT (revealInFinder()) );
        }
    } else {
        // MORE THAN ONE
        // REVEAL (can't do) =========
        //
        // SECTIONS STUFF ============
        // allows multiple selections
        menu.addSeparator();
        menu.addAction("Calculate Section Info for these " + QString::number(rowCount) + " songs...",
                       this, [this, selectedRows]{ EstimateSectionsForTheseSongs(selectedRows); });
        menu.addAction("Remove Section info for these " + QString::number(rowCount) + " songs....",
                       this, [this, selectedRows]{ RemoveSectionsForTheseSongs(selectedRows);   });
    }
#endif

#if defined(Q_OS_LINUX)
            menu.addAction ( "Open containing folder" , this , SLOT (revealInFinder()) );
#endif

    if (rowCount == 1) {

        QString pathToMP3 = ui->songTable->item(selectedRows[0], kPathCol)->data(Qt::UserRole).toString(); // only one row, so one MP3 file

        // just one track selected, so we can do Tags stuff with it (that we can't do with multiple selected tracks)
        // TAGS STUFF ==================
        menu.addSeparator();
        menu.addAction( "Edit Tags...", this, SLOT (editTags()) ); // text editor for tags


        SongSetting settings;
        songSettings.loadSettings(pathToMP3, settings);
        if (settings.isSetTags())
        {
            QString curTagString = settings.getTags();
            // currentTags = settings.getTags().split(" ");
            currentTags = curTagString.split(" ");

            // if the song has some tags, offer to Remove them
            if (currentTags.count() > 1 || currentTags[0] != "") {
                // for some reason, count == 1 is one tag that is an empty string, means there are zero tags
                // but sometimes, like when we manually do Edit Tags, there's no empty string.
                // thus the need for that counterintuitive if clause above.
                menu.addAction( "Remove all Tags from this song", this, [this] {
                    this->removeAllTagsFromSong();
                    refreshAllPlaylists();
                });
            }

        }

        // and the PULLDOWN MENU WITH CHECKBOXES for editing tags
        QMenu *tagsMenu(new QMenu("Tags", this));
        QHash<QString,QPair<QString,QString>> tagColors(songSettings.getTagColors()); // we don't use the colors
        QStringList tags(tagColors.keys()); // we use these keys (the names of the tags)
        tags.sort(Qt::CaseInsensitive);

        for (const auto &tagUntrimmed : tags)
        {
            QString tag(tagUntrimmed.trimmed());

            if (tag.length() <= 0)
                continue;

            bool set = false;
            for (const auto &t : currentTags)
            {
                // if (t.compare(tag, Qt::CaseInsensitive) == 0)
                if (t.compare(tag) == 0)
                {
                    set = true;
                }
            }
            QAction *action(new QAction(tag));
            action->setCheckable(true);
            action->setChecked(set);
            connect(action, &QAction::triggered,
                    [this, set, tag]()
                    {
                        this->changeTagOnCurrentSongSelection(tag, !set);
                        refreshAllPlaylists();
                    });
            tagsMenu->addAction(action);
        }
        menu.addMenu(tagsMenu);
    } else if (rowCount > 1) {
        // more than one row in songTable has been selected -- bulk tag operations (#1782)
        QStringList selectedPaths;
        for (int i = 0; i < rowCount; i++) {
            selectedPaths.append(ui->songTable->item(selectedRows[i], kPathCol)->data(Qt::UserRole).toString());
        }
        addMultiSongTagActions(&menu, selectedPaths);
    }

    // DO IT ==========
    menu.popup(QCursor::pos());
    menu.exec();

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    return;
}

// -----------------------------------------------
void MainWindow::addPlaylistItemsToBottom(int whichSlot) { // slot is 0 - 2

    qDebug() << "playlistItemToBottom:" << whichSlot;

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    MyTableWidget *theTableWidget;
    QString PlaylistFileName = "foobar";
    switch (whichSlot) {
        case 0: theTableWidget = ui->playlist1Table; break;
        case 1: theTableWidget = ui->playlist2Table; break;
        case 2: theTableWidget = ui->playlist3Table; break;
    }

    // ------------------------------------------------------------------------------------
    for (const auto &mi : ui->songTable->selectionModel()->selectedRows()) {
        int row = mi.row();  // this is the actual row number of each selected row
        // qDebug() << "ROW ADD TO BOTTOM:" << row;

        QString theFullPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        // qDebug() << "playlistItemToBottom will add THIS: " << whichSlot << theFullPath;

        if (ui->songTable->isRowHidden(row)) {
            // qDebug() << "SLOT " << whichSlot << ", ROW" << row << "IS HIDDEN: " << theFullPath;
            continue;
        } else {
            // qDebug() << "SLOT " << whichSlot << ", ROW" << row << "WILL BE ADDED: " << theFullPath;
        }

        // make a new row, after all the other ones
        theTableWidget->insertRow(theTableWidget->rowCount()); // always make a new row
        int songCount = theTableWidget->rowCount();

        // # column
        QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
        theTableWidget->setItem(songCount-1, 0, num);

        // TITLE column
        QString theRelativePath = theFullPath;
        QString absPath = theFullPath; // already is fully qualified

        theRelativePath.replace(musicRootPath, "");
        QString theCanonicalRelativePath = makeCanonicalRelativePath(theRelativePath); // display as "LABEL NUM - Title", even if filename is reversed (issue #1665)
        setTitleField(theTableWidget, songCount-1, theCanonicalRelativePath, true, PlaylistFileName, theRelativePath); // whichTable, whichRow, fullPath, bool isPlaylist, PlaylistFilename (for errors)

        // LEVELS column
        QTableWidgetItem *lev = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
        lev->setTextAlignment(Qt::AlignCenter);
        theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev);

        // PITCH column
        QString thePitch = ui->songTable->item(row, kPitchCol)->text();
        QTableWidgetItem *pit = new QTableWidgetItem(thePitch);
        theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

        // TEMPO column
        QString theTempo = ui->songTable->item(row, kTempoCol)->text();
        QTableWidgetItem *tem = new QTableWidgetItem(theTempo);
        theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

        // PATH column
        QTableWidgetItem *fullPath = new QTableWidgetItem(absPath); // full ABSOLUTE path
        theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

        // LOADED column
        QTableWidgetItem *loaded = new QTableWidgetItem("");
        theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);

        theTableWidget->resizeColumnToContents(COLUMN_NUMBER); // FIX: perhaps only if this is the first row?
    //    theTableWidget->resizeColumnToContents(COLUMN_PITCH);
    //    theTableWidget->resizeColumnToContents(COLUMN_TEMPO);
    }

    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget); // issue #1803

    QTimer::singleShot(250, [theTableWidget]{
        // NOTE: We have to do it this way with a single-shot timer, because you can't scroll immediately to a new item, until it's been processed
        //   after insertion by the table.  So, there's a delay.  Yeah, this is kludgey, but it works.

        // theTableWidget->selectRow(songCount-1); // for some reason this has to be here, or it won't scroll all the way to the bottom.
        // theTableWidget->scrollToItem(theTableWidget->item(songCount-1,1), QAbstractItemView::PositionAtCenter); // ensure that the new item is visible

        // same thing, but without forcing us to select the last item in the playlist
        theTableWidget->verticalScrollBar()->setSliderPosition(theTableWidget->verticalScrollBar()->maximum());
        });

    slotModified[whichSlot] = true;
    saveSlotNow(whichSlot);
    // playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // no need for this now, it's immediate

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])
}

// -----------------------------------------------
void MainWindow::addPlaylistItemToBottom(int whichSlot, QString title, QString thePitch, QString theTempo, QString theFullPath, QString isLoaded) { // slot is 0 - 2

    Q_UNUSED(title)
    Q_UNUSED(isLoaded)

    MyTableWidget *theTableWidget;
    QString PlaylistFileName = "foobar";
    switch (whichSlot) {
        default:
        case 0: theTableWidget = ui->playlist1Table; break;
        case 1: theTableWidget = ui->playlist2Table; break;
        case 2: theTableWidget = ui->playlist3Table; break;
    }

    // make a new row, after all the other ones
    theTableWidget->insertRow(theTableWidget->rowCount()); // always make a new row
    int songCount = theTableWidget->rowCount();

    // # column
    QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
    theTableWidget->setItem(songCount-1, 0, num);

    // TITLE column
    QString theRelativePath = theFullPath;
    QString absPath = theFullPath; // already is fully qualified

    theRelativePath.replace(musicRootPath, "");
    QString theCanonicalRelativePath = makeCanonicalRelativePath(theRelativePath); // display as "LABEL NUM - Title", even if filename is reversed (issue #1665)
    setTitleField(theTableWidget, songCount-1, theCanonicalRelativePath, true, PlaylistFileName, theRelativePath); // whichTable, whichRow, fullPath, bool isPlaylist, PlaylistFilename (for errors)

    // LEVELS column
    QTableWidgetItem *lev2 = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
    lev2->setTextAlignment(Qt::AlignCenter);
    theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev2);

    // PITCH column
    QTableWidgetItem *pit = new QTableWidgetItem(thePitch);
    theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

    // TEMPO column
    QTableWidgetItem *tem = new QTableWidgetItem(theTempo);
    theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

    // PATH column
    QTableWidgetItem *fullPath = new QTableWidgetItem(absPath); // full ABSOLUTE path
    theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

    // LOADED column
    QTableWidgetItem *loaded = new QTableWidgetItem("");
    theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);

    theTableWidget->resizeColumnToContents(COLUMN_NUMBER); // FIX: perhaps only if this is the first row?
    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget, absPath); // just the added song's rows (issue #1803)
//    theTableWidget->resizeColumnToContents(COLUMN_PITCH);
//    theTableWidget->resizeColumnToContents(COLUMN_TEMPO);

    QTimer::singleShot(250, [theTableWidget]{
        // NOTE: We have to do it this way with a single-shot timer, because you can't scroll immediately to a new item, until it's been processed
        //   after insertion by the table.  So, there's a delay.  Yeah, this is kludgey, but it works.

        // theTableWidget->selectRow(songCount-1); // for some reason this has to be here, or it won't scroll all the way to the bottom.
        // theTableWidget->scrollToItem(theTableWidget->item(songCount-1,1), QAbstractItemView::PositionAtCenter); // ensure that the new item is visible

        // same thing, but without forcing us to select the last item in the playlist
        theTableWidget->verticalScrollBar()->setSliderPosition(theTableWidget->verticalScrollBar()->maximum());
        });

    slotModified[whichSlot] = true;
    // playlistSlotWatcherTimer->start(std::chrono::seconds(10));  // no need for this, it's immediate now
    saveSlotNow(whichSlot);
}

void MainWindow::revealInFinder()
{
    int row = selectedSongRow();
    if (row >= 0) {

        // exactly 1 row was selected (good)
        QString pathToMP3 = ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();

        QStringList pathPieces = pathToMP3.split("/");
        QString pathToOpen;
        bool fiExists;
        do {
            pathToOpen = pathPieces.join("/");
            QFile f(pathToOpen);
            QFileInfo fi(f);
            fiExists = fi.exists();
            pathPieces.removeLast();
            // qDebug() << "CHECKING: " << fiExists << pathToOpen;
        } while (!fiExists);

        // qDebug() << "FILE OR FOLDER TO OPEN TO FIX THIS PROBLEM: " << pathToOpen;

        showInFinderOrExplorer(pathToOpen);
    }
    else {
            // more than 1 row or no rows at all selected (BAD)
    }
}

// --------------


void MainWindow::on_actionSwitch_to_Light_Mode_triggered()
{
    QString newMode = "Dark";
    if (darkmode) {
        newMode = "Light";
    }

#ifdef TESTRESTARTINGSQUAREDESK
    if (!testRestartingSquareDesk) {
#endif
        QMessageBox msgBox;
        msgBox.setText("Switch to " + newMode + " Mode requires restarting SquareDesk.");
        msgBox.setIcon(QMessageBox::Question);
        msgBox.setInformativeText("OK to restart SquareDesk now?");
        msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
        msgBox.setDefaultButton(QMessageBox::Yes);
        int ret = msgBox.exec();

        if (ret == QMessageBox::No) {
            return;
        }
#ifdef TESTRESTARTINGSQUAREDESK
    }
#endif

    // OK to switch!
    // set prefs so we come up in the right mode next time ----
    if (darkmode) {
        // switch to LIGHT mode (OLD)
        prefsManager.SetdarkMode(false);
    } else {
        // switch to DARK mode (NEW)
        prefsManager.SetdarkMode(true);
    }

    // now restart the app
    qApp->exit(RESTART_SQUAREDESK); // special exit code understood by main.cpp
}


void MainWindow::on_actionNormalize_Track_Audio_toggled(bool checked)
{
    if (checked) {
        ui->actionNormalize_Track_Audio->setChecked(true);
        cBass->SetNormalizeTrackAudio(true);
        ui->seekBar->setWholeTrackPeak(cBass->GetWholeTrackPeak()); // scale the waveform
    }
    else {
        ui->actionNormalize_Track_Audio->setChecked(false);
        cBass->SetNormalizeTrackAudio(false);
        ui->seekBar->setWholeTrackPeak(1.0); // disables waveform scaling
    }

    // the Normalize Track Audio setting is persistent across restarts of the application
    prefsManager.SetnormalizeTrackAudio(ui->actionNormalize_Track_Audio->isChecked());

    if (cBass->GetWholeTrackPeak() != 1.0) {
        ui->seekBar->updateBgPixmap((float*)1, 1);  // update the bg pixmap, in case it was a singing call
    }
}

// ===================================================================================================
// make folderName as a subfolder of musicRootPath, if and only if it doesn't already exist
//  NOTE: folderName does NOT have a leading slash
void MainWindow::maybeMakeRequiredFolder(QString folderName) {
    if (musicRootPath == "") {
        // a bit of error checking, just in case...
        return;
    }

    QString fullPathToDir = musicRootPath + "/" + folderName;

    // if the directory doesn't exist, create it)
    QDir dir(fullPathToDir);
    if (!dir.exists()) {
        qDebug() << "Required folder created: " << folderName;
        dir.mkpath(".");  // make it
    }
}

void MainWindow::maybeMakeAllRequiredFolders() {
    maybeMakeRequiredFolder(".squaredesk");
    maybeMakeRequiredFolder(".squaredesk/bulk");
    maybeMakeRequiredFolder("lyrics");
    maybeMakeRequiredFolder("lyrics/downloaded");
    maybeMakeRequiredFolder("lyrics/templates");
    maybeMakeRequiredFolder("patter");
    maybeMakeRequiredFolder("playlists");
    maybeMakeRequiredFolder("playlists/templates");
    maybeMakeRequiredFolder("reference");
    maybeMakeRequiredFolder("sd");
    maybeMakeRequiredFolder("sd/dances");
    maybeMakeRequiredFolder("singing");
    maybeMakeRequiredFolder("soundfx");
    maybeMakeRequiredFolder("vocals");
    maybeMakeRequiredFolder("xtras");
}

void MainWindow::maybeInstallTemplates() {
    // qDebug() << "maybeInstallTemplates()";

#if defined(Q_OS_MAC)
        QString pathFromAppDirPathToResources = "/../Resources";
        QString templatesDir = musicRootPath + "/lyrics/templates";

        QStringList templateNames = {"lyrics.template.html", "lyrics.template.2col.html"};

        for (const auto &templateName : std::as_const(templateNames))
        {
            QString theName = templateName;
            QString source = QCoreApplication::applicationDirPath() + pathFromAppDirPathToResources + "/" + theName;
            QString destination = templatesDir + "/" + theName;

            QFile dest(destination);
            if (!dest.exists()) {
                QFile::copy(source, destination);
            }

        }
#endif
}

// sets the current* from the pathname
void MainWindow::setCurrentSongMetadata(QString type) {
    // qDebug() << "setCurrentSongMetadata: " << type;
    currentSongTypeName = type.toLower();  // e.g "hoedown"

    currentSongIsPatter = songTypeNamesForPatter.contains(currentSongTypeName);
    currentSongIsSinger = songTypeNamesForSinging.contains(currentSongTypeName);
    currentSongIsVocal  = songTypeNamesForCalled.contains(currentSongTypeName);
    currentSongIsExtra  = songTypeNamesForExtras.contains(currentSongTypeName);
    currentSongIsUndefined = !(currentSongIsPatter || currentSongIsSinger || currentSongIsVocal || currentSongIsExtra); // none of the existing categories

    // now set the category name, e.g. "hoedown", et.al. --> "patter"
    // NOTE: this must match filepath2SongCategoryName()
    if (currentSongIsPatter) {
        currentSongCategoryName = "patter";
    } else if (currentSongIsSinger) {
        currentSongCategoryName = "singing";
    } else if (currentSongIsVocal) {
        currentSongCategoryName = "called";
    } else if (currentSongIsExtra) {
        currentSongCategoryName = "extras";
    } else {
        currentSongCategoryName = "unknown";
    }

    // qDebug() << "setCurrentSongMetadata(): " << currentSongTypeName  << currentSongCategoryName << currentSongIsPatter << currentSongIsSinger << currentSongIsVocal << currentSongIsExtra << currentSongIsUndefined;
}

void MainWindow::on_actionMove_on_to_Next_Song_triggered()
{
    // qDebug() << "on_actionMove_on_to_Next_Song_triggered";

    // if (currentSongPlaylistTable == ui->playlist1Table) {
    //     qDebug() << "Loaded Playlist 1 from row " << currentSongPlaylistRow;
    // } else if (currentSongPlaylistTable == ui->playlist2Table) {
    //     qDebug() << "Loaded Playlist 2 from row " << currentSongPlaylistRow;
    // } else if (currentSongPlaylistTable == ui->playlist3Table) {
    //     qDebug() << "Loaded Playlist 3 from row " << currentSongPlaylistRow;
    // } else {
    //     qDebug() << "Playlist UNKNOWN, row " << currentSongPlaylistRow;
    // }

    if (currentSongPlaylistTable != nullptr) {
        int nextRow = currentSongPlaylistRow + 1;
        if (nextRow < currentSongPlaylistTable->rowCount()) {
            // count is say 5, row nums are 0 - 4
            // qDebug() << "going to row " << nextRow;
            handlePlaylistDoubleClick(currentSongPlaylistTable->item(currentSongPlaylistRow+1,0));
            currentSongPlaylistTable->clearSelection();   // deselect this one
            currentSongPlaylistTable->selectRow(nextRow); // and select the next one
            currentSongPlaylistRow = nextRow;
        }
    }
}

void MainWindow::auditionSetStartMs(QString auditionSongFilePath) {
    // now get Loop Point (patter) or Figure 1 Start Point (singer)
    SongSetting settings;
    double intro = 0.0;
    double songLen_sec = 0.0;
    double songBPM = 125.0;

    auditionStartHere_ms = 0; // always start at the beginning, unless there's an intro/loop point set

    if (songSettings.loadSettings(auditionSongFilePath, settings)) {
        if (settings.isSetIntroPos()) {
            intro = settings.getIntroPos();
        }

        if (settings.isSetSongLength()) {
            songLen_sec = settings.getSongLength();
        }

        // note: tempo is what it's currently set to, NOT what is the base tempo of the file
        // if (settings.isSetTempo()) {
        //     if (settings.isSetTempoIsPercent()) {
        //         songBPM = 125.0;
        //     } else {
        //         songBPM = settings.getTempo();
        //     }
        // }

        songBPM = 125.0; // we're gonna assume that the base tempo is approx 125 for all songs.
                         //   it's OK if this is not precisely correct.

        double oneMeasure_ms = 4.5 * (60.0/songBPM) * 1000.0; // approx. to get idea of lead-up to start point

        // NOTE: depending on exactly which beat was selected by bar/beat detection to be beat 1
        //  of a measure, and the ACTUAL BPM of the song (which might not be 125),
        //  the user might hear 4, 5, or even 6 beats before the start of the measure.  I think
        //  this is acceptable.  Note that when bar detection is one beat off, it's one beat off
        //  on both ends, so the loop still sounds seamless.

        if (intro >= 0.0 && intro <= 1.0 && songLen_sec > 1.0) {
            // if everything looks valid, change the start playback point
            auditionStartHere_ms = (qint64)(intro * songLen_sec * 1000.0 - oneMeasure_ms);
            if (auditionStartHere_ms < 0) {
                auditionStartHere_ms = 0;
            }
        }
    }

    // qDebug() << "auditionSetStartMs:" << auditionStartHere_ms;
}

void MainWindow::auditionByKeyPress(void) {
    // qDebug() << "***** auditionByKeyPress";

    QModelIndexList list1 = ui->playlist1Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot1;
    for (const auto &m : std::as_const(list1)) {
        rowsPaletteSlot1.append(m.row());
    }

    QModelIndexList list2 = ui->playlist2Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot2;
    for (const auto &m : std::as_const(list2)) {
        rowsPaletteSlot2.append(m.row());
    }

    QModelIndexList list3 = ui->playlist3Table->selectionModel()->selectedRows();
    QList<int> rowsPaletteSlot3;
    for (const auto &m : std::as_const(list3)) {
        rowsPaletteSlot3.append(m.row());
    }

    QModelIndexList list4 = ui->songTable->selectionModel()->selectedRows();
    QList<int> rowsSongTable;
    for (const auto &m : std::as_const(list4)) {
        rowsSongTable.append(m.row());
    }

    // qDebug() << rowsSongTable.count() << rowsPaletteSlot1.count() << rowsPaletteSlot2.count() << rowsPaletteSlot3.count();

    QString auditionSongFilePath = "";
    QString playlistPitch = "";  // a playlist row's own pitch and tempo (empty for the songTable)
    QString playlistTempo = "";

    if (rowsSongTable.count() >= 1) {
        auditionInProgress = true;
        int row = list4.at(0).row();
        auditionSongFilePath = this->ui->songTable->item(row,kPathCol)->data(Qt::UserRole).toString();
    } else if (rowsPaletteSlot1.count() >= 1) {
        int row = list1.at(0).row();
        auditionSongFilePath = ui->playlist1Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist1Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist1Table->item(row,COLUMN_TEMPO)->text();
    } else if (rowsPaletteSlot2.count() >= 1) {
        int row = list2.at(0).row();
        auditionSongFilePath = ui->playlist2Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist2Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist2Table->item(row,COLUMN_TEMPO)->text();
    } else if (rowsPaletteSlot3.count() >= 1) {
        int row = list3.at(0).row();
        auditionSongFilePath = ui->playlist3Table->item(row,COLUMN_PATH)->text();
        playlistPitch = ui->playlist3Table->item(row,COLUMN_PITCH)->text();
        playlistTempo = ui->playlist3Table->item(row,COLUMN_TEMPO)->text();
    } else {
        return;  // nothing was selected, so nothing to do
    }
    // qDebug() << "selection = auditionSongFilePath:" << auditionSongFilePath;

    auditionInProgress = true;
    // qDebug() << "setting auditionInProgress to true";

    auditionStart(auditionSongFilePath, playlistPitch, playlistTempo);
}

// Start auditioning a song, at the pitch, tempo and volume a real load of it would use (issue #1817).
//   Shared by the songTable's audition buttons and OPT-/.  playlistPitch/playlistTempo are the
//   Pitch and Tempo columns of the playlist row being auditioned ("" when it's not from a playlist).
void MainWindow::auditionStart(const QString &auditionSongFilePath,
                               const QString &playlistPitch, const QString &playlistTempo) {
    auditionSetStartMs(auditionSongFilePath);

    SongSetting settings;
    bool haveSettings = songSettings.loadSettings(auditionSongFilePath, settings);

    // A playlist row carries its own pitch and tempo, which can differ from the song's saved
    //   settings, and those are what loading it from that row plays.  So they win here, too.
    //   The tempo text says its own units: "138" is BPM, "105%" is percent.  "0" means "default".
    if (!playlistPitch.trimmed().isEmpty()) {
        settings.setPitch(playlistPitch.trimmed().toInt());
        haveSettings = true;
    }
    QString tempoText = playlistTempo.trimmed();
    bool tempoIsPercent = tempoText.endsWith("%");
    int playlistTempoValue = tempoText.remove("%").toInt();
    if (playlistTempoValue != 0) {
        settings.setTempo(playlistTempoValue);
        settings.setTempoIsPercent(tempoIsPercent);
        haveSettings = true;
    }

    // PITCH and VOLUME: the saved values, through the same slider ranges a load puts them through
    int pitch = 0;
    if (haveSettings && settings.isSetPitch()) {
        pitch = qBound(ui->pitchSlider->minimum(), settings.getPitch(), ui->pitchSlider->maximum());
    }
    int volume = 100;
    if (haveSettings && settings.isSetVolume()) {
        volume = qBound(ui->volumeSlider->minimum(), settings.getVolume(), ui->volumeSlider->maximum());
    }
    double volumeGain = voltageLevelForVolumeSlider(volume) / 100.0;

    // TEMPO: the same three steps as a load -- handleDurationBPM() picks the units and range,
    //   loadSettingsForSong() applies the saved tempo, and then the "set all songs to N BPM"
    //   preference gets the last word.  The units can depend on the song's detected BPM, so this
    //   runs once the AuditionPlayer has decoded enough of the song to detect it.
    double id3BPM = getID3BPM(auditionSongFilePath);  // 0.0 if none
    QString categoryName = filepath2SongCategoryName(auditionSongFilePath);
    bool tryToSetInitialBPM = prefsManager.GettryToSetInitialBPM();
    int initialBPM = prefsManager.GetinitialBPM();

    auto tempoForDetectedBPM = [=](int detectedBPM) {
        SongTempoRange range = tempoRangeForSong(detectedBPM, id3BPM, categoryName);
        int tempo = range.defaultValue;
        if (haveSettings) {
            tempo = savedTempoForSlider(settings, range.tempoIsBPM, range.minimum, range.maximum, tempo);
        }
        tempo = qBound(range.minimum, tempo, range.maximum);  // the clamp tempoSlider->setValue() does
        if (tryToSetInitialBPM && range.tempoIsBPM) {
            tempo = qBound(range.minimum, initialBPM, range.maximum);
        }
        return(tempoPercentForSliderValue(range.tempoIsBPM, range.baseBPM, tempo));
    };

    // Use the selected audition playback device, or default if not set
    QAudioDevice selectedDevice;
    if (!auditionPlaybackDeviceName.isEmpty()) {
        selectedDevice = getAudioDeviceByName(auditionPlaybackDeviceName);
    } else {
        selectedDevice = QMediaDevices::defaultAudioOutput();
    }

    auditionPlayer.start(auditionSongFilePath, selectedDevice, auditionStartHere_ms,
                         pitch, volumeGain,
                         id3BPM == 0.0,  // an ID3 TBPM tag overrides detection, so no need to detect
                         tempoForDetectedBPM);
}

void MainWindow::auditionByKeyRelease(void) {
    // qDebug() << "***** auditionByKeyRelease";

    this->auditionPlayer.stop();
    auditionInProgress = false;
}

// =============================================================================
// check to see if a) vamp exists, b) vamp can be run, and c) vamp can find the beatbartracker and segmentino plugins
//   returns
//      0: everything is fine
//      1: could not find vamp executable
//      2: could not run vamp
//      3: vamp could not find either QM plugins (beatbartracker)
//      4: vamp could not find Segmentino
int MainWindow::testVamp() {

    // return(99); // DEBUG DEBUG DEBUG

    QString pathNameToVamp(QCoreApplication::applicationDirPath());
    pathNameToVamp.append("/vamp-simple-host");

    // a) Check to see if vamp-simple-host exists ------------------
    if (!QFileInfo::exists(pathNameToVamp) ) {
        return(1);
    }

    // b) Check to see if we can execute ./vamp-simple-host -l ------------------
    QProcess vamp;

    QString workDir = QCoreApplication::applicationDirPath();
    vamp.setWorkingDirectory(workDir);
    // qDebug() << "working dir: " << workDir;

    QStringList vampArgs;
    vampArgs << "-l"; //

    vamp.start(pathNameToVamp, vampArgs);
    if (!vamp.waitForFinished(2000)) { // Wait 2 sec max for vamp to finish
        return(2); // if we timed out, return 2
    }

    QStringList vampOutput = QString(vamp.readAllStandardOutput()).split("\n");
    // qDebug() << "vamp output:" << vampOutput;

    bool foundQM = false;
    bool foundSegmentino = false;
    for (const QString &str : vampOutput) {
        if (str.contains("./qm-vamp-plugins.dylib:")) {
            // qDebug() << "testVamp:" << str;
            foundQM = true;
        } else if (str.contains("./segmentino.dylib:")) {
            // qDebug() << "testVamp:" << str;
            foundSegmentino = true;
        }
    }

    if (!foundQM) {
        return(3); // can't do beat/bar detection
    } else if (!foundSegmentino) {
        return(4); // can't do segmentation
    }

    return(0); // all is well
}

// ---------------------------------------------
// SORT Persistence
//
void MainWindow::handleNewSort(QString newSortString) {
    // qDebug() << "handleNewSort:" << newSortString;
    prefsManager.SetcurrentSortOrder(newSortString); // persist it
}

void MainWindow::on_actionReset_Patter_Timer_triggered()
{
    on_warningLabel_clicked();
}

// The File > "Resync with Apple Music" menu item is meaningless when the user has turned
//   Apple Music sync off in Preferences > Apple Music, so hide it entirely in that case
//   (issue #1740).  Call this at startup, and again whenever the Prefs dialog is accepted.
void MainWindow::updateAppleMusicMenuItems()
{
    ui->actionResync_to_Apple_Music->setVisible(prefsManager.GetenableAppleMusic());
}

void MainWindow::on_actionResync_to_Apple_Music_triggered()
{
    ui->statusBar->showMessage("Getting playlist info from Apple Music...");
    qApp->processEvents();
    invalidateAppleMusicImport(); // this is the one place the user asks for a fresh read, by name (issue #1784)
    findMusic(musicRootPath, true);
    loadMusicList(nullptr, currentTypeFilter, true, true);
    filterMusic();
    refreshAllPlaylists();
    adjustFontSizes();
    QString msg1 = QString("Songs found: %1").arg(QString::number(pathStack->size()));
    ui->statusBar->showMessage(msg1);
}


void MainWindow::on_actionRescan_Music_Directory_triggered()
{
    // qDebug() << "on_actionRescan_Music_Directory_triggered";
    musicRootModified(QString("MANUAL_RESCAN"));
}

