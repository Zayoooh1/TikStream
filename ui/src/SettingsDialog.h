#pragma once
#include <QDialog>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>

class QListWidget;
class QStackedWidget;
class QLabel;
class QLineEdit;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QPushButton;
class QKeySequenceEdit;
class QProgressBar;
class QTimer;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(const QJsonObject &settings, const QJsonObject &audioDevices, bool live, QWidget *parent = nullptr);
    QJsonObject result() const;
    void selectPage(const QString &title);

signals:
    void applied(const QJsonObject &settings);
    void checkForUpdatesRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *pageGeneral();
    QWidget *pageStream();
    QWidget *pageOutput();
    QWidget *pageVideo();
    QWidget *pageAudio();
    QWidget *pageTts();
    QWidget *pageHotkeys();
    QWidget *pageAdvanced();
    void addPage(const QString &title, const QString &icon, QWidget *page);
    void markDirty();
    void addTtsFilterWordsFromInput();
    void removeSelectedTtsFilterWords();
    void updateTtsFilterUi();
    template <typename W> W *track(W *w);

    QJsonObject m_s;
    QJsonObject m_devices;
    bool m_live;

    QListWidget *m_nav = nullptr;
    QStackedWidget *m_pages = nullptr;
    QPushButton *m_apply = nullptr;

    // general
    QCheckBox *m_confirmStop = nullptr, *m_autoRecord = nullptr, *m_snapping = nullptr, *m_snapSources = nullptr, *m_autoUpdate = nullptr, *m_minToTray = nullptr;
    QCheckBox *m_showSummary = nullptr, *m_autoSaveReports = nullptr;
    // stream
    QLineEdit *m_server = nullptr, *m_key = nullptr;
    QLineEdit *m_signerKey = nullptr, *m_signerUrl = nullptr;
    QCheckBox *m_secondEnabled = nullptr;
    QLineEdit *m_secondName = nullptr, *m_secondServer = nullptr, *m_secondKey = nullptr;
    QComboBox *m_secondCanvas = nullptr;
    QSpinBox *m_secondBitrate = nullptr;
    // output
    QSpinBox *m_bitrate = nullptr, *m_keyframe = nullptr, *m_bframes = nullptr, *m_replaySec = nullptr;
    QComboBox *m_preset = nullptr, *m_profile = nullptr, *m_audioBitrate = nullptr, *m_recFormat = nullptr, *m_recCodec = nullptr;
    QCheckBox *m_aq = nullptr, *m_lookahead = nullptr, *m_zeroFpsImpact = nullptr, *m_multiTrack = nullptr;
    QLineEdit *m_folder = nullptr;
    // video
    QSpinBox *m_videoWidth = nullptr, *m_videoHeight = nullptr, *m_fps = nullptr, *m_transitionMs = nullptr, *m_dualW = nullptr, *m_dualH = nullptr;
    QCheckBox *m_dualCanvas = nullptr, *m_dualPreview = nullptr;
    QComboBox *m_dualRecordTarget = nullptr;
    // audio & global auto-ducking
    QComboBox *m_desktopDev = nullptr, *m_micDev = nullptr;
    QCheckBox *m_duckEnabled = nullptr, *m_duckSmoothCurve = nullptr;
    QComboBox *m_duckInputCombo = nullptr, *m_duckPresetCombo = nullptr;
    QSpinBox *m_duckAmount = nullptr, *m_duckThreshold = nullptr, *m_duckKnee = nullptr, *m_duckHysteresis = nullptr;
    QSpinBox *m_duckTriggerDelay = nullptr, *m_duckAttack = nullptr, *m_duckHold = nullptr, *m_duckRelease = nullptr;
    QListWidget *m_duckTargetsList = nullptr;
    QProgressBar *m_duckMicBar = nullptr, *m_duckGrBar = nullptr;
    QLabel *m_duckMicLabel = nullptr, *m_duckGrLabel = nullptr;
    QTimer *m_duckPollTimer = nullptr;
    bool m_duckTargetsTouched = false;
    // tts
    QCheckBox *m_ttsEnabled = nullptr, *m_ttsOnGift = nullptr, *m_ttsOnFollow = nullptr, *m_ttsOnChat = nullptr, *m_ttsChatAlwaysActive = nullptr;
    QCheckBox *m_ttsAllowEveryone = nullptr, *m_ttsAllowFollowers = nullptr, *m_ttsAllowSuperFans = nullptr, *m_ttsAllowModerators = nullptr;
    QCheckBox *m_ttsFilterEnabled = nullptr, *m_ttsFilterSmartMatch = nullptr;
    QComboBox *m_ttsProvider = nullptr, *m_ttsVoice = nullptr, *m_ttsMonitor = nullptr;
    QSpinBox *m_ttsRate = nullptr, *m_ttsVolume = nullptr, *m_ttsMonitorVolume = nullptr, *m_ttsGiftMinDiamonds = nullptr, *m_ttsCooldown = nullptr, *m_ttsMaxChars = nullptr;
    QLineEdit *m_ttsChatPrefix = nullptr, *m_ttsFilterInput = nullptr;
    QListWidget *m_ttsFilterList = nullptr;
    QLabel *m_ttsFilterCount = nullptr;
    QPushButton *m_ttsFilterRemoveBtn = nullptr, *m_ttsFilterClearBtn = nullptr;
    // hotkeys
    QHash<QString, QKeySequenceEdit *> m_hotkeys;
    // advanced
    QComboBox *m_priority = nullptr;
    QCheckBox *m_preview = nullptr, *m_reconnect = nullptr;
    QSpinBox *m_retryDelay = nullptr, *m_retryMax = nullptr;
};
