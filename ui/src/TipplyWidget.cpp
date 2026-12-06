#include "TipplyWidget.h"

#include "Widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr const char *kDefaultProfileUrl = "https://tipply.pl/@zayo";
constexpr const char *kTipplyApiBase = "https://tipply.pl/api";
constexpr const char *kTipplyProxyBase = "https://proxy.tipply.pl";
constexpr const char *kTipplyEventsBase = "https://events.tipply.pl";
constexpr const char *kTipplyWidgetOrigin = "https://widgets.tipply.pl";

QNetworkRequest makeTipplyRequest(const QUrl &url, bool widgetHeaders = true)
{
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    req.setRawHeader("Accept", "application/json");
    if (widgetHeaders) {
        req.setRawHeader("Origin", kTipplyWidgetOrigin);
        req.setRawHeader("Referer", "https://widgets.tipply.pl/");
    } else {
        req.setRawHeader("Origin", "https://tipply.pl");
        req.setRawHeader("Referer", "https://tipply.pl/");
    }
    return req;
}
} // namespace

TipplyWidget::TipplyWidget(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // ---------- Top header bar ----------
    auto *header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(6);

    m_creatorBadge = new QLabel("@zayo");
    m_creatorBadge->setStyleSheet(
        "background: #172722; color: #2bd283; border: 1px solid #245c43; border-radius: 6px;"
        "padding: 2px 8px; font-weight: 700; font-size: 9pt;");
    m_creatorBadge->setToolTip("Strona Tipply: https://tipply.pl/@zayo");
    header->addWidget(m_creatorBadge);

    m_statusPill = new QLabel("Oczekiwanie");
    m_statusPill->setStyleSheet(
        "background: #22242e; color: #9ea3b8; border: 1px solid #303344; border-radius: 6px;"
        "padding: 2px 8px; font-size: 8.5pt; font-weight: 600;");
    header->addWidget(m_statusPill);
    header->addStretch(1);

    auto makeMiniBtn = [](const QString &txt, const QString &tip) {
        auto *b = new QPushButton(txt);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(tip);
        b->setFixedHeight(24);
        b->setStyleSheet("QPushButton { padding: 2px 7px; font-size: 8.5pt; min-height: 0px; }");
        return b;
    };

    auto *zoomOut = makeMiniBtn("A-", "Zmniejsz czcionkę treści donejta");
    auto *zoomIn = makeMiniBtn("A+", "Powiększ czcionkę treści donejta");
    auto *refreshBtn = makeMiniBtn("Odśwież", "Pobierz najnowsze donejty z Tipply");
    auto *testBtn = makeMiniBtn("Test", "Wyświetl przykładowy donejt do podglądu");
    m_settingsToggleBtn = makeMiniBtn("Link", "Pokaż / ukryj konfigurację linku Tipply i widżetu");
    m_settingsToggleBtn->setCheckable(true);

    header->addWidget(zoomOut);
    header->addWidget(zoomIn);
    header->addWidget(refreshBtn);
    header->addWidget(testBtn);
    header->addWidget(m_settingsToggleBtn);
    root->addLayout(header);

    // ---------- Collapsible Tipply URL / Widget Setup ----------
    m_setupBox = new QFrame;
    m_setupBox->setObjectName("card");
    auto *sv = new QVBoxLayout(m_setupBox);
    sv->setContentsMargins(10, 8, 10, 8);
    sv->setSpacing(6);

    auto *profRow = new QHBoxLayout;
    profRow->setSpacing(6);
    auto *profLbl = new QLabel("Profil:");
    profLbl->setFixedWidth(48);
    profLbl->setObjectName("hint");
    m_profileEdit = new QLineEdit(kDefaultProfileUrl);
    m_profileEdit->setPlaceholderText("https://tipply.pl/@zayo");
    auto *openProfileBtn = makeMiniBtn("Otwórz", "Otwórz stronę Tipply w przeglądarce");
    profRow->addWidget(profLbl);
    profRow->addWidget(m_profileEdit, 1);
    profRow->addWidget(openProfileBtn);
    sv->addLayout(profRow);

    auto *widRow = new QHBoxLayout;
    widRow->setSpacing(6);
    auto *widLbl = new QLabel("Widżet:");
    widLbl->setFixedWidth(48);
    widLbl->setObjectName("hint");
    m_widgetEdit = new QLineEdit;
    m_widgetEdit->setPlaceholderText("https://widgets.tipply.pl/TIP_ALERT/... lub LATEST_DONATES/...");
    auto *connectBtn = makeMiniBtn("Połącz", "Połącz na żywo z Tipply");
    connectBtn->setObjectName("primary");
    auto *openPanelBtn = makeMiniBtn("Panel", "Otwórz panel widżetów Tipply (app.tipply.pl), aby skopiować link widżetu");
    widRow->addWidget(widLbl);
    widRow->addWidget(m_widgetEdit, 1);
    widRow->addWidget(connectBtn);
    widRow->addWidget(openPanelBtn);
    sv->addLayout(widRow);

    auto *setupHint = new QLabel(
        "Wklej link dowolnego widżetu z panelu Tipply (Alerty lub Ostatnie wpłaty), aby na żywo odbierać najnowsze donejty — bez logowania.");
    setupHint->setObjectName("hint");
    setupHint->setWordWrap(true);
    sv->addWidget(setupHint);
    root->addWidget(m_setupBox);

    // ---------- Spotlight: Latest Donation Card ----------
    m_spotlightCard = new QFrame;
    m_spotlightCard->setStyleSheet(
        "QFrame { background: #181a22; border: 1px solid #2b3a34; border-left: 3px solid #2bd283; border-radius: 9px; }");
    auto *cv = new QVBoxLayout(m_spotlightCard);
    cv->setContentsMargins(12, 10, 12, 10);
    cv->setSpacing(8);

    auto *topMeta = new QHBoxLayout;
    topMeta->setSpacing(8);
    m_donorLabel = new QLabel("Brak donejta");
    m_donorLabel->setStyleSheet("border: none; background: transparent; color: #f1f3fa; font-weight: 700; font-size: 11.5pt;");
    m_donorLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_amountBadge = new QLabel("");
    m_amountBadge->setStyleSheet(
        "border: 1px solid #267350; background: #163327; color: #47f0a0; border-radius: 7px;"
        "padding: 2px 9px; font-weight: 800; font-size: 10.5pt;");
    m_amountBadge->setVisible(false);

    m_timeLabel = new QLabel("");
    m_timeLabel->setStyleSheet("border: none; background: transparent; color: #7e8399; font-size: 8.5pt;");

    topMeta->addWidget(m_donorLabel, 1);
    topMeta->addWidget(m_amountBadge);
    topMeta->addWidget(m_timeLabel);
    cv->addLayout(topMeta);

    auto *msgScroll = new QScrollArea;
    msgScroll->setWidgetResizable(true);
    msgScroll->setFrameShape(QFrame::NoFrame);
    msgScroll->setMinimumHeight(74);
    msgScroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }");
    m_messageLabel = new QLabel("Oczekiwanie na najnowszy donejt z Tipply (@zayo)…");
    m_messageLabel->setWordWrap(true);
    m_messageLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_messageLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_messageLabel->setStyleSheet("border: none; background: transparent; color: #dce0ee;");
    updateMessageFontSize();
    msgScroll->setWidget(m_messageLabel);
    cv->addWidget(msgScroll, 1);

    auto *cardFoot = new QHBoxLayout;
    cardFoot->setContentsMargins(0, 0, 0, 0);
    cardFoot->addStretch(1);
    m_copyMsgBtn = makeMiniBtn("Kopiuj treść", "Skopiuj treść wyświetlanego donejta do schowka");
    m_copyMsgBtn->setEnabled(false);
    cardFoot->addWidget(m_copyMsgBtn);
    cv->addLayout(cardFoot);

    root->addWidget(m_spotlightCard, 2);

    // ---------- Recent donations compact list ----------
    auto *histHdr = new QLabel("OSTATNIE DONEJTY");
    histHdr->setStyleSheet("color: #6e7285; font-size: 7.5pt; font-weight: 700; letter-spacing: 0.5px;");
    root->addWidget(histHdr);

    m_historyList = new QListWidget;
    m_historyList->setMinimumHeight(68);
    m_historyList->setMaximumHeight(150);
    m_historyList->setStyleSheet(
        "QListWidget { background: #161820; border: 1px solid #262936; border-radius: 7px; padding: 3px; }"
        "QListWidget::item { padding: 4px 7px; border-radius: 5px; font-size: 8.5pt; }");
    root->addWidget(m_historyList, 1);

    // ---------- Timers ----------
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &TipplyWidget::startRealtimeStream);

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(25000);
    connect(m_pollTimer, &QTimer::timeout, this, [this] {
        if (!m_widgetUserId.isEmpty()) fetchLastTips();
    });

    m_flashTimer = new QTimer(this);
    m_flashTimer->setSingleShot(true);
    m_flashTimer->setInterval(1800);
    connect(m_flashTimer, &QTimer::timeout, this, [this] {
        m_spotlightCard->setStyleSheet(
            "QFrame { background: #181a22; border: 1px solid #2b3a34; border-left: 3px solid #2bd283; border-radius: 9px; }");
    });

    // ---------- Signals ----------
    connect(zoomOut, &QPushButton::clicked, this, [this] {
        m_msgFontPt = std::max(10, m_msgFontPt - 1);
        updateMessageFontSize();
    });
    connect(zoomIn, &QPushButton::clicked, this, [this] {
        m_msgFontPt = std::min(24, m_msgFontPt + 1);
        updateMessageFontSize();
    });
    connect(refreshBtn, &QPushButton::clicked, this, [this] {
        fetchPublicProfile();
        if (!m_widgetUserId.isEmpty()) {
            fetchLastTips();
            if (!m_sseReply) startRealtimeStream();
        }
    });
    connect(testBtn, &QPushButton::clicked, this, [this] {
        TipplyDonation demo;
        demo.id = QStringLiteral("demo_%1").arg(QDateTime::currentMSecsSinceEpoch());
        demo.donor = QStringLiteral("widz_zayo");
        demo.amountText = QStringLiteral("15,00 zł");
        demo.message = QStringLiteral("Siema Zayo! Super stream, łap donejta na kawkę i lecimy dalej!");
        demo.timestampText = QDateTime::currentDateTime().toString("HH:mm");
        demo.isTest = true;
        ingestDonation(demo, true, false);
    });
    connect(m_settingsToggleBtn, &QPushButton::toggled, this, [this](bool on) {
        m_setupBox->setVisible(on);
    });
    connect(openProfileBtn, &QPushButton::clicked, this, [this] {
        const QString u = m_profileEdit->text().trimmed().isEmpty() ? QString::fromLatin1(kDefaultProfileUrl) : m_profileEdit->text().trimmed();
        QDesktopServices::openUrl(QUrl::fromUserInput(u));
    });
    connect(openPanelBtn, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://app.tipply.pl/panel-uzytkownika/widzety")));
    });
    connect(connectBtn, &QPushButton::clicked, this, &TipplyWidget::applyConfigFromInputs);
    connect(m_profileEdit, &QLineEdit::returnPressed, this, &TipplyWidget::applyConfigFromInputs);
    connect(m_widgetEdit, &QLineEdit::returnPressed, this, &TipplyWidget::applyConfigFromInputs);
    connect(m_copyMsgBtn, &QPushButton::clicked, this, [this] {
        if (auto *cb = QApplication::clipboard()) {
            const QString txt = m_displayed.message.isEmpty()
                ? QStringLiteral("%1 (%2)").arg(m_displayed.donor, m_displayed.amountText)
                : QStringLiteral("%1 (%2): %3").arg(m_displayed.donor, m_displayed.amountText, m_displayed.message);
            cb->setText(txt);
        }
    });
    connect(m_historyList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item) return;
        const int idx = item->data(Qt::UserRole).toInt();
        if (idx >= 0 && idx < m_history.size())
            displayDonation(m_history[idx], false);
    });
}

