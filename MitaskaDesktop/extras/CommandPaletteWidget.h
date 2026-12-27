#pragma once

#include "CommandRegistry.h"

#include <QDialog>

class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace Mitaska {

class CommandPaletteWidget final : public QDialog {
    Q_OBJECT

public:
    explicit CommandPaletteWidget(
        CommandRegistry *registry,
        QWidget *parent = nullptr);

    void openForAccount(const QString &accountKey);

signals:
    void commandError(const QString &message);
    void preferencesChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void executeItem(QListWidgetItem *item);

    CommandRegistry *m_registry = nullptr;
    QLineEdit *m_search = nullptr;
    QListWidget *m_results = nullptr;
    QString m_accountKey;
};

} // namespace Mitaska
