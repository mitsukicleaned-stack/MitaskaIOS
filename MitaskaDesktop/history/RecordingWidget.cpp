#include "RecordingWidget.h"

#include <QHideEvent>
#include <QLabel>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace Mitaska {

RecordingWidget::RecordingWidget(
        RecordingTracker *tracker,
        QWidget *parent)
    : QWidget(parent)
    , m_tracker(tracker) {
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);

    m_active = new QLabel(this);
    m_active->setWordWrap(true);
    m_active->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_layout->addWidget(m_active);

    m_history = new QLabel(this);
    m_history->setWordWrap(true);
    m_history->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_layout->addWidget(m_history);

    m_timer = new QTimer(this);
    m_timer->setInterval(250);
    m_timer->setTimerType(Qt::CoarseTimer);
    connect(m_timer, &QTimer::timeout, this, [this] { refresh(); });

    if (tracker) {
        connect(tracker, &RecordingTracker::changed, this,
            [this](const QString &account, const QString &chat) {
                if (account == m_accountKey && chat == m_chatKey) {
                    refresh();
                }
            });
    }

    refresh();
}

void RecordingWidget::setContext(
        const QString &accountKey,
        const QString &chatKey) {
    m_accountKey = accountKey;
    m_chatKey = chatKey;
    refresh();
}

void RecordingWidget::clearContext() {
    setContext(QString(), QString());
}

QString RecordingWidget::duration(qint64 milliseconds) {
    const qint64 seconds = qMax<qint64>(0, milliseconds) / 1000;
    if (seconds < 60) {
        return QStringLiteral("около %1 секунд").arg(seconds);
    }

    return QStringLiteral("около %1 мин. %2 сек.")
        .arg(seconds / 60)
        .arg(seconds % 60);
}

QString RecordingWidget::actionName(RecordingKind kind, bool active) {
    switch (kind) {
    case RecordingKind::Voice:
        return active
            ? QStringLiteral("🎙 Записывает голосовое")
            : QStringLiteral("🎙 Записывал голосовое");
    case RecordingKind::Round:
        return active
            ? QStringLiteral("📹 Записывает кружочек")
            : QStringLiteral("📹 Записывал кружочек");
    case RecordingKind::Video:
        return active
            ? QStringLiteral("🎥 Записывает видео")
            : QStringLiteral("🎥 Записывал видео");
    case RecordingKind::Upload:
        return active
            ? QStringLiteral("📎 Загружает медиафайл")
            : QStringLiteral("📎 Загружал медиафайл");
    }
    return QStringLiteral("Медиаактивность");
}

QString RecordingWidget::missingMediaText(RecordingKind kind) {
    switch (kind) {
    case RecordingKind::Voice:
        return QStringLiteral("Голосовое не поступило.");
    case RecordingKind::Round:
        return QStringLiteral("Видеосообщение не поступило.");
    case RecordingKind::Video:
        return QStringLiteral("Видео не поступило.");
    case RecordingKind::Upload:
        return QStringLiteral("Медиафайл не поступил.");
    }
    return QStringLiteral("Медиа не поступило.");
}

void RecordingWidget::refresh() {
    if (!m_tracker
            || m_accountKey.isEmpty()
            || m_chatKey.isEmpty()
            || !m_tracker->isActive()
            || !m_tracker->settings(m_accountKey).enabled) {
        m_active->clear();
        m_history->clear();
        hide();
        return;
    }

    m_tracker->maintenance();
    show();

    const auto now = QDateTime::currentDateTimeUtc();
    const auto active = m_tracker->activeRecordings(m_accountKey, m_chatKey);
    QStringList activeLines;

    for (const auto &session : active) {
        activeLines.push_back(QStringLiteral("%1… %2 · начало %3")
            .arg(
                actionName(session.kind, true),
                duration(session.startedAtUtc.msecsTo(now)),
                session.startedAtUtc.toLocalTime().toString(
                    QStringLiteral("HH:mm"))));
    }

    m_active->setText(activeLines.join(QLatin1Char('\n')));
    m_active->setVisible(!activeLines.isEmpty());

    auto events = m_tracker->history()->events(m_accountKey, m_chatKey);
    std::sort(events.begin(), events.end(),
        [](const RecordingEvent &left, const RecordingEvent &right) {
            return left.endedAtUtc > right.endedAtUtc;
        });

    if (events.size() > 20) {
        events.erase(events.begin() + 20, events.end());
    }

    QStringList blocks;
    for (const auto &event : events) {
        const QString first = QStringLiteral("%1 %2 · %3")
            .arg(
                actionName(event.kind, false),
                duration(event.durationMilliseconds),
                event.endedAtUtc.toLocalTime().toString(QStringLiteral("HH:mm")));

        const QString second = event.mediaReceived
            ? QStringLiteral("Медиа поступило.")
            : missingMediaText(event.kind);

        blocks.push_back(first + QLatin1Char('\n') + second);
    }

    m_history->setText(blocks.join(QStringLiteral("\n\n")));
    m_history->setVisible(!blocks.isEmpty());
}

void RecordingWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    m_timer->start();
    refresh();
}

void RecordingWidget::hideEvent(QHideEvent *event) {
    m_timer->stop();
    QWidget::hideEvent(event);
}

} // namespace Mitaska