TipplyWidget::~TipplyWidget()
{
    stopRealtimeStream();
}

QString TipplyWidget::extractProfileSlug(const QString &input)
{
    QString s = input.trimmed();
    if (s.isEmpty()) return QStringLiteral("zayo");
    const QRegularExpression re(QStringLiteral("(?:tipply\\.pl/)?@?([A-Za-z0-9_.-]{1,64})"), QRegularExpression::CaseInsensitiveOption);
    const QUrl url = QUrl::fromUserInput(s);
    if (url.isValid() && url.host().contains("tipply.pl", Qt::CaseInsensitive)) {
        QString path = url.path();
        path.remove(QRegularExpression(QStringLiteral("^/+")));
        path = path.section('/', 0, 0);
        if (path.startsWith('@')) path.remove(0, 1);
        if (!path.isEmpty()) return path;
    }
    const auto m = re.match(s);
    return m.hasMatch() ? m.captured(1) : QStringLiteral("zayo");
}

QString TipplyWidget::extractWidgetUserId(const QString &input)
{
    const QString s = input.trimmed();
    if (s.isEmpty()) return {};
    // Match UUID directly or inside widgets.tipply.pl/<TYPE>/<userId>[/...]
    const QRegularExpression uuidRe(QStringLiteral("([0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12})"));
    const auto um = uuidRe.match(s);
    if (um.hasMatch()) return um.captured(1);

    const QUrl url = QUrl::fromUserInput(s);
    if (url.isValid() && url.host().contains("tipply.pl", Qt::CaseInsensitive)) {
        const QStringList segs = url.path().split('/', Qt::SkipEmptyParts);
        if (segs.size() >= 2 && (segs[0].compare("TIP_ALERT", Qt::CaseInsensitive) == 0
                                 || segs[0].compare("LATEST_DONATES", Qt::CaseInsensitive) == 0
                                 || segs[0].compare("LARGEST_DONATES", Qt::CaseInsensitive) == 0
                                 || segs[0].compare("TIPS_GOAL", Qt::CaseInsensitive) == 0
                                 || segs[0].compare("COUNTER_TO_END_LIVE", Qt::CaseInsensitive) == 0
                                 || segs[0].compare("GOAL_VOTING", Qt::CaseInsensitive) == 0)) {
            return segs[1];
        }
    }
    return {};
}

