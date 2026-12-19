package icu.nullptr.hidemyapplist.data

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

class UpdateInfo(
    val versionName: String,
    val content: String,
    val downloadUrl: String,
)

private const val CONNECT_TIMEOUT_MS = 5_000
private const val READ_TIMEOUT_MS = 8_000
private const val MAX_RESPONSE_BYTES = 512 * 1024

suspend fun fetchLatestUpdate(): UpdateInfo? = withContext(Dispatchers.IO) {
    val connection = (URL(AppConstants.UPDATE_CHECK_URL).openConnection() as HttpURLConnection).apply {
        connectTimeout = CONNECT_TIMEOUT_MS
        readTimeout = READ_TIMEOUT_MS
        requestMethod = "GET"
        setRequestProperty("Accept", "application/vnd.github+json")
        setRequestProperty("User-Agent", "HMA-OSS-UID/${android.os.Build.VERSION.SDK_INT}")
    }

    try {
        if (connection.responseCode !in 200..299) return@withContext null
        val bytes = connection.inputStream.use { input ->
            val output = java.io.ByteArrayOutputStream()
            val buffer = ByteArray(8 * 1024)
            var total = 0
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                total += count
                if (total > MAX_RESPONSE_BYTES) return@withContext null
                output.write(buffer, 0, count)
            }
            output.toByteArray()
        }
        val json = JSONObject(bytes.toString(Charsets.UTF_8))
        UpdateInfo(
            versionName = json.optString("tag_name").takeIf { it.isNotBlank() } ?: return@withContext null,
            content = json.optString("body"),
            downloadUrl = json.optString("html_url").takeIf { it.startsWith("https://") }
                ?: return@withContext null,
        )
    } catch (_: Exception) {
        null
    } finally {
        connection.disconnect()
    }
}
