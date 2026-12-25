#include "ActivityWidget.h"

#include <QLabel>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace Mitaska {

ActivityWidget::ActivityWidget(
        ActivityTracker *tracker,
        QWidget *parent)
    : QWidget(parent)
    , m_tracker(tracker) {
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(4);

    m_activeLabel = new QLabel(this);
    m_activeLabel->setWordWrap(true);
    m_activeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_layout->addWidget(m_activeLabel);

    m_historyLabel = new QLabel(this);
    m_historyLabel->setWordWrap(true);
    m_historyLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_layout->addWidget(m_historyLabel);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(250);
    m_refreshTimer->setTimerType(Qt::CoarseTimer);

    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
        refresh();
    });

    if (m_tracker) {
        connect(
            m_tracker,
            &ActivityTracker::activityChanged,
            this,
            [this](const QString &account, const QString &chat) {
                if (account == m_accountKey && chat == m_chatKey) {
                    refresh();
                }
            });
    }

    refresh();
}

void ActivityWidget::setContext(
        const QString &accountKey,
        const QString &chatKey) {
    m_accountKey = accountKey;
    m_chatKey = chatKey;
    refresh();
}

void ActivityWidget::clearContext() {
    m_accountKey.clear();
    m_chatKey.clear();
    refresh();
}

void ActivityWidget::refresh() {
    if (!m_tracker
            || m_accountKey.isEmpty()
            || m_chatKey.isEmpty()
            || !m_tracker->isActive()
            || !m_tracker->chatSettings(m_accountKey, m_chatKey).enabled) {
        m_activeLabel->clear();
        m_historyLabel->clear();
        hide();
        return;
    }

    m_tracker->maintenance();
    show();

    const QDateTime now = QDateTime::currentDateTimeUtc();
    auto active = m_tracker->activeActivities(m_accountKey, m_chatKey);

    std::sort(active.begin(), active.end(),
        [](const ActiveActivity &left, const ActiveActivity &right) {
            return left.startedAtUtc < right.startedAtUtc;
        });

    QStringList activeLines;
    for (const auto &session : active) {
        const qint64 duration = qMax<qint64>(
            0,
            session.startedAtUtc.msecsTo(now));

        activeLines.push_back(QStringLiteral("✏️ Печатает… %1 · начало %2")
            .arg(
                durationText(duration),
                session.startedAtUtc.toLocalTime().toString(
                    QStringLiteral("HH:mm"))));
    }

    m_activeLabel->setText(activeLines.join(QLatin1Char('\n')));
    m_activeLabel->setVisible(!activeLines.isEmpty());

    auto events = m_tracker->history()->events(m_accountKey, m_chatKey);
    std::sort(events.begin(), events.end(),
        [](const ActivityEvent &left, const ActivityEvent &right) {
            return left.endedAtUtc > right.endedAtUtc;
        });

    constexpr qsizetype kVisibleHistoryEvents = 20;
    if (events.size() > kVisibleHistoryEvents) {
        events.erase(events.begin() + kVisibleHistoryEvents, events.end());
    }

    QStringList historyBlocks;
    for (const auto &event : events) {
        historyBlocks.push_back(historyText(event));
    }

    m_historyLabel->setText(historyBlocks.join(QStringLiteral("\n\n")));
    m_historyLabel->setVisible(!historyBlocks.isEmpty());
}

void ActivityWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    m_refreshTimer->start();
    refresh();
}

void ActivityWidget::hideEvent(QHideEvent *event) {
    m_refreshTimer->stop();
    QWidget::hideEvent(event);
}

QString ActivityWidget::durationText(qint64 milliseconds) {
    const qint64 seconds = qMax<qint64>(0, milliseconds) / 1000;

    if (seconds < 60) {
        return QStringLiteral("около %1 сек.").arg(seconds);
    }

    const qint64 minutes = seconds / 60;
    const qint64 remainder = seconds % 60;

    if (remainder == 0) {
        return QStringLiteral("около %1 мин.").arg(minutes);
    }

    return QStringLiteral("около %1 мин. %2 сек.")
        .arg(minutes)
        .arg(remainder);
}

QString ActivityWidget::historyText(const ActivityEvent &event) {
    const QString firstLine = QStringLiteral("✏️ Печатал %1 · %2")
        .arg(
            durationText(event.durationMilliseconds),
            event.endedAtUtc.toLocalTime().toString(QStringLiteral("HH:mm")));

    // Независимо от причины завершения не утверждается, что пользователь
    // намеренно отменил сообщение.
    const QString secondLine = event.messageReceived
        ? QStringLiteral("Сообщение поступило.")
        : QStringLiteral("Сообщение не поступило.");

    return firstLine + QLatin1Char('\n') + secondLine;
}

} // namespace Mitaska