void TipplyWidget::configure(const QString &profileUrl, const QString &widgetUrl)
{
    const QString normProfile = profileUrl.trimmed().isEmpty() ? QString::fromLatin1(kDefaultProfileUrl) : profileUrl.trimmed();
    const QString normWidget = widgetUrl.trimmed();

    m_profileUrl = normProfile;
    m_profileSlug = extractProfileSlug(normProfile);
    m_widgetUrl = normWidget;
    const QString newUserId = extractWidgetUserId(normWidget);

    if (m_profileEdit) m_profileEdit->setText(m_profileUrl);
    if (m_widgetEdit) m_widgetEdit->setText(m_widgetUrl);
    if (m_creatorBadge) {
        m_creatorBadge->setText("@" + m_profileSlug);
        m_creatorBadge->setToolTip("Strona Tipply: " + m_profileUrl);
    }

    const bool hasWidget = !newUserId.isEmpty();
    m_setupBox->setVisible(!hasWidget);
    m_settingsToggleBtn->setChecked(!hasWidget);

    fetchPublicProfile();

    if (newUserId != m_widgetUserId) {
        stopRealtimeStream();
        m_widgetUserId = newUserId;
        m_reconnectMs = 2000;
    }

    if (m_widgetUserId.isEmpty()) {
        m_pollTimer->stop();
        setStatusPill(QStringLiteral("Profil @%1 · wklej link widżetu").arg(m_profileSlug), QStringLiteral("idle"));
    } else {
        setStatusPill(QStringLiteral("Łączenie…"), QStringLiteral("connecting"));
        fetchLastTips();
        startRealtimeStream();
        if (!m_pollTimer->isActive()) m_pollTimer->start();
    }
}

