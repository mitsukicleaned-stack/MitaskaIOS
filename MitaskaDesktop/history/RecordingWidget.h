#pragma once

#include "RecordingTracker.h"

#include <QWidget>

class QLabel;
class QTimer;
class QVBoxLayout;

namespace Mitaska {

class RecordingWidget final : public QWidget {
    Q_OBJECT

public:
    explicit RecordingWidget(
        RecordingTracker *tracker,
        QWidget *parent = nullptr);

    void setContext(const QString &accountKey, const QString &chatKey);
    void clearContext();
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    [[nodiscard]] static QString duration(qint64 milliseconds);
    [[nodiscard]] static QString actionName(RecordingKind kind, bool active);
    [[nodiscard]] static QString missingMediaText(RecordingKind kind);

    RecordingTracker *m_tracker = nullptr;
    QString m_accountKey;
    QString m_chatKey;
    QVBoxLayout *m_layout = nullptr;
    QLabel *m_active = nullptr;
    QLabel *m_history = nullptr;
    QTimer *m_timer = nullptr;
};

} // namespace Mitaska
