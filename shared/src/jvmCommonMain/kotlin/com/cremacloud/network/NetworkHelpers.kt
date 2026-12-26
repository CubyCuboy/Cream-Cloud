package com.cremacloud.network

import com.cremacloud.core.tr

import com.cremacloud.core.CremaProtocol
import java.net.Inet4Address
import java.net.InetAddress
import java.net.NetworkInterface
import java.security.MessageDigest
import java.time.Instant
import java.time.temporal.ChronoUnit
import java.util.Base64

object NetworkHelpers {
    fun sha256Hex(bytes: ByteArray): String {
        val digest = MessageDigest.getInstance("SHA-256").digest(bytes)
        val sb = StringBuilder(digest.size * 2)
        for (b in digest) {
            val v = b.toInt() and 0xFF
            sb.append(HEX_CHARS[v ushr 4])
            sb.append(HEX_CHARS[v and 0x0F])
        }
        return sb.toString()
    }

    fun encodeBase64(bytes: ByteArray): String = Base64.getEncoder().encodeToString(bytes)

    fun decodeBase64(encoded: String): ByteArray = Base64.getDecoder().decode(encoded)

    fun currentIsoUtc(): String =
        Instant.now().truncatedTo(ChronoUnit.SECONDS).toString()

    fun enumerateLocalLanIpv4Addresses(): List<String> {
        val lan = mutableListOf<String>()
        val other = mutableListOf<String>()
        val interfaces = runCatching { NetworkInterface.getNetworkInterfaces()?.toList().orEmpty() }
            .getOrDefault(emptyList())

        for (iface in interfaces) {
            val isUp = runCatching { iface.isUp && !iface.isLoopback }.getOrDefault(false)
            if (!isUp) continue
            for (addr in iface.inetAddresses.toList()) {
                if (addr is Inet4Address && !addr.isLoopbackAddress && !addr.isLinkLocalAddress) {
                    val ip = addr.hostAddress ?: continue
                    if (isPrivateLanIpv4(ip)) {
                        if (ip !in lan) lan.add(ip)
                    } else {
                        if (ip !in other) other.add(ip)
                    }
                }
            }
        }
        return lan + other
    }

    fun enumerateBroadcastAddresses(): List<InetAddress> {
        val result = linkedSetOf<InetAddress>()
        runCatching { result.add(InetAddress.getByName("255.255.255.255")) }
        val interfaces = runCatching { NetworkInterface.getNetworkInterfaces()?.toList().orEmpty() }
            .getOrDefault(emptyList())
        for (iface in interfaces) {
            val isUp = runCatching { iface.isUp && !iface.isLoopback }.getOrDefault(false)
            if (!isUp) continue
            for (ifAddr in iface.interfaceAddresses) {
                val broadcast = ifAddr.broadcast
                if (broadcast is Inet4Address) {
                    result.add(broadcast)
                }
            }
        }
        return result.toList()
    }

    internal fun nearbyPrivateIpv4Addresses(): List<String> {
        val interfaces = runCatching { NetworkInterface.getNetworkInterfaces()?.toList().orEmpty() }
            .getOrDefault(emptyList())
        val local = interfaces.filter { runCatching { it.isUp && !it.isLoopback }.getOrDefault(false) }
            .flatMap { it.interfaceAddresses }
            .filter { it.address is Inet4Address && isPrivateLanIpv4(it.address.hostAddress.orEmpty()) }
        val ownAddresses = local.mapNotNull { it.address.hostAddress }.toSet()
        return local.asSequence()
            .flatMap {
                nearbyIpv4Addresses(it.address.address, it.networkPrefixLength.toInt()).asSequence()
            }
            .filterNot { it in ownAddresses }
            .distinct()
            .take(512)
            .toList()
    }

    internal fun nearbyIpv4Addresses(address: ByteArray, prefixLength: Int): List<String> {
        if (address.size != 4 || prefixLength !in 1..31) return emptyList()
        val prefix = address.take(3).joinToString(".") { (it.toInt() and 255).toString() }
        val own = address[3].toInt() and 255
        val blockSize = 1 shl (32 - prefixLength.coerceAtLeast(24))
        val first = (own / blockSize) * blockSize
        val last = first + blockSize - 1
        val hosts = when {
            prefixLength == 31 -> first..last
            prefixLength < 24 -> first..last
            else -> (first + 1) until last
        }
        return hosts.filter { it != own }.map { "$prefix.$it" }
    }

    fun normalizeBaseUrl(rawInput: String, defaultPort: Int = CremaProtocol.DEFAULT_HTTP_PORT): String {
        val trimmed = rawInput.trim().removeSuffix("/")
        require(trimmed.isNotEmpty()) { tr("core_server_address_empty") }
        val withScheme = if (trimmed.startsWith("http://", ignoreCase = true) ||
            trimmed.startsWith("https://", ignoreCase = true)
        ) {
            trimmed
        } else {
            "http://$trimmed"
        }
        val uri = java.net.URI(withScheme)
        val host = uri.host ?: throw IllegalArgumentException(tr("core_host_invalid", rawInput))
        val port = if (uri.port != -1) uri.port else defaultPort
        return "${uri.scheme.lowercase()}://$host:$port"
    }

    private fun isPrivateLanIpv4(ip: String): Boolean {
        if (ip.startsWith("192.168.") || ip.startsWith("10.")) return true
        if (ip.startsWith("172.")) {
            val second = ip.split('.').getOrNull(1)?.toIntOrNull() ?: return false
            return second in 16..31
        }
        return false
    }

    private const val HEX_CHARS = "0123456789abcdef"
}