void TipplyWidget::restoreLastDonation(const QString &donor, const QString &amount, const QString &message, const QString &timestamp)
{
    if (donor.trimmed().isEmpty() && message.trimmed().isEmpty()) return;
    TipplyDonation d;
    d.id = QStringLiteral("saved_%1_%2").arg(donor, timestamp);
    d.donor = donor.trimmed().isEmpty() ? QStringLiteral("Anonim") : donor.trimmed();
    d.amountText = amount.trimmed();
    d.message = message.trimmed();
    d.timestampText = timestamp.trimmed();
    if (m_history.isEmpty()) {
        m_history.prepend(d);
        rebuildHistoryList();
        displayDonation(d, false);
    }
}

void TipplyWidget::applyConfigFromInputs()
{
    const QString p = m_profileEdit ? m_profileEdit->text().trimmed() : QString::fromLatin1(kDefaultProfileUrl);
    const QString w = m_widgetEdit ? m_widgetEdit->text().trimmed() : QString();
    const bool pChanged = p != m_profileUrl;
    const bool wChanged = w != m_widgetUrl;
    configure(p, w);
    if (pChanged) emit profileUrlChanged(m_profileUrl);
    if (wChanged) emit widgetUrlChanged(m_widgetUrl);
}

void TipplyWidget::fetchPublicProfile()
{
    if (m_profileReply) {
        m_profileReply->abort();
        m_profileReply->deleteLater();
        m_profileReply = nullptr;
    }
    const QUrl url(QStringLiteral("%1/public/user/profile/%2")
                       .arg(QString::fromLatin1(kTipplyProxyBase), QString::fromLatin1(QUrl::toPercentEncoding(m_profileSlug))));
    m_profileReply = m_net.get(makeTipplyRequest(url, false));
    connect(m_profileReply, &QNetworkReply::finished, this, [this] {
        QPointer<QNetworkReply> r = m_profileReply;
        m_profileReply = nullptr;
        if (!r) return;
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) return;
        const auto doc = QJsonDocument::fromJson(r->readAll());
        if (!doc.isObject()) return;
        const auto obj = doc.object();
        const QString nick = obj["nick_name"].toString().trimmed();
        if (!nick.isEmpty()) {
            m_profileVerified = true;
            m_creatorBadge->setText("@" + nick);
            const QString desc = obj["description"].toString().trimmed();
            m_creatorBadge->setToolTip(desc.isEmpty() ? m_profileUrl : (m_profileUrl + "\n" + desc));
            if (m_widgetUserId.isEmpty())
                setStatusPill(QStringLiteral("Profil @%1 OK · wklej widżet").arg(nick), QStringLiteral("idle"));
        }
    });
}

