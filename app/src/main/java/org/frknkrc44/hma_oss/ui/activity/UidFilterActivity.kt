package org.frknkrc44.hma_oss.ui.activity

import android.os.Bundle
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import com.google.android.material.button.MaterialButton
import com.google.android.material.materialswitch.MaterialSwitch
import icu.nullptr.hidemyapplist.service.ConfigManager
import icu.nullptr.hidemyapplist.service.ServiceClient
import icu.nullptr.hidemyapplist.common.JsonConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.frknkrc44.hma_oss.BuildConfig
import org.frknkrc44.hma_oss.R
import java.io.File
import java.util.concurrent.TimeUnit

/** The manager owns the switch; the matching backend owns policy publication. */
class UidFilterActivity : AppCompatActivity() {
    private lateinit var state: TextView
    private lateinit var toggle: MaterialSwitch
    private lateinit var install: MaterialButton
    private var updating = false
    private fun ready() = ServiceClient.serviceVersionName == BuildConfig.VERSION_NAME

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = getString(R.string.uid_filter_activity_title)
        val dp = resources.displayMetrics.density
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding((24 * dp).toInt(), (36 * dp).toInt(), (24 * dp).toInt(), (24 * dp).toInt())
        }
        fun text(message: String, size: Float = 15f) = TextView(this).apply {
            text = message; textSize = size
            setPadding(0, (10 * dp).toInt(), 0, (10 * dp).toInt())
            box.addView(this, ViewGroup.LayoutParams(-1, -2))
        }
        text(getString(R.string.uid_filter_activity_header), 24f)
        text(getString(R.string.uid_filter_activity_description))
        text(getString(R.string.uid_filter_activity_behavior))
        state = text(getString(R.string.uid_filter_activity_loading))
        toggle = MaterialSwitch(this).apply { text = getString(R.string.uid_filter_activity_toggle); box.addView(this) }
        install = MaterialButton(this).apply {
            text = getString(R.string.uid_filter_activity_install)
            box.addView(this)
            setOnClickListener { installBackend() }
        }
        MaterialButton(this).apply {
            text = getString(R.string.uid_filter_activity_refresh); box.addView(this)
            setOnClickListener { refresh() }
        }
        text(getString(R.string.uid_filter_activity_details))
        MaterialButton(this).apply { text = getString(R.string.uid_filter_activity_back); box.addView(this); setOnClickListener { finish() } }
        val scroll = android.widget.ScrollView(this).apply { addView(box) }
        setContentView(scroll)
        toggle.setOnCheckedChangeListener { _, enabled -> if (!updating) change(enabled) }
        refresh()
    }

    private fun refresh() {
        updating = true
        val available = ready()
        toggle.isEnabled = available
        if (available) {
            ConfigManager.init()
            toggle.isChecked = ConfigManager.uidFilterEnabled
            state.text = getString(
                R.string.uid_filter_activity_backend_status,
                ServiceClient.serviceVersionName,
                ServiceClient.uidFilterStatus,
            )
        } else {
            toggle.isChecked = false
            state.text = getString(
                R.string.uid_filter_activity_backend_missing,
                ServiceClient.serviceVersionName ?: getString(R.string.service_not_connected),
            )
        }
        updating = false
    }

    private fun change(enabled: Boolean) {
        toggle.isEnabled = false
        lifecycleScope.launch {
            val outcome = withContext(Dispatchers.IO) {
                runCatching {
                    check(ready()) { "后端版本不匹配" }
                    ConfigManager.uidFilterEnabled = enabled
                    check(JsonConfig.parse(ServiceClient.config).let { (it.uidFilterEnabled && it.uidFilterRevision == 3) == enabled }) { "后端未确认开关状态" }
                    var status = "PENDING"
                    for (attempt in 0 until 300) {
                        status = ServiceClient.uidFilterStatus
                        if ((enabled && status.startsWith("READY ")) || (!enabled && status == "OFF") || status.startsWith("ERROR")) break
                        Thread.sleep(100)
                    }
                    check(if (enabled) status.startsWith("READY ") else status == "OFF") { "规则尚未就绪：$status，请刷新后重试" }
                    val stopped = ServiceClient.restartUidFilterTargets()
                    "${if (enabled) "已启用规则" else "已关闭规则"}，已结束 $stopped 个受保护应用。重新打开后生效。\n规则状态：$status"
                }
            }
            refresh()
            state.text = outcome.getOrElse {
                getString(R.string.uid_filter_activity_not_finished, it.message.orEmpty())
            }
        }
    }

    private fun installBackend() {
        install.isEnabled = false
        state.text = getString(R.string.uid_filter_activity_update_in_progress)
        lifecycleScope.launch {
            val result = withContext(Dispatchers.IO) {
                runCatching {
                    val folder = File(filesDir, "uid-payload").apply { mkdirs() }
                    java.util.zip.ZipInputStream(assets.open("uid-backend.zip")).use { zip ->
                        while (true) {
                            val item = zip.nextEntry ?: break
                            require(!item.name.contains("..") && !item.name.startsWith("/"))
                            val target = File(folder, item.name)
                            if (item.isDirectory) target.mkdirs() else {
                                target.parentFile?.mkdirs()
                                target.outputStream().use { zip.copyTo(it) }
                            }
                        }
                    }
                    val command = "sh '${File(folder, "install-backend.sh").absolutePath}' '${folder.absolutePath}'"
                    val process = ProcessBuilder("su", "-c", command).redirectErrorStream(true).start()
                    val output = StringBuilder()
                    val reader = Thread { process.inputStream.bufferedReader().useLines { lines ->
                        lines.forEach { if (output.length < 16000) output.append(it).append('\n') }
                    } }.apply { isDaemon = true; start() }
                    if (!process.waitFor(120, TimeUnit.SECONDS)) { process.destroy(); error("Root 操作超时，请查看模块状态") }
                    reader.join(1000)
                    check(process.exitValue() == 0) { output.toString() }
                    output.toString()
                }
            }
            install.isEnabled = true
            state.text = result.getOrElse {
                getString(R.string.uid_filter_activity_update_not_finished, it.message.orEmpty())
            }
        }
    }
}
