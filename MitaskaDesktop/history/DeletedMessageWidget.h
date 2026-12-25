#pragma once

#include "DeletedMessageArchive.h"

#include <QWidget>

class QLineEdit;
class QListWidget;
class QPlainTextEdit;

namespace Mitaska {

class DeletedMessageWidget final : public QWidget {
    Q_OBJECT

public:
    explicit DeletedMessageWidget(
        DeletedMessageArchive *archive,
        QWidget *parent = nullptr);

    void setAccount(const QString &accountKey);
    void refresh();

private:
    DeletedMessageArchive *m_archive = nullptr;
    QString m_accountKey;
    QLineEdit *m_search = nullptr;
    QListWidget *m_list = nullptr;
    QPlainTextEdit *m_details = nullptr;
    QList<DeletedMessageRecord> m_visible;
};

} // namespace Mitaska
