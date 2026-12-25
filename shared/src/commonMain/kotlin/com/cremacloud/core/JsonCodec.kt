package com.cremacloud.core

/**
 * Lightweight, pure-Kotlin RFC-8259 JSON AST, parser, and deterministic formatter.
 * Used across all targets without requiring external compiler plugins.
 */
sealed interface JsonValue {
    data object Null : JsonValue
    data class Bool(val value: Boolean) : JsonValue
    data class Num(val raw: String) : JsonValue {
        fun asLong(): Long = raw.toLongOrNull()
            ?: raw.toDoubleOrNull()?.toLong()
            ?: throw IllegalArgumentException("Not a valid integer: $raw")

        fun asInt(): Int = asLong().toInt()
    }

    data class Str(val value: String) : JsonValue
    data class Arr(val items: List<JsonValue>) : JsonValue
    data class Obj(val entries: Map<String, JsonValue>) : JsonValue {
        fun stringOrNull(key: String): String? = (entries[key] as? Str)?.value
        fun string(key: String): String = stringOrNull(key)
            ?: throw IllegalArgumentException("Missing or non-string JSON field '$key'")

        fun intOrNull(key: String): Int? = (entries[key] as? Num)?.asInt()
        fun int(key: String): Int = intOrNull(key)
            ?: throw IllegalArgumentException("Missing or non-int JSON field '$key'")

        fun longOrNull(key: String): Long? = (entries[key] as? Num)?.asLong()
        fun long(key: String): Long = longOrNull(key)
            ?: throw IllegalArgumentException("Missing or non-long JSON field '$key'")

        fun boolOrNull(key: String): Boolean? = (entries[key] as? Bool)?.value
        fun bool(key: String): Boolean = boolOrNull(key)
            ?: throw IllegalArgumentException("Missing or non-boolean JSON field '$key'")

        fun objOrNull(key: String): Obj? = entries[key] as? Obj
        fun arrayOrNull(key: String): Arr? = entries[key] as? Arr
    }
}

fun jsonObjectOf(vararg pairs: Pair<String, Any?>): JsonValue.Obj {
    val map = LinkedHashMap<String, JsonValue>(pairs.size)
    for ((k, v) in pairs) {
        map[k] = toJsonValue(v)
    }
    return JsonValue.Obj(map)
}

fun toJsonValue(value: Any?): JsonValue = when (value) {
    null -> JsonValue.Null
    is JsonValue -> value
    is Boolean -> JsonValue.Bool(value)
    is Int -> JsonValue.Num(value.toString())
    is Long -> JsonValue.Num(value.toString())
    is Double -> JsonValue.Num(value.toString())
    is Float -> JsonValue.Num(value.toString())
    is String -> JsonValue.Str(value)
    is List<*> -> JsonValue.Arr(value.map { toJsonValue(it) })
    is Map<*, *> -> {
        val map = LinkedHashMap<String, JsonValue>()
        for ((k, v) in value) {
            map[k.toString()] = toJsonValue(v)
        }
        JsonValue.Obj(map)
    }
    else -> JsonValue.Str(value.toString())
}

object JsonCodec {
    fun parse(input: String): JsonValue = parse(input, strict = false)

    /** Security-sensitive local protocols may reject noncanonical syntax,
     * duplicate fields and pathological nesting without changing the legacy
     * JSON tolerance of the app's unrelated protocols. */
    fun parseStrictObject(input: String): JsonValue.Obj =
        parse(input, strict = true) as? JsonValue.Obj
            ?: throw IllegalArgumentException("Expected strict JSON object")

    private fun parse(input: String, strict: Boolean): JsonValue {
        val parser = Parser(input, strict)
        val result = parser.readValue()
        parser.skipWhitespace()
        if (!parser.isAtEnd()) {
            throw IllegalArgumentException("Unexpected trailing JSON content at index ${parser.index}")
        }
        return result
    }

    fun parseObject(input: String): JsonValue.Obj {
        val parsed = parse(input)
        return parsed as? JsonValue.Obj
            ?: throw IllegalArgumentException("Expected JSON object")
    }

