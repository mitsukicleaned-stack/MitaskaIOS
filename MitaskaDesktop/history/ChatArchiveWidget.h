#pragma once

#include "ChatArchiveService.h"

#include <QWidget>

class QComboBox;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace Mitaska {

class ChatArchiveWidget final : public QWidget {
    Q_OBJECT

public:
    explicit ChatArchiveWidget(
        ChatArchiveService *service,
        QWidget *parent = nullptr);

    void setAccount(const QString &accountKey);
    void refreshChats();

signals:
    void errorOccurred(const QString &message);
    void information(const QString &message);

private:
    void refreshMessages();
    void exportSelectedChat();
    void deleteSelectedChat();
    [[nodiscard]] QString selectedChatKey() const;

    ChatArchiveService *m_service = nullptr;
    QString m_accountKey;

    QLineEdit *m_search = nullptr;
    QListWidget *m_chatList = nullptr;
    QPlainTextEdit *m_messages = nullptr;
    QComboBox *m_exportFormat = nullptr;
    QPushButton *m_exportButton = nullptr;
    QPushButton *m_deleteButton = nullptr;

    QList<ArchiveSearchResult> m_searchResults;
};

} // namespace Mitaska
