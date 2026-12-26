package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertTrue
import kotlin.test.assertFalse
import kotlin.test.assertEquals

class UpdateNoticePolicyTest {
    @Test fun checksOnlyStrictlyNewerNativeBuilds() {
        val p=UpdateNoticePolicy()
        assertFalse(p.mayPrompt(4, null, 0L))
        assertFalse(p.mayPrompt(4,4,0L))
        assertFalse(p.mayPrompt(3,4,0L))
        assertTrue(p.mayPrompt(5,4,0L))
    }
    @Test fun omitOneReleaseNotWholeChannel() {
        val p=UpdateNoticePolicy().after(UpdateChoice.SKIP,5,0L)
        assertFalse(p.mayPrompt(5,4,1L)); assertTrue(p.mayPrompt(6,4,1L))
    }
    @Test fun snoozeSurvivesRestartButNotNewBuild() {
        val p=UpdateNoticePolicy().after(UpdateChoice.LATER, 5, 2000L)
        assertFalse(p.mayPrompt(5,4,2001L))
        assertTrue(p.mayPrompt(6,4,2001L))
        assertTrue(p.mayPrompt(5,4,2000L+86_400_000L))
    }
    @Test fun disableIsNotSkip() {
        val p=UpdateNoticePolicy().after(UpdateChoice.DISABLE,5,0L)
        assertFalse(p.mayPrompt(6,4,0L)); assertEquals(0,p.skipped)
        assertTrue(p.copy(automatic=true).mayPrompt(5,4,1L))
    }
    @Test fun privacyAndOptionalDrivePrecedeReview() {
        assertEquals(SetupStep.PRIVACY,nextSetupStep(SetupStep.EMULATORS,false))
        assertEquals(SetupStep.DRIVE,nextSetupStep(SetupStep.PRIVACY,false))
        assertEquals(SetupStep.REVIEW,nextSetupStep(SetupStep.DRIVE,false))
    }
    @Test fun wizardResumesButNeverSkipsMissingStoragePermission() {
        assertEquals(SetupStep.LANGUAGE,restoreSetupStep("UNKNOWN","/some/folder"))
        assertEquals(SetupStep.FILES,restoreSetupStep("REVIEW",null))
        assertEquals(SetupStep.DRIVE,restoreSetupStep("DRIVE","/some/folder"))
        assertTrue(onboardingIsComplete(true,false,true,false))
        assertFalse(onboardingIsComplete(false,true,true,false))
    }
}