void TipplyWidget::fetchLastTips()
{
    if (m_widgetUserId.isEmpty()) return;
    if (m_tipsReply) {
        m_tipsReply->abort();
        m_tipsReply->deleteLater();
        m_tipsReply = nullptr;
    }
    const QUrl url(QStringLiteral("%1/widget/last-tips/%2?limit=10")
                       .arg(QString::fromLatin1(kTipplyApiBase), QString::fromLatin1(QUrl::toPercentEncoding(m_widgetUserId))));
    m_tipsReply = m_net.get(makeTipplyRequest(url, true));
    connect(m_tipsReply, &QNetworkReply::finished, this, [this] {
        QPointer<QNetworkReply> r = m_tipsReply;
        m_tipsReply = nullptr;
        if (!r) return;
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            const int httpStatus = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpStatus == 404)
                setStatusPill(QStringLiteral("Nieprawidłowy link widżetu"), QStringLiteral("error"));
            return;
        }
        const auto doc = QJsonDocument::fromJson(r->readAll());
        if (!doc.isArray()) return;
        const QJsonArray arr = doc.array();
        if (arr.isEmpty()) return;
        // Iterate oldest -> newest so newest ends up at top of m_history and displayed in spotlight
        for (int i = arr.size() - 1; i >= 0; --i) {
            if (!arr[i].isObject()) continue;
            const TipplyDonation d = parseDonationJson(arr[i].toObject());
            ingestDonation(d, false, i == 0);
        }
    });
}

