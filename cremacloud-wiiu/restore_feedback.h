#pragma once
#include <stdbool.h>

typedef enum {
    RESTORE_FEEDBACK_PREPARE, RESTORE_FEEDBACK_COMPARE, RESTORE_FEEDBACK_BACKUP,
    RESTORE_FEEDBACK_VERIFY, RESTORE_FEEDBACK_INSTALL, RESTORE_FEEDBACK_CONFIRM,
    RESTORE_FEEDBACK_COMPLETE, RESTORE_FEEDBACK_RECOVER
} RestoreFeedback;

static inline RestoreFeedback restore_feedback(unsigned progress)
{
    if(progress>100)return RESTORE_FEEDBACK_RECOVER;
    if(progress==100)return RESTORE_FEEDBACK_COMPLETE;
    if(progress==99)return RESTORE_FEEDBACK_CONFIRM;
    if(progress>=85)return RESTORE_FEEDBACK_INSTALL;
    if(progress>=5)return RESTORE_FEEDBACK_VERIFY;
    if(progress==4)return RESTORE_FEEDBACK_BACKUP;
    return progress?RESTORE_FEEDBACK_COMPARE:RESTORE_FEEDBACK_PREPARE;
}
