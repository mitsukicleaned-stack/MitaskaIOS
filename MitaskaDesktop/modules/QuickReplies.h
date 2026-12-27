#pragma once
#include "MitaskaCore.h"
#include <QDateTime>
#include <QListWidget>
#include <QLineEdit>
#include <QWidget>

namespace Mitaska {

struct QuickReplyTarget {
    QString accountId;
    QString peerId;
    QString topicId;
    quint64 draftRevision = 0;
};

class IQuickReplyEditor {
public:
    virtual ~IQuickReplyEditor() = default;
    virtual bool canInsert(const QuickReplyTarget &target) const = 0;
    virtual Result<void> insertText(const QuickReplyTarget &target,
                                    const QString &text) = 0;
};

struct QuickReply {
    QString id;
    QString name;
    QString shortcut;
    QString categoryId;
    QString text;
};

class QuickReplyService {
public:
    explicit QuickReplyService(SettingsManager *settings);
    void reload();
    Result<QString> addCategory(const QString &name);
    QHash<QString,QString> categories() const;
    Result<QString> add(const QString &name, const QString &shortcut,
                        const QString &categoryId, const QString &text);
    Result<void> update(const QuickReply &reply);
    Result<void> remove(const QString &id);
    Result<void> restoreLastRemoved();
    QList<QuickReply> search(const QString &query, const QString &categoryId = {}) const;
    QString preview(const QString &id) const;
    Result<void> insert(const QString &id, const QuickReplyTarget &target,
                        IQuickReplyEditor *editor) const;

private:
    Result<void> save();
    SettingsManager *settings_;
    QList<QuickReply> replies_;
    QHash<QString, QString> categories_;
    std::optional<QuickReply> removed_;
};

class QuickRepliesModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    ModuleContext context_;
    std::unique_ptr<QuickReplyService> service_;
};

class QuickReplyWidget final : public QWidget {
public:
    explicit QuickReplyWidget(QuickReplyService *service, QWidget *parent = nullptr);
private:
    void refresh();
    QuickReplyService *service_;
    QLineEdit *search_;
    QListWidget *list_;
};

} // namespace Mitaska
