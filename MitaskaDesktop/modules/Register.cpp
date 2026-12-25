#include "MitaskaCore.h"
#include "QuickReplies.h"
#include "SmartBookmarks.h"
#include "AppearanceEngine.h"
#include "Translator.h"
#include "SmartFolders.h"
#include "DownloadManager.h"

Mitaska::Result<void> registerMitaskaModules(Mitaska::MitaskaCore &core) {
    using namespace Mitaska;

    auto result = core.addModule(std::make_unique<QuickRepliesModule>());
    if (!result.ok()) return result;
    result = core.addModule(std::make_unique<SmartBookmarksModule>());
    if (!result.ok()) return result;
    result = core.addModule(std::make_unique<AppearanceModule>());
    if (!result.ok()) return result;
    result = core.addModule(std::make_unique<TranslatorModule>());
    if (!result.ok()) return result;
    result = core.addModule(std::make_unique<SmartFoldersModule>());
    if (!result.ok()) return result;
    result = core.addModule(std::make_unique<DownloadManagerModule>());
    return result;
}
