package org.telegram.messenger.mitaska

import android.content.Context
import android.util.AtomicFile
import com.mitaska.core.SignedCatalogueCache
import java.io.File
import java.io.IOException

/** App-private, excluded from cloud backup; signature checked on every read. */
class AndroidSignedCatalogueCache(context: Context) : SignedCatalogueCache {
    private val file = AtomicFile(File(context.noBackupFilesDir, "mitaska-catalogue.json"))
    @Synchronized override fun read(): String? = try {
        file.openRead().use { input ->
            val bytes = input.readBytes()
            if (bytes.size > 1_048_576) null else bytes.toString(Charsets.UTF_8)
        }
    } catch (_: IOException) { null }

    @Synchronized override fun write(envelope: String) {
        val bytes = envelope.toByteArray(Charsets.UTF_8)
        require(bytes.size <= 1_048_576)
        val stream = file.startWrite()
        try {
            stream.write(bytes)
            file.finishWrite(stream)
        } catch (e: IOException) {
            file.failWrite(stream)
            throw e
        }
    }
}
