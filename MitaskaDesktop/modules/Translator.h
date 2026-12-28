#pragma once
#include <QPointer>
// Adapters must dispatch callbacks on the Qt application thread.
#include "MitaskaCore.h"
#include <QHash>

namespace Mitaska {

struct IncomingMessageKey {
    QString accountId;
    QString peerId;
    QString topicId;
    qint64 messageId = 0;
    quint64 contentRevision = 0;
    bool operator==(const IncomingMessageKey &) const = default;
};

struct DraftTranslationTarget {
    QString accountId;
    QString peerId;
    QString topicId;
    quint64 draftRevision = 0;
};

class ITranslationProvider : public QObject {
public:
    using Callback = std::function<void(quint64, Result<QString>)>;
    virtual ~ITranslationProvider() = default;
    virtual QString id() const = 0;
    virtual int privacyNoticeVersion() const = 0;
    virtual bool remote() const = 0;
    virtual void translate(quint64 requestId, const QString &text,
        const QString &sourceLanguage, const QString &targetLanguage, Callback callback) = 0;
    virtual void cancel(quint64 requestId) = 0;
};

class ITranslationEditor : public QObject {
public:
    virtual ~ITranslationEditor() = default;
    virtual bool incomingValid(const IncomingMessageKey &key) const = 0;
    virtual bool draftValid(const DraftTranslationTarget &target) const = 0;
    virtual void showIncoming(const IncomingMessageKey &key,
                              const QString &translatedText) = 0;
    virtual void showOriginal(const IncomingMessageKey &key) = 0;
    virtual void showDraftTranslation(const DraftTranslationTarget &target,
                                      const QString &text) = 0;
    virtual Result<void> insertTranslatedDraft(const DraftTranslationTarget &target,
                                               const QString &text) = 0;
};

class TranslatorService : public QObject {
public:
    explicit TranslatorService(SettingsManager *settings);
    ~TranslatorService() override;
    void reload();
    void cancelAll();
    Result<quint64> translateIncoming(const IncomingMessageKey &key, const QString &text,
        const QString &targetLanguage, ITranslationProvider *provider, ITranslationEditor *editor);
    Result<quint64> translateDraft(const DraftTranslationTarget &target, const QString &text,
        const QString &targetLanguage, ITranslationProvider *provider, ITranslationEditor *editor);
    Result<void> insertDraft(const DraftTranslationTarget &target, ITranslationEditor *editor);
    void showOriginal(const IncomingMessageKey &key, ITranslationEditor *editor);

private:
    bool consent(ITranslationProvider *provider);
    void pruneDeadProviders();
    quint64 next_ = 1;
    SettingsManager *settings_;
    QHash<quint64, QPointer<ITranslationProvider>> pending_;
    QHash<QString, QString> incoming_;
    QHash<QString, QString> drafts_;
};

class TranslatorModule final : public IMitaskaModule {
public:
    ModuleDescriptor descriptor() const override;
    Result<void> initialize(const ModuleContext &context) override;
    Result<void> start() override;
    void stop() override;
    void sessionChanged() override;
private:
    std::unique_ptr<TranslatorService> service_;
};

} // namespace Mitaska
