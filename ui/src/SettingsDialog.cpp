#include "SettingsDialog.h"

#include "EngineHost.h"
#include "Hotkeys.h"
#include "SourceTypes.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <numeric>
#include <memory>

namespace {
QString loginBrowser()
{
    const QStringList candidates{
        QStringLiteral("chrome.exe"), QStringLiteral("msedge.exe"), QStringLiteral("brave.exe")
    };
    for (const auto &name : candidates) {
        const QString key = "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\" + name;
        for (const auto &root : {QStringLiteral("HKEY_CURRENT_USER"), QStringLiteral("HKEY_LOCAL_MACHINE")}) {
            QSettings registry(root + '\\' + key, QSettings::NativeFormat);
            const QString path = registry.value(".").toString();
            if (QFileInfo(path).isFile()) return path;
        }
    }
    const QStringList installs{
        QStringLiteral("Google/Chrome/Application/chrome.exe"),
        QStringLiteral("Microsoft/Edge/Application/msedge.exe"),
        QStringLiteral("BraveSoftware/Brave-Browser/Application/brave.exe")
    };
    for (const auto &root : {qEnvironmentVariable("ProgramFiles"), qEnvironmentVariable("ProgramFiles(x86)"),
                            qEnvironmentVariable("LOCALAPPDATA")}) {
        if (root.isEmpty()) continue;
        for (const auto &install : installs) {
            const QString path = QDir(root).filePath(install);
            if (QFileInfo(path).isFile()) return path;
        }
    }
    return {};
}

QFrame *card(QWidget *parent, QFormLayout **form, const QString &title, const QString &subtitle = {})
{
    auto *f = new QFrame(parent);
    f->setObjectName("card");
    auto *v = new QVBoxLayout(f);
    v->setContentsMargins(18, 14, 18, 16);
    v->setSpacing(10);
    auto *t = new QLabel(title, f);
    t->setObjectName("cardTitle");
    v->addWidget(t);
    if (!subtitle.isEmpty()) {
        auto *s = new QLabel(subtitle, f);
        s->setObjectName("hint");
        s->setWordWrap(true);
        v->addWidget(s);
    }
    *form = new QFormLayout();
    (*form)->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    (*form)->setHorizontalSpacing(16);
    (*form)->setVerticalSpacing(10);
    (*form)->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    v->addLayout(*form);
    return f;
}

QWidget *page(QVBoxLayout **v)
{
    auto *w = new QWidget;
    *v = new QVBoxLayout(w);
    (*v)->setContentsMargins(0, 0, 10, 0);
    (*v)->setSpacing(12);
    return w;
}

QWidget *scrollPage(QWidget *content, QVBoxLayout *v)
{
    v->addStretch();
    auto *sa = new QScrollArea;
    sa->setWidgetResizable(true);
    sa->setFrameShape(QFrame::NoFrame);
    sa->setWidget(content);
    return sa;
}

QLabel *hint(const QString &text)
{
    auto *l = new QLabel(text);
    l->setObjectName("hint");
    l->setWordWrap(true);
    return l;
}

QLabel *value(const QString &text)
{
    auto *l = new QLabel(text);
    l->setObjectName("valueLabel");
    return l;
}

QJsonObject firstSourceOfType(const QJsonArray &sources, const QString &type)
{
    for (const auto &v : sources)
        if (v.toObject()["type"].toString() == type && v.toObject()["globalAudio"].toBool()) return v.toObject();
    return {};
}
} // namespace

template <typename W>
W *SettingsDialog::track(W *w)
{
    if constexpr (std::is_base_of_v<QCheckBox, W>) connect(w, &QCheckBox::toggled, this, &SettingsDialog::markDirty);
    else if constexpr (std::is_base_of_v<QComboBox, W>) connect(w, &QComboBox::currentIndexChanged, this, &SettingsDialog::markDirty);
    else if constexpr (std::is_base_of_v<QSpinBox, W>) connect(w, &QSpinBox::valueChanged, this, &SettingsDialog::markDirty);
    else if constexpr (std::is_base_of_v<QLineEdit, W>) connect(w, &QLineEdit::textChanged, this, &SettingsDialog::markDirty);
    return w;
}

SettingsDialog::SettingsDialog(const QJsonObject &settings, const QJsonObject &audioDevices, bool live, QWidget *parent)
    : QDialog(parent), m_s(settings), m_devices(audioDevices), m_live(live)
{
    setWindowTitle("Settings");
    resize(980, 700);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(12);

    auto *body = new QHBoxLayout();
    body->setSpacing(12);
    m_nav = new QListWidget(this);
    m_nav->setObjectName("settingsNav");
    m_nav->setFixedWidth(210);
    m_nav->setIconSize(QSize(20, 20));
    m_pages = new QStackedWidget(this);
    body->addWidget(m_nav);
    body->addWidget(m_pages, 1);
    root->addLayout(body, 1);

    addPage("General", "gear", pageGeneral());
    addPage("Stream", "broadcast", pageStream());
    addPage("Output", "output", pageOutput());
    addPage("Video", "monitor", pageVideo());
    addPage("Audio", "speaker", pageAudio());
    addPage("TTS", "mic", pageTts());
    addPage("Hotkeys", "keyboard", pageHotkeys());
    addPage("Advanced", "sliders", pageAdvanced());
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);

    if (m_live) root->addWidget(hint("Streaming or recording is active — encoder and video settings can be changed after stopping."));

    auto *buttons = new QDialogButtonBox(this);
    auto *ok = buttons->addButton("OK", QDialogButtonBox::AcceptRole);
    auto *cancel = buttons->addButton("Cancel", QDialogButtonBox::RejectRole);
    m_apply = buttons->addButton("Apply", QDialogButtonBox::ApplyRole);
    ok->setObjectName("primary");
    m_apply->setEnabled(false);
    connect(ok, &QPushButton::clicked, this, [this] {
        addTtsFilterWordsFromInput();
        emit applied(result());
        accept();
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_apply, &QPushButton::clicked, this, [this] {
        addTtsFilterWordsFromInput();
        emit applied(result());
        m_apply->setEnabled(false);
    });
    root->addWidget(buttons);
}

void SettingsDialog::selectPage(const QString &title)
{
    if (!m_nav || title.isEmpty()) return;
    for (int i = 0; i < m_nav->count(); ++i) {
        if (m_nav->item(i)->text().compare(title, Qt::CaseInsensitive) == 0) {
            m_nav->setCurrentRow(i);
            return;
        }
    }
}

