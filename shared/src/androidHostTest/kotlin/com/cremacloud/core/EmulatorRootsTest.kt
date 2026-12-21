package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class EmulatorRootsTest {
    @Test fun nativeProvidersRequireMatchingRootAndBothGrants() {
        for (emulator in WiiUEmulator.entries) {
            val authority = "${emulator.androidPackage}.provider"
            val other = WiiUEmulator.entries.single { it != emulator }
            for (root in listOf("root/", "root/mlc01")) {
                assertTrue(emulator.acceptsTree(authority, root, true, true, false))
                assertFalse(other.acceptsTree(authority, root, true, true, true))
                assertFalse(emulator.acceptsTree(authority, root, false, true, false))
                assertFalse(emulator.acceptsTree(authority, root, true, false, true))
            }
            assertFalse(emulator.acceptsTree(authority, "root/mlc01/usr/save", true, true, true))
        }
    }

    @Test fun sharedRootsNeedExplicitBindingAndNeverUseAndroidData() {
        val authority = "com.android.externalstorage.documents"
        val emulator = WiiUEmulator.FRACTAL
        for (root in listOf("primary:Documents/Fractal", "C002-C105:My games/mlc01")) {
            assertFalse(emulator.acceptsTree(authority, root, true, true, false))
            assertTrue(emulator.acceptsTree(authority, root, true, true, true))
        }
        assertFalse(emulator.acceptsTree(authority, "primary:Android/data/dev.dfd.fractal/files", true, true, true))
        assertFalse(emulator.acceptsTree(authority, "primary:Documents/../Android/data", true, true, true))
    }
}
