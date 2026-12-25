package com.cremacloud.ui

import androidx.datastore.preferences.core.*
import com.cremacloud.updates.*
import kotlin.test.*

class VerifiedInstallFlowTest {
    private val release=UpdateRelease("1.0.4",7,"notes","CreamCloud-Android.apk",12345,"a".repeat(64))
    private val store=PendingUpdateStore(UpdateTarget.ANDROID)
    @Test fun passiveChecksAndConsumedRequestsNeverLaunch() {
        for(gate in InstallGate.entries.filterNot { it == InstallGate.WAIT_IDLE || it == InstallGate.REQUESTED_PERMISSION })
            assertFalse(shouldDispatchInstaller(gate,true,true,true),gate.name)
        assertTrue(shouldDispatchInstaller(InstallGate.WAIT_IDLE,true,true,false))
        assertFalse(shouldDispatchInstaller(InstallGate.RETRY,true,true,true))
    }
    @Test fun doesNotLaunchFromHomeOrDuringTransfers() {
        for(gate in listOf(InstallGate.WAIT_IDLE,InstallGate.REQUESTED_PERMISSION)) {
            assertFalse(shouldDispatchInstaller(gate,false,true,true))
            assertFalse(shouldDispatchInstaller(gate,true,false,true))
        }
    }
    @Test fun returnFromPermissionRequiresActualGrant() {
        assertFalse(shouldDispatchInstaller(InstallGate.REQUESTED_PERMISSION,true,true,false))
        assertTrue(shouldDispatchInstaller(InstallGate.REQUESTED_PERMISSION,true,true,true))
        assertFalse(shouldDispatchInstaller(InstallGate.NEED_PERMISSION,true,true,true))
    }
    @Test fun recoverOnlyTheRecentlyRequestedPermissionHandoff() {
        val p=mutablePreferencesOf()
        store.write(p,PendingUpdate(release,"/own/folder/file.apk",InstallGate.REQUESTED_PERMISSION,1000))
        assertEquals(InstallGate.REQUESTED_PERMISSION,store.read(p,6,1100)?.gate)
        assertEquals(InstallGate.NEED_PERMISSION,store.read(p,6,2000000)?.gate)
        assertNull(store.read(p,7,1100)); assertNull(store.read(p,null,1100))
        assertNull(PendingUpdateStore(UpdateTarget.WINDOWS).read(p,1,1100))
    }
    @Test fun aRestartDoesNotSilentlyLaunchOrRepeatAnOpenedInstaller() {
        val p=mutablePreferencesOf()
        for(gate in listOf(InstallGate.WAIT_IDLE,InstallGate.RETRY,InstallGate.OPENED,InstallGate.BLOCKED,InstallGate.UNSIGNED)) {
            store.write(p,PendingUpdate(release,"/own/folder/file.apk",gate,1000))
            val restored=assertNotNull(store.read(p,6,1100))
            assertEquals(release,restored.release)
            assertFalse(shouldDispatchInstaller(restored.gate,true,true,true))
        }
        store.clear(p);assertNull(store.read(p,6,1100))
    }
    @Test fun assetTagPersistsButLegacyTagNeedsSignedCatalogRecovery() {
        val p=mutablePreferencesOf()
        val tagged=release.copy(tag="android-windows-v1.0.8")
        store.write(p,PendingUpdate(tagged,"/own/folder/file.apk",InstallGate.REQUESTED_PERMISSION,1000))
        assertEquals(tagged,store.read(p,6,1100)?.release)
        assertFalse(assertNotNull(store.read(p,6,1100)).legacyTag)
        p.remove(stringPreferencesKey("updates_android_verified_tag"))
        val legacy=assertNotNull(store.read(p,6,1100))
        assertTrue(legacy.legacyTag)
        assertEquals(PREVIEW_RELEASE_TAG,legacy.release.tag)
        p[stringPreferencesKey("updates_android_verified_tag")]="../arbitrary"
        assertNull(store.read(p,6,1100))
    }
    @Test fun invalidPersistedMetadataCannotArmAnInstaller() {
        val p=mutablePreferencesOf()
        store.write(p,PendingUpdate(release.copy(sha256="invalid"),"/own/folder/file.apk",InstallGate.WAIT_IDLE,1000))
        assertNull(store.read(p,6,1100))
    }
}