void TipplyWidget::startRealtimeStream()
{
    if (m_widgetUserId.isEmpty()) return;
    stopRealtimeStream();

    const QUrl ticketUrl(QStringLiteral("%1/widget/%2/stream-ticket")
                             .arg(QString::fromLatin1(kTipplyApiBase), QString::fromLatin1(QUrl::toPercentEncoding(m_widgetUserId))));
    QNetworkRequest req = makeTipplyRequest(ticketUrl, true);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    m_ticketReply = m_net.post(req, QByteArray("{}"));
    connect(m_ticketReply, &QNetworkReply::finished, this, [this] {
        QPointer<QNetworkReply> r = m_ticketReply;
        m_ticketReply = nullptr;
        if (!r) return;
        r->deleteLater();
        if (m_widgetUserId.isEmpty()) return;
        if (r->error() != QNetworkReply::NoError) {
            const int httpStatus = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpStatus == 404) {
                setStatusPill(QStringLiteral("Nieprawidłowy link widżetu"), QStringLiteral("error"));
                return;
            }
            setStatusPill(QStringLiteral("Ponowne łączenie…"), QStringLiteral("connecting"));
            scheduleReconnect();
            return;
        }
        const auto doc = QJsonDocument::fromJson(r->readAll());
        const QString ticket = doc.object()["ticket"].toString().trimmed();
        if (ticket.isEmpty()) {
            scheduleReconnect();
            return;
        }

        QUrl sseUrl(QStringLiteral("%1/stream").arg(QString::fromLatin1(kTipplyEventsBase)));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("ticket"), ticket);
        q.addQueryItem(QStringLiteral("alerts"), QStringLiteral("1"));
        sseUrl.setQuery(q);

        QNetworkRequest sseReq = makeTipplyRequest(sseUrl, true);
        sseReq.setRawHeader("Accept", "text/event-stream");
        sseReq.setRawHeader("Cache-Control", "no-cache");
        m_sseBuffer.clear();
        m_sseReply = m_net.get(sseReq);
        connect(m_sseReply, &QNetworkReply::metaDataChanged, this, [this] {
            if (!m_sseReply) return;
            const int code = m_sseReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code >= 200 && code < 300) {
                m_reconnectMs = 2000;
                setStatusPill(QStringLiteral("Połączono na żywo"), QStringLiteral("live"));
            }
        });
        connect(m_sseReply, &QNetworkReply::readyRead, this, &TipplyWidget::handleSseChunk);
        connect(m_sseReply, &QNetworkReply::finished, this, [this] {
            if (m_sseReply) {
                m_sseReply->deleteLater();
                m_sseReply = nullptr;
            }
            if (!m_widgetUserId.isEmpty()) {
                setStatusPill(QStringLiteral("Rozłączono · wznawiam…"), QStringLiteral("connecting"));
                scheduleReconnect();
            }
        });
    });
}

void TipplyWidget::stopRealtimeStream()
{
    if (m_reconnectTimer) m_reconnectTimer->stop();
    if (m_ticketReply) {
        m_ticketReply->disconnect(this);
        m_ticketReply->abort();
        m_ticketReply->deleteLater();
        m_ticketReply = nullptr;
    }
    if (m_sseReply) {
        m_sseReply->disconnect(this);
        m_sseReply->abort();
        m_sseReply->deleteLater();
        m_sseReply = nullptr;
    }
    m_sseBuffer.clear();
}

void TipplyWidget::scheduleReconnect()
{
    if (m_widgetUserId.isEmpty() || !m_reconnectTimer) return;
    m_reconnectTimer->start(m_reconnectMs);
    m_reconnectMs = std::min(30000, m_reconnectMs * 2);
}