bool SettingsDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (watched == m_ttsFilterInput && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
            addTtsFilterWordsFromInput();
            return true;
        }
        if (watched == m_ttsFilterList && (ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace)) {
            removeSelectedTtsFilterWords();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SettingsDialog::addTtsFilterWordsFromInput()
{
    if (!m_ttsFilterInput || !m_ttsFilterList) return;
    const QString raw = m_ttsFilterInput->text();
    if (raw.trimmed().isEmpty()) return;

    const QStringList parts = raw.split(QRegularExpression(QStringLiteral("[,;\\r\\n]+")), Qt::SkipEmptyParts);
    bool addedAny = false;
    QListWidgetItem *lastExisting = nullptr;
    for (QString part : parts) {
        part = part.trimmed();
        if (part.isEmpty()) continue;

        QListWidgetItem *existing = nullptr;
        for (int i = 0; i < m_ttsFilterList->count(); ++i) {
            if (m_ttsFilterList->item(i)->text().compare(part, Qt::CaseInsensitive) == 0) {
                existing = m_ttsFilterList->item(i);
                break;
            }
        }
        if (existing) {
            lastExisting = existing;
            continue;
        }
        auto *item = new QListWidgetItem(part, m_ttsFilterList);
        m_ttsFilterList->scrollToItem(item);
        addedAny = true;
    }

    m_ttsFilterInput->clear();
    if (addedAny) {
        updateTtsFilterUi();
        markDirty();
    } else if (lastExisting) {
        m_ttsFilterList->setCurrentItem(lastExisting);
        m_ttsFilterList->scrollToItem(lastExisting);
    }
}

void SettingsDialog::removeSelectedTtsFilterWords()
{
    if (!m_ttsFilterList) return;
    const auto selected = m_ttsFilterList->selectedItems();
    if (selected.isEmpty()) return;
    for (QListWidgetItem *item : selected)
        delete m_ttsFilterList->takeItem(m_ttsFilterList->row(item));
    updateTtsFilterUi();
    markDirty();
}

void SettingsDialog::updateTtsFilterUi()
{
    if (!m_ttsFilterList) return;
    const int n = m_ttsFilterList->count();
    if (m_ttsFilterCount) {
        m_ttsFilterCount->setText(n == 0
            ? QStringLiteral("Lista pusta — brak zablokowanych słów")
            : QStringLiteral("Zablokowanych pozycji: %1").arg(n));
    }
    if (m_ttsFilterRemoveBtn)
        m_ttsFilterRemoveBtn->setEnabled(!m_ttsFilterList->selectedItems().isEmpty());
    if (m_ttsFilterClearBtn)
        m_ttsFilterClearBtn->setEnabled(n > 0);
}

void SettingsDialog::addPage(const QString &title, const QString &icon, QWidget *p)
{
    auto *item = new QListWidgetItem(themedIcon(icon), title, m_nav);
    item->setSizeHint(QSize(0, 40));
    m_pages->addWidget(p);
}

void SettingsDialog::markDirty() { if (m_apply) m_apply->setEnabled(true); }

// =============================== pages ===============================

QWidget *SettingsDialog::pageGeneral()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Streaming"));
    m_confirmStop = track(new QCheckBox("Ask for confirmation before stopping stream"));
    m_confirmStop->setChecked(m_s["confirmStreamStop"].toBool(true));
    m_autoRecord = track(new QCheckBox("Automatically record when streaming"));
    m_autoRecord->setChecked(m_s["recordToFile"].toBool());
    m_minToTray = track(new QCheckBox("Minimize to system tray when closing window"));
    m_minToTray->setChecked(m_s["minimizeToTray"].toBool(false));
    m_showSummary = track(new QCheckBox("Show Post-Stream Summary after stopping stream"));
    m_showSummary->setChecked(m_s["showPostStreamSummary"].toBool(true));
    m_autoSaveReports = track(new QCheckBox("Auto-save stream reports as JSON in AppData\\TikStream\\reports"));
    m_autoSaveReports->setChecked(m_s["autoSaveStreamReports"].toBool(true));
    f->addRow(m_confirmStop);
    f->addRow(m_autoRecord);
    f->addRow(m_minToTray);
    f->addRow(m_showSummary);
    f->addRow(m_autoSaveReports);

    QFormLayout *f2;
    v->addWidget(card(w, &f2, "Preview", "How items behave when dragging them with the mouse."));
    m_snapping = track(new QCheckBox("Snap to screen edges and center"));
    m_snapping->setChecked(m_s["snapping"].toBool(true));
    m_snapSources = track(new QCheckBox("Snap sources to other sources' edges and centers"));
    m_snapSources->setChecked(m_s["snapToSources"].toBool(true));
    f2->addRow(m_snapping);
    f2->addRow(m_snapSources);

    QFormLayout *f3;
    v->addWidget(card(w, &f3, "Updates", "Checks GitHub Releases for newer TikStream versions."));
    m_autoUpdate = track(new QCheckBox("Automatically check for updates on startup and periodically"));
    m_autoUpdate->setChecked(m_s["autoUpdateEnabled"].toBool(true));
    f3->addRow(m_autoUpdate);
    auto *checkRow = new QHBoxLayout();
    auto *checkBtn = new QPushButton("Check for Updates Now");
    checkBtn->setCursor(Qt::PointingHandCursor);
    connect(checkBtn, &QPushButton::clicked, this, &SettingsDialog::checkForUpdatesRequested);
    const QString ver = EngineHost::instance().callObj("appVersion")["version"].toString();
    checkRow->addWidget(checkBtn);
    if (!ver.isEmpty()) checkRow->addWidget(hint("Installed version: v" + ver));
    checkRow->addStretch();
    f3->addRow("", checkRow);
    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageStream()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Stream Destination", "Paste the server URL and stream key from your streaming platform (e.g., TikTok LIVE, Twitch, or Kick)."));
    m_server = track(new QLineEdit(m_s["serverUrl"].toString()));
    m_server->setPlaceholderText("rtmps://server-address/app");
    f->addRow("Server", m_server);
    auto *keyRow = new QHBoxLayout();
    m_key = track(new QLineEdit(m_s["streamKey"].toString()));
    m_key->setEchoMode(QLineEdit::Password);
    m_key->setPlaceholderText("stream key");
    auto *show = new QPushButton("Show");
    show->setCheckable(true);
    connect(show, &QPushButton::toggled, this, [this, show](bool on) {
        m_key->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        show->setText(on ? "Hide" : "Show");
    });
    keyRow->addWidget(m_key, 1);
    keyRow->addWidget(show);
    f->addRow("Stream Key", keyRow);
    f->addRow("", hint("The key is stored encrypted (Windows DPAPI) — no one else on this computer can read it."));
    m_server->setEnabled(!m_live);
    m_key->setEnabled(!m_live);

    QFormLayout *f2;
    v->addWidget(card(w, &f2, "Multistream (Second RTMP Output)", "Sends a parallel RTMP stream to a second platform (e.g., Kick, YouTube, Twitch) using either the main 9:16 canvas (shared NVENC) or the horizontal 16:9 Dual Canvas (dedicated zero-copy NVENC)."));
    m_secondEnabled = track(new QCheckBox("Enable second parallel output"));
    m_secondEnabled->setChecked(m_s["secondStreamEnabled"].toBool());
    m_secondName = track(new QLineEdit(m_s["secondStreamName"].toString("Second Channel")));
    m_secondName->setPlaceholderText("e.g. Kick / YouTube");
    m_secondServer = track(new QLineEdit(m_s["secondServerUrl"].toString()));
    m_secondServer->setPlaceholderText("rtmps://second-server-address/app");
    auto *keyRow2 = new QHBoxLayout();
    m_secondKey = track(new QLineEdit(m_s["secondStreamKey"].toString()));
    m_secondKey->setEchoMode(QLineEdit::Password);
    m_secondKey->setPlaceholderText("second stream key");
    auto *show2 = new QPushButton("Show");
    show2->setCheckable(true);
    connect(show2, &QPushButton::toggled, this, [this, show2](bool on) {
        m_secondKey->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        show2->setText(on ? "Hide" : "Show");
    });
    keyRow2->addWidget(m_secondKey, 1);
    keyRow2->addWidget(show2);
    m_secondCanvas = track(new QComboBox);
    m_secondCanvas->addItem("Pionowy 9:16 (główny — współdzielony NVENC)", "vertical");
    m_secondCanvas->addItem("Poziomy 16:9 (Dual Canvas — osobny NVENC)", "horizontal");
    m_secondCanvas->setCurrentIndex(m_s["secondStreamCanvas"].toString("vertical").compare("horizontal", Qt::CaseInsensitive) == 0 ? 1 : 0);
    m_secondBitrate = track(new PaddedSpinBox);
    m_secondBitrate->setRange(0, 20000);
    m_secondBitrate->setSingleStep(500);
    m_secondBitrate->setSuffix(" kbps");
    m_secondBitrate->setSpecialValueText("Same as main video bitrate");
    m_secondBitrate->setValue(m_s["secondStreamVideoBitrateKbps"].toInt(0));
    f2->addRow(m_secondEnabled);
    f2->addRow("Output Name", m_secondName);
    f2->addRow("RTMP Server", m_secondServer);
    f2->addRow("Stream Key", keyRow2);
    f2->addRow("Canvas", m_secondCanvas);
    f2->addRow("Video Bitrate", m_secondBitrate);
    auto updateSecondEnabled = [this] {
        const bool e = m_secondEnabled->isChecked() && !m_live;
        const bool isHoriz = m_secondCanvas->currentData().toString() == "horizontal";
        m_secondName->setEnabled(e);
        m_secondServer->setEnabled(e);
        m_secondKey->setEnabled(e);
        m_secondCanvas->setEnabled(e);
        m_secondBitrate->setEnabled(e && isHoriz);
    };
    connect(m_secondEnabled, &QCheckBox::toggled, this, [updateSecondEnabled](bool) { updateSecondEnabled(); });
    connect(m_secondCanvas, &QComboBox::currentIndexChanged, this, [updateSecondEnabled](int) { updateSecondEnabled(); });
    m_secondEnabled->setEnabled(!m_live);
    updateSecondEnabled();

    // ---------- TikTok LIVE Native Account (QR + LIVE Studio Import) ----------
    QFormLayout *ttForm;
    v->addWidget(card(w, &ttForm, "Konto TikTok LIVE (QR / LIVE Studio)",
        "Zaloguj się bezpośrednio kodem QR w aplikacji TikTok lub zaimportuj aktywną sesję z TikTok LIVE Studio. Sesja jest szyfrowana lokalnie (Windows DPAPI)."));

    auto *ttAccountLabel = new QLabel("Sprawdzanie statusu konta…");
    ttAccountLabel->setTextFormat(Qt::PlainText);
    ttAccountLabel->setWordWrap(true);
    ttAccountLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    ttAccountLabel->setStyleSheet("color: #e2e8f0; font-weight: 500;");

    auto *ttStatusLabel = new QLabel("");
    ttStatusLabel->setTextFormat(Qt::PlainText);
    ttStatusLabel->setWordWrap(true);
    ttStatusLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    ttStatusLabel->setStyleSheet("color: #94a3b8;");

    auto *qrImageLabel = new QLabel;
    qrImageLabel->setAlignment(Qt::AlignCenter);
    qrImageLabel->setFixedSize(224, 224);
    qrImageLabel->setStyleSheet("background: #ffffff; border-radius: 8px; padding: 6px;");
    qrImageLabel->setVisible(false);

    auto *btnQr = new QPushButton("Zaloguj przez kod QR");
    auto *btnQrCancel = new QPushButton("Anuluj QR");
    btnQrCancel->setVisible(false);
    auto *btnImport = new QPushButton("Importuj z LIVE Studio");
    auto *btnCheckLive = new QPushButton("Sprawdź dostęp LIVE");
    auto *btnLogout = new QPushButton("Wyloguj");

    auto *ttBtnRow = new QHBoxLayout;
    ttBtnRow->addWidget(btnQr);
    ttBtnRow->addWidget(btnQrCancel);
    ttBtnRow->addWidget(btnImport);
    ttBtnRow->addWidget(btnCheckLive);
    ttBtnRow->addWidget(btnLogout);
    ttBtnRow->addStretch();

    ttForm->addRow("Konto", ttAccountLabel);
    ttForm->addRow(ttBtnRow);
    ttForm->addRow("", qrImageLabel);
    ttForm->addRow("", ttStatusLabel);

    // Optional advanced signer fields (collapsed by default — not needed for QR login)
    auto *advToggle = new QCheckBox("Zaawansowane: zewnętrzny signer API (opcjonalne)");
    ttForm->addRow("", advToggle);

    auto *advBox = new QWidget;
    auto *advForm = new QFormLayout(advBox);
    advForm->setContentsMargins(0, 4, 0, 0);
    m_signerKey = track(new QLineEdit(m_s["tikTokSignerKey"].toString()));
    m_signerKey->setEchoMode(QLineEdit::Password);
    m_signerKey->setPlaceholderText("Opcjonalny klucz X-RapidAPI-Key");
    auto *signerRow = new QHBoxLayout;
    signerRow->addWidget(m_signerKey, 1);
    auto *showSigner = new QToolButton;
    showSigner->setText("Pokaż");
    showSigner->setCheckable(true);
    connect(showSigner, &QToolButton::toggled, m_signerKey, [this, showSigner](bool on) {
        m_signerKey->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        showSigner->setText(on ? "Ukryj" : "Pokaż");
    });
    signerRow->addWidget(showSigner);
    advForm->addRow("Klucz Signera", signerRow);

    const QString defaultSignerUrl = QStringLiteral("https://tiktok-live-studio-api-signer1.p.rapidapi.com/");
    m_signerUrl = track(new QLineEdit(m_s["tikTokSignerUrl"].toString(defaultSignerUrl)));
    m_signerUrl->setPlaceholderText(defaultSignerUrl);
    advForm->addRow("URL Signera", m_signerUrl);

    advBox->setVisible(false);
    connect(advToggle, &QCheckBox::toggled, advBox, &QWidget::setVisible);
    ttForm->addRow(advBox);

    auto *qrTimer = new QTimer(w);
    auto qrRendered = std::make_shared<QString>();

    auto refreshTikTokAccount = [ttAccountLabel, btnCheckLive, btnLogout, btnQr, btnImport, qrTimer] {
        const auto info = EngineHost::instance().callObj("tiktokAccountStatus");
        const auto acct = info["account"].toObject();
        const bool loggedIn = acct["loggedIn"].toBool();
        const bool qrActive = qrTimer->isActive();
        if (loggedIn) {
            const QString name = acct["displayName"].toString();
            const QString src = acct["source"].toString() == "live_studio" ? "LIVE Studio" : "QR";
            const QString reg = acct["region"].toString();
            QString text = QString("Zalogowano: %1 (sesja: %2)").arg(name.isEmpty() ? acct["userId"].toString() : name, src);
            if (!reg.isEmpty()) text += " · region: " + reg;
            ttAccountLabel->setText(text);
        } else {
            ttAccountLabel->setText("Nie zalogowano.");
        }
        btnCheckLive->setEnabled(loggedIn && !qrActive);
        btnLogout->setVisible(loggedIn);
        btnQr->setEnabled(!qrActive);
        btnImport->setEnabled(!qrActive);
    };

    auto stopQrUi = [qrTimer, qrImageLabel, btnQrCancel, qrRendered, refreshTikTokAccount] {
        qrTimer->stop();
        qrImageLabel->clear();
        qrImageLabel->setVisible(false);
        btnQrCancel->setVisible(false);
        qrRendered->clear();
        refreshTikTokAccount();
    };

    connect(qrTimer, &QTimer::timeout, w, [ttStatusLabel, qrImageLabel, qrRendered, stopQrUi] {
        const auto st = EngineHost::instance().callObj("tiktokQrPoll");
        const QString status = st["status"].toString();
        const QString text = st["statusText"].toString();
        if (!text.isEmpty()) ttStatusLabel->setText(text);

        const QString b64 = st["qrcodeB64"].toString();
        if (!b64.isEmpty() && b64 != *qrRendered) {
            QPixmap px;
            if (px.loadFromData(QByteArray::fromBase64(b64.toLatin1()))) {
                qrImageLabel->setPixmap(px.scaled(210, 210, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                qrImageLabel->setVisible(true);
                *qrRendered = b64;
            }
        }

        if (status == "confirmed" || status == "expired" || status == "error" || status == "idle") {
            if (status == "error" && st.contains("error"))
                ttStatusLabel->setText("Błąd: " + st["error"].toString());
            stopQrUi();
        }
    });

    connect(btnQr, &QPushButton::clicked, w, [this, ttStatusLabel, btnQrCancel, qrTimer, qrRendered, refreshTikTokAccount] {
        const auto res = EngineHost::instance().callObj("tiktokQrBegin", {
            {"signerKey", m_signerKey->text().trimmed()},
            {"signerUrl", m_signerUrl->text().trimmed()},
        });
        if (res.contains("error")) {
            ttStatusLabel->setText("Błąd: " + res["error"].toString());
            return;
        }
        qrRendered->clear();
        ttStatusLabel->setText(res["statusText"].toString("Generowanie kodu QR…"));
        btnQrCancel->setVisible(true);
        qrTimer->start(1000);
        refreshTikTokAccount();
    });

    connect(btnQrCancel, &QPushButton::clicked, w, [ttStatusLabel, stopQrUi] {
        EngineHost::instance().callObj("tiktokQrCancel");
        ttStatusLabel->setText("Anulowano logowanie QR.");
        stopQrUi();
    });

    connect(btnImport, &QPushButton::clicked, w, [ttStatusLabel, refreshTikTokAccount] {
        const auto res = EngineHost::instance().callObj("tiktokImportStudio");
        if (res.contains("error")) {
            ttStatusLabel->setText("Błąd importu: " + res["error"].toString());
        } else {
            const auto acct = res["account"].toObject();
            ttStatusLabel->setText("Zaimportowano sesję LIVE Studio: " + acct["displayName"].toString());
        }
        refreshTikTokAccount();
    });

    connect(btnLogout, &QPushButton::clicked, w, [ttStatusLabel, stopQrUi] {
        EngineHost::instance().callObj("tiktokLogout");
        ttStatusLabel->setText("Wylogowano z konta TikTok.");
        stopQrUi();
    });

    connect(btnCheckLive, &QPushButton::clicked, w, [this, w, btnCheckLive, ttStatusLabel] {
        btnCheckLive->setEnabled(false);
        ttStatusLabel->setText("Sprawdzanie webcast/room/create_info/…");
        const QString sk = m_signerKey->text().trimmed();
        const QString su = m_signerUrl->text().trimmed();
        QPointer<QWidget> guard(w);
        auto *th = QThread::create([sk, su, guard, btnCheckLive, ttStatusLabel] {
            const auto res = EngineHost::instance().callObj("tiktokCheckCreateInfo", {
                {"signerKey", sk},
                {"signerUrl", su},
            });
            if (!guard) return;
            QMetaObject::invokeMethod(guard, [res, guard, btnCheckLive, ttStatusLabel] {
                if (!guard) return;
                btnCheckLive->setEnabled(true);
                if (res["ok"].toBool())
                    ttStatusLabel->setText("OK: " + res["message"].toString());
                else
                    ttStatusLabel->setText("Błąd: " + res["error"].toString("Nieznany błąd create_info."));
            }, Qt::QueuedConnection);
        });
        connect(th, &QThread::finished, th, &QObject::deleteLater);
        th->start();
    });

    connect(this, &QDialog::finished, w, [qrTimer] {
        if (qrTimer->isActive()) {
            qrTimer->stop();
            EngineHost::instance().callObj("tiktokQrCancel");
        }
    });
    refreshTikTokAccount();

    QFormLayout *loginForm;
    v->addWidget(card(w, &loginForm, "TikTok · Sandbox", "Sign in via browser to verify connection with a Sandbox test account."));
    auto *login = new QPushButton("Sign in with TikTok");
    auto *configure = new QPushButton("Sandbox Credentials");
    auto *clear = new QPushButton;
    auto *status = hint("");
    status->setTextFormat(Qt::PlainText);
    auto *row = new QHBoxLayout;
    row->addWidget(login);
    row->addWidget(clear);
    row->addWidget(configure);
    row->addStretch();
    loginForm->addRow(row);
    loginForm->addRow(status);

    auto *loginTimer = new QTimer(w);
    auto *browser = new QProcess(w);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("TIKSTREAM_TIKTOK_SANDBOX_KEY");
    environment.remove("TIKSTREAM_TIKTOK_SANDBOX_SECRET");
    browser->setProcessEnvironment(environment);
    // Isolated profile allows closing only the window opened by TikStream.
    auto profile = std::make_shared<std::unique_ptr<QTemporaryDir>>();
    auto closeBrowser = [browser] {
        if (browser->state() == QProcess::NotRunning) return;
        const auto pid = browser->processId();
        browser->terminate();
        QTimer::singleShot(1200, browser, [browser, pid] {
            if (pid != 0 && browser->processId() == pid) browser->kill();
        });
    };
    auto refresh = [login, clear, configure, status, loginTimer, closeBrowser] {
        const auto info = EngineHost::instance().callObj("tiktokLoginStatus");
        const auto name = info["name"].toString();
        const bool pending = info["pending"].toBool();
        if (pending && !loginTimer->isActive()) loginTimer->start(500);
        if (!pending) {
            loginTimer->stop();
            closeBrowser();
        }
        login->setEnabled(!pending && name.isEmpty());
        configure->setEnabled(!pending);
        clear->setVisible(pending || !name.isEmpty());
        clear->setText(pending ? "Cancel" : "Clear Profile");
        status->setText(pending ? "Complete sign-in in your browser." :
            name.isEmpty() ? info["error"].toString() : "TikTok Profile: " + name);
    };
    connect(loginTimer, &QTimer::timeout, w, refresh);
    auto configureLogin = [this, refresh, status] {
        QDialog dialog(this);
        dialog.setWindowTitle("TikTok Sandbox Credentials");
        auto *form = new QFormLayout(&dialog);
        auto *key = new QLineEdit;
        auto *secret = new QLineEdit;
        secret->setEchoMode(QLineEdit::Password);
        form->addRow("Client key", key);
        form->addRow("Client secret", secret);
        form->addRow(hint("Use credentials from the Sandbox tab. They are kept in memory only until TikStream closes."));
        auto *buttons = new QDialogButtonBox(&dialog);
        auto *ok = buttons->addButton("Save", QDialogButtonBox::AcceptRole);
        buttons->addButton("Cancel", QDialogButtonBox::RejectRole);
        ok->setEnabled(false);
        auto validate = [key, secret, ok] { ok->setEnabled(!key->text().trimmed().isEmpty() && !secret->text().trimmed().isEmpty()); };
        connect(key, &QLineEdit::textChanged, &dialog, validate);
        connect(secret, &QLineEdit::textChanged, &dialog, validate);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        form->addRow(buttons);
        if (dialog.exec() != QDialog::Accepted) return false;
        const auto result = EngineHost::instance().callObj("configureTikTokSandbox",
            {{"key", key->text()}, {"secret", secret->text()}});
        secret->clear();
        refresh();
        if (result.contains("error")) status->setText(result["error"].toString());
        return result["ok"].toBool();
    };
    connect(configure, &QPushButton::clicked, w, configureLogin);
    connect(login, &QPushButton::clicked, w, [refresh, status, configureLogin, browser, profile] {
        if (browser->state() != QProcess::NotRunning) return;
        const auto program = loginBrowser();
        if (program.isEmpty()) {
            status->setText("Chrome, Edge, or Brave is required for the isolated login window.");
            return;
        }
        auto &host = EngineHost::instance();
        auto result = host.callObj("beginTikTokLogin");
        if (result["needsCredentials"].toBool()) {
            if (!configureLogin()) return;
            result = host.callObj("beginTikTokLogin");
        }
        if (result.contains("error")) {
            status->setText(result["error"].toString());
            return;
        }
        *profile = std::make_unique<QTemporaryDir>();
        if (!(*profile)->isValid()) {
            host.callObj("clearTikTokLogin");
            refresh();
            status->setText("Failed to create temporary browser profile.");
            return;
        }
        browser->start(program, {"--user-data-dir=" + (*profile)->path(), "--incognito",
                                 "--no-first-run", "--no-default-browser-check",
                                 "--app=" + result["url"].toString()});
        refresh();
    });
    connect(browser, &QProcess::errorOccurred, w, [profile, status, refresh](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        EngineHost::instance().callObj("clearTikTokLogin");
        profile->reset();
        refresh();
        status->setText("Failed to open the login window.");
    });
    connect(browser, &QProcess::finished, w, [this, profile, refresh, status] {
        profile->reset();
        auto &host = EngineHost::instance();
        const bool wasPending = host.callObj("tiktokLoginStatus")["pending"].toBool();
        if (wasPending) host.callObj("clearTikTokLogin");
        refresh();
        if (wasPending) status->setText("Login window was closed.");
        raise();
        activateWindow();
    });
    connect(this, &QDialog::finished, w, [browser] {
        if (browser->state() == QProcess::NotRunning) return;
        EngineHost::instance().callObj("clearTikTokLogin");
        browser->terminate();
        if (!browser->waitForFinished(500)) {
            browser->kill();
            browser->waitForFinished(500);
        }
    });
    connect(clear, &QPushButton::clicked, w, [refresh] {
        EngineHost::instance().callObj("clearTikTokLogin");
        refresh();
    });
    refresh();
    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageOutput()
{
    QVBoxLayout *v;
    auto *w = page(&v);

    QFormLayout *f;
    v->addWidget(card(w, &f, "Video (NVIDIA NVENC H.264)", "Hardware encoding on the GPU's NVENC engine — frames never leave VRAM."));
    f->addRow("Rate Control", value("Constant Bitrate (CBR)"));
    m_bitrate = track(new PaddedSpinBox);
    m_bitrate->setRange(1000, 20000);
    m_bitrate->setSingleStep(500);
    m_bitrate->setSuffix(" kbps");
    m_bitrate->setValue(m_s["videoBitrateKbps"].toInt(6000));
    f->addRow("Bitrate", m_bitrate);
    m_keyframe = track(new PaddedSpinBox);
    m_keyframe->setRange(1, 10);
    m_keyframe->setSuffix(" s");
    m_keyframe->setValue(m_s["keyframeSec"].toInt(2));
    f->addRow("Keyframe Interval", m_keyframe);
    m_preset = track(new QComboBox);
    m_preset->addItems({"P1: Fastest (lowest quality)", "P2: Faster", "P3: Fast", "P4: Medium",
                        "P5: Slow (good quality)", "P6: Slower", "P7: Slowest (best quality)"});
    m_preset->setCurrentIndex(std::clamp(m_s["nvencPreset"].toString("p5").mid(1).toInt(), 1, 7) - 1);
    f->addRow("Preset", m_preset);
    m_profile = track(new QComboBox);
    m_profile->addItem("high (recommended)", "high");
    m_profile->addItem("main", "main");
    m_profile->setCurrentIndex(m_s["nvencProfile"].toString("high") == "main" ? 1 : 0);
    f->addRow("Profile", m_profile);
    m_bframes = track(new PaddedSpinBox);
    m_bframes->setRange(0, 4);
    m_bframes->setValue(m_s["bFrames"].toInt(2));
    f->addRow("B-frames", m_bframes);
    m_aq = track(new QCheckBox("Adaptive Quantization (better quality in dark scenes)"));
    m_aq->setChecked(m_s["spatialAq"].toBool(true));
    m_lookahead = track(new QCheckBox("Look-ahead (better bitrate distribution, +latency)"));
    m_lookahead->setChecked(m_s["lookAhead"].toBool());
    m_zeroFpsImpact = track(new QCheckBox("Zero FPS Impact Mode (1-Pass, no AQ/Look-ahead — zero CUDA contention)"));
    m_zeroFpsImpact->setChecked(m_s["nvencZeroFpsImpact"].toBool(false));
    auto updateZeroFps = [this](bool on) {
        m_aq->setEnabled(!m_live && !on);
        m_lookahead->setEnabled(!m_live && !on);
    };
    connect(m_zeroFpsImpact, &QCheckBox::toggled, this, updateZeroFps);
    f->addRow("", m_zeroFpsImpact);
    f->addRow("", m_aq);
    f->addRow("", m_lookahead);
    f->addRow("", hint("Zero FPS Impact disables CUDA-based NVENC features (AQ, Look-ahead, 2-Pass), protecting game FPS at 98–100% GPU load."));

    QFormLayout *fa;
    v->addWidget(card(w, &fa, "Audio"));
    fa->addRow("Encoder", value("AAC-LC • 48 kHz • stereo"));
    m_audioBitrate = track(new QComboBox);
    for (int b : {128, 160, 192, 256, 320}) m_audioBitrate->addItem(QString("%1 kbps").arg(b), b);
    m_audioBitrate->setCurrentIndex(std::max(0, m_audioBitrate->findData(m_s["audioBitrateKbps"].toInt(160))));
    fa->addRow("Bitrate", m_audioBitrate);

    QFormLayout *fr;
    v->addWidget(card(w, &fr, "Recording", "Recording shares the same encoder as streaming — no extra overhead."));
    auto *row = new QHBoxLayout();
    m_folder = track(new QLineEdit(m_s["recordFolder"].toString()));
    auto *browse = new QPushButton("Browse");
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, "Recording Folder", m_folder->text());
        if (!d.isEmpty()) m_folder->setText(QDir::toNativeSeparators(d));
    });
    row->addWidget(m_folder, 1);
    row->addWidget(browse);
    fr->addRow("Folder", row);
    m_recFormat = track(new QComboBox);
    m_recFormat->addItem("Matroska (.mkv) — crash-resistant", "mkv");
    m_recFormat->addItem("MP4 (.mp4) — fragmented, ready for editing", "mp4");
    m_recFormat->setCurrentIndex(m_s["recordFormat"].toString("mkv") == "mp4" ? 1 : 0);
    fr->addRow("Format", m_recFormat);
    m_recCodec = track(new QComboBox);
    m_recCodec->addItem("H.264 NVENC (shared with stream — zero extra GPU load)", "h264");
    m_recCodec->addItem("HEVC / H.265 NVENC (better compression)", "hevc");
    m_recCodec->addItem("AV1 NVENC (RTX 40xx+ — best quality per bitrate)", "av1");
    m_recCodec->setCurrentIndex(std::max(0, m_recCodec->findData(m_s["recordCodec"].toString("h264"))));
    fr->addRow("Recording Codec", m_recCodec);
    m_multiTrack = track(new QCheckBox("Multi-track audio (MKV only — Track 1: Full Mix, Tracks 2+: separate audio sources)"));
    m_multiTrack->setChecked(m_s["multiTrackAudio"].toBool(false));
    auto updateMultiTrack = [this] {
        m_multiTrack->setEnabled(!m_live && m_recFormat->currentData().toString() == "mkv");
    };
    connect(m_recFormat, &QComboBox::currentIndexChanged, this, updateMultiTrack);
    fr->addRow("", m_multiTrack);

    QFormLayout *fb;
    v->addWidget(card(w, &fb, "Replay Buffer", "Keeps the last N seconds of encoded video and audio in RAM with zero extra encoding overhead."));
    m_replaySec = track(new PaddedSpinBox);
    m_replaySec->setRange(10, 120);
    m_replaySec->setSingleStep(5);
    m_replaySec->setSuffix(" s");
    m_replaySec->setValue(m_s["replayBufferSec"].toInt(30));
    fb->addRow("Buffer Length", m_replaySec);
    fb->addRow("", hint("Use the Controls dock or Hotkeys to start/stop the replay buffer and save instant clips to your recording folder."));

    for (QWidget *x : std::initializer_list<QWidget *>{m_bitrate, m_keyframe, m_preset, m_profile, m_bframes, m_zeroFpsImpact, m_aq, m_lookahead, m_audioBitrate, m_recFormat, m_recCodec, m_replaySec})
        x->setEnabled(!m_live);
    updateMultiTrack();
    if (m_zeroFpsImpact->isChecked()) {
        m_aq->setEnabled(false);
        m_lookahead->setEnabled(false);
    }
    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageVideo()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Video", "Canvas size and frame rate apply to preview, streaming, and recording."));
    auto *preset = new QComboBox;
    preset->addItem("Custom");
    for (const auto &size : {QSize(1920, 1080), QSize(1280, 720), QSize(1080, 1920), QSize(720, 1280)})
        preset->addItem(QString("%1 × %2").arg(size.width()).arg(size.height()), size);
    f->addRow("Resolution", preset);

    m_videoWidth = track(new PaddedSpinBox);
    m_videoHeight = track(new PaddedSpinBox);
    for (auto *field : {m_videoWidth, m_videoHeight}) {
        field->setRange(128, 4096);
        field->setSingleStep(2);
        field->setSuffix(" px");
        connect(field, &QSpinBox::editingFinished, this, [field] { field->setValue(field->value() & ~1); });
    }
    m_videoWidth->setValue(m_s["width"].toInt(1080));
    m_videoHeight->setValue(m_s["height"].toInt(1920));
    f->addRow("Width", m_videoWidth);
    f->addRow("Height", m_videoHeight);

    auto *aspect = value("");
    f->addRow("Aspect Ratio", aspect);
    auto updateSize = [this, preset, aspect] {
        const QSize size(m_videoWidth->value(), m_videoHeight->value());
        const int divisor = std::gcd(size.width(), size.height());
        aspect->setText(QString("%1:%2").arg(size.width() / divisor).arg(size.height() / divisor));
        preset->setCurrentIndex(std::max(0, preset->findData(size)));
    };
    connect(m_videoWidth, &QSpinBox::valueChanged, this, updateSize);
    connect(m_videoHeight, &QSpinBox::valueChanged, this, updateSize);
    connect(preset, &QComboBox::activated, this, [this, preset](int index) {
        if (index == 0) return;
        const QSize size = preset->itemData(index).toSize();
        m_videoWidth->setValue(size.width());
        m_videoHeight->setValue(size.height());
    });
    updateSize();

    m_fps = track(new PaddedSpinBox);
    m_fps->setRange(1, 120);
    m_fps->setValue(m_s["fps"].toInt(60));
    f->addRow("Frames per second", m_fps);
    m_transitionMs = track(new PaddedSpinBox);
    m_transitionMs->setRange(0, 1500);
    m_transitionMs->setSingleStep(50);
    m_transitionMs->setSuffix(" ms");
    m_transitionMs->setValue(m_s["sceneTransitionMs"].toInt(250));
    f->addRow("Scene Transition (Fade)", m_transitionMs);
    f->addRow(hint("0 ms = instant cut. GPU crossfade runs directly on the canvas with zero extra CPU cost."));
    f->addRow(hint("NVENC requires even width and height. Odd values will be rounded down."));

    QFormLayout *fd;
    v->addWidget(card(w, &fd, "Dual-Canvas Recording (Horizontal + Vertical)", "Record a second resolution (e.g. 1920×1080 horizontal VOD) simultaneously while streaming vertical 9:16."));
    m_dualCanvas = track(new QCheckBox("Enable Dual-Canvas recording output"));
    m_dualCanvas->setChecked(m_s["dualCanvasEnabled"].toBool(false));
    fd->addRow("", m_dualCanvas);
    m_dualPreview = track(new QCheckBox("Show horizontal Dual-Canvas preview in detached side dock"));
    m_dualPreview->setChecked(m_s["dualCanvasPreviewEnabled"].toBool(true));
    fd->addRow("", m_dualPreview);
    m_dualRecordTarget = track(new QComboBox);
    m_dualRecordTarget->addItem("Horizontal only (Dual-Canvas)", "Horizontal");
    m_dualRecordTarget->addItem("Vertical only (main canvas)", "Vertical");
    m_dualRecordTarget->addItem("Both Vertical & Horizontal simultaneously", "Both");
    m_dualRecordTarget->setCurrentIndex(std::max(0, m_dualRecordTarget->findData(m_s["dualRecordTarget"].toString("Horizontal"))));
    fd->addRow("Record View", m_dualRecordTarget);
    auto *dualRow = new QHBoxLayout();
    m_dualW = track(new PaddedSpinBox);
    m_dualW->setRange(128, 4096); m_dualW->setSingleStep(2); m_dualW->setSuffix(" px"); m_dualW->setValue(m_s["dualCanvasWidth"].toInt(1920));
    m_dualH = track(new PaddedSpinBox);
    m_dualH->setRange(128, 4096); m_dualH->setSingleStep(2); m_dualH->setSuffix(" px"); m_dualH->setValue(m_s["dualCanvasHeight"].toInt(1080));
    dualRow->addWidget(m_dualW, 1);
    dualRow->addWidget(new QLabel("×"));
    dualRow->addWidget(m_dualH, 1);
    fd->addRow("Recording Canvas", dualRow);
    auto updateDual = [this] {
        const bool dualOn = m_dualCanvas->isChecked();
        const bool secondHoriz = m_secondEnabled && m_secondEnabled->isChecked()
            && m_secondCanvas && m_secondCanvas->currentData().toString() == "horizontal";
        const bool anyDual = dualOn || (m_secondEnabled && m_secondEnabled->isChecked());
        m_dualW->setEnabled(!m_live && (dualOn || secondHoriz));
        m_dualH->setEnabled(!m_live && (dualOn || secondHoriz));
        m_dualRecordTarget->setEnabled(!m_live && dualOn);
        m_dualPreview->setEnabled(anyDual);
    };
    connect(m_dualCanvas, &QCheckBox::toggled, this, [updateDual](bool) { updateDual(); });
    if (m_secondEnabled) connect(m_secondEnabled, &QCheckBox::toggled, this, [updateDual](bool) { updateDual(); });
    if (m_secondCanvas) connect(m_secondCanvas, &QComboBox::currentIndexChanged, this, [updateDual](int) { updateDual(); });
    m_dualCanvas->setEnabled(!m_live);
    updateDual();

    for (QWidget *field : std::initializer_list<QWidget *>{preset, m_videoWidth, m_videoHeight, m_fps})
        field->setEnabled(!m_live);
    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageAudio()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Global Audio Devices", "Desktop audio and microphone are active across all scenes. Add extra devices via \"Add Source\"."));
    f->addRow("Sample Rate", value("48 kHz • stereo"));

    auto fill = [this](QComboBox *cb, const QJsonArray &devs, const QJsonObject &src) {
        cb->addItem("Disabled", "off");
        cb->addItem("System default device", "");
        for (const auto &d : devs) cb->addItem(d.toObject()["name"].toString(), d.toObject()["id"].toString());
        if (src.isEmpty()) cb->setCurrentIndex(0);
        else cb->setCurrentIndex(std::max(1, cb->findData(src["deviceId"].toString())));
        track(cb);
    };
    const QJsonArray sources = m_s["sources"].toArray();
    m_desktopDev = new QComboBox;
    fill(m_desktopDev, m_devices["outputs"].toArray(), firstSourceOfType(sources, "AudioOutput"));
    f->addRow("Desktop Audio", m_desktopDev);
    m_micDev = new QComboBox;
    fill(m_micDev, m_devices["inputs"].toArray(), firstSourceOfType(sources, "AudioInput"));
    f->addRow("Microphone", m_micDev);

    // ---------- Centralized Smooth Auto-Ducking ----------
    QFormLayout *fd;
    v->addWidget(card(w, &fd, "Auto-Ducking (Płynne ściszanie pod głos)",
        "Automatycznie, łagodnie i naturalnie ścisza wybrane źródła dźwięku (np. Spotify, grę, dźwięk pulpitu), gdy mówisz przez wybrane urządzenie wejściowe."));

    m_duckEnabled = track(new QCheckBox("Włącz Auto-Ducking"));
    m_duckEnabled->setChecked(m_s.value("globalDuckingEnabled").toBool(false));
    fd->addRow("", m_duckEnabled);

    m_duckInputCombo = new QComboBox;
    m_duckInputCombo->addItem("Auto (aktywny mikrofon)", "");
    for (const auto &sv : sources) {
        const auto so = sv.toObject();
        if (so["type"].toString() == "AudioInput")
            m_duckInputCombo->addItem(themedIcon("mic"), "Źródło: " + so["name"].toString(), "src:" + so["id"].toString());
    }
    for (const auto &d : m_devices["inputs"].toArray()) {
        const auto dev = d.toObject();
        m_duckInputCombo->addItem(themedIcon("mic"), "Urządzenie: " + dev["name"].toString(), dev["id"].toString());
    }
    const QString curInput = m_s["globalDuckingInputDeviceId"].toString();
    const int inIdx = m_duckInputCombo->findData(curInput);
    m_duckInputCombo->setCurrentIndex(inIdx >= 0 ? inIdx : 0);
    track(m_duckInputCombo);
    fd->addRow("Urządzenie wejściowe", m_duckInputCombo);

    m_duckPresetCombo = new QComboBox;
    m_duckPresetCombo->addItem("— Wybierz preset (opcjonalnie) —", "");
    m_duckPresetCombo->addItem("Naturalny / Spokojny (Domyślny)", "natural");
    m_duckPresetCombo->addItem("Delikatny (Muzyka / Spotify w tle)", "gentle");
    m_duckPresetCombo->addItem("Podcast / Radio (wyraźne ściszenie)", "podcast");
    m_duckPresetCombo->addItem("Szybki (Gry / dynamiczna mowa)", "fast");
    fd->addRow("Preset charakteru", m_duckPresetCombo);

    // Live Mic Level + Gain Reduction preview meters
    auto *liveWrap = new QWidget;
    auto *liveGrid = new QVBoxLayout(liveWrap);
    liveGrid->setContentsMargins(0, 2, 0, 2);
    liveGrid->setSpacing(4);
    auto makeMeterRow = [](const QString &cap, QProgressBar *&bar, QLabel *&lbl, const QString &chunkColor) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto *c = new QLabel(cap);
        c->setFixedWidth(92);
        c->setObjectName("hint");
        bar = new QProgressBar;
        bar->setTextVisible(false);
        bar->setFixedHeight(10);
        bar->setRange(0, 600);
        bar->setValue(0);
        bar->setStyleSheet(QStringLiteral(
            "QProgressBar { background: #14151c; border: 1px solid #2b2e3c; border-radius: 5px; }"
            "QProgressBar::chunk { background: %1; border-radius: 4px; }").arg(chunkColor));
        lbl = new QLabel("-inf dB");
        lbl->setFixedWidth(98);
        lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        lbl->setObjectName("hint");
        row->addWidget(c);
        row->addWidget(bar, 1);
        row->addWidget(lbl);
        return row;
    };
    liveGrid->addLayout(makeMeterRow("Głos (mikrofon)", m_duckMicBar, m_duckMicLabel, "#25f4ee"));
    liveGrid->addLayout(makeMeterRow("Ściszenie", m_duckGrBar, m_duckGrLabel, "#fe2c55"));
    m_duckGrBar->setRange(0, 360);
    m_duckGrLabel->setText("0.0 dB");
    fd->addRow("Podgląd na żywo", liveWrap);

    // Checkable Audio Sources list (include/exclude which sources are ducked)
    auto *targetsWrap = new QWidget;
    auto *tv = new QVBoxLayout(targetsWrap);
    tv->setContentsMargins(0, 0, 0, 0);
    tv->setSpacing(6);

    m_duckTargetsList = new QListWidget;
    m_duckTargetsList->setMinimumHeight(125);
    m_duckTargetsList->setMaximumHeight(200);
    const bool targetsConfigured = m_s.value("globalDuckingTargetsConfigured").toBool(false);
    m_duckTargetsTouched = targetsConfigured;
    QSet<QString> savedTargets;
    for (const auto &tvItem : m_s.value("globalDuckingTargetIds").toArray())
        savedTargets.insert(tvItem.toString());

    auto addTargetRow = [&](const QString &id, const QString &label, const QString &iconName, bool defaultOn) {
        auto *it = new QListWidgetItem(themedIcon(iconName), label, m_duckTargetsList);
        it->setData(Qt::UserRole, id);
        it->setData(Qt::UserRole + 1, defaultOn);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        const bool checked = targetsConfigured ? savedTargets.contains(id) : defaultOn;
        it->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        it->setSizeHint(QSize(0, 28));
    };

    for (const auto &sv : sources) {
        const auto so = sv.toObject();
        const QString t = so["type"].toString();
        const QString id = so["id"].toString();
        if (t == "AudioInput") continue;
        if (t == "AudioApplication" || t == "AudioOutput" || t == "Media" || t == "Browser") {
            QString label = so["name"].toString();
            if (t == "AudioApplication") {
                const QString app = so["deviceId"].toString();
                if (!app.isEmpty() && !label.contains(app, Qt::CaseInsensitive))
                    label += " (" + app + ")";
                else
                    label += " (Aplikacja)";
            } else if (t == "AudioOutput") {
                label += " (Wyjście / Pulpit)";
            } else if (t == "Media") {
                label += " (Media)";
            } else if (t == "Browser") {
                label += " (Przeglądarka)";
            }
            addTargetRow(id, label, sourceTypeInfo(t).icon, true);
        } else if (t == "AlertBox") {
            addTargetRow(id, so["name"].toString() + " (Alerty)", "broadcast", false);
        }
    }
    addTargetRow("__soundboard__", "Soundboard", "speaker", false);
    addTargetRow("__tts__", "Wbudowany TTS", "text", false);

    connect(m_duckTargetsList, &QListWidget::itemChanged, this, [this] {
        m_duckTargetsTouched = true;
        markDirty();
    });
    tv->addWidget(m_duckTargetsList);

    auto *tBtns = new QHBoxLayout;
    tBtns->setContentsMargins(0, 0, 0, 0);
    tBtns->setSpacing(6);
    auto *btnAll = new QPushButton("Zaznacz wszystkie");
    auto *btnMusicGames = new QPushButton("Muzyka i gry");
    auto *btnNone = new QPushButton("Odznacz wszystkie");
    for (auto *b : {btnAll, btnMusicGames, btnNone}) {
        b->setCursor(Qt::PointingHandCursor);
        tBtns->addWidget(b);
    }
    tBtns->addStretch(1);
    connect(btnAll, &QPushButton::clicked, this, [this] {
        QSignalBlocker b(m_duckTargetsList);
        for (int i = 0; i < m_duckTargetsList->count(); ++i)
            m_duckTargetsList->item(i)->setCheckState(Qt::Checked);
        m_duckTargetsTouched = true;
        markDirty();
    });
    connect(btnMusicGames, &QPushButton::clicked, this, [this] {
        QSignalBlocker b(m_duckTargetsList);
        for (int i = 0; i < m_duckTargetsList->count(); ++i) {
            auto *it = m_duckTargetsList->item(i);
            it->setCheckState(it->data(Qt::UserRole + 1).toBool() ? Qt::Checked : Qt::Unchecked);
        }
        m_duckTargetsTouched = true;
        markDirty();
    });
    connect(btnNone, &QPushButton::clicked, this, [this] {
        QSignalBlocker b(m_duckTargetsList);
        for (int i = 0; i < m_duckTargetsList->count(); ++i)
            m_duckTargetsList->item(i)->setCheckState(Qt::Unchecked);
        m_duckTargetsTouched = true;
        markDirty();
    });
    tv->addLayout(tBtns);
    tv->addWidget(hint("Zaznacz źródła, które mają się ściszać podczas mówienia (np. Spotify, gra, Desktop Audio), i odznacz te, które mają pozostać bez zmian (np. Discord)."));
    fd->addRow("Podatne źródła", targetsWrap);

    auto makeSliderSpin = [&](int minV, int maxV, int step, int val, const QString &suffix, QSpinBox *&outSpin) -> QWidget * {
        auto *wrap = new QWidget;
        auto *row = new QHBoxLayout(wrap);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto *sl = new QSlider(Qt::Horizontal);
        sl->setRange(minV, maxV);
        sl->setSingleStep(step);
        sl->setValue(std::clamp(val, minV, maxV));
        auto *sp = new PaddedSpinBox;
        sp->setRange(minV, maxV);
        sp->setSingleStep(step);
        sp->setSuffix(suffix);
        sp->setFixedWidth(96);
        sp->setValue(sl->value());
        row->addWidget(sl, 1);
        row->addWidget(sp);
        connect(sl, &QSlider::valueChanged, this, [this, sp](int x) {
            if (sp->value() != x) { QSignalBlocker b(sp); sp->setValue(x); }
            markDirty();
        });
        connect(sp, &QSpinBox::valueChanged, this, [this, sl](int x) {
            if (sl->value() != x) { QSignalBlocker b(sl); sl->setValue(x); }
            markDirty();
        });
        outSpin = sp;
        return wrap;
    };

    fd->addRow("Poziom ściszenia", makeSliderSpin(-36, 0, 1, qRound(m_s.value("globalDuckingAmountDb").toDouble(-10.0)), " dB", m_duckAmount));
    fd->addRow("Próg głosu", makeSliderSpin(-60, 0, 1, qRound(m_s.value("globalDuckingThresholdDb").toDouble(-34.0)), " dB", m_duckThreshold));
    fd->addRow("Miękkie kolano (Knee)", makeSliderSpin(0, 18, 1, qRound(m_s.value("globalDuckingKneeDb").toDouble(6.0)), " dB", m_duckKnee));
    fd->addRow("Histereza", makeSliderSpin(0, 10, 1, qRound(m_s.value("globalDuckingHysteresisDb").toDouble(3.0)), " dB", m_duckHysteresis));
    fd->addRow("Opóźnienie startu (Delay)", makeSliderSpin(0, 300, 5, m_s.value("globalDuckingTriggerDelayMs").toInt(20), " ms", m_duckTriggerDelay));
    fd->addRow("Atak (czas ściszania)", makeSliderSpin(10, 1000, 10, m_s.value("globalDuckingAttackMs").toInt(140), " ms", m_duckAttack));
    fd->addRow("Podtrzymanie (Hold)", makeSliderSpin(0, 2500, 25, m_s.value("globalDuckingHoldMs").toInt(400), " ms", m_duckHold));
    fd->addRow("Powrót (Release)", makeSliderSpin(100, 3000, 50, m_s.value("globalDuckingReleaseMs").toInt(900), " ms", m_duckRelease));

    m_duckSmoothCurve = track(new QCheckBox("Płynna krzywa S-curve (naturalne, spokojne wejście i powrót głośności w skali dB)"));
    m_duckSmoothCurve->setChecked(m_s.value("globalDuckingSmoothCurve").toBool(true));
    fd->addRow("", m_duckSmoothCurve);
    fd->addRow("", hint("Wskazówka: wyższy Attack (120–220 ms), Hold (350–500 ms), Release (800–1200 ms) i Soft Knee (6–8 dB) sprawiają, że Spotify i gra wyciszają się miękko, bez gwałtownego „pompowania”. Kliknij Apply, aby od razu przetestować na żywo."));

    connect(m_duckPresetCombo, &QComboBox::currentIndexChanged, this, [this] {
        const QString p = m_duckPresetCombo->currentData().toString();
        if (p.isEmpty()) return;
        if (p == "natural") {
            m_duckAmount->setValue(-10); m_duckThreshold->setValue(-34); m_duckKnee->setValue(6); m_duckHysteresis->setValue(3);
            m_duckTriggerDelay->setValue(20); m_duckAttack->setValue(140); m_duckHold->setValue(400); m_duckRelease->setValue(900);
            m_duckSmoothCurve->setChecked(true);
        } else if (p == "gentle") {
            m_duckAmount->setValue(-7); m_duckThreshold->setValue(-32); m_duckKnee->setValue(8); m_duckHysteresis->setValue(3);
            m_duckTriggerDelay->setValue(30); m_duckAttack->setValue(220); m_duckHold->setValue(500); m_duckRelease->setValue(1200);
            m_duckSmoothCurve->setChecked(true);
        } else if (p == "podcast") {
            m_duckAmount->setValue(-14); m_duckThreshold->setValue(-36); m_duckKnee->setValue(5); m_duckHysteresis->setValue(3);
            m_duckTriggerDelay->setValue(10); m_duckAttack->setValue(90); m_duckHold->setValue(350); m_duckRelease->setValue(750);
            m_duckSmoothCurve->setChecked(true);
        } else if (p == "fast") {
            m_duckAmount->setValue(-12); m_duckThreshold->setValue(-30); m_duckKnee->setValue(3); m_duckHysteresis->setValue(2);
            m_duckTriggerDelay->setValue(0); m_duckAttack->setValue(45); m_duckHold->setValue(250); m_duckRelease->setValue(500);
            m_duckSmoothCurve->setChecked(true);
        }
        markDirty();
    });

    m_duckPollTimer = new QTimer(this);
    m_duckPollTimer->setInterval(65);
    connect(m_duckPollTimer, &QTimer::timeout, this, [this] {
        if (!isVisible()) return;
        const QJsonObject st = EngineHost::instance().callObj("duckingStatus");
        const double micDb = st.value("micLevelDb").toDouble(-90.0);
        const double redDb = st.value("reductionDb").toDouble(0.0);
        const bool active = st.value("active").toBool(false);
        const int micBarVal = std::clamp(qRound((micDb + 60.0) * 10.0), 0, 600);
        const int grBarVal = std::clamp(qRound(-redDb * 10.0), 0, 360);
        if (m_duckMicBar) m_duckMicBar->setValue(micBarVal);
        if (m_duckMicLabel) m_duckMicLabel->setText(micDb <= -89.0 ? QStringLiteral("-inf dB") : QStringLiteral("%1 dB").arg(micDb, 0, 'f', 1));
        if (m_duckGrBar) m_duckGrBar->setValue(grBarVal);
        if (m_duckGrLabel) m_duckGrLabel->setText(active ? QStringLiteral("%1 dB · DUCK").arg(redDb, 0, 'f', 1) : QStringLiteral("%1 dB").arg(redDb, 0, 'f', 1));
    });
    m_duckPollTimer->start();

    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageTts()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Wbudowany TTS (Text-to-Speech)",
        "Czyta na głos gifty, followy i wiadomości z czatu klasycznym głosem donejtowym (Google TTS / Ivona / Windows Offline) na dedykowanym kanale miksera audio."));

    m_ttsEnabled = track(new QCheckBox("Włącz wbudowany TTS"));
    m_ttsEnabled->setChecked(m_s["ttsEnabled"].toBool(false));
    f->addRow("", m_ttsEnabled);

    m_ttsProvider = track(new QComboBox);
    m_ttsProvider->addItem("Google TTS (Donejtowy)", "google");
    m_ttsProvider->addItem("Ivona / Polly (Maja, Jacek, Jan, Ewa)", "streamelements");
    m_ttsProvider->addItem("Windows (Offline)", "windows");
    const QString initProvider = m_s["ttsProvider"].toString("google");
    m_ttsProvider->setCurrentIndex(std::max(0, m_ttsProvider->findData(initProvider)));
    f->addRow("Silnik TTS", m_ttsProvider);

    auto *voiceRow = new QHBoxLayout;
    m_ttsVoice = track(new QComboBox);
    auto populateVoices = [this](const QString &provider, const QString &selectedId) {
        const QSignalBlocker blocked(m_ttsVoice);
        m_ttsVoice->clear();
        if (provider == "windows")
            m_ttsVoice->addItem("Domyślny głos systemu Windows", "");
        for (const auto &vv : EngineHost::instance().callArr("listTtsVoices", QJsonObject{{"provider", provider}})) {
            const auto vo = vv.toObject();
            const QString id = vo["id"].toString();
            const QString label = provider == "windows"
                ? QStringLiteral("%1 (%2)").arg(vo["displayName"].toString(), vo["language"].toString())
                : vo["displayName"].toString();
            m_ttsVoice->addItem(label, id);
        }
        const int idx = m_ttsVoice->findData(selectedId);
        m_ttsVoice->setCurrentIndex(idx >= 0 ? idx : 0);
    };
    populateVoices(m_ttsProvider->currentData().toString(), m_s["ttsVoice"].toString());
    auto *refreshVoices = new QPushButton("Odśwież");
    refreshVoices->setCursor(Qt::PointingHandCursor);
    connect(refreshVoices, &QPushButton::clicked, this, [this, populateVoices] {
        populateVoices(m_ttsProvider->currentData().toString(), m_ttsVoice->currentData().toString());
    });
    voiceRow->addWidget(m_ttsVoice, 1);
    voiceRow->addWidget(refreshVoices);
    f->addRow("Głos", voiceRow);

    m_ttsRate = track(new PaddedSpinBox);
    m_ttsRate->setRange(50, 200);
    m_ttsRate->setSingleStep(10);
    m_ttsRate->setSuffix(" %");
    m_ttsRate->setValue(int(std::lround(m_s["ttsRate"].toDouble(1.0) * 100.0)));
    m_ttsRate->setToolTip("Szybkość mowy (50%–200%) bez zmiany tonacji głosu (pitch-preserving).");
    f->addRow("Szybkość mowy", m_ttsRate);

    connect(m_ttsProvider, &QComboBox::currentIndexChanged, this, [this, populateVoices](int) {
        populateVoices(m_ttsProvider->currentData().toString(), "");
    });

    m_ttsMonitor = track(new QComboBox);
    m_ttsMonitor->addItem("Monitor and Output (stream + słuchawki)", "MonitorAndOutput");
    m_ttsMonitor->addItem("Monitor Only (tylko słuchawki)", "MonitorOnly");
    m_ttsMonitor->addItem("Output Only (tylko stream)", "Off");
    m_ttsMonitor->setCurrentIndex(std::max(0, m_ttsMonitor->findData(m_s["ttsMonitorMode"].toString("MonitorAndOutput"))));
    f->addRow("Odsłuch (Monitoring)", m_ttsMonitor);

    auto makeVolRow = [this](QSpinBox *&spin, double initVal, const QString &tip) {
        auto *row = new QHBoxLayout;
        auto *sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 200);
        sl->setObjectName("volume");
        spin = track(new PaddedSpinBox);
        spin->setRange(0, 200);
        spin->setSingleStep(5);
        spin->setSuffix(" %");
        spin->setFixedWidth(92);
        const int v0 = std::clamp(int(std::lround(initVal * 100.0)), 0, 200);
        sl->setValue(v0);
        spin->setValue(v0);
        sl->setToolTip(tip);
        spin->setToolTip(tip);
        connect(sl, &QSlider::valueChanged, spin, &QSpinBox::setValue);
        connect(spin, &QSpinBox::valueChanged, sl, &QSlider::setValue);
        row->addWidget(sl, 1);
        row->addWidget(spin);
        return row;
    };
    f->addRow("Głośność dla widzów (LIVE)", makeVolRow(m_ttsVolume, m_s.value("ttsVolume").toDouble(1.0),
        "Poziom głośności TTS słyszany przez widzów na streamie (0%–200%)."));
    f->addRow("Głośność odsłuchu (Ty)", makeVolRow(m_ttsMonitorVolume, m_s.value("ttsMonitorVolume").toDouble(1.0),
        "Niezależny poziom głośności TTS słyszany przez Ciebie w słuchawkach (0%–200%)."));

    auto *testRow = new QHBoxLayout;
    auto *testBtn = new QPushButton("Test TTS");
    testBtn->setCursor(Qt::PointingHandCursor);
    auto *skipBtn = new QPushButton("Skip");
    skipBtn->setCursor(Qt::PointingHandCursor);
    connect(testBtn, &QPushButton::clicked, this, [this] {
        const QString prov = m_ttsProvider->currentData().toString();
        const QString voice = m_ttsVoice->currentData().toString();
        const double rate = m_ttsRate->value() / 100.0;
        const bool isEnglish = voice == "en" || voice == "Brian" || voice == "Amy" || voice == "Joey";
        const QString sample = isEnglish
            ? QStringLiteral("Testing TikStream donation voice. Thank you for the gift!")
            : QStringLiteral("Test głosu donejtowego TikStream. Dzięki wielkie za gifta!");
        EngineHost::instance().call("ttsSpeak", QJsonObject{
            {"text", sample},
            {"priority", true},
            {"bypassFilter", true},
            {"provider", prov},
            {"voice", voice},
            {"rate", rate},
            {"volume", m_ttsVolume->value() / 100.0},
            {"monitorVolume", m_ttsMonitorVolume->value() / 100.0},
            {"monitorMode", m_ttsMonitor->currentData().toString()},
        });
    });
    connect(skipBtn, &QPushButton::clicked, this, [] { EngineHost::instance().call("ttsSkip"); });
    testRow->addWidget(testBtn);
    testRow->addWidget(skipBtn);
    testRow->addStretch(1);
    f->addRow("", testRow);

    QFormLayout *f2;
    v->addWidget(card(w, &f2, "Reguły wyzwalania TTS"));
    m_ttsOnGift = track(new QCheckBox("Czytaj gifty z TikTok LIVE"));
    m_ttsOnGift->setChecked(m_s["ttsOnGift"].toBool(true));
    f2->addRow("", m_ttsOnGift);

    m_ttsGiftMinDiamonds = track(new PaddedSpinBox);
    m_ttsGiftMinDiamonds->setRange(0, 1000000);
    m_ttsGiftMinDiamonds->setSuffix(" 💎");
    m_ttsGiftMinDiamonds->setValue(m_s["ttsGiftMinDiamonds"].toInt(10));
    f2->addRow("Min. diamentów (gift)", m_ttsGiftMinDiamonds);

    m_ttsOnFollow = track(new QCheckBox("Czytaj nowe followy"));
    m_ttsOnFollow->setChecked(m_s["ttsOnFollow"].toBool(false));
    f2->addRow("", m_ttsOnFollow);

    m_ttsOnChat = track(new QCheckBox("Czytaj wiadomości z czatu"));
    m_ttsOnChat->setChecked(m_s["ttsOnChat"].toBool(false));
    f2->addRow("", m_ttsOnChat);

    m_ttsChatAlwaysActive = track(new QCheckBox("Zawsze aktywny TTS (czytaj bez prefiksu)"));
    m_ttsChatAlwaysActive->setChecked(m_s.value("ttsChatAlwaysActive").toBool(false));
    m_ttsChatAlwaysActive->setToolTip("Gdy zaznaczone, TTS automatycznie czyta każdą wiadomość z czatu od uprawnionych osób — bez konieczności wpisywania prefiksu (np. kropki lub !tts).");
    f2->addRow("", m_ttsChatAlwaysActive);

    m_ttsChatPrefix = track(new QLineEdit(m_s["ttsChatPrefix"].toString("!tts")));
    m_ttsChatPrefix->setPlaceholderText("np. !tts lub . (puste = czytaj wszystko)");
    f2->addRow("Prefix czatu", m_ttsChatPrefix);

    auto syncChatPrefixState = [this] {
        const bool alwaysOn = m_ttsChatAlwaysActive->isChecked();
        const bool chatOn = m_ttsOnChat->isChecked();
        m_ttsChatPrefix->setEnabled(chatOn && !alwaysOn);
        m_ttsChatPrefix->setToolTip(alwaysOn
            ? QStringLiteral("Prefix jest ignorowany, ponieważ włączono 'Zawsze aktywny TTS'.")
            : QStringLiteral("Wiadomości zaczynające się od tego prefiksu będą czytane przez TTS (puste = czytaj wszystko)."));
    };
    connect(m_ttsChatAlwaysActive, &QCheckBox::toggled, this, [this, syncChatPrefixState](bool on) {
        if (on && !m_ttsOnChat->isChecked()) {
            const QSignalBlocker b(m_ttsOnChat);
            m_ttsOnChat->setChecked(true);
        }
        syncChatPrefixState();
    });
    connect(m_ttsOnChat, &QCheckBox::toggled, this, [this, syncChatPrefixState](bool on) {
        if (!on && m_ttsChatAlwaysActive->isChecked()) {
            const QSignalBlocker b(m_ttsChatAlwaysActive);
            m_ttsChatAlwaysActive->setChecked(false);
        }
        syncChatPrefixState();
    });
    syncChatPrefixState();

    auto *permWrap = new QWidget;
    auto *permLayout = new QVBoxLayout(permWrap);
    permLayout->setContentsMargins(0, 2, 0, 2);
    permLayout->setSpacing(4);
    auto *permRow1 = new QHBoxLayout;
    permRow1->setContentsMargins(0, 0, 0, 0);
    permRow1->setSpacing(14);
    auto *permRow2 = new QHBoxLayout;
    permRow2->setContentsMargins(0, 0, 0, 0);
    permRow2->setSpacing(14);

    const bool initFlw = m_s.value("ttsAllowFollowers").toBool(false);
    const bool initSf = m_s.value("ttsAllowSuperFans").toBool(false);
    const bool initMod = m_s.value("ttsAllowModerators").toBool(false);
    const bool initAll = m_s.contains("ttsAllowEveryone") ? m_s.value("ttsAllowEveryone").toBool(true) : (!initFlw && !initSf && !initMod);

    m_ttsAllowEveryone = track(new QCheckBox("Wszyscy"));
    m_ttsAllowEveryone->setChecked(initAll);
    m_ttsAllowFollowers = track(new QCheckBox("Obserwujący (Follow)"));
    m_ttsAllowFollowers->setChecked(initAll ? false : initFlw);
    m_ttsAllowSuperFans = track(new QCheckBox("Superfani (Sub / SuperFan)"));
    m_ttsAllowSuperFans->setChecked(initAll ? false : initSf);
    m_ttsAllowModerators = track(new QCheckBox("Moderatorzy"));
    m_ttsAllowModerators->setChecked(initAll ? false : initMod);

    connect(m_ttsAllowEveryone, &QCheckBox::toggled, this, [this](bool on) {
        if (!on) return;
        const QSignalBlocker b1(m_ttsAllowFollowers), b2(m_ttsAllowSuperFans), b3(m_ttsAllowModerators);
        m_ttsAllowFollowers->setChecked(false);
        m_ttsAllowSuperFans->setChecked(false);
        m_ttsAllowModerators->setChecked(false);
    });
    auto uncheckEveryoneOnSpecific = [this](bool on) {
        if (!on || !m_ttsAllowEveryone->isChecked()) return;
        const QSignalBlocker b(m_ttsAllowEveryone);
        m_ttsAllowEveryone->setChecked(false);
    };
    connect(m_ttsAllowFollowers, &QCheckBox::toggled, this, uncheckEveryoneOnSpecific);
    connect(m_ttsAllowSuperFans, &QCheckBox::toggled, this, uncheckEveryoneOnSpecific);
    connect(m_ttsAllowModerators, &QCheckBox::toggled, this, uncheckEveryoneOnSpecific);

    permRow1->addWidget(m_ttsAllowEveryone);
    permRow1->addWidget(m_ttsAllowFollowers);
    permRow1->addStretch(1);
    permRow2->addWidget(m_ttsAllowSuperFans);
    permRow2->addWidget(m_ttsAllowModerators);
    permRow2->addStretch(1);
    permLayout->addLayout(permRow1);
    permLayout->addLayout(permRow2);
    permLayout->addWidget(hint("Zaznacz „Wszyscy” albo wybierz jedną lub więcej grup (np. Superfani + Moderatorzy)."));
    f2->addRow("Kto może korzystać z TTS", permWrap);

    m_ttsCooldown = track(new PaddedSpinBox);
    m_ttsCooldown->setRange(0, 120);
    m_ttsCooldown->setSuffix(" s");
    m_ttsCooldown->setValue(m_s["ttsCooldownSec"].toInt(5));
    f2->addRow("Cooldown (czat)", m_ttsCooldown);

    m_ttsMaxChars = track(new PaddedSpinBox);
    m_ttsMaxChars->setRange(20, 500);
    m_ttsMaxChars->setValue(m_s["ttsMaxChars"].toInt(140));
    f2->addRow("Maks. znaków", m_ttsMaxChars);

    QFormLayout *f3;
    v->addWidget(card(w, &f3, "Filtr słów TTS",
        "Wiadomości z czatu oraz nicki zawierające słowa z czarnej listy zostaną automatycznie pominięte przez TTS. Domyślnie zawiera listę słów zakazanych na Twitchu, TikToku i Kicku."));

    m_ttsFilterEnabled = track(new QCheckBox("Włącz filtr słów TTS"));
    m_ttsFilterEnabled->setChecked(m_s.value("ttsFilterEnabled").toBool(true));
    f3->addRow("", m_ttsFilterEnabled);

    m_ttsFilterSmartMatch = track(new QCheckBox("Ochrona przed omijaniem (polskie znaki, leetspeak, kropki/spacje)"));
    m_ttsFilterSmartMatch->setChecked(m_s.value("ttsFilterSmartMatch").toBool(true));
    m_ttsFilterSmartMatch->setToolTip("Ignoruje wielkość liter i polskie znaki (ą/ć/ę/ł/ń/ó/ś/ź/ż), znaki między literami (np. s.ł.o.w.o, s ł o w o), cyfry zamiast liter (np. 3→e, 0→o), powtórzone litery oraz ukryte znaki Unicode.");
    f3->addRow("", m_ttsFilterSmartMatch);

    auto *addFilterRow = new QHBoxLayout;
    m_ttsFilterInput = new QLineEdit;
    m_ttsFilterInput->setPlaceholderText("Wpisz słowo lub frazę (wiele oddziel przecinkiem)…");
    m_ttsFilterInput->installEventFilter(this);
    connect(m_ttsFilterInput, &QLineEdit::textChanged, this, [this](const QString &t) {
        if (!t.trimmed().isEmpty()) markDirty();
    });
    auto *addFilterBtn = new QPushButton("Dodaj");
    addFilterBtn->setObjectName("primary");
    addFilterBtn->setCursor(Qt::PointingHandCursor);
    connect(addFilterBtn, &QPushButton::clicked, this, &SettingsDialog::addTtsFilterWordsFromInput);
    addFilterRow->addWidget(m_ttsFilterInput, 1);
    addFilterRow->addWidget(addFilterBtn);
    f3->addRow("Dodaj słowo / frazę", addFilterRow);

    m_ttsFilterList = new QListWidget;
    m_ttsFilterList->setObjectName("ttsFilterList");
    m_ttsFilterList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_ttsFilterList->setMinimumHeight(130);
    m_ttsFilterList->setMaximumHeight(220);
    m_ttsFilterList->installEventFilter(this);
    const QJsonArray savedFilterWords = m_s.value("ttsFilterWords").toArray();
    for (const auto &wv : savedFilterWords) {
        const QString word = wv.toString().trimmed();
        if (!word.isEmpty()) m_ttsFilterList->addItem(word);
    }
    f3->addRow("Zablokowane słowa", m_ttsFilterList);

    auto *filterActions = new QHBoxLayout;
    m_ttsFilterRemoveBtn = new QPushButton("Usuń zaznaczone");
    m_ttsFilterRemoveBtn->setCursor(Qt::PointingHandCursor);
    m_ttsFilterClearBtn = new QPushButton("Wyczyść listę");
    m_ttsFilterClearBtn->setCursor(Qt::PointingHandCursor);
    auto *loadDefaultsBtn = new QPushButton("Załaduj listę Twitch/TikTok/Kick");
    loadDefaultsBtn->setCursor(Qt::PointingHandCursor);
    m_ttsFilterCount = hint("");
    connect(m_ttsFilterRemoveBtn, &QPushButton::clicked, this, &SettingsDialog::removeSelectedTtsFilterWords);
    connect(m_ttsFilterClearBtn, &QPushButton::clicked, this, [this] {
        if (!m_ttsFilterList || m_ttsFilterList->count() == 0) return;
        m_ttsFilterList->clear();
        updateTtsFilterUi();
        markDirty();
    });
    connect(loadDefaultsBtn, &QPushButton::clicked, this, [this] {
        if (!m_ttsFilterList) return;
        QSet<QString> existing;
        for (int i = 0; i < m_ttsFilterList->count(); ++i)
            existing.insert(m_ttsFilterList->item(i)->text().trimmed().toLower());
        int added = 0;
        for (const auto &v : EngineHost::instance().callArr("defaultTtsFilterWords")) {
            const QString w = v.toString().trimmed();
            if (w.isEmpty() || existing.contains(w.toLower())) continue;
            existing.insert(w.toLower());
            m_ttsFilterList->addItem(w);
            ++added;
        }
        if (added > 0) {
            updateTtsFilterUi();
            markDirty();
        }
    });
    connect(m_ttsFilterList, &QListWidget::itemSelectionChanged, this, &SettingsDialog::updateTtsFilterUi);
    filterActions->addWidget(m_ttsFilterRemoveBtn);
    filterActions->addWidget(m_ttsFilterClearBtn);
    filterActions->addWidget(loadDefaultsBtn);
    filterActions->addStretch(1);
    filterActions->addWidget(m_ttsFilterCount);
    f3->addRow("", filterActions);
    updateTtsFilterUi();

    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageHotkeys()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Hotkeys", "Work globally — even when a game is in the foreground. Click a field and press a key combination."));
    const QJsonObject hk = m_s["hotkeys"].toObject();
    for (const auto &[id, label] : Hotkeys::actions()) {
        auto *row = new QHBoxLayout();
        auto *edit = new QKeySequenceEdit(QKeySequence(hk[id].toString(), QKeySequence::PortableText));
        edit->setMaximumSequenceLength(1);
        edit->setClearButtonEnabled(true);
        if (auto *le = edit->findChild<QLineEdit *>()) le->setPlaceholderText("Click and press shortcut…");
        connect(edit, &QKeySequenceEdit::keySequenceChanged, this, &SettingsDialog::markDirty);
        row->addWidget(edit, 1);
        f->addRow(label, row);
        m_hotkeys[id] = edit;
    }
    return scrollPage(w, v);
}

