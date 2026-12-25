#pragma once

#include "ActivityTracker.h"

#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace Mitaska {

class ActivityWidget final : public QWidget {
    Q_OBJECT

public:
    explicit ActivityWidget(
        ActivityTracker *tracker,
        QWidget *parent = nullptr);

    void setContext(
        const QString &accountKey,
        const QString &chatKey);

    void clearContext();

public slots:
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    [[nodiscard]] static QString durationText(qint64 milliseconds);
    [[nodiscard]] static QString historyText(const ActivityEvent &event);

    ActivityTracker *m_tracker = nullptr;
    QString m_accountKey;
    QString m_chatKey;
    QVBoxLayout *m_layout = nullptr;
    QLabel *m_activeLabel = nullptr;
    QLabel *m_historyLabel = nullptr;
    QTimer *m_refreshTimer = nullptr;
};

} // namespace Mitaska