void TipplyWidget::handleSseChunk()
{
    if (!m_sseReply) return;
    m_sseBuffer.append(m_sseReply->readAll());
    m_sseBuffer.replace("\r\n", "\n");

    int sep = -1;
    while ((sep = m_sseBuffer.indexOf("\n\n")) >= 0) {
        const QByteArray rawBlock = m_sseBuffer.left(sep);
        m_sseBuffer.remove(0, sep + 2);
        if (rawBlock.trimmed().isEmpty()) continue;

        QString eventName = QStringLiteral("message");
        QByteArray dataPayload;
        const QList<QByteArray> lines = rawBlock.split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith(':')) continue;
            if (line.startsWith("event:")) {
                eventName = QString::fromUtf8(line.mid(6)).trimmed();
            } else if (line.startsWith("data:")) {
                QByteArray part = line.mid(5);
                if (part.startsWith(' ')) part.remove(0, 1);
                if (!dataPayload.isEmpty()) dataPayload.append('\n');
                dataPayload.append(part);
            }
        }
        if (!dataPayload.isEmpty())
            processSseEvent(eventName, dataPayload);
    }
}

void TipplyWidget::processSseEvent(const QString &eventName, const QByteArray &data)
{
    if (eventName != "alert" && eventName != "tip_consumed") return;
    const auto doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();
    if (!obj.contains("nickname") && !obj.contains("amount") && !obj.contains("message")) {
        // Some tip_consumed payloads notify a tip completed without carrying full fields — refresh last-tips
        if (eventName == "tip_consumed") fetchLastTips();
        return;
    }
    const TipplyDonation d = parseDonationJson(obj);
    ingestDonation(d, true, !d.isTest);
}

TipplyDonation TipplyWidget::parseDonationJson(const QJsonObject &obj)
{
    TipplyDonation d;
    d.id = obj["id"].toString().trimmed();
    d.donor = obj["nickname"].toString().trimmed();
    if (d.donor.isEmpty()) d.donor = QStringLiteral("Anonim");
    const qint64 amountMinor = qRound64(obj["amount"].toDouble(0.0));
    d.amountText = amountMinor > 0 ? formatAmountPln(amountMinor) : QString();
    d.message = obj["message"].toString().trimmed();
    const QString created = obj.contains("created_at") ? obj["created_at"].toString() : obj["createdAt"].toString();
    d.timestampText = formatTimestamp(created);
    d.goalTitle = obj.contains("goal_title") ? obj["goal_title"].toString().trimmed() : obj["goalTitle"].toString().trimmed();
    d.isTest = obj["test"].toBool(false);
    if (d.id.isEmpty())
        d.id = QStringLiteral("%1|%2|%3|%4").arg(d.donor, d.amountText, d.message, created);
    return d;
}

QString TipplyWidget::formatAmountPln(qint64 minorUnits)
{
    const bool neg = minorUnits < 0;
    const qint64 absVal = qAbs(minorUnits);
    const qint64 zl = absVal / 100;
    const qint64 gr = absVal % 100;
    return QStringLiteral("%1%2,%3 zł")
        .arg(neg ? QStringLiteral("-") : QString())
        .arg(zl)
        .arg(gr, 2, 10, QChar('0'));
}

QString TipplyWidget::formatTimestamp(const QString &iso)
{
    if (iso.trimmed().isEmpty()) return QDateTime::currentDateTime().toString("HH:mm");
    const QDateTime dt = QDateTime::fromString(iso.trimmed(), Qt::ISODateWithMs).isValid()
        ? QDateTime::fromString(iso.trimmed(), Qt::ISODateWithMs)
        : QDateTime::fromString(iso.trimmed(), Qt::ISODate);
    if (!dt.isValid()) return QDateTime::currentDateTime().toString("HH:mm");
    const QDateTime local = dt.toLocalTime();
    if (local.date() == QDate::currentDate()) return local.toString("HH:mm");
    return local.toString("dd.MM HH:mm");
}