    fun stringify(value: JsonValue, pretty: Boolean = false): String {
        val sb = StringBuilder()
        writeJson(sb, value, pretty, depth = 0)
        if (pretty) sb.append('\n')
        return sb.toString()
    }

    private fun writeJson(sb: StringBuilder, value: JsonValue, pretty: Boolean, depth: Int) {
        when (value) {
            JsonValue.Null -> sb.append("null")
            is JsonValue.Bool -> sb.append(if (value.value) "true" else "false")
            is JsonValue.Num -> sb.append(value.raw)
            is JsonValue.Str -> writeEscapedString(sb, value.value)
            is JsonValue.Arr -> {
                if (value.items.isEmpty()) {
                    sb.append("[]")
                    return
                }
                sb.append('[')
                value.items.forEachIndexed { idx, item ->
                    if (idx > 0) sb.append(',')
                    if (pretty) {
                        sb.append('\n')
                        repeat(depth + 1) { sb.append("  ") }
                    }
                    writeJson(sb, item, pretty, depth + 1)
                }
                if (pretty) {
                    sb.append('\n')
                    repeat(depth) { sb.append("  ") }
                }
                sb.append(']')
            }
            is JsonValue.Obj -> {
                if (value.entries.isEmpty()) {
                    sb.append("{}")
                    return
                }
                sb.append('{')
                var first = true
                for ((k, v) in value.entries) {
                    if (!first) sb.append(',')
                    first = false
                    if (pretty) {
                        sb.append('\n')
                        repeat(depth + 1) { sb.append("  ") }
                    }
                    writeEscapedString(sb, k)
                    sb.append(if (pretty) ": " else ":")
                    writeJson(sb, v, pretty, depth + 1)
                }
                if (pretty) {
                    sb.append('\n')
                    repeat(depth) { sb.append("  ") }
                }
                sb.append('}')
            }
        }
    }

    private fun writeEscapedString(sb: StringBuilder, s: String) {
        sb.append('"')
        for (ch in s) {
            when (ch) {
                '"' -> sb.append("\\\"")
                '\\' -> sb.append("\\\\")
                '\b' -> sb.append("\\b")
                '\u000C' -> sb.append("\\f")
                '\n' -> sb.append("\\n")
                '\r' -> sb.append("\\r")
                '\t' -> sb.append("\\t")
                else -> {
                    if (ch.code < 0x20) {
                        sb.append("\\u")
                        sb.append(ch.code.toString(16).padStart(4, '0'))
                    } else {
                        sb.append(ch)
                    }
                }
            }
        }
        sb.append('"')
    }

    private class Parser(private val src: String, private val strict: Boolean) {
        private var nodes = 0
        var index: Int = 0
            private set

        fun isAtEnd(): Boolean = index >= src.length

        fun skipWhitespace() {
            while (index < src.length && (if (strict) src[index] in " \t\r\n" else src[index].isWhitespace())) {
                index++
            }
        }

        fun readValue(depth: Int = 0): JsonValue {
            if (strict) require(depth <= 24 && ++nodes <= 16_384) { "JSON structure limit exceeded" }
            skipWhitespace()
            if (isAtEnd()) throw IllegalArgumentException("Unexpected end of JSON input")
            return when (val ch = src[index]) {
                '{' -> readObject(depth)
                '[' -> readArray(depth)
                '"' -> JsonValue.Str(readString())
                't', 'f' -> readBoolean()
                'n' -> readNull()
                '-', in '0'..'9' -> readNumber()
                else -> throw IllegalArgumentException("Unexpected char '$ch' at index $index")
            }
        }

        private fun readObject(depth: Int): JsonValue.Obj {
            expect('{')
            skipWhitespace()
            val map = LinkedHashMap<String, JsonValue>()
            if (peek() == '}') {
                index++
                return JsonValue.Obj(map)
            }
            while (true) {
                skipWhitespace()
                if (peek() != '"') throw IllegalArgumentException("Expected string key at index $index")
                val key = readString()
                skipWhitespace()
                expect(':')
                if (strict) require(key !in map) { "Duplicate JSON field" }
                val value = readValue(depth + 1)
                map[key] = value
                skipWhitespace()
                when (val next = peek()) {
                    ',' -> index++
                    '}' -> {
                        index++
                        return JsonValue.Obj(map)
                    }
                    else -> throw IllegalArgumentException("Expected ',' or '}' at index $index, got '$next'")
                }
            }
        }

