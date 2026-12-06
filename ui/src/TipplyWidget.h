#pragma once

#include <QList>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSet>
#include <QWidget>

class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkReply;
class QPushButton;
class QTimer;

struct TipplyDonation
{
    QString id;
    QString donor;
    QString amountText;
    QString message;
    QString timestampText;
    QString goalTitle;
    bool isTest = false;
};

class TipplyWidget final : public QWidget
{
    Q_OBJECT
public:
    explicit TipplyWidget(QWidget *parent = nullptr);
    ~TipplyWidget() override;

    void configure(const QString &profileUrl, const QString &widgetUrl);
    void restoreLastDonation(const QString &donor, const QString &amount, const QString &message, const QString &timestamp);
    QString profileUrl() const { return m_profileUrl; }
    QString widgetUrl() const { return m_widgetUrl; }

    static QString extractWidgetUserId(const QString &input);
    static QString extractProfileSlug(const QString &input);

signals:
    void profileUrlChanged(const QString &url);
    void widgetUrlChanged(const QString &url);
    void latestDonationChanged(const QString &donor, const QString &amount, const QString &message, const QString &timestamp);

private:
    void applyConfigFromInputs();
    void fetchPublicProfile();
    void fetchLastTips();
    void startRealtimeStream();
    void stopRealtimeStream();
    void scheduleReconnect();
    void handleSseChunk();
    void processSseEvent(const QString &eventName, const QByteArray &data);
    void ingestDonation(const TipplyDonation &donation, bool fromLiveStream, bool persist);
    void displayDonation(const TipplyDonation &donation, bool flashHighlight);
    void rebuildHistoryList();
    void setStatusPill(const QString &text, const QString &state);
    void updateMessageFontSize();
    static TipplyDonation parseDonationJson(const QJsonObject &obj);
    static QString formatAmountPln(qint64 minorUnits);
    static QString formatTimestamp(const QString &iso);

    QNetworkAccessManager m_net;
    QPointer<QNetworkReply> m_sseReply;
    QPointer<QNetworkReply> m_ticketReply;
    QPointer<QNetworkReply> m_tipsReply;
    QPointer<QNetworkReply> m_profileReply;

    QTimer *m_reconnectTimer = nullptr;
    QTimer *m_pollTimer = nullptr;
    QTimer *m_flashTimer = nullptr;
    int m_reconnectMs = 2000;
    QByteArray m_sseBuffer;

    QString m_profileUrl = QStringLiteral("https://tipply.pl/@zayo");
    QString m_profileSlug = QStringLiteral("zayo");
    QString m_widgetUrl;
    QString m_widgetUserId;
    bool m_profileVerified = false;
    int m_msgFontPt = 13;

    QList<TipplyDonation> m_history;
    QSet<QString> m_seenIds;
    TipplyDonation m_displayed;

    // UI elements
    QLabel *m_creatorBadge = nullptr;
    QLabel *m_statusPill = nullptr;
    QPushButton *m_settingsToggleBtn = nullptr;
    QFrame *m_setupBox = nullptr;
    QLineEdit *m_profileEdit = nullptr;
    QLineEdit *m_widgetEdit = nullptr;

    QFrame *m_spotlightCard = nullptr;
    QLabel *m_donorLabel = nullptr;
    QLabel *m_amountBadge = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_messageLabel = nullptr;
    QPushButton *m_copyMsgBtn = nullptr;

    QListWidget *m_historyList = nullptr;
};
