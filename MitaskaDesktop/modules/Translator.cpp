#include "Translator.h"
#include <QCryptographicHash>
#include <QRegularExpression>

namespace Mitaska {
namespace {

QString normalized(QString language) {
    language = language.trimmed().toLower().replace('_', '-');
    static const QRegularExpression valid("^(auto|[a-z]{2,3}(-[a-z0-9]{2,8})?)$");
    return valid.match(language).hasMatch() ? language : QString();
}

QString keyOf(const IncomingMessageKey &key) {
    return key.accountId + QLatin1Char(':') + key.peerId + QLatin1Char(':') +
        key.topicId + QLatin1Char(':') + QString::number(key.messageId)
        + QLatin1Char(':') + QString::number(key.contentRevision);
}

QString keyOf(const DraftTranslationTarget &key) {
    return key.accountId + QLatin1Char(':') + key.peerId + QLatin1Char(':') + key.topicId + QLatin1Char(':') + QString::number(key.draftRevision);
}

} // namespace

TranslatorService::TranslatorService(SettingsManager *settings) : settings_(settings) {}
TranslatorService::~TranslatorService() { cancelAll(); }

void TranslatorService::pruneDeadProviders() {
    for (auto it=pending_.begin();it!=pending_.end();) {
        if (!it.value()) it=pending_.erase(it);
        else ++it;
    }
}

void TranslatorService::reload() {
    cancelAll();
    incoming_.clear();
    drafts_.clear();
}

void TranslatorService::cancelAll() {
    const auto requests = pending_;
    pending_.clear();
    for (auto it = requests.cbegin(); it != requests.cend(); ++it)
        if (it.value()) it.value()->cancel(it.key());
}

bool TranslatorService::consent(ITranslationProvider *provider) {
    if (!provider->remote()) return true;
    const auto key = "translator.consent." + provider->id();
    const auto value = settings_->value(SettingScope::Account, key).toObject();
    return value.value("accepted").toBool() &&
        value.value("noticeVersion").toInt() == provider->privacyNoticeVersion();
}

Result<quint64> TranslatorService::translateIncoming(const IncomingMessageKey &key,
        const QString &text, const QString &targetLanguage, ITranslationProvider *provider,
        ITranslationEditor *editor) {
    pruneDeadProviders();
    const auto target = normalized(targetLanguage);
    if (!provider || !editor || key.accountId != settings_->accountId() ||
        !editor->incomingValid(key) || text.isEmpty() || text.size() > 200000 ||
        target.isEmpty() || target == "auto" || pending_.size() >= 32 || !consent(provider))
        return Result<quint64>::failure(error(ErrorCode::Permission, "Translation unavailable"));

    const auto id = next_++;
    pending_.insert(id, provider);
    provider->translate(id, text, "auto", target,
        [this, guard=QPointer<TranslatorService>(this), id, key, editor=QPointer<ITranslationEditor>(editor)](quint64 returnedId, Result<QString> result) mutable {
            if (!guard || !pending_.remove(id) || returnedId!=id || !editor
                || key.accountId!=settings_->accountId() || !editor->incomingValid(key)) return;
            if (result.ok() && result.value().size()<=200000) {
                const auto cacheKey=keyOf(key);
                if (incoming_.size()>=64 && !incoming_.contains(cacheKey)) incoming_.erase(incoming_.begin());
                incoming_.insert(cacheKey, result.value());
                editor->showIncoming(key, result.value());
            }
        });
    return Result<quint64>::success(id);
}

Result<quint64> TranslatorService::translateDraft(const DraftTranslationTarget &target,
        const QString &text, const QString &targetLanguage, ITranslationProvider *provider,
        ITranslationEditor *editor) {
    pruneDeadProviders();
    const auto language = normalized(targetLanguage);
    if (!provider || !editor || target.accountId != settings_->accountId() ||
        !editor->draftValid(target) || text.isEmpty() || text.size() > 200000 ||
        language.isEmpty() || language == "auto" || pending_.size() >= 32 || !consent(provider))
        return Result<quint64>::failure(error(ErrorCode::Permission, "Translation unavailable"));

    const auto id = next_++;
    pending_.insert(id, provider);
    provider->translate(id, text, "auto", language,
        [this, guard=QPointer<TranslatorService>(this), id, target, editor=QPointer<ITranslationEditor>(editor)](quint64 returnedId, Result<QString> result) mutable {
            if (!guard || !pending_.remove(id) || returnedId!=id || !editor
                || target.accountId!=settings_->accountId() || !editor->draftValid(target)) return;
            if (result.ok() && result.value().size()<=200000) {
                const auto key = keyOf(target);
                if (drafts_.size() >= 16 && !drafts_.contains(key)) drafts_.erase(drafts_.begin());
                drafts_.insert(key, result.value());
                editor->showDraftTranslation(target, result.value());
            }
        });
    return Result<quint64>::success(id);
}

Result<void> TranslatorService::insertDraft(
        const DraftTranslationTarget &target, ITranslationEditor *editor) {
    if (!editor || target.accountId != settings_->accountId() || !editor->draftValid(target))
        return Result<void>::failure(error(ErrorCode::Permission, "Draft changed"));
    const auto text = drafts_.value(keyOf(target));
    if (text.isEmpty()) return Result<void>::failure(error(ErrorCode::NotFound, "No translation"));
    return editor->insertTranslatedDraft(target, text);
}

void TranslatorService::showOriginal(const IncomingMessageKey &key, ITranslationEditor *editor) {
    if (key.accountId!=settings_->accountId()) return;
    incoming_.remove(keyOf(key));
    if (editor && editor->incomingValid(key)) editor->showOriginal(key);
}

ModuleDescriptor TranslatorModule::descriptor() const {
    return {"mitaska.translator", QObject::tr("Translator"), 1, {}};
}
Result<void> TranslatorModule::initialize(const ModuleContext &context) {
    service_ = std::make_unique<TranslatorService>(context.settings);
    service_->reload();
    return Result<void>::success();
}
Result<void> TranslatorModule::start() { return Result<void>::success(); }
void TranslatorModule::stop() { if (service_) service_->cancelAll(); }
void TranslatorModule::sessionChanged() { if (service_) service_->reload(); }

} // namespace Mitaska