        private fun readArray(depth: Int): JsonValue.Arr {
            expect('[')
            skipWhitespace()
            val list = ArrayList<JsonValue>()
            if (peek() == ']') {
                index++
                return JsonValue.Arr(list)
            }
            while (true) {
                list.add(readValue(depth + 1))
                skipWhitespace()
                when (val next = peek()) {
                    ',' -> index++
                    ']' -> {
                        index++
                        return JsonValue.Arr(list)
                    }
                    else -> throw IllegalArgumentException("Expected ',' or ']' at index $index, got '$next'")
                }
            }
        }

        private fun readString(): String {
            expect('"')
            val sb = StringBuilder()
            while (index < src.length) {
                val ch = src[index++]
                when (ch) {
                    '"' -> {
                        val value = sb.toString()
                        if (strict) {
                            var i = 0
                            while (i < value.length) {
                                val c = value[i++]
                                if (c in '\uD800'..'\uDBFF') {
                                    require(i < value.length && value[i++] in '\uDC00'..'\uDFFF')
                                } else require(c !in '\uDC00'..'\uDFFF')
                            }
                        }
                        return value
                    }
                    '\\' -> {
                        if (isAtEnd()) throw IllegalArgumentException("Unterminated escape sequence")
                        when (val esc = src[index++]) {
                            '"' -> sb.append('"')
                            '\\' -> sb.append('\\')
                            '/' -> sb.append('/')
                            'b' -> sb.append('\b')
                            'f' -> sb.append('\u000C')
                            'n' -> sb.append('\n')
                            'r' -> sb.append('\r')
                            't' -> sb.append('\t')
                            'u' -> {
                                if (index + 4 > src.length) {
                                    throw IllegalArgumentException("Invalid unicode escape at index $index")
                                }
                                val hex = src.substring(index, index + 4)
                                index += 4
                                if (strict) require(hex.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' })
                                sb.append(hex.toInt(16).toChar())
                            }
                            else -> throw IllegalArgumentException("Unknown escape '\\$esc'")
                        }
                    }
                    else -> {
                        if (strict) require(ch >= ' ') { "Unescaped JSON control" }
                        sb.append(ch)
                    }
                }
            }
            throw IllegalArgumentException("Unterminated string literal")
        }

        private fun readBoolean(): JsonValue.Bool {
            return if (src.startsWith("true", index)) {
                index += 4
                JsonValue.Bool(true)
            } else if (src.startsWith("false", index)) {
                index += 5
                JsonValue.Bool(false)
            } else {
                throw IllegalArgumentException("Invalid boolean at index $index")
            }
        }

        private fun readNull(): JsonValue.Null {
            if (src.startsWith("null", index)) {
                index += 4
                return JsonValue.Null
            }
            throw IllegalArgumentException("Invalid null at index $index")
        }

        private fun readNumber(): JsonValue.Num {
            val start = index
            if (src[index] == '-') index++
            while (index < src.length && (src[index].isDigit() || src[index] in ".eE+-")) {
                index++
            }
            val raw = src.substring(start, index)
            if ((strict && !Regex("-?(0|[1-9][0-9]*)([.][0-9]+)?([eE][+-]?[0-9]+)?").matches(raw)) || raw.toDoubleOrNull() == null) {
                throw IllegalArgumentException("Invalid number '$raw' at index $start")
            }
            return JsonValue.Num(raw)
        }

        private fun peek(): Char {
            if (isAtEnd()) throw IllegalArgumentException("Unexpected end of JSON input")
            return src[index]
        }

        private fun expect(expected: Char) {
            if (isAtEnd() || src[index] != expected) {
                throw IllegalArgumentException("Expected '$expected' at index $index")
            }
            index++
        }
    }
}
