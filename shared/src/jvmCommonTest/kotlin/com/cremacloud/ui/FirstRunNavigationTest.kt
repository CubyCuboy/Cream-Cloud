package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals

class FirstRunNavigationTest {
    @Test fun normalFlowDoesNotSkipSound() {
        assertEquals(SetupStep.SOUND, nextSetupStep(SetupStep.LOOK, false))
    }

    @Test fun anEditFromReviewReturnsDirectly() {
        for (step in SetupStep.entries) assertEquals(SetupStep.REVIEW, nextSetupStep(step, true))
    }
}