QWidget *SettingsDialog::pageAdvanced()
{
    QVBoxLayout *v;
    auto *w = page(&v);
    QFormLayout *f;
    v->addWidget(card(w, &f, "Performance"));
    m_priority = track(new QComboBox);
    m_priority->addItem("Normal", "Normal");
    m_priority->addItem("Above Normal (recommended)", "AboveNormal");
    m_priority->addItem("High", "High");
    m_priority->setCurrentIndex(std::max(0, m_priority->findData(m_s["processPriority"].toString("AboveNormal"))));
    f->addRow("Process Priority", m_priority);
    m_preview = track(new QCheckBox("Live preview (disable for maximum performance)"));
    m_preview->setChecked(m_s["previewEnabled"].toBool(true));
    f->addRow("Preview", m_preview);

    QFormLayout *fn;
    v->addWidget(card(w, &fn, "Auto-Reconnect", "Automatically reconnects to the server and resumes streaming if the connection drops."));
    m_reconnect = track(new QCheckBox("Enable"));
    m_reconnect->setChecked(m_s["autoReconnect"].toBool(true));
    fn->addRow("", m_reconnect);
    m_retryDelay = track(new PaddedSpinBox);
    m_retryDelay->setRange(1, 60);
    m_retryDelay->setSuffix(" s");
    m_retryDelay->setValue(m_s["reconnectDelaySec"].toInt(2));
    fn->addRow("Retry Delay", m_retryDelay);
    m_retryMax = track(new PaddedSpinBox);
    m_retryMax->setRange(1, 1000);
    m_retryMax->setValue(m_s["reconnectMaxRetries"].toInt(25));
    fn->addRow("Maximum Retries", m_retryMax);
    connect(m_reconnect, &QCheckBox::toggled, m_retryDelay, &QWidget::setEnabled);
    connect(m_reconnect, &QCheckBox::toggled, m_retryMax, &QWidget::setEnabled);
    m_retryDelay->setEnabled(m_reconnect->isChecked());
    m_retryMax->setEnabled(m_reconnect->isChecked());

    QFormLayout *fd;
    v->addWidget(card(w, &fd, "Diagnostics"));
    auto *logBtn = new QPushButton("Open Log File");
    connect(logBtn, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(EngineHost::instance().callObj("logPath")["path"].toString()));
    });
    fd->addRow("Log", logBtn);
    return scrollPage(w, v);
}

