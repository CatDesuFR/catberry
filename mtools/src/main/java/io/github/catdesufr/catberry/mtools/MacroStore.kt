package io.github.catdesufr.catberry.mtools

import android.content.Context
import io.github.catdesufr.catberry.touch.Macro
import io.github.catdesufr.catberry.touch.decodeMacros
import io.github.catdesufr.catberry.touch.encodeMacros
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.io.File

/** The saved macros, in the app's own files (macros.json). */
object MacroStore {
    private val _macros = MutableStateFlow<List<Macro>>(emptyList())
    val macros: StateFlow<List<Macro>> = _macros
    private var file: File? = null

    fun load(ctx: Context) {
        if (file != null) return
        file = File(ctx.filesDir, "macros.json").also { f -> if (f.exists()) _macros.value = decodeMacros(f.readText()) }
    }

    fun set(list: List<Macro>) {
        _macros.value = list
        file?.let { f ->
            val tmp = File(f.path + ".tmp")
            tmp.writeText(encodeMacros(list))
            tmp.renameTo(f)
        }
    }

    fun newName(): String {
        val names = _macros.value.map { it.name }.toSet()
        return generateSequence(1) { it + 1 }.map { "Macro $it" }.first { it !in names }
    }
}