void TipplyWidget::ingestDonation(const TipplyDonation &donation, bool fromLiveStream, bool persist)
{
    if (!donation.id.isEmpty() && m_seenIds.contains(donation.id)) return;
    if (!donation.id.isEmpty()) m_seenIds.insert(donation.id);

    // Replace placeholder saved entry if real history arrives
    if (m_history.size() == 1 && m_history[0].id.startsWith("saved_"))
        m_history.clear();

    m_history.prepend(donation);
    while (m_history.size() > 15) m_history.removeLast();

    rebuildHistoryList();
    displayDonation(donation, fromLiveStream);

    if (persist) {
        emit latestDonationChanged(donation.donor, donation.amountText, donation.message, donation.timestampText);
    }
}

void TipplyWidget::displayDonation(const TipplyDonation &donation, bool flashHighlight)
{
    m_displayed = donation;
    QString title = donation.donor.isEmpty() ? QStringLiteral("Anonim") : donation.donor;
    if (donation.isTest) title += QStringLiteral("  [TEST]");
    m_donorLabel->setText(title);

    m_amountBadge->setText(donation.amountText);
    m_amountBadge->setVisible(!donation.amountText.isEmpty());
    m_timeLabel->setText(donation.timestampText);

    if (donation.message.isEmpty()) {
        m_messageLabel->setText(QStringLiteral("(Brak wiadomości w donejcie)"));
        m_messageLabel->setStyleSheet("border: none; background: transparent; color: #7e8399; font-style: italic;");
    } else {
        m_messageLabel->setText(donation.message);
        m_messageLabel->setStyleSheet("border: none; background: transparent; color: #f0f2fa;");
    }
    updateMessageFontSize();
    m_copyMsgBtn->setEnabled(true);

    if (flashHighlight) {
        m_spotlightCard->setStyleSheet(
            "QFrame { background: #182923; border: 1px solid #2bd283; border-left: 4px solid #47f0a0; border-radius: 9px; }");
        m_flashTimer->start();
    }
}

void TipplyWidget::rebuildHistoryList()
{
    m_historyList->clear();
    for (int i = 0; i < m_history.size(); ++i) {
        const auto &d = m_history[i];
        QString snippet = d.message;
        snippet.replace('\n', ' ');
        if (snippet.size() > 54) snippet = snippet.left(54) + QStringLiteral("…");
        const QString line = snippet.isEmpty()
            ? QStringLiteral("%1  %2  •  %3").arg(d.timestampText, d.donor, d.amountText)
            : QStringLiteral("%1  %2 (%3): %4").arg(d.timestampText, d.donor, d.amountText, snippet);
        auto *it = new QListWidgetItem(line, m_historyList);
        it->setData(Qt::UserRole, i);
    }
    if (m_historyList->count() > 0) m_historyList->setCurrentRow(0);
}

void TipplyWidget::setStatusPill(const QString &text, const QString &state)
{
    m_statusPill->setText(text);
    if (state == "live") {
        m_statusPill->setStyleSheet(
            "background: #143326; color: #47f0a0; border: 1px solid #2bd283; border-radius: 6px;"
            "padding: 2px 8px; font-size: 8.5pt; font-weight: 700;");
    } else if (state == "error") {
        m_statusPill->setStyleSheet(
            "background: #351822; color: #ff6b86; border: 1px solid #fe2c55; border-radius: 6px;"
            "padding: 2px 8px; font-size: 8.5pt; font-weight: 700;");
    } else if (state == "connecting") {
        m_statusPill->setStyleSheet(
            "background: #2f2816; color: #ffd166; border: 1px solid #8a6d1f; border-radius: 6px;"
            "padding: 2px 8px; font-size: 8.5pt; font-weight: 600;");
    } else {
        m_statusPill->setStyleSheet(
            "background: #22242e; color: #9ea3b8; border: 1px solid #303344; border-radius: 6px;"
            "padding: 2px 8px; font-size: 8.5pt; font-weight: 600;");
    }
}

void TipplyWidget::updateMessageFontSize()
{
    if (!m_messageLabel) return;
    QFont f = m_messageLabel->font();
    f.setPointSize(m_msgFontPt);
    m_messageLabel->setFont(f);
}