// =============================== result ===============================

QJsonObject SettingsDialog::result() const
{
    QJsonObject s = m_s;
    s["confirmStreamStop"] = m_confirmStop->isChecked();
    s["recordToFile"] = m_autoRecord->isChecked();
    s["minimizeToTray"] = m_minToTray->isChecked();
    s["showPostStreamSummary"] = m_showSummary->isChecked();
    s["autoSaveStreamReports"] = m_autoSaveReports->isChecked();
    s["snapping"] = m_snapping->isChecked();
    s["snapToSources"] = m_snapSources->isChecked();
    s["autoUpdateEnabled"] = m_autoUpdate->isChecked();

    s["serverUrl"] = m_server->text().trimmed();
    s["streamKey"] = m_key->text().trimmed();
    s["tikTokSignerKey"] = m_signerKey->text().trimmed();
    s["tikTokSignerUrl"] = m_signerUrl->text().trimmed();
    s["secondStreamEnabled"] = m_secondEnabled->isChecked();
    s["secondStreamName"] = m_secondName->text().trimmed();
    s["secondServerUrl"] = m_secondServer->text().trimmed();
    s["secondStreamKey"] = m_secondKey->text().trimmed();
    s["secondStreamCanvas"] = m_secondCanvas->currentData().toString();
    s["secondStreamVideoBitrateKbps"] = m_secondBitrate->value();

    s["videoBitrateKbps"] = m_bitrate->value();
    s["keyframeSec"] = m_keyframe->value();
    s["nvencPreset"] = QString("p%1").arg(m_preset->currentIndex() + 1);
    s["nvencProfile"] = m_profile->currentData().toString();
    s["bFrames"] = m_bframes->value();
    s["spatialAq"] = m_aq->isChecked();
    s["lookAhead"] = m_lookahead->isChecked();
    s["nvencZeroFpsImpact"] = m_zeroFpsImpact->isChecked();
    s["audioBitrateKbps"] = m_audioBitrate->currentData().toInt();
    s["recordFolder"] = m_folder->text().trimmed();
    s["recordFormat"] = m_recFormat->currentData().toString();
    s["recordCodec"] = m_recCodec->currentData().toString();
    s["multiTrackAudio"] = m_multiTrack->isChecked();
    s["replayBufferSec"] = m_replaySec->value();

    s["width"] = m_videoWidth->value() & ~1;
    s["height"] = m_videoHeight->value() & ~1;
    s["fps"] = m_fps->value();
    s["sceneTransitionMs"] = m_transitionMs->value();
    s["dualCanvasEnabled"] = m_dualCanvas->isChecked();
    s["dualCanvasPreviewEnabled"] = m_dualPreview->isChecked();
    s["dualRecordTarget"] = m_dualRecordTarget->currentData().toString();
    s["dualCanvasWidth"] = m_dualW->value() & ~1;
    s["dualCanvasHeight"] = m_dualH->value() & ~1;

    // Global audio devices are active across all scenes.
    QJsonArray sources = s["sources"].toArray();
    auto applyDevice = [&sources](const QString &type, const QString &name, const QString &choice) {
        int idx = -1;
        for (int i = 0; i < sources.size(); ++i)
            if (sources[i].toObject()["type"].toString() == type && sources[i].toObject()["globalAudio"].toBool()) { idx = i; break; }
        if (choice == "off") {
            if (idx >= 0) sources.removeAt(idx);
            return;
        }
        QJsonObject src = idx >= 0 ? sources[idx].toObject()
                                   : QJsonObject{{"id", QUuid::createUuid().toString(QUuid::Id128)}, {"type", type}, {"name", name}, {"volume", 1.0}, {"muted", false}};
        src["deviceId"] = choice;
        src["globalAudio"] = true;
        if (idx >= 0) sources[idx] = src; else sources.append(src);
    };
    applyDevice("AudioOutput", "Desktop Audio", m_desktopDev->currentData().toString());
    applyDevice("AudioInput", "Microphone", m_micDev->currentData().toString());
    s["sources"] = sources;

    s["globalDuckingEnabled"] = m_duckEnabled->isChecked();
    s["globalDuckingInputDeviceId"] = m_duckInputCombo->currentData().toString();
    s["globalDuckingAmountDb"] = double(m_duckAmount->value());
    s["globalDuckingThresholdDb"] = double(m_duckThreshold->value());
    s["globalDuckingKneeDb"] = double(m_duckKnee->value());
    s["globalDuckingHysteresisDb"] = double(m_duckHysteresis->value());
    s["globalDuckingTriggerDelayMs"] = m_duckTriggerDelay->value();
    s["globalDuckingAttackMs"] = m_duckAttack->value();
    s["globalDuckingHoldMs"] = m_duckHold->value();
    s["globalDuckingReleaseMs"] = m_duckRelease->value();
    s["globalDuckingSmoothCurve"] = m_duckSmoothCurve->isChecked();
    if (m_duckTargetsList && (m_duckTargetsTouched || m_duckEnabled->isChecked())) {
        QJsonArray targetIds;
        for (int i = 0; i < m_duckTargetsList->count(); ++i) {
            auto *it = m_duckTargetsList->item(i);
            if (it->checkState() == Qt::Checked)
                targetIds.append(it->data(Qt::UserRole).toString());
        }
        s["globalDuckingTargetsConfigured"] = true;
        s["globalDuckingTargetIds"] = targetIds;
    }

    QJsonObject hk;
    for (auto it = m_hotkeys.begin(); it != m_hotkeys.end(); ++it) {
        const QString seq = it.value()->keySequence().toString(QKeySequence::PortableText);
        if (!seq.isEmpty()) hk[it.key()] = seq;
    }
    s["hotkeys"] = hk;

    s["processPriority"] = m_priority->currentData().toString();
    s["previewEnabled"] = m_preview->isChecked();
    s["autoReconnect"] = m_reconnect->isChecked();
    s["reconnectDelaySec"] = m_retryDelay->value();
    s["reconnectMaxRetries"] = m_retryMax->value();

    s["ttsEnabled"] = m_ttsEnabled->isChecked();
    s["ttsProvider"] = m_ttsProvider->currentData().toString();
    s["ttsVoice"] = m_ttsVoice->currentData().toString();
    s["ttsRate"] = m_ttsRate->value() / 100.0;
    s["ttsVolume"] = m_ttsVolume->value() / 100.0;
    s["ttsMonitorVolume"] = m_ttsMonitorVolume->value() / 100.0;
    s["ttsMonitorMode"] = m_ttsMonitor->currentData().toString();
    s["ttsOnGift"] = m_ttsOnGift->isChecked();
    s["ttsGiftMinDiamonds"] = m_ttsGiftMinDiamonds->value();
    s["ttsOnFollow"] = m_ttsOnFollow->isChecked();
    s["ttsOnChat"] = m_ttsOnChat->isChecked();
    s["ttsChatAlwaysActive"] = m_ttsChatAlwaysActive->isChecked();
    s["ttsChatPrefix"] = m_ttsChatPrefix->text().trimmed();
    s["ttsAllowEveryone"] = m_ttsAllowEveryone->isChecked();
    s["ttsAllowFollowers"] = m_ttsAllowFollowers->isChecked();
    s["ttsAllowSuperFans"] = m_ttsAllowSuperFans->isChecked();
    s["ttsAllowModerators"] = m_ttsAllowModerators->isChecked();
    s["ttsCooldownSec"] = m_ttsCooldown->value();
    s["ttsMaxChars"] = m_ttsMaxChars->value();
    s["ttsFilterEnabled"] = m_ttsFilterEnabled->isChecked();
    s["ttsFilterSmartMatch"] = m_ttsFilterSmartMatch->isChecked();
    QJsonArray filterWords;
    if (m_ttsFilterList) {
        for (int i = 0; i < m_ttsFilterList->count(); ++i) {
            const QString w = m_ttsFilterList->item(i)->text().trimmed();
            if (!w.isEmpty()) filterWords.append(w);
        }
    }
    s["ttsFilterWords"] = filterWords;
    return s;
}